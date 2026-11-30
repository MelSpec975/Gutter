// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QSortFilterProxyModel>

/**
 * The library as the cover grid shows it: searched, filtered by reading
 * state and sorted. Exposed to QML as "LibraryView".
 */
class LibraryFilter : public QSortFilterProxyModel
{
    Q_OBJECT
    /// Words to look for in the title, series, writer or file name.
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY searchTextChanged)
    Q_PROPERTY(State state READ state WRITE setState NOTIFY stateChanged)
    Q_PROPERTY(Sort sort READ sortOrder WRITE setSortOrder NOTIFY sortOrderChanged)

public:
    enum State { All, Unread, InProgress, Read };
    Q_ENUM(State)

    enum Sort {
        BySeries, // series, then volume, then issue number
        ByTitle,
        RecentlyRead, // most recently opened first; never-opened last
        RecentlyAdded,
    };
    Q_ENUM(Sort)

    explicit LibraryFilter(QObject *parent = nullptr);

    QString searchText() const;
    void setSearchText(const QString &text);
    State state() const;
    void setState(State state);
    Sort sortOrder() const;
    void setSortOrder(Sort sort);

    /// Path of the book shown at @p row.
    Q_INVOKABLE QString pathAt(int row) const;

    /// Series order: series (or title), then volume, then issue number.
    static bool seriesLessThan(const QModelIndex &left, const QModelIndex &right);
    /// Title order, then path so the order is stable.
    static bool titleLessThan(const QModelIndex &left, const QModelIndex &right);

Q_SIGNALS:
    void searchTextChanged();
    void stateChanged();
    void sortOrderChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &left, const QModelIndex &right) const override;

private:
    // Wrap a change to what the filter accepts.
    void beginRefresh();
    void endRefresh();

    QString m_searchText;
    QStringList m_words;
    State m_state = All;
    Sort m_sort = BySeries;
};
