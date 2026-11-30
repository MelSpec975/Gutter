// SPDX-License-Identifier: GPL-3.0-or-later
#include "libraryshelf.h"

#include "archivereader.h"
#include "library.h"
#include "libraryfilter.h"

#include <QDesktopServices>
#include <QFileInfo>
#include <QHash>
#include <QSet>

#include <algorithm>

namespace
{

bool isInside(const QString &path, const QString &folder)
{
    return !folder.isEmpty() && path.startsWith(folder.endsWith(QLatin1Char('/')) ? folder : folder + QLatin1Char('/'));
}

QString folderOf(const QString &path)
{
    return QFileInfo(path).absolutePath();
}

QString nameOf(const QString &folder)
{
    const QString name = QFileInfo(folder).fileName();
    return name.isEmpty() ? folder : name;
}

} // namespace

LibraryShelf::LibraryShelf(QObject *parent)
    : QAbstractListModel(parent)
{
    // Changes come in bursts (a scan adds books one by one, sorting moves
    // many at once), so gather them up.
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(0);
    connect(&m_refreshTimer, &QTimer::timeout, this, &LibraryShelf::refresh);
}

void LibraryShelf::setSourceModel(LibraryFilter *filter)
{
    if (m_filter) {
        disconnect(m_filter, nullptr, this, nullptr);
        if (m_filter->sourceModel()) {
            disconnect(m_filter->sourceModel(), nullptr, this, nullptr);
        }
    }
    m_filter = filter;
    if (filter) {
        for (QAbstractItemModel *model : {static_cast<QAbstractItemModel *>(filter), filter->sourceModel()}) {
            if (!model) {
                continue;
            }
            // The library itself too: a series' counts include issues the
            // filter hides.
            connect(model, &QAbstractItemModel::rowsInserted, this, &LibraryShelf::scheduleRefresh);
            connect(model, &QAbstractItemModel::rowsRemoved, this, &LibraryShelf::scheduleRefresh);
            connect(model, &QAbstractItemModel::rowsMoved, this, &LibraryShelf::scheduleRefresh);
            connect(model, &QAbstractItemModel::modelReset, this, &LibraryShelf::scheduleRefresh);
            connect(model, &QAbstractItemModel::layoutChanged, this, &LibraryShelf::scheduleRefresh);
            connect(model, &QAbstractItemModel::dataChanged, this, &LibraryShelf::scheduleRefresh);
        }
        if (Library *lib = library()) {
            connect(lib, &Library::foldersChanged, this, &LibraryShelf::scheduleRefresh);
        }
    }
    navigate();
}

Library *LibraryShelf::library() const
{
    return m_filter ? qobject_cast<Library *>(m_filter->sourceModel()) : nullptr;
}

int LibraryShelf::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

QVariant LibraryShelf::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size()) {
        return {};
    }
    const Item &item = m_items.at(index.row());
    switch (role) {
    case KindRole:
        return int(item.kind);
    case KeyRole:
        return item.key;
    case PathRole:
        return item.path;
    case UrlRole:
        return item.url;
    case Qt::DisplayRole:
    case DisplayTitleRole:
        return item.displayTitle;
    case TitleRole:
        return item.title;
    case SeriesRole:
        return item.series;
    case CoverUrlRole:
        return item.coverUrl;
    case PageCountRole:
        return item.pageCount;
    case CurrentPageRole:
        return item.currentPage;
    case ProgressRole:
        return item.progress;
    case ReadRole:
        return item.read;
    case InProgressRole:
        return item.inProgress;
    case BrokenRole:
        return item.broken;
    case BookCountRole:
        return item.bookCount;
    case ReadCountRole:
        return item.readCount;
    default:
        return {};
    }
}

QHash<int, QByteArray> LibraryShelf::roleNames() const
{
    return {
        {KindRole, "kind"},
        {KeyRole, "key"},
        {PathRole, "path"},
        {UrlRole, "url"},
        {DisplayTitleRole, "displayTitle"},
        {TitleRole, "title"},
        {SeriesRole, "series"},
        {CoverUrlRole, "coverUrl"},
        {PageCountRole, "pageCount"},
        {CurrentPageRole, "currentPage"},
        {ProgressRole, "progress"},
        {ReadRole, "read"},
        {InProgressRole, "inProgress"},
        {BrokenRole, "broken"},
        {BookCountRole, "bookCount"},
        {ReadCountRole, "readCount"},
    };
}

LibraryShelf::View LibraryShelf::view() const
{
    return m_view;
}

