// SPDX-License-Identifier: GPL-3.0-or-later
#include "bookinfo.h"

#include "archivereader.h"
#include "epubsource.h"
#include "imagedecoder.h"
#include "pdfsource.h"

#include <QFileInfo>
#include <QRegularExpression>
#include <QXmlStreamReader>

#include <poppler-qt6.h>

namespace
{

enum class Format { Archive, Pdf, Epub };

Format formatOf(const QString &path)
{
    QFile file(path);
    QByteArray head;
    if (file.open(QIODevice::ReadOnly)) {
        head = file.read(64);
    }
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (head.startsWith("%PDF") || suffix == QLatin1String("pdf")) {
        return Format::Pdf;
    }
    if ((head.startsWith("PK") && head.contains("mimetypeapplication/epub+zip")) || suffix == QLatin1String("epub")) {
        return Format::Epub;
    }
    return Format::Archive;
}

QString stripLeadingZeros(const QString &number)
{
    qsizetype i = 0;
    while (i + 1 < number.size() && number.at(i) == QLatin1Char('0') && number.at(i + 1).isDigit()) {
        ++i;
    }
    return number.mid(i);
}

void readComicInfo(const QByteArray &xml, BookInfo *info)
{
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement()) {
            continue;
        }
        const auto name = reader.name();
        if (name == QLatin1String("Pages")) {
            reader.skipCurrentElement();
            continue;
        }
        if (name == QLatin1String("ComicInfo")) {
            continue;
        }
        const QString text = reader.readElementText().simplified();
        if (name == QLatin1String("Title")) {
            info->title = text;
        } else if (name == QLatin1String("Series")) {
            info->series = text;
        } else if (name == QLatin1String("Number")) {
            info->number = stripLeadingZeros(text);
        } else if (name == QLatin1String("Writer")) {
            info->writer = text;
        } else if (name == QLatin1String("Volume")) {
            info->volume = text.toInt();
        } else if (name == QLatin1String("Year")) {
            info->year = text.toInt();
        } else if (name == QLatin1String("Manga")) {
            info->rightToLeft = text.compare(QLatin1String("YesAndRightToLeft"), Qt::CaseInsensitive) == 0;
        }
    }
}

void readArchive(const QString &path, BookInfo *info)
{
    const QStringList pages = ArchiveReader::listPages(path);
    info->pageCount = pages.size();
    info->broken = pages.isEmpty();

    for (const QString &name : ArchiveReader::listEntries(path)) {
        if (name.compare(QLatin1String("ComicInfo.xml"), Qt::CaseInsensitive) == 0) {
            readComicInfo(ArchiveReader::readEntry(path, name), info);
            break;
        }
    }
}

void readPdf(const QString &path, BookInfo *info)
{
    std::unique_ptr<Poppler::Document> document = Poppler::Document::load(path);
    if (!document || document->isLocked()) {
        info->broken = true;
        return;
    }
    info->pageCount = document->numPages();
    info->title = document->info(QStringLiteral("Title")).simplified();
    info->writer = document->info(QStringLiteral("Author")).simplified();
    info->broken = info->pageCount <= 0;
}

void readEpub(const QString &path, BookInfo *info)
{
    const std::optional<EpubSource::Book> book = EpubSource::readBook(path, nullptr);
    if (!book) {
        info->broken = true;
        return;
    }
    info->pageCount = book->pages.size();
    info->title = book->title;
    info->series = book->series;
    info->number = stripLeadingZeros(book->seriesIndex);
    info->rightToLeft = book->rightToLeft;
}

bool isPlainNumber(const QString &text, double *value)
{
    static const QRegularExpression number(QStringLiteral("^-?\\d+(\\.\\d+)?$"));
    if (!number.match(text).hasMatch()) {
        return false;
    }
    *value = text.toDouble();
    return true;
}

} // namespace

QString BookInfo::displayTitle() const
{
    QString base = series;
    if (!base.isEmpty() && !number.isEmpty()) {
        // "Saga #3", but "Saga Annual 1" rather than "Saga #Annual 1".
        base += (number.front().isDigit() ? QStringLiteral(" #") : QStringLiteral(" ")) + number;
    }
    if (base.isEmpty()) {
        return title.isEmpty() ? QFileInfo(path).completeBaseName() : title;
    }
    return base;
}

QJsonObject BookInfo::toJson() const
{
    QJsonObject o;
    o[QLatin1String("path")] = path;
    o[QLatin1String("size")] = size;
    o[QLatin1String("modified")] = modified;
    o[QLatin1String("added")] = added;
    auto put = [&o](const char *key, const QString &value) {
        if (!value.isEmpty()) {
            o[QLatin1String(key)] = value;
        }
    };
    put("title", title);
    put("series", series);
    put("number", number);
    put("writer", writer);
    if (volume) {
        o[QLatin1String("volume")] = volume;
    }
    if (year) {
        o[QLatin1String("year")] = year;
    }
    o[QLatin1String("pageCount")] = pageCount;
    if (rightToLeft) {
        o[QLatin1String("rightToLeft")] = true;
    }
    if (broken) {
        o[QLatin1String("broken")] = true;
    }
    return o;
}

