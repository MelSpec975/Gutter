// SPDX-License-Identifier: GPL-3.0-or-later
#include "archivereader.h"

#include <QFile>
#include <QFileInfo>

#include <archive.h>
#include <archive_entry.h>

#include <algorithm>
#include <memory>

namespace
{

struct ArchiveDeleter {
    void operator()(archive *a) const
    {
        archive_read_free(a);
    }
};
using ArchivePtr = std::unique_ptr<archive, ArchiveDeleter>;

ArchivePtr openArchive(const QString &path, QString *error)
{
    ArchivePtr a(archive_read_new());
    archive_read_support_filter_all(a.get());
    archive_read_support_format_all(a.get());

    const QByteArray encoded = QFile::encodeName(path);
    if (archive_read_open_filename(a.get(), encoded.constData(), 64 * 1024) != ARCHIVE_OK) {
        if (error) {
            *error = QString::fromUtf8(archive_error_string(a.get()));
        }
        return nullptr;
    }
    return a;
}

QString entryName(archive_entry *entry)
{
    // Prefer the UTF-8 name; fall back to the locale-encoded one for old
    // archives that don't flag their encoding.
    if (const char *utf8 = archive_entry_pathname_utf8(entry)) {
        return QString::fromUtf8(utf8);
    }
    return QFile::decodeName(archive_entry_pathname(entry));
}

bool isSkippedPath(const QString &name)
{
    if (name.startsWith(QLatin1String("__MACOSX/")) || name.contains(QLatin1String("/__MACOSX/"))) {
        return true;
    }
    const QString base = name.section(QLatin1Char('/'), -1);
    return base.startsWith(QLatin1Char('.'));
}

} // namespace

