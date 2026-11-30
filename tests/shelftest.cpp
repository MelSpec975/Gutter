// SPDX-License-Identifier: GPL-3.0-or-later
// The library grid's arrangement: series grouped into one card, every book
// on its own, or folder by folder.
#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "library.h"
#include "libraryfilter.h"
#include "libraryshelf.h"
#include "progressstore.h"
#include "testutils.h"

namespace
{

QByteArray comicInfo(const QString &series, const QString &number)
{
    return QStringLiteral("<?xml version=\"1.0\"?><ComicInfo><Series>%1</Series><Number>%2</Number></ComicInfo>").arg(series, number).toUtf8();
}

bool writeComic(const QString &path, const QByteArray &info = {})
{
    QList<std::pair<QString, QByteArray>> entries = {{QStringLiteral("1.png"), pngBytes(60, 90, Qt::red)},
                                                      {QStringLiteral("2.png"), pngBytes(60, 90, Qt::blue)},
                                                      {QStringLiteral("3.png"), pngBytes(60, 90, Qt::green)}};
    if (!info.isEmpty()) {
        entries.append({QStringLiteral("ComicInfo.xml"), info});
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    return writeArchive(path, ARCHIVE_FORMAT_ZIP, entries);
}

bool waitForScan(Library &library)
{
    QSignalSpy finished(&library, &Library::scanFinished);
    return library.isScanning() ? finished.wait(10000) : true;
}

QStringList titles(LibraryShelf &shelf)
{
    shelf.refresh();
    QStringList values;
    for (int row = 0; row < shelf.rowCount(); ++row) {
        const QModelIndex index = shelf.index(row);
        QString text = index.data(LibraryShelf::DisplayTitleRole).toString();
        switch (index.data(LibraryShelf::KindRole).toInt()) {
        case LibraryShelf::SeriesGroup:
            text = QStringLiteral("[%1 ×%2]").arg(text).arg(index.data(LibraryShelf::BookCountRole).toInt());
            break;
        case LibraryShelf::Folder:
            text = QStringLiteral("%1/ (%2)").arg(text).arg(index.data(LibraryShelf::BookCountRole).toInt());
            break;
        default:
            break;
        }
        values.append(text);
    }
    return values;
}

int rowOf(LibraryShelf &shelf, const QString &title)
{
    for (int row = 0; row < shelf.rowCount(); ++row) {
        if (shelf.index(row).data(LibraryShelf::DisplayTitleRole).toString() == title) {
            return row;
        }
    }
    return -1;
}

} // namespace

class ShelfTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QString m_root;
    std::unique_ptr<ProgressStore> m_progress;
    std::unique_ptr<Library> m_library;
    std::unique_ptr<LibraryFilter> m_filter;

    QString path(const QString &name) const
    {
        return m_root + QLatin1Char('/') + name;
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        m_root = m_dir.filePath(QStringLiteral("comics"));
        // Saga in two folders, Akira in one, and odds and ends.
        QVERIFY(writeComic(path(QStringLiteral("Saga/Saga 002.cbz")), comicInfo(QStringLiteral("Saga"), QStringLiteral("2"))));
        QVERIFY(writeComic(path(QStringLiteral("Saga/Saga 001.cbz")), comicInfo(QStringLiteral("Saga"), QStringLiteral("1"))));
        QVERIFY(writeComic(path(QStringLiteral("Saga/Saga 010.cbz")), comicInfo(QStringLiteral("Saga"), QStringLiteral("10"))));
        QVERIFY(writeComic(path(QStringLiteral("New/saga 011.cbz")), comicInfo(QStringLiteral("saga"), QStringLiteral("11"))));
        QVERIFY(writeComic(path(QStringLiteral("Akira/Akira 01.cbz"))));
        QVERIFY(writeComic(path(QStringLiteral("Akira/Akira 02.cbz"))));
        QVERIFY(writeComic(path(QStringLiteral("Paper Girls 001.cbz"))));
        QVERIFY(writeComic(path(QStringLiteral("Maus.cbz"))));
        // Named with volumes and titles; nothing inside says the series.
        QVERIFY(writeComic(path(QStringLiteral("Y/Y - THE LAST MAN - VOLUME 02 - CYCLES (2003) (Pudgy-DCP).cbz"))));
        QVERIFY(writeComic(path(QStringLiteral("Y/Y - THE LAST MAN - VOLUME 10 - WHYS AND WHEREFORES (2008) (Pudgy-DCP).cbz"))));
        QVERIFY(writeComic(path(QStringLiteral("Y/Y - THE LAST MAN - VOLUME 01 - UNMANNED (2003) (Pudgy-DCP).cbz"))));

        m_progress = std::make_unique<ProgressStore>(m_dir.filePath(QStringLiteral("progress.ini")));
        m_library = std::make_unique<Library>(m_progress.get(), m_dir.filePath(QStringLiteral("library.json")));
        m_library->addFolder(QUrl::fromLocalFile(m_root));
        QVERIFY(waitForScan(*m_library));
        QCOMPARE(m_library->count(), 11);
        m_filter = std::make_unique<LibraryFilter>();
        m_filter->setSourceModel(m_library.get());
    }