BookInfo BookInfo::fromJson(const QJsonObject &o)
{
    BookInfo info;
    info.path = o.value(QLatin1String("path")).toString();
    info.size = o.value(QLatin1String("size")).toInteger();
    info.modified = o.value(QLatin1String("modified")).toInteger();
    info.added = o.value(QLatin1String("added")).toInteger();
    info.title = o.value(QLatin1String("title")).toString();
    info.series = o.value(QLatin1String("series")).toString();
    info.number = o.value(QLatin1String("number")).toString();
    info.writer = o.value(QLatin1String("writer")).toString();
    info.volume = o.value(QLatin1String("volume")).toInt();
    info.year = o.value(QLatin1String("year")).toInt();
    info.pageCount = o.value(QLatin1String("pageCount")).toInt();
    info.rightToLeft = o.value(QLatin1String("rightToLeft")).toBool();
    info.broken = o.value(QLatin1String("broken")).toBool();
    return info;
}

namespace BookMetadata
{

void parseFileName(const QString &fileName, QString *series, QString *number)
{
    series->clear();
    number->clear();

    // Drop the extension and bracketed tags: "(2013)", "(Digital)", "[Group]".
    static const QRegularExpression brackets(QStringLiteral("\\s*[\\(\\[][^\\)\\]]*[\\)\\]]"));
    QString name = QFileInfo(fileName).completeBaseName();
    name.remove(brackets);
    name.replace(QLatin1Char('_'), QLatin1Char(' '));
    name = name.simplified();

    // "Series 012", "Series #12", "Series - 12", "Series 12 of 24".
    static const QRegularExpression issue(QStringLiteral("^(.*?\\S)[\\s.-]*#?(\\d+(?:\\.\\d+)?)(?:\\s+of\\s+\\d+)?$"),
                                          QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = issue.match(name);
    if (!match.hasMatch()) {
        return;
    }
    QString parsedSeries = match.captured(1).trimmed();
    while (parsedSeries.endsWith(QLatin1Char('-')) || parsedSeries.endsWith(QLatin1Char('.'))) {
        parsedSeries.chop(1);
        parsedSeries = parsedSeries.trimmed();
    }
    // "0042" is a number, not series "0" issue 42.
    static const QRegularExpression letter(QStringLiteral("\\p{L}"));
    if (!parsedSeries.contains(letter)) {
        return;
    }
    *series = parsedSeries;
    *number = stripLeadingZeros(match.captured(2));
}

int compareIssueNumbers(const QString &left, const QString &right)
{
    if (left.isEmpty() || right.isEmpty()) {
        return left.isEmpty() == right.isEmpty() ? 0 : (left.isEmpty() ? 1 : -1);
    }
    double a = 0;
    double b = 0;
    const bool aNumber = isPlainNumber(left, &a);
    const bool bNumber = isPlainNumber(right, &b);
    if (aNumber && bNumber) {
        return a < b ? -1 : (a > b ? 1 : 0);
    }
    if (aNumber != bNumber) {
        return aNumber ? -1 : 1;
    }
    return ArchiveReader::naturalCompare(left, right);
}

BookInfo read(const QString &path)
{
    BookInfo info;
    const QFileInfo file(path);
    info.path = file.absoluteFilePath();
    info.size = file.size();
    info.modified = file.lastModified().toMSecsSinceEpoch();

    switch (formatOf(path)) {
    case Format::Pdf:
        readPdf(path, &info);
        break;
    case Format::Epub:
        readEpub(path, &info);
        break;
    case Format::Archive:
        readArchive(path, &info);
        break;
    }

    if (info.series.isEmpty()) {
        QString series;
        QString number;
        parseFileName(file.fileName(), &series, &number);
        // Only fill in what the book itself didn't say.
        info.series = series;
        if (info.number.isEmpty()) {
            info.number = number;
        }
    }
    return info;
}

QImage cover(const QString &path, const QSize &size)
{
    switch (formatOf(path)) {
    case Format::Pdf: {
        QString error;
        std::shared_ptr<PdfSource> source = PdfSource::open(path, &error);
        return source ? source->image(0, size, nullptr) : QImage();
    }
    case Format::Epub: {
        const std::optional<EpubSource::Book> book = EpubSource::readBook(path, nullptr);
        if (!book || book->pages.isEmpty()) {
            return {};
        }
        return ImageDecoder::decode(ArchiveReader::readEntry(path, book->pages.first()), size, nullptr, path);
    }
    case Format::Archive: {
        const QStringList pages = ArchiveReader::listPages(path);
        if (pages.isEmpty()) {
            return {};
        }
        return ImageDecoder::decode(ArchiveReader::readEntry(path, pages.first()), size, nullptr, path);
    }
    }
    return {};
}

} // namespace BookMetadata