namespace ArchiveReader
{

int naturalCompare(const QString &left, const QString &right)
{
    // QCollator's numeric mode depends on ICU and the user's locale and
    // silently falls back to plain ordering without them, so do it by hand:
    // runs of digits compare by value, everything else case-insensitively.
    qsizetype i = 0;
    qsizetype j = 0;
    while (i < left.size() && j < right.size()) {
        if (left.at(i).isDigit() && right.at(j).isDigit()) {
            qsizetype iEnd = i;
            qsizetype jEnd = j;
            while (iEnd < left.size() && left.at(iEnd).isDigit()) {
                ++iEnd;
            }
            while (jEnd < right.size() && right.at(jEnd).isDigit()) {
                ++jEnd;
            }
            // Ignore leading zeros, then the longer number is larger.
            qsizetype iStart = i;
            qsizetype jStart = j;
            while (iStart + 1 < iEnd && left.at(iStart) == QLatin1Char('0')) {
                ++iStart;
            }
            while (jStart + 1 < jEnd && right.at(jStart) == QLatin1Char('0')) {
                ++jStart;
            }
            const qsizetype lengthDiff = (iEnd - iStart) - (jEnd - jStart);
            if (lengthDiff != 0) {
                return lengthDiff < 0 ? -1 : 1;
            }
            const int digits = QStringView(left).sliced(iStart, iEnd - iStart).compare(QStringView(right).sliced(jStart, jEnd - jStart));
            if (digits != 0) {
                return digits;
            }
            i = iEnd;
            j = jEnd;
            continue;
        }

        const QChar a = left.at(i).toCaseFolded();
        const QChar b = right.at(j).toCaseFolded();
        if (a != b) {
            return a < b ? -1 : 1;
        }
        ++i;
        ++j;
    }
    if (i < left.size() || j < right.size()) {
        return i < left.size() ? 1 : -1;
    }
    // Equal apart from case or leading zeros: fall back to a stable order.
    return left.compare(right);
}

bool isImageFile(const QString &fileName)
{
    static const QStringList extensions = {
        QStringLiteral("jpg"),
        QStringLiteral("jpeg"),
        QStringLiteral("png"),
        QStringLiteral("gif"),
        QStringLiteral("webp"),
        QStringLiteral("bmp"),
        QStringLiteral("avif"),
        QStringLiteral("jxl"),
    };
    return extensions.contains(QFileInfo(fileName).suffix().toLower());
}

QStringList listPages(const QString &path, QString *error)
{
    ArchivePtr a = openArchive(path, error);
    if (!a) {
        return {};
    }

    QStringList pages;
    archive_entry *entry = nullptr;
    int status = ARCHIVE_OK;
    while ((status = archive_read_next_header(a.get(), &entry)) == ARCHIVE_OK) {
        if (archive_entry_filetype(entry) != AE_IFREG) {
            continue;
        }
        const QString name = entryName(entry);
        if (!isSkippedPath(name) && isImageFile(name)) {
            pages.append(name);
        }
        archive_read_data_skip(a.get());
    }

    if (status != ARCHIVE_EOF && pages.isEmpty()) {
        if (error) {
            *error = QString::fromUtf8(archive_error_string(a.get()));
        }
        return {};
    }

    std::sort(pages.begin(), pages.end(), [](const QString &l, const QString &r) {
        return naturalCompare(l, r) < 0;
    });

    if (pages.isEmpty() && error) {
        *error = QStringLiteral("The archive contains no images.");
    }
    return pages;
}

QByteArray readEntry(const QString &path, const QString &wanted)
{
    ArchivePtr a = openArchive(path, nullptr);
    if (!a) {
        return {};
    }

    archive_entry *entry = nullptr;
    while (archive_read_next_header(a.get(), &entry) == ARCHIVE_OK) {
        if (entryName(entry) != wanted) {
            archive_read_data_skip(a.get());
            continue;
        }

        QByteArray data;
        const la_int64_t size = archive_entry_size(entry);
        if (size > 0) {
            data.reserve(size);
        }
        char buffer[64 * 1024];
        la_ssize_t read = 0;
        while ((read = archive_read_data(a.get(), buffer, sizeof(buffer))) > 0) {
            data.append(buffer, read);
        }
        return read < 0 ? QByteArray() : data;
    }
    return {};
}

QStringList listEntries(const QString &path, QString *error)
{
    ArchivePtr a = openArchive(path, error);
    if (!a) {
        return {};
    }
    QStringList names;
    archive_entry *entry = nullptr;
    int status = ARCHIVE_OK;
    while ((status = archive_read_next_header(a.get(), &entry)) == ARCHIVE_OK) {
        if (archive_entry_filetype(entry) == AE_IFREG) {
            names.append(entryName(entry));
        }
        archive_read_data_skip(a.get());
    }
    if (status != ARCHIVE_EOF && names.isEmpty() && error) {
        *error = QString::fromUtf8(archive_error_string(a.get()));
    }
    return names;
}

QHash<QString, QByteArray> readEntries(const QString &path, const QSet<QString> &names, qint64 maxBytesEach)
{
    QHash<QString, QByteArray> result;
    if (names.isEmpty()) {
        return result;
    }
    ArchivePtr a = openArchive(path, nullptr);
    if (!a) {
        return result;
    }

    archive_entry *entry = nullptr;
    while (result.size() < names.size() && archive_read_next_header(a.get(), &entry) == ARCHIVE_OK) {
        const QString name = entryName(entry);
        if (!names.contains(name) || result.contains(name)) {
            archive_read_data_skip(a.get());
            continue;
        }
        QByteArray data;
        char buffer[64 * 1024];
        la_ssize_t read = 0;
        while ((read = archive_read_data(a.get(), buffer, sizeof(buffer))) > 0) {
            data.append(buffer, read);
            if (maxBytesEach > 0 && data.size() >= maxBytesEach) {
                break;
            }
        }
        if (read < 0) {
            continue;
        }
        result.insert(name, data);
    }
    return result;
}

} // namespace ArchiveReader
