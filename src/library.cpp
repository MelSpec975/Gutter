// SPDX-License-Identifier: GPL-3.0-or-later
#include "library.h"

#include "pagesource.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QtConcurrent>

namespace
{

QString defaultCacheFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/gutter/library.json");
}

bool isInside(const QString &path, const QString &folder)
{
    return path == folder || path.startsWith(folder.endsWith(QLatin1Char('/')) ? folder : folder + QLatin1Char('/'));
}

} // namespace

Library::Library(ProgressStore *progress, const QString &cacheFile, QObject *parent)
    : QAbstractListModel(parent)
    , m_progress(progress)
    , m_cacheFile(cacheFile.isEmpty() ? defaultCacheFile() : cacheFile)
{
    connect(&m_scanWatcher, &QFutureWatcher<ScanResult>::finished, this, [this] {
        applyScan(m_scanWatcher.result());
        if (m_rescanPending) {
            m_rescanPending = false;
            rescan();
            return;
        }
        Q_EMIT scanningChanged();
        Q_EMIT scanFinished();
    });

    // Changes on disk usually come in bursts (a copy of many files), so
    // wait for things to settle before rescanning.
    m_watchTimer.setSingleShot(true);
    m_watchTimer.setInterval(1500);
    connect(&m_watchTimer, &QTimer::timeout, this, &Library::rescan);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_watchTimer, qOverload<>(&QTimer::start));

    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(500);
    connect(&m_saveTimer, &QTimer::timeout, this, &Library::saveNow);

    if (m_progress) {
        connect(m_progress, &ProgressStore::changed, this, &Library::progressChanged);
    }

    load();
}

Library::~Library()
{
    if (m_scanWatcher.isRunning()) {
        m_scanWatcher.waitForFinished();
    }
    if (m_saveTimer.isActive()) {
        saveNow();
    }
}

void Library::load()
{
    QFile file(m_cacheFile);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    for (const QJsonValue &folder : root.value(QLatin1String("folders")).toArray()) {
        m_folders.append(folder.toString());
    }
    for (const QJsonValue &value : root.value(QLatin1String("books")).toArray()) {
        BookInfo book = BookInfo::fromJson(value.toObject());
        if (book.series.isEmpty()) {
            // Books cached by an older Gutter that read fewer kinds of file
            // name. Cheap: no file is opened.
            BookMetadata::fillFromFileName(&book);
        }
        if (!book.path.isEmpty() && !m_rowOfPath.contains(book.path)) {
            m_rowOfPath.insert(book.path, m_books.size());
            m_books.append(book);
        }
    }
}

void Library::saveNow()
{
    m_saveTimer.stop();
    QJsonArray books;
    for (const BookInfo &book : std::as_const(m_books)) {
        books.append(book.toJson());
    }
    QJsonObject root;
    root[QLatin1String("version")] = 1;
    root[QLatin1String("folders")] = QJsonArray::fromStringList(m_folders);
    root[QLatin1String("books")] = books;

    QDir().mkpath(QFileInfo(m_cacheFile).absolutePath());
    QSaveFile file(m_cacheFile);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        file.commit();
    }
}

void Library::scheduleSave()
{
    m_saveTimer.start();
}

int Library::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_books.size();
}

int Library::count() const
{
    return m_books.size();
}

QStringList Library::folders() const
{
    return m_folders;
}

bool Library::isScanning() const
{
    return m_scanWatcher.isRunning();
}

const BookInfo *Library::book(const QString &path) const
{
    const auto it = m_rowOfPath.constFind(path);
    return it == m_rowOfPath.constEnd() ? nullptr : &m_books.at(*it);
}

QString Library::coverUrl(const BookInfo &book)
{
    // The modification time makes the URL change when the file does, so a
    // replaced book never shows its old cover.
    // (Concatenated rather than .arg()'d: the encoded path is full of "%2F".)
    return QStringLiteral("image://covers/") + QString::fromLatin1(QUrl::toPercentEncoding(book.path)) + QLatin1Char('?')
        + QString::number(book.modified);
}