    void init()
    {
        for (int row = 0; row < m_library->count(); ++row) {
            m_progress->setRead(m_library->index(row).data(Library::PathRole).toString(), false);
        }
        m_filter->setSearchText({});
        m_filter->setState(LibraryFilter::All);
        m_filter->setSortOrder(LibraryFilter::BySeries);
    }

    void groupsSeries()
    {
        LibraryShelf shelf;
        shelf.setSourceModel(m_filter.get());
        QCOMPARE(shelf.view(), LibraryShelf::Series);
        QVERIFY(shelf.groupAcrossFolders());
        // Saga gathers its issues from both folders; one book of a series
        // stays a book.
        QCOMPARE(titles(shelf),
                 QStringList({QStringLiteral("[Akira ×2]"), QStringLiteral("Maus"), QStringLiteral("Paper Girls #1"), QStringLiteral("[Saga ×4]"),
                              QStringLiteral("[Y - THE LAST MAN ×3]")}));
        QCOMPARE(shelf.bookCount(), 11);
        QVERIFY(!shelf.canGoUp());

        // Only within a folder, when asked.
        shelf.setGroupAcrossFolders(false);
        QCOMPARE(titles(shelf),
                 QStringList({QStringLiteral("[Akira ×2]"), QStringLiteral("Maus"), QStringLiteral("Paper Girls #1"), QStringLiteral("[Saga ×3]"),
                              QStringLiteral("saga #11"), QStringLiteral("[Y - THE LAST MAN ×3]")}));
        shelf.setGroupAcrossFolders(true);

        // Opening a series lists its issues in number order.
        const int saga = rowOf(shelf, QStringLiteral("Saga"));
        QSignalSpy moved(&shelf, &LibraryShelf::locationChanged);
        shelf.enter(saga);
        QVERIFY(moved.count() > 0);
        QVERIFY(shelf.canGoUp());
        QCOMPARE(shelf.locationTitle(), QStringLiteral("Saga"));
        QCOMPARE(titles(shelf), QStringList({QStringLiteral("Saga #1"), QStringLiteral("Saga #2"), QStringLiteral("Saga #10"), QStringLiteral("saga #11")}));
        QCOMPARE(shelf.bookCount(), 4);
        shelf.enter(0); // a book: nothing happens
        QCOMPARE(shelf.rowCount(), 4);
        shelf.goUp();
        QVERIFY(!shelf.canGoUp());
        QVERIFY(shelf.locationTitle().isEmpty());
        QCOMPARE(shelf.rowCount(), 5);

        // Volumes named only by their file names, in order, with their titles.
        shelf.enter(rowOf(shelf, QStringLiteral("Y - THE LAST MAN")));
        QCOMPARE(titles(shelf),
                 QStringList({QStringLiteral("Y - THE LAST MAN Vol. 1"), QStringLiteral("Y - THE LAST MAN Vol. 2"), QStringLiteral("Y - THE LAST MAN Vol. 10")}));
        QCOMPARE(shelf.index(0).data(LibraryShelf::TitleRole).toString(), QStringLiteral("UNMANNED"));
        shelf.goUp();
    }

