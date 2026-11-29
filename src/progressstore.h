// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QSettings>
#include <QString>

#include <optional>

/**
 * Remembers, for each book, the page you were on and any reading direction
 * you chose. Books are identified by their full path.
 *
 * Stored in ~/.local/share/gutter/progress.ini by default.
 */
class ProgressStore
{
public:
    /// Uses @p fileName, or the default location when it is empty.
    explicit ProgressStore(const QString &fileName = {});

    struct Entry {
        int page = 0;
        std::optional<bool> rightToLeft; // unset: use the book's own setting
    };

    Entry load(const QString &bookPath) const;
    void savePage(const QString &bookPath, int page);
    void saveRightToLeft(const QString &bookPath, bool rightToLeft);

    QString fileName() const;

private:
    static QString keyFor(const QString &bookPath);

    mutable QSettings m_settings;
};