ProgressStore::Entry Library::progressFor(const QString &path) const
{
    if (!m_progress) {
        return {};
    }
    auto it = m_progressCache.find(path);
    if (it == m_progressCache.end()) {
        it = m_progressCache.insert(path, m_progress->load(path));
    }
    return *it;
}

QVariant Library::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_books.size()) {
        return {};
    }
    const BookInfo &book = m_books.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case DisplayTitleRole:
        return book.displayTitle();
    case PathRole:
        return book.path;
    case UrlRole:
        return QUrl::fromLocalFile(book.path);
    case TitleRole:
        return book.title;
    case SeriesRole:
        return book.series;
    case NumberRole:
        return book.number;
    case WriterRole:
        return book.writer;
    case VolumeRole:
        return book.volume;
    case YearRole:
        return book.year;
    case PageCountRole:
        return book.pageCount;
    case AddedRole:
        return QDateTime::fromMSecsSinceEpoch(book.added);
    case CoverUrlRole:
        return coverUrl(book);
    case BrokenRole:
        return book.broken;
    default:
        break;
    }

    const ProgressStore::Entry progress = progressFor(book.path);
    const int pages = progress.pageCount > 0 ? progress.pageCount : book.pageCount;
    switch (role) {
    case CurrentPageRole:
        return progress.page;
    case ProgressRole:
        if (progress.read) {
            return 1.0;
        }
        return pages > 1 && progress.lastRead.isValid() ? qBound(0.0, double(progress.page) / (pages - 1), 1.0) : 0.0;
    case ReadRole:
        return progress.read;
    case InProgressRole:
        return !progress.read && progress.lastRead.isValid() && progress.page > 0;
    case LastReadRole:
        return progress.lastRead;
    default:
        return {};
    }
}

QHash<int, QByteArray> Library::roleNames() const
{
    return {
        {PathRole, "path"},
        {UrlRole, "url"},
        {DisplayTitleRole, "displayTitle"},
        {TitleRole, "title"},
        {SeriesRole, "series"},
        {NumberRole, "number"},
        {WriterRole, "writer"},
        {VolumeRole, "volume"},
        {YearRole, "year"},
        {PageCountRole, "pageCount"},
        {CurrentPageRole, "currentPage"},
        {ProgressRole, "progress"},
        {ReadRole, "read"},
        {InProgressRole, "inProgress"},
        {AddedRole, "added"},
        {LastReadRole, "lastRead"},
        {CoverUrlRole, "coverUrl"},
        {BrokenRole, "broken"},
    };
}

void Library::addFolder(const QUrl &url)
{
    const QString folder = QDir::cleanPath(url.isLocalFile() ? url.toLocalFile() : url.toString());
    if (folder.isEmpty() || !QFileInfo(folder).isDir()) {
        return;
    }
    // Adding a folder that's already covered (or covers one we have) just
    // keeps the outermost one.
    for (const QString &existing : std::as_const(m_folders)) {
        if (isInside(folder, existing)) {
            rescan();
            return;
        }
    }
    m_folders.erase(std::remove_if(m_folders.begin(), m_folders.end(), [&folder](const QString &existing) {
                        return isInside(existing, folder);
                    }),
                    m_folders.end());
    m_folders.append(folder);
    Q_EMIT foldersChanged();
    scheduleSave();
    rescan();
}

void Library::removeFolder(const QString &folder)
{
    if (!m_folders.removeOne(folder)) {
        return;
    }
    Q_EMIT foldersChanged();
    scheduleSave();
    rescan();
}

void Library::rescan()
{
    if (m_scanWatcher.isRunning()) {
        m_rescanPending = true;
        return;
    }
    QHash<QString, BookInfo> known;
    known.reserve(m_books.size());
    for (const BookInfo &book : std::as_const(m_books)) {
        known.insert(book.path, book);
    }
    m_scanWatcher.setFuture(QtConcurrent::run(&Library::scan, m_folders, known));
    Q_EMIT scanningChanged();
}

