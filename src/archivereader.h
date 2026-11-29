// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

/**
 * Thin wrapper over libarchive for comic archives (CBZ, CBR, CB7, CBT).
 *
 * All functions are stateless and safe to call from any thread: each call
 * opens its own libarchive handle.
 */
namespace ArchiveReader
{

/**
 * Compares two file names the way a person would order them: "page2" sorts
 * before "page10", and letters compare case-insensitively. Returns a
 * negative, zero or positive number like QString::compare().
 */
int naturalCompare(const QString &left, const QString &right);

/// Returns true if @p fileName has an extension we treat as a page image.
bool isImageFile(const QString &fileName);

/**
 * Lists the page images inside the archive at @p path, in reading order
 * (natural sort, so "page2" comes before "page10"). Hidden files and
 * macOS resource forks are skipped.
 *
 * On failure returns an empty list and sets @p error if it is not null.
 */
QStringList listPages(const QString &path, QString *error = nullptr);

/**
 * Reads the raw bytes of the entry named @p entryName from the archive at
 * @p path. Returns an empty array if it cannot be found or read.
 */
QByteArray readEntry(const QString &path, const QString &entryName);

/**
 * Lists every regular file in the archive, in archive order, without any
 * filtering or sorting. Used for formats with their own structure (EPUB).
 */
QStringList listEntries(const QString &path, QString *error = nullptr);

/**
 * Reads several entries in a single pass over the archive. When
 * @p maxBytesEach is positive, at most that many bytes of each entry are
 * read, which is enough to find an image's dimensions without decoding it.
 * Entries that are missing are absent from the result.
 */
QHash<QString, QByteArray> readEntries(const QString &path, const QSet<QString> &names, qint64 maxBytesEach = -1);

}