    void seriesShowsProgress()
    {
        LibraryShelf shelf;
        shelf.setSourceModel(m_filter.get());
        titles(shelf);
        const int saga = rowOf(shelf, QStringLiteral("Saga"));
        QModelIndex index = shelf.index(saga);
        QCOMPARE(index.data(LibraryShelf::ReadCountRole).toInt(), 0);
        QCOMPARE(index.data(LibraryShelf::PathRole).toString(), path(QStringLiteral("Saga/Saga 001.cbz")));
        QVERIFY(!index.data(LibraryShelf::InProgressRole).toBool());

        // Reading #1 makes #2 the next issue, and its cover the series'.
        m_progress->setRead(path(QStringLiteral("Saga/Saga 001.cbz")), true);
        titles(shelf);
        index = shelf.index(rowOf(shelf, QStringLiteral("Saga")));
        QCOMPARE(index.data(LibraryShelf::ReadCountRole).toInt(), 1);
        QCOMPARE(index.data(LibraryShelf::PathRole).toString(), path(QStringLiteral("Saga/Saga 002.cbz")));
        QVERIFY(index.data(LibraryShelf::CoverUrlRole).toString().contains(QStringLiteral("Saga%20002")));
        QVERIFY(index.data(LibraryShelf::InProgressRole).toBool());
        QCOMPARE(index.data(LibraryShelf::ProgressRole).toDouble(), 0.25);

        // Marking the series read marks every issue.
        shelf.setRead(rowOf(shelf, QStringLiteral("Saga")), true);
        titles(shelf);
        index = shelf.index(rowOf(shelf, QStringLiteral("Saga")));
        QVERIFY(index.data(LibraryShelf::ReadRole).toBool());
        QCOMPARE(index.data(LibraryShelf::ReadCountRole).toInt(), 4);
        QVERIFY(m_progress->load(path(QStringLiteral("New/saga 011.cbz"))).read);
        // All read: back to the first issue.
        QCOMPARE(index.data(LibraryShelf::PathRole).toString(), path(QStringLiteral("Saga/Saga 001.cbz")));
    }

    void followsSearchFilterAndSort()
    {
        LibraryShelf shelf;
        shelf.setSourceModel(m_filter.get());

        // A series with one matching issue shows that issue.
        m_filter->setSearchText(QStringLiteral("saga 11"));
        QCOMPARE(titles(shelf), QStringList{QStringLiteral("saga #11")});
        m_filter->setSearchText(QStringLiteral("saga"));
        QCOMPARE(titles(shelf), QStringList{QStringLiteral("[Saga ×4]")}); // counts the whole series
        QCOMPARE(shelf.bookCount(), 4);
        m_filter->setSearchText({});

        // Unread hides finished issues inside the series too.
        m_progress->setRead(path(QStringLiteral("Saga/Saga 001.cbz")), true);
        m_filter->setState(LibraryFilter::Unread);
        titles(shelf);
        shelf.enter(rowOf(shelf, QStringLiteral("Saga")));
        QCOMPARE(titles(shelf), QStringList({QStringLiteral("Saga #2"), QStringLiteral("Saga #10"), QStringLiteral("saga #11")}));
        shelf.goUp();
        m_filter->setState(LibraryFilter::All);

        // A series sits where its most recently read issue would.
        m_progress->savePage(path(QStringLiteral("Akira/Akira 02.cbz")), 1, 3);
        QTest::qWait(1100); // reading times are kept to the second
        m_progress->savePage(path(QStringLiteral("Saga/Saga 010.cbz")), 1, 3);
        m_filter->setSortOrder(LibraryFilter::RecentlyRead);
        QCOMPARE(titles(shelf).first(), QStringLiteral("[Saga ×4]"));
        QCOMPARE(titles(shelf).at(1), QStringLiteral("[Akira ×2]"));
    }

