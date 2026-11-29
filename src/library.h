// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "bookinfo.h"
#include "progressstore.h"

#include <QAbstractListModel>
#include <QFileSystemWatcher>
#include <QFutureWatcher>
#include <QHash>
#include <QTimer>
#include <QUrl>

/**
 * The books in the folders you've added, exposed to QML as "Library".
 *
 * Folders are scanned in the background. What's known about each book is
 * cached in ~/.local/share/gutter/library.json, so the library appears
 * instantly on start-up and only new or changed files are read again.
 * Folders are watched, so files added, removed or renamed while Gutter runs
 * show up after a short pause. Reading progress comes from ProgressStore.
 */
class Library : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QStringList folders READ folders NOTIFY foldersChanged)
    Q_PROPERTY(bool scanning READ isScanning NOTIFY scanningChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Role {
        PathRole = Qt::UserRole + 1,
        UrlRole,
        DisplayTitleRole,
        TitleRole,
        SeriesRole,
        NumberRole,
        WriterRole,
        VolumeRole,
        YearRole,
        PageCountRole,
        CurrentPageRole,
        ProgressRole, // 0..1
        ReadRole,
        InProgressRole, // started and not finished
        AddedRole,
        LastReadRole,
        CoverUrlRole,
        BrokenRole,
    };
    Q_ENUM(Role)

    /// Uses @p cacheFile, or the default location when it is empty.
    explicit Library(ProgressStore *progress, const QString &cacheFile = {}, QObject *parent = nullptr);
    ~Library() override;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QStringList folders() const;
    bool isScanning() const;
    int count() const;

    /// The cached details of the book at @p path, or nullptr.
    const BookInfo *book(const QString &path) const;

    Q_INVOKABLE void addFolder(const QUrl &folder);
    Q_INVOKABLE void removeFolder(const QString &folder);
    Q_INVOKABLE void rescan();

    Q_INVOKABLE void setRead(const QString &path, bool read);
    Q_INVOKABLE void showInFolder(const QString &path);

    /// Writes the cache now rather than after the usual short delay.
    void saveNow();

    /// URL for a book's cover from the "covers" image provider.
    static QString coverUrl(const BookInfo &book);

Q_SIGNALS:
    void foldersChanged();
    void scanningChanged();
    void countChanged();
    /// A scan finished and the model reflects what's on disk.
    void scanFinished();

private:
    struct ScanResult {
        QList<BookInfo> books;
        QStringList directories;
    };
    static ScanResult scan(const QStringList &folders, const QHash<QString, BookInfo> &known);

    void load();
    void scheduleSave();
    void applyScan(const ScanResult &result);
    void progressChanged(const QString &path);
    ProgressStore::Entry progressFor(const QString &path) const;

    ProgressStore *m_progress;
    QString m_cacheFile;
    QStringList m_folders;
    QList<BookInfo> m_books;
    QHash<QString, int> m_rowOfPath;

    mutable QHash<QString, ProgressStore::Entry> m_progressCache;

    QFutureWatcher<ScanResult> m_scanWatcher;
    bool m_rescanPending = false;
    QFileSystemWatcher m_watcher;
    QTimer m_watchTimer;
    QTimer m_saveTimer;
};