void LibraryShelf::setView(View view)
{
    if (view == m_view) {
        return;
    }
    m_view = view;
    m_group.clear();
    m_folder.clear();
    Q_EMIT viewChanged();
    navigate();
}

bool LibraryShelf::groupAcrossFolders() const
{
    return m_acrossFolders;
}

void LibraryShelf::setGroupAcrossFolders(bool across)
{
    if (across == m_acrossFolders) {
        return;
    }
    m_acrossFolders = across;
    m_group.clear();
    Q_EMIT groupAcrossFoldersChanged();
    navigate();
}

bool LibraryShelf::canGoUp() const
{
    if (!m_group.isEmpty()) {
        return true;
    }
    if (m_view != Folders || m_folder.isEmpty()) {
        return false;
    }
    // With a single library folder, the top is that folder.
    const Library *lib = library();
    return !(lib && lib->folders().size() == 1 && lib->folders().constFirst() == m_folder);
}

QString LibraryShelf::locationTitle() const
{
    return m_locationTitle;
}

int LibraryShelf::bookCount() const
{
    return m_bookCount;
}

QString LibraryShelf::seriesKey(const QString &path, const QString &series, bool acrossFolders)
{
    const QString name = series.simplified().toCaseFolded();
    if (name.isEmpty()) {
        return {};
    }
    return acrossFolders ? name : folderOf(path) + QLatin1Char('\n') + name;
}

void LibraryShelf::enter(int row)
{
    if (row < 0 || row >= m_items.size()) {
        return;
    }
    const Item &item = m_items.at(row);
    if (item.kind == SeriesGroup) {
        m_group = item.key;
    } else if (item.kind == Folder) {
        m_folder = item.key;
        m_group.clear();
    } else {
        return;
    }
    navigate();
}

void LibraryShelf::goUp()
{
    if (!canGoUp()) {
        return;
    }
    if (!m_group.isEmpty()) {
        m_group.clear();
    } else {
        const Library *lib = library();
        const bool isRoot = lib && lib->folders().contains(m_folder);
        m_folder = isRoot ? QString() : folderOf(m_folder);
    }
    navigate();
}

void LibraryShelf::setRead(int row, bool read)
{
    Library *lib = library();
    if (!lib || row < 0 || row >= m_items.size()) {
        return;
    }
    // Copied: marking a book changes the shelf.
    const Item item = m_items.at(row);
    if (item.kind == Book) {
        lib->setRead(item.path, read);
    } else if (item.kind == SeriesGroup) {
        for (const QString &path : item.members) {
            lib->setRead(path, read);
        }
    }
}

void LibraryShelf::showInFolder(int row)
{
    if (row < 0 || row >= m_items.size()) {
        return;
    }
    const Item &item = m_items.at(row);
    QDesktopServices::openUrl(QUrl::fromLocalFile(item.kind == Folder ? item.path : folderOf(item.path)));
}

void LibraryShelf::scheduleRefresh()
{
    m_refreshTimer.start();
}

void LibraryShelf::navigate()
{
    m_refreshTimer.stop();
    const QList<Item> items = build();
    beginResetModel();
    m_items = items;
    endResetModel();
    Q_EMIT locationChanged();
}

void LibraryShelf::refresh()
{
    m_refreshTimer.stop();
    const QString group = m_group;
    const QString folder = m_folder;
    const QString title = m_locationTitle;
    apply(build());
    if (group != m_group || folder != m_folder || title != m_locationTitle) {
        Q_EMIT locationChanged();
    }
}