    void showsEveryBook()
    {
        LibraryShelf shelf;
        shelf.setSourceModel(m_filter.get());
        shelf.setView(LibraryShelf::Books);
        QCOMPARE(shelf.rowCount(), 11);
        QCOMPARE(titles(shelf).first(), QStringLiteral("Akira #1"));
        QVERIFY(!shelf.canGoUp());
    }

    void browsesFolders()
    {
        LibraryShelf shelf;
        shelf.setSourceModel(m_filter.get());
        shelf.setView(LibraryShelf::Folders);
        // One library folder: its contents are the top. Sub-folders first.
        QVERIFY(!shelf.canGoUp());
        QCOMPARE(titles(shelf),
                 QStringList({QStringLiteral("Akira/ (2)"), QStringLiteral("New/ (1)"), QStringLiteral("Saga/ (3)"), QStringLiteral("Y/ (3)"), QStringLiteral("Maus"),
                              QStringLiteral("Paper Girls #1")}));

        // Inside a folder, series group within it only.
        shelf.enter(rowOf(shelf, QStringLiteral("Saga")));
        QVERIFY(shelf.canGoUp());
        QCOMPARE(shelf.locationTitle(), QStringLiteral("Saga"));
        QCOMPARE(titles(shelf), QStringList{QStringLiteral("[Saga ×3]")});
        QCOMPARE(shelf.bookCount(), 3);
        shelf.enter(0);
        QCOMPARE(titles(shelf), QStringList({QStringLiteral("Saga #1"), QStringLiteral("Saga #2"), QStringLiteral("Saga #10")}));
        shelf.goUp();
        QCOMPARE(titles(shelf), QStringList{QStringLiteral("[Saga ×3]")});
        shelf.goUp();
        QVERIFY(!shelf.canGoUp());
        QCOMPARE(shelf.rowCount(), 6);

        // A second library folder: the top lists both.
        const QString other = m_dir.filePath(QStringLiteral("more"));
        QVERIFY(writeComic(other + QStringLiteral("/Bone 01.cbz")));
        m_library->addFolder(QUrl::fromLocalFile(other));
        QVERIFY(waitForScan(*m_library));
        // You stay where you were, and can now go up to see both.
        QCOMPARE(shelf.rowCount(), 6);
        QVERIFY(shelf.canGoUp());
        QCOMPARE(shelf.locationTitle(), QStringLiteral("comics"));
        shelf.goUp();
        QVERIFY(!shelf.canGoUp());
        QCOMPARE(titles(shelf), QStringList({QStringLiteral("comics/ (11)"), QStringLiteral("more/ (1)")}));
        shelf.enter(0);
        QCOMPARE(shelf.rowCount(), 6);
        shelf.goUp();
        m_library->removeFolder(other);
        QVERIFY(waitForScan(*m_library));
        QCOMPARE(titles(shelf).size(), 6);
        QVERIFY(!shelf.canGoUp());
    }

    void keepsRowsWhenBooksChange()
    {
        LibraryShelf shelf;
        shelf.setSourceModel(m_filter.get());
        shelf.setView(LibraryShelf::Books);
        titles(shelf);
        QSignalSpy reset(&shelf, &QAbstractItemModel::modelReset);
        QSignalSpy inserted(&shelf, &QAbstractItemModel::rowsInserted);
        QSignalSpy changed(&shelf, &QAbstractItemModel::dataChanged);

        m_progress->savePage(path(QStringLiteral("Maus.cbz")), 1, 3);
        titles(shelf);
        QCOMPARE(changed.count(), 1);

        QVERIFY(writeComic(path(QStringLiteral("Zot.cbz"))));
        m_library->rescan();
        QVERIFY(waitForScan(*m_library));
        QCOMPARE(titles(shelf).last(), QStringLiteral("Zot"));
        QCOMPARE(inserted.count(), 1);
        QCOMPARE(reset.count(), 0);
        QVERIFY(QFile::remove(path(QStringLiteral("Zot.cbz"))));
        m_library->rescan();
        QVERIFY(waitForScan(*m_library));
        QCOMPARE(titles(shelf).size(), 11);
    }
};

QTEST_MAIN(ShelfTest)
#include "shelftest.moc"
