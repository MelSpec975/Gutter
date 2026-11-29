// SPDX-License-Identifier: GPL-3.0-or-later
#include "epubsource.h"

#include "archivereader.h"

#include <QCoreApplication>
#include <QDir>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <QXmlStreamReader>

namespace
{

const QString ContainerPath = QStringLiteral("META-INF/container.xml");
const QString EncryptionPath = QStringLiteral("META-INF/encryption.xml");
const QString RightsPath = QStringLiteral("META-INF/rights.xml");

QString tr(const char *text)
{
    return QCoreApplication::translate("EpubSource", text);
}

struct ManifestItem {
    QString path; // resolved archive path
    QString mediaType;
};

struct Package {
    QHash<QString, ManifestItem> manifest; // by id
    QStringList spine; // ids, in reading order
    bool rightToLeft = false;
    QString title;
    QString series;
    QString seriesIndex;
};

// Turns an href found in @p baseFile into a path inside the archive.
QString resolve(const QString &baseFile, const QString &href)
{
    QString target = href.section(QLatin1Char('#'), 0, 0);
    target = QUrl::fromPercentEncoding(target.toUtf8());
    if (target.isEmpty()) {
        return {};
    }
    if (target.startsWith(QLatin1Char('/'))) {
        return QDir::cleanPath(target.mid(1));
    }
    const qsizetype slash = baseFile.lastIndexOf(QLatin1Char('/'));
    const QString dir = slash < 0 ? QString() : baseFile.left(slash + 1);
    return QDir::cleanPath(dir + target);
}

QString rootFilePath(const QByteArray &containerXml)
{
    QXmlStreamReader reader(containerXml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement() && reader.name() == QLatin1String("rootfile")) {
            return reader.attributes().value(QLatin1String("full-path")).toString();
        }
    }
    return {};
}

Package parsePackage(const QString &opfPath, const QByteArray &opf)
{
    Package package;
    QXmlStreamReader reader(opf);
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement()) {
            continue;
        }
        const auto attributes = reader.attributes();
        if (reader.name() == QLatin1String("title") && reader.namespaceUri() == QLatin1String("http://purl.org/dc/elements/1.1/")) {
            const QString title = reader.readElementText().simplified();
            if (package.title.isEmpty()) {
                package.title = title;
            }
        } else if (reader.name() == QLatin1String("meta")) {
            // Series: Calibre's <meta name="calibre:series" content="…"/>, or
            // EPUB 3's <meta property="belongs-to-collection">…</meta>.
            const auto name = attributes.value(QLatin1String("name"));
            const auto property = attributes.value(QLatin1String("property"));
            if (name == QLatin1String("calibre:series")) {
                package.series = attributes.value(QLatin1String("content")).toString().simplified();
            } else if (name == QLatin1String("calibre:series_index")) {
                package.seriesIndex = attributes.value(QLatin1String("content")).toString().trimmed();
            } else if (property == QLatin1String("belongs-to-collection")) {
                const QString series = reader.readElementText().simplified();
                if (package.series.isEmpty()) {
                    package.series = series;
                }
            } else if (property == QLatin1String("group-position")) {
                const QString index = reader.readElementText().trimmed();
                if (package.seriesIndex.isEmpty()) {
                    package.seriesIndex = index;
                }
            }
        } else if (reader.name() == QLatin1String("item")) {
            package.manifest.insert(attributes.value(QLatin1String("id")).toString(),
                                    {resolve(opfPath, attributes.value(QLatin1String("href")).toString()),
                                     attributes.value(QLatin1String("media-type")).toString()});
        } else if (reader.name() == QLatin1String("spine")) {
            package.rightToLeft = attributes.value(QLatin1String("page-progression-direction")) == QLatin1String("rtl");
        } else if (reader.name() == QLatin1String("itemref")) {
            package.spine.append(attributes.value(QLatin1String("idref")).toString());
        }
    }
    return package;
}

