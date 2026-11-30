// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>
#include <QJsonObject>
#include <QSize>
#include <QString>

/**
 * What the library knows about one book file, read once when it's scanned
 * and cached until the file changes.
 */
struct BookInfo {
    QString path;
    qint64 size = 0;
    qint64 modified = 0; // file modification time, ms since epoch
    qint64 added = 0; // when the library first saw it, ms since epoch

    QString title;
    QString series;
    QString number; // issue number as written: "1", "1.5", "Annual 2"
    QString writer;
    int volume = 0;
    int year = 0;
    int pageCount = 0;
    bool rightToLeft = false;

    /// True if this book couldn't be opened when it was scanned.
    bool broken = false;

    /// "Saga #12", "Saga #12: Title", or the title / file name alone.
    QString displayTitle() const;

    QJsonObject toJson() const;
    static BookInfo fromJson(const QJsonObject &object);
};

namespace BookMetadata
{

/// Reads a book's details from its contents (ComicInfo.xml, PDF info, EPUB
/// package), falling back to what its file name suggests.
BookInfo read(const QString &path);

/**
 * Guesses series and issue number from a file name such as
 * "Saga 012 (2013) (Digital).cbz" -> "Saga", "12", and a title when one
 * follows the number: "Y - The Last Man - Volume 01 - Unmanned.cbr" ->
 * "Y - The Last Man", "Vol. 1", "Unmanned". Leaves them empty if the name
 * has no issue number.
 */
void parseFileName(const QString &fileName, QString *series, QString *number, QString *title = nullptr);

/// Fills in a book's series, number and title from its file name where its
/// contents didn't give a series.
void fillFromFileName(BookInfo *info);

/**
 * Orders issue numbers the way readers expect: 1, 1.5, 2, 10, then
 * anything that isn't a plain number ("Annual 1") in natural order.
 */
int compareIssueNumbers(const QString &left, const QString &right);

/// Renders a cover for @p path that fits in @p size. Null on failure.
QImage cover(const QString &path, const QSize &size);

}