QList<LibraryShelf::Item> LibraryShelf::build()
{
    QList<Item> items;
    const int oldCount = m_bookCount;
    auto finish = [&] {
        if (m_bookCount != oldCount) {
            Q_EMIT bookCountChanged();
        }
        return items;
    };
    m_bookCount = 0;
    m_locationTitle.clear();
    const Library *lib = library();
    if (!m_filter || !lib) {
        m_group.clear();
        m_folder.clear();
        return finish();
    }

    // Browsing by folder is about where files are, so there a series is
    // only grouped within the folder.
    const bool across = m_acrossFolders && m_view != Folders;
    auto keyOf = [across](const QModelIndex &index) {
        return seriesKey(index.data(Library::PathRole).toString(), index.data(Library::SeriesRole).toString(), across);
    };

    // Every issue of every series, read or not, matching or not.
    QHash<QString, QList<QModelIndex>> series;
    for (int row = 0; row < lib->rowCount(); ++row) {
        const QModelIndex index = lib->index(row);
        if (const QString key = keyOf(index); !key.isEmpty()) {
            series[key].append(index);
        }
    }
    for (QList<QModelIndex> &issues : series) {
        std::sort(issues.begin(), issues.end(), &LibraryFilter::seriesLessThan);
    }

    // Stay somewhere that still exists.
    const QStringList roots = lib->folders();
    if (m_view == Folders) {
        const bool known = std::any_of(roots.cbegin(), roots.cend(), [this](const QString &root) {
            return m_folder == root || isInside(m_folder, root);
        });
        if (m_folder.isEmpty() || !known) {
            m_folder = roots.size() == 1 ? roots.constFirst() : QString();
        }
    } else {
        m_folder.clear();
    }
    if (!m_group.isEmpty() && !series.contains(m_group)) {
        m_group.clear();
    }

    // The matching books here, in the chosen order.
    QList<QModelIndex> books;
    for (int row = 0; row < m_filter->rowCount(); ++row) {
        const QModelIndex index = m_filter->index(row, 0);
        if (!m_group.isEmpty()) {
            if (keyOf(index) != m_group) {
                continue;
            }
        } else if (!m_folder.isEmpty() && !isInside(index.data(Library::PathRole).toString(), m_folder)) {
            continue;
        }
        books.append(index);
    }
    m_bookCount = books.size();

    auto bookItem = [](const QModelIndex &index) {
        Item item;
        item.kind = Book;
        item.path = index.data(Library::PathRole).toString();
        item.key = item.path;
        item.url = index.data(Library::UrlRole).toUrl();
        item.displayTitle = index.data(Library::DisplayTitleRole).toString();
        item.title = index.data(Library::TitleRole).toString();
        item.series = index.data(Library::SeriesRole).toString();
        item.coverUrl = index.data(Library::CoverUrlRole).toString();
        item.pageCount = index.data(Library::PageCountRole).toInt();
        item.currentPage = index.data(Library::CurrentPageRole).toInt();
        item.progress = index.data(Library::ProgressRole).toDouble();
        item.read = index.data(Library::ReadRole).toBool();
        item.inProgress = index.data(Library::InProgressRole).toBool();
        item.broken = index.data(Library::BrokenRole).toBool();
        item.bookCount = 1;
        item.readCount = item.read ? 1 : 0;
        return item;
    };

    auto seriesItem = [&](const QString &key) {
        const QList<QModelIndex> &issues = series.value(key);
        Item item;
        item.kind = SeriesGroup;
        item.key = key;
        item.bookCount = issues.size();
        bool started = false;
        QModelIndex next;
        for (const QModelIndex &issue : issues) {
            item.members.append(issue.data(Library::PathRole).toString());
            if (issue.data(Library::ReadRole).toBool()) {
                ++item.readCount;
            } else {
                started |= issue.data(Library::InProgressRole).toBool();
                if (!next.isValid()) {
                    next = issue;
                }
            }
        }
        // The cover and the book that opens are the next one to read, or
        // the first once you've read them all.
        if (!next.isValid()) {
            next = issues.constFirst();
        }
        item.path = next.data(Library::PathRole).toString();
        item.url = next.data(Library::UrlRole).toUrl();
        item.coverUrl = next.data(Library::CoverUrlRole).toString();
        item.series = next.data(Library::SeriesRole).toString().simplified();
        item.displayTitle = item.series;
        item.read = item.readCount == item.bookCount;
        item.inProgress = !item.read && (started || item.readCount > 0);
        item.progress = double(item.readCount) / item.bookCount;
        return item;
    };

    // Books, with each series that has two or more of them here shown once
    // as a series, where its first one would be.
    auto grouped = [&](const QList<QModelIndex> &list) {
        QHash<QString, int> matching;
        QList<QString> keys;
        keys.reserve(list.size());
        for (const QModelIndex &index : list) {
            keys.append(keyOf(index));
            if (!keys.last().isEmpty()) {
                ++matching[keys.last()];
            }
        }
        QSet<QString> shown;
        for (int i = 0; i < list.size(); ++i) {
            const QString &key = keys.at(i);
            if (key.isEmpty() || matching.value(key) < 2) {
                items.append(bookItem(list.at(i)));
            } else if (!shown.contains(key)) {
                shown.insert(key);
                items.append(seriesItem(key));
            }
        }
    };

    if (!m_group.isEmpty()) {
        // An open series: its issues in order, whatever the sort.
        std::sort(books.begin(), books.end(), &LibraryFilter::seriesLessThan);
        for (const QModelIndex &index : std::as_const(books)) {
            items.append(bookItem(index));
        }
        m_locationTitle = seriesItem(m_group).displayTitle;
        return finish();
    }

    if (m_view == Books) {
        for (const QModelIndex &index : std::as_const(books)) {
            items.append(bookItem(index));
        }
        return finish();
    }

    if (m_view == Series) {
        grouped(books);
        return finish();
    }

    // Folders: sub-folders with matching books in them, then the books here.
    QStringList children;
    QHash<QString, QList<QModelIndex>> under;
    QList<QModelIndex> here;
    for (const QModelIndex &index : std::as_const(books)) {
        const QString path = index.data(Library::PathRole).toString();
        QString child;
        if (m_folder.isEmpty()) {
            for (const QString &root : roots) {
                if (isInside(path, root)) {
                    child = root;
                    break;
                }
            }
            if (child.isEmpty()) {
                continue;
            }
        } else {
            const QString rest = path.mid(m_folder.size() + (m_folder.endsWith(QLatin1Char('/')) ? 0 : 1));
            const int slash = rest.indexOf(QLatin1Char('/'));
            if (slash < 0) {
                here.append(index);
                continue;
            }
            child = path.left(path.size() - rest.size() + slash);
        }
        if (!under.contains(child)) {
            children.append(child);
        }
        under[child].append(index);
    }
    std::sort(children.begin(), children.end(), [](const QString &a, const QString &b) {
        const int c = ArchiveReader::naturalCompare(nameOf(a), nameOf(b));
        return c != 0 ? c < 0 : a < b;
    });
    for (const QString &child : std::as_const(children)) {
        const QList<QModelIndex> &inside = under.value(child);
        Item item;
        item.kind = Folder;
        item.key = child;
        item.path = child;
        item.url = QUrl::fromLocalFile(child);
        item.displayTitle = nameOf(child);
        // The first book with a cover to show.
        const auto shown = std::find_if(inside.cbegin(), inside.cend(), [](const QModelIndex &index) {
            return !index.data(Library::BrokenRole).toBool();
        });
        item.coverUrl = shown != inside.cend() ? shown->data(Library::CoverUrlRole).toString() : QString();
        item.bookCount = inside.size();
        for (const QModelIndex &index : inside) {
            item.readCount += index.data(Library::ReadRole).toBool() ? 1 : 0;
        }
        item.read = item.readCount == item.bookCount;
        item.progress = double(item.readCount) / item.bookCount;
        items.append(item);
    }
    grouped(here);
    if (!m_folder.isEmpty() && canGoUp()) {
        m_locationTitle = nameOf(m_folder);
    }
    return finish();
}