// The first picture a page's XHTML or SVG shows: <img src>, or an SVG
// <image href> / <image xlink:href>. Regular expressions rather than an XML
// parser, because real-world EPUB pages often use HTML entities that a
// strict XML parser rejects.
QString firstImageReference(const QByteArray &markup)
{
    static const QRegularExpression pattern(
        QStringLiteral(R"re(<(?:img\b[^>]*?\bsrc|image\b[^>]*?\b(?:xlink:)?href)\s*=\s*["']([^"']+)["'])re"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = pattern.match(QString::fromUtf8(markup));
    return match.hasMatch() ? match.captured(1) : QString();
}

// Files the EPUB says are encrypted (fonts are often "obfuscated", which is
// harmless; encrypted pages or images mean DRM).
QSet<QString> encryptedFiles(const QByteArray &encryptionXml)
{
    QSet<QString> files;
    QXmlStreamReader reader(encryptionXml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (reader.isStartElement() && reader.name() == QLatin1String("CipherReference")) {
            // URIs are relative to the root of the container.
            files.insert(resolve(QString(), reader.attributes().value(QLatin1String("URI")).toString()));
        }
    }
    return files;
}

} // namespace

namespace EpubSource
{

std::optional<Book> readBook(const QString &path, QString *error)
{
    auto fail = [error](const QString &message) -> std::optional<Book> {
        if (error) {
            *error = message;
        }
        return std::nullopt;
    };

    QString archiveError;
    const QStringList entries = ArchiveReader::listEntries(path, &archiveError);
    if (entries.isEmpty()) {
        return fail(archiveError.isEmpty() ? tr("The EPUB is empty.") : archiveError);
    }
    const QSet<QString> entrySet(entries.cbegin(), entries.cend());

    const auto meta = ArchiveReader::readEntries(path, {ContainerPath, EncryptionPath, RightsPath});
    if (meta.contains(RightsPath)) {
        return fail(tr("This EPUB is protected by DRM, so Gutter can't open it."));
    }

    const QString opfPath = rootFilePath(meta.value(ContainerPath));
    if (opfPath.isEmpty() || !entrySet.contains(opfPath)) {
        return fail(tr("The EPUB is damaged: it has no package file."));
    }
    const Package package = parsePackage(opfPath, ArchiveReader::readEntry(path, opfPath));

    // Read every markup page in the spine in one pass.
    QSet<QString> markupFiles;
    for (const QString &id : package.spine) {
        const ManifestItem item = package.manifest.value(id);
        if (!item.mediaType.startsWith(QLatin1String("image/")) || item.mediaType == QLatin1String("image/svg+xml")) {
            markupFiles.insert(item.path);
        }
    }
    const auto markup = ArchiveReader::readEntries(path, markupFiles);

    QStringList pages;
    int textOnlyPages = 0;
    for (const QString &id : package.spine) {
        const ManifestItem item = package.manifest.value(id);
        QString image;
        if (item.mediaType.startsWith(QLatin1String("image/")) && item.mediaType != QLatin1String("image/svg+xml")) {
            image = item.path;
        } else if (const QString ref = firstImageReference(markup.value(item.path)); !ref.isEmpty()) {
            image = resolve(item.path, ref);
        } else {
            ++textOnlyPages;
            continue;
        }
        if (entrySet.contains(image) && ArchiveReader::isImageFile(image)) {
            pages.append(image);
        }
    }

    if (pages.isEmpty()) {
        if (textOnlyPages > 0) {
            return fail(tr("This EPUB is a text book rather than a comic, so it has no pages to show. Try a book reader such as Arianna."));
        }
        return fail(tr("The EPUB has no pages Gutter can show."));
    }

    const QSet<QString> encrypted = encryptedFiles(meta.value(EncryptionPath));
    for (const QString &page : std::as_const(pages)) {
        if (encrypted.contains(page)) {
            return fail(tr("This EPUB is protected by DRM, so Gutter can't open it."));
        }
    }

    Book book;
    book.pages = pages;
    book.rightToLeft = package.rightToLeft;
    book.title = package.title;
    book.series = package.series;
    // Calibre writes whole issues as "3.0".
    book.seriesIndex = package.seriesIndex.endsWith(QLatin1String(".0")) ? package.seriesIndex.chopped(2) : package.seriesIndex;
    return book;
}

std::shared_ptr<ArchiveSource> open(const QString &path, QString *error)
{
    const std::optional<Book> book = readBook(path, error);
    if (!book) {
        return nullptr;
    }
    std::shared_ptr<ArchiveSource> source = ArchiveSource::fromEntries(path, book->pages);
    source->setPrefersRightToLeft(book->rightToLeft);
    return source;
}

} // namespace EpubSource
