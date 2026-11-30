// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QAbstractListModel>
#include <QPointer>
#include <QTimer>
#include <QUrl>

class Library;
class LibraryFilter;

/**
 * What the library grid shows, exposed to QML as "Shelf": the searched,
 * filtered and sorted books from LibraryFilter, arranged by the chosen view.
 *
 * - Series: books that belong to the same series become one series card,
 *   wherever they are (or only within a folder, see groupAcrossFolders). Opening it shows its issues in number order. A series
 *   with only one book showing stays a plain book.
 * - Books: every book on its own, as LibraryFilter has them.
 * - Folders: the library folder by folder. Sub-folders come first, then the
 *   books in the folder, grouped into series as in the Series view.
 *
 * A series card sits where its first matching issue would in the chosen
 * sort order, so with "Recently read" the series you're reading comes first.
 * Its issue count, read count and cover (the next issue to read) cover the
 * whole series, even when a search or filter hides some issues.
 */
class LibraryShelf : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(View view READ view WRITE setView NOTIFY viewChanged)
    /// Group a series across folders (the default) rather than only within
    /// one folder. The Folders view always groups within a folder.
    Q_PROPERTY(bool groupAcrossFolders READ groupAcrossFolders WRITE setGroupAcrossFolders NOTIFY groupAcrossFoldersChanged)
    /// True inside a series or a folder, where Back leads somewhere.
    Q_PROPERTY(bool canGoUp READ canGoUp NOTIFY locationChanged)
    /// The open series' or folder's name, or empty at the top.
    Q_PROPERTY(QString locationTitle READ locationTitle NOTIFY locationChanged)
    /// How many matching books are here (in the open series or folder and
    /// its sub-folders, or the whole library at the top).
    Q_PROPERTY(int bookCount READ bookCount NOTIFY bookCountChanged)

public:
    enum View { Series, Books, Folders };
    Q_ENUM(View)

    enum Kind { Book, SeriesGroup, Folder };
    Q_ENUM(Kind)

    enum Role {
        KindRole = Qt::UserRole + 100,
        KeyRole, // book path, series key or folder path
        PathRole, // the book; for a series, its next issue; for a folder, the folder
        UrlRole, // the book to open (the next issue for a series)
        DisplayTitleRole,
        TitleRole,
        SeriesRole,
        CoverUrlRole,
        PageCountRole,
        CurrentPageRole,
        ProgressRole, // a book's pages, or a series' or folder's books, read: 0..1
        ReadRole,
        InProgressRole,
        BrokenRole,
        BookCountRole, // issues in a series, matching books under a folder
        ReadCountRole,
    };
    Q_ENUM(Role)

    explicit LibraryShelf(QObject *parent = nullptr);

    /// The filtered, sorted books to arrange. Its source must be a Library.
    void setSourceModel(LibraryFilter *filter);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    View view() const;
    void setView(View view);
    bool groupAcrossFolders() const;
    void setGroupAcrossFolders(bool across);
    bool canGoUp() const;
    QString locationTitle() const;
    int bookCount() const;

    /// Opens the series or folder at @p row. Does nothing for a book.
    Q_INVOKABLE void enter(int row);
    /// Back out of the open series, or up one folder.
    Q_INVOKABLE void goUp();
    /// Marks the book at @p row, or every issue of the series, read or unread.
    Q_INVOKABLE void setRead(int row, bool read);
    /// Opens the folder holding the book or series, or the folder itself.
    Q_INVOKABLE void showInFolder(int row);

    /// Brings the shelf up to date now rather than on the next event loop
    /// pass. Changes to the books are gathered up and applied together.
    void refresh();

    /// The series a book belongs to, for grouping: empty if it has none.
    static QString seriesKey(const QString &path, const QString &series, bool acrossFolders);

Q_SIGNALS:
    void viewChanged();
    void groupAcrossFoldersChanged();
    void locationChanged();
    void bookCountChanged();

private:
    struct Item {
        Kind kind = Book;
        QString key;
        QString path;
        QUrl url;
        QString displayTitle;
        QString title;
        QString series;
        QString coverUrl;
        int pageCount = 0;
        int currentPage = 0;
        double progress = 0;
        bool read = false;
        bool inProgress = false;
        bool broken = false;
        int bookCount = 0;
        int readCount = 0;
        QStringList members; // a series' issues, for marking them all read

        bool operator==(const Item &o) const
        {
            return kind == o.kind && key == o.key && path == o.path && url == o.url && displayTitle == o.displayTitle && title == o.title
                && series == o.series && coverUrl == o.coverUrl && pageCount == o.pageCount && currentPage == o.currentPage
                && progress == o.progress && read == o.read && inProgress == o.inProgress && broken == o.broken && bookCount == o.bookCount
                && readCount == o.readCount && members == o.members;
        }
    };

    void scheduleRefresh();
    void navigate(); // refresh with a fresh start, after moving somewhere
    QList<Item> build();
    void apply(const QList<Item> &items);

    Library *library() const;

    QPointer<LibraryFilter> m_filter;
    QList<Item> m_items;
    View m_view = Series;
    bool m_acrossFolders = true;
    QString m_folder; // Folders view: the open folder, empty at the top
    QString m_group; // the open series' key, or empty
    QString m_locationTitle;
    int m_bookCount = 0;
    QTimer m_refreshTimer;
};