void LibraryShelf::apply(const QList<Item> &items)
{
    // Keep what stayed the same in place, so the grid doesn't jump back to
    // the top when one book is added or finished.
    const int oldSize = m_items.size();
    const int newSize = items.size();
    auto sameItem = [](const Item &a, const Item &b) {
        return a.kind == b.kind && a.key == b.key;
    };
    int prefix = 0;
    while (prefix < oldSize && prefix < newSize && sameItem(m_items.at(prefix), items.at(prefix))) {
        ++prefix;
    }
    int suffix = 0;
    while (suffix < oldSize - prefix && suffix < newSize - prefix
           && sameItem(m_items.at(oldSize - 1 - suffix), items.at(newSize - 1 - suffix))) {
        ++suffix;
    }

    // Rows that changed but stayed put.
    QList<int> changed;
    for (int row = 0; row < prefix; ++row) {
        if (!(m_items.at(row) == items.at(row))) {
            changed.append(row);
        }
    }
    for (int i = 0; i < suffix; ++i) {
        if (!(m_items.at(oldSize - 1 - i) == items.at(newSize - 1 - i))) {
            changed.append(newSize - 1 - i);
        }
    }

    const int removeEnd = oldSize - suffix; // exclusive
    if (removeEnd > prefix) {
        beginRemoveRows({}, prefix, removeEnd - 1);
        m_items.remove(prefix, removeEnd - prefix);
        endRemoveRows();
    }
    const int insertEnd = newSize - suffix; // exclusive
    if (insertEnd > prefix) {
        beginInsertRows({}, prefix, insertEnd - 1);
        m_items.insert(prefix, insertEnd - prefix, Item{});
        for (int row = prefix; row < insertEnd; ++row) {
            m_items[row] = items.at(row);
        }
        endInsertRows();
    }
    for (int row : std::as_const(changed)) {
        m_items[row] = items.at(row);
        Q_EMIT dataChanged(index(row), index(row));
    }
}
