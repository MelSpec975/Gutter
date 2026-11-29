// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QDateTime>
#include <QObject>
#include <QSettings>
#include <QString>

#include <optional>

/**
 * Remembers, for each book, the page you were on, how many pages it has,
 * whether you've finished it, and any reading direction you chose. Books
 * are identified by their full path.
 *
 * Stored in ~/.local/share/gutter/progress.ini by default.
 */
class ProgressStore : public QObject
{
    Q_OBJECT

public:
    /// Uses @p fileName, or the default location when it is empty.
    explicit ProgressStore(const QString &fileName = {}, QObject *parent = nullptr);

    struct Entry {
        int page = 0;
        int pageCount = 0; // 0 if the book has never been opened
        bool read = false;
        QDateTime lastRead; // invalid if never opened
        std::optional<bool> rightToLeft; // unset: use the book's own setting
    };

    Entry load(const QString &bookPath) const;

    /// Records that @p bookPath is open on @p page of @p pageCount.
    void savePage(const QString &bookPath, int page, int pageCount = 0);
    void saveRightToLeft(const QString &bookPath, bool rightToLeft);

    /// Marks a book as finished or not. Marking it unread also sends it back
    /// to the first page, so it reads as new.
    void setRead(const QString &bookPath, bool read);

    QString fileName() const;

Q_SIGNALS:
    /// Something about @p bookPath was saved.
    void changed(const QString &bookPath);

private:
    static QString keyFor(const QString &bookPath);

    mutable QSettings m_settings;
};