Library::ScanResult Library::scan(const QStringList &folders, const QHash<QString, BookInfo> &known)
{
    ScanResult result;
    const QStringList extensions = PageSource::supportedExtensions();
    QSet<QString> seen;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    for (const QString &folder : folders) {
        if (!QFileInfo(folder).isDir()) {
            // An unplugged drive or unmounted share: keep what we knew, so
            // the books reappear as they were when it comes back.
            for (const BookInfo &book : known) {
                if (isInside(book.path, folder) && !seen.contains(book.path)) {
                    seen.insert(book.path);
                    result.books.append(book);
                }
            }
            continue;
        }
        result.directories.append(folder);
        QDirIterator it(folder, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            const QFileInfo info = it.fileInfo();
            if (info.isDir()) {
                if (!info.fileName().startsWith(QLatin1Char('.'))) {
                    result.directories.append(info.absoluteFilePath());
                }
                continue;
            }
            if (info.fileName().startsWith(QLatin1Char('.')) || !extensions.contains(info.suffix().toLower())) {
                continue;
            }
            const QString path = info.absoluteFilePath();
            if (it.filePath().contains(QLatin1String("/."))) {
                continue; // inside a hidden folder
            }
            if (seen.contains(path)) {
                continue;
            }
            seen.insert(path);

            const auto previous = known.constFind(path);
            const qint64 modified = info.lastModified().toMSecsSinceEpoch();
            if (previous != known.constEnd() && previous->size == info.size() && previous->modified == modified) {
                result.books.append(*previous);
                continue;
            }
            BookInfo book = BookMetadata::read(path);
            book.added = previous != known.constEnd() ? previous->added : now;
            result.books.append(book);
        }
    }
    return result;
}

void Library::applyScan(const ScanResult &result)
{
    QHash<QString, const BookInfo *> fresh;
    fresh.reserve(result.books.size());
    for (const BookInfo &book : result.books) {
        fresh.insert(book.path, &book);
    }

    bool changed = false;

    // Remove books that are gone, from the end so rows stay valid.
    for (int row = m_books.size() - 1; row >= 0; --row) {
        if (!fresh.contains(m_books.at(row).path)) {
            beginRemoveRows({}, row, row);
            m_books.removeAt(row);
            endRemoveRows();
            changed = true;
        }
    }
    m_rowOfPath.clear();
    for (int row = 0; row < m_books.size(); ++row) {
        m_rowOfPath.insert(m_books.at(row).path, row);
    }

    // Update changed books in place and append new ones.
    for (const BookInfo &book : result.books) {
        const auto it = m_rowOfPath.constFind(book.path);
        if (it != m_rowOfPath.constEnd()) {
            BookInfo &existing = m_books[*it];
            if (existing.size != book.size || existing.modified != book.modified) {
                existing = book;
                const QModelIndex index = this->index(*it);
                Q_EMIT dataChanged(index, index);
                changed = true;
            }
            continue;
        }
        const int row = m_books.size();
        beginInsertRows({}, row, row);
        m_books.append(book);
        m_rowOfPath.insert(book.path, row);
        endInsertRows();
        changed = true;
    }

    // Watch every folder so changes on disk trigger a rescan.
    if (!m_watcher.directories().isEmpty()) {
        m_watcher.removePaths(m_watcher.directories());
    }
    if (!result.directories.isEmpty()) {
        m_watcher.addPaths(result.directories);
    }

    if (changed) {
        Q_EMIT countChanged();
        scheduleSave();
    }
}

void Library::progressChanged(const QString &path)
{
    m_progressCache.remove(path);
    const auto it = m_rowOfPath.constFind(QFileInfo(path).absoluteFilePath());
    if (it != m_rowOfPath.constEnd()) {
        const QModelIndex index = this->index(*it);
        Q_EMIT dataChanged(index, index, {CurrentPageRole, ProgressRole, ReadRole, InProgressRole, LastReadRole});
    }
}

void Library::setRead(const QString &path, bool read)
{
    if (m_progress) {
        m_progress->setRead(path, read);
    }
}

void Library::showInFolder(const QString &path)
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
}
