// SPDX-License-Identifier: GPL-3.0-or-later
#include "libraryfilter.h"

#include "archivereader.h"
#include "bookinfo.h"
#include "library.h"

#include <QDateTime>
#include <QFileInfo>

LibraryFilter::LibraryFilter(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    // Re-sort and re-filter as books are added or their progress changes.
    setDynamicSortFilter(true);
    sort(0);
}

QString LibraryFilter::searchText() const
{
    return m_searchText;
}

void LibraryFilter::setSearchText(const QString &text)
{
    if (text == m_searchText) {
        return;
    }
    beginRefresh();
    m_searchText = text;
    m_words = text.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    endRefresh();
    Q_EMIT searchTextChanged();
}

LibraryFilter::State LibraryFilter::state() const
{
    return m_state;
}

void LibraryFilter::setState(State state)
{
    if (state == m_state) {
        return;
    }
    beginRefresh();
    m_state = state;
    endRefresh();
    Q_EMIT stateChanged();
}

LibraryFilter::Sort LibraryFilter::sortOrder() const
{
    return m_sort;
}

void LibraryFilter::setSortOrder(Sort sort)
{
    if (sort == m_sort) {
        return;
    }
    m_sort = sort;
    Q_EMIT sortOrderChanged();
    invalidate();
}

void LibraryFilter::beginRefresh()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    beginFilterChange();
#endif
}

void LibraryFilter::endRefresh()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    invalidateFilter();
#endif
}

QString LibraryFilter::pathAt(int row) const
{
    return index(row, 0).data(Library::PathRole).toString();
}

bool LibraryFilter::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QModelIndex index = sourceModel()->index(sourceRow, 0, sourceParent);

    switch (m_state) {
    case Unread:
        if (index.data(Library::ReadRole).toBool() || index.data(Library::InProgressRole).toBool()) {
            return false;
        }
        break;
    case InProgress:
        if (!index.data(Library::InProgressRole).toBool()) {
            return false;
        }
        break;
    case Read:
        if (!index.data(Library::ReadRole).toBool()) {
            return false;
        }
        break;
    case All:
        break;
    }

    if (m_words.isEmpty()) {
        return true;
    }
    const QString haystack = QStringList{
        index.data(Library::DisplayTitleRole).toString(),
        index.data(Library::TitleRole).toString(),
        index.data(Library::WriterRole).toString(),
        QFileInfo(index.data(Library::PathRole).toString()).fileName(),
    }.join(QLatin1Char(' '));
    for (const QString &word : m_words) {
        if (!haystack.contains(word, Qt::CaseInsensitive)) {
            return false;
        }
    }
    return true;
}

bool LibraryFilter::seriesLessThan(const QModelIndex &left, const QModelIndex &right)
{
    auto text = [](const QModelIndex &index, int role) {
        return index.data(role).toString();
    };
    // Books without a series sort among the series by their title.
    auto key = [&](const QModelIndex &index) {
        const QString series = text(index, Library::SeriesRole);
        return series.isEmpty() ? text(index, Library::DisplayTitleRole) : series;
    };
    if (const int c = ArchiveReader::naturalCompare(key(left), key(right)); c != 0) {
        return c < 0;
    }
    const int lv = left.data(Library::VolumeRole).toInt();
    const int rv = right.data(Library::VolumeRole).toInt();
    if (lv != rv) {
        return lv < rv;
    }
    if (const int c = BookMetadata::compareIssueNumbers(text(left, Library::NumberRole), text(right, Library::NumberRole)); c != 0) {
        return c < 0;
    }
    return titleLessThan(left, right);
}

bool LibraryFilter::titleLessThan(const QModelIndex &left, const QModelIndex &right)
{
    auto text = [](const QModelIndex &index, int role) {
        return index.data(role).toString();
    };
    const int c = ArchiveReader::naturalCompare(text(left, Library::DisplayTitleRole), text(right, Library::DisplayTitleRole));
    return c != 0 ? c < 0 : text(left, Library::PathRole) < text(right, Library::PathRole);
}

bool LibraryFilter::lessThan(const QModelIndex &left, const QModelIndex &right) const
{
    auto byTitle = [&] {
        return titleLessThan(left, right);
    };
    auto bySeries = [&] {
        return seriesLessThan(left, right);
    };

    switch (m_sort) {
    case ByTitle:
        return byTitle();
    case RecentlyRead: {
        const QDateTime l = left.data(Library::LastReadRole).toDateTime();
        const QDateTime r = right.data(Library::LastReadRole).toDateTime();
        if (l.isValid() != r.isValid()) {
            return l.isValid();
        }
        if (l != r) {
            return l > r;
        }
        return bySeries();
    }
    case RecentlyAdded: {
        const QDateTime l = left.data(Library::AddedRole).toDateTime();
        const QDateTime r = right.data(Library::AddedRole).toDateTime();
        if (l != r) {
            return l > r;
        }
        return bySeries();
    }
    case BySeries:
        break;
    }
    return bySeries();
}
