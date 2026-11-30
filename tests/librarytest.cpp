// SPDX-License-Identifier: GPL-3.0-or-later
// The library: reading book details, scanning folders, covers, reading
// state, and the searched/filtered/sorted view.
#include <QDir>
#include <QFile>
#include <QPainter>
#include <QPdfWriter>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "bookinfo.h"
#include "comicbook.h"
#include "coverimageprovider.h"
#include "library.h"
#include "libraryfilter.h"
#include "progressstore.h"
#include "testutils.h"

namespace
{

QByteArray comicInfo(const QString &series, const QString &number, const QString &title = {}, int volume = 0)
{
    QString xml = QStringLiteral("<?xml version=\"1.0\"?><ComicInfo><Series>%1</Series><Number>%2</Number>").arg(series, number);
    if (!title.isEmpty()) {
        xml += QStringLiteral("<Title>%1</Title>").arg(title);
    }
    if (volume) {
        xml += QStringLiteral("<Volume>%1</Volume>").arg(volume);
    }
    xml += QStringLiteral("<Writer>Ann Author</Writer><Year>2013</Year></ComicInfo>");
    return xml.toUtf8();
}

bool writeComic(const QString &path, const QByteArray &info = {}, QColor colour = Qt::red, int pages = 3)
{
    QList<std::pair<QString, QByteArray>> entries;
    for (int i = 1; i <= pages; ++i) {
        entries.append({QStringLiteral("%1.png").arg(i), pngBytes(60, 90, colour)});
    }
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

QStringList column(const QAbstractItemModel &model, int role)
{
    QStringList values;
    for (int row = 0; row < model.rowCount(); ++row) {
        values.append(model.index(row, 0).data(role).toString());
    }
    return values;
}

} // namespace

class LibraryTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QString path(const QString &name) const
    {
        return m_dir.filePath(name);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
    }

    void parsesFileNames_data()
    {
        QTest::addColumn<QString>("fileName");
        QTest::addColumn<QString>("series");
        QTest::addColumn<QString>("number");
        QTest::newRow("padded") << "Saga 012 (2013) (Digital).cbz" << "Saga" << "12";
        QTest::newRow("hash") << "Saga #3.cbr" << "Saga" << "3";
        QTest::newRow("underscores") << "The_Wicked_+_The_Divine_005.cbz" << "The Wicked + The Divine" << "5";
        QTest::newRow("dash") << "Paper Girls - 001.cbz" << "Paper Girls" << "1";
        QTest::newRow("half") << "Invincible 1.5.cbz" << "Invincible" << "1.5";
        QTest::newRow("of") << "Watchmen 03 of 12.cbz" << "Watchmen" << "3";
        QTest::newRow("group tag") << "[Scans] Akira 02.cbz" << "Akira" << "2";
        QTest::newRow("no number") << "Maus.cbz" << "" << "";
        QTest::newRow("only number") << "0042.cbz" << "" << "";
        QTest::newRow("volume and title") << "Y - THE LAST MAN - VOLUME 01 - UNMANNED (2003) (Pudgy-DCP).cbr" << "Y - THE LAST MAN" << "Vol. 1";
        QTest::newRow("volume ten") << "Y - THE LAST MAN - VOLUME 10 - WHYS AND WHEREFORES (2008) (Pudgy-DCP).cbr" << "Y - THE LAST MAN" << "Vol. 10";
        QTest::newRow("vol.") << "Saga Vol. 2.cbz" << "Saga" << "Vol. 2";
        QTest::newRow("v03") << "Saga v03 (2014).cbz" << "Saga" << "Vol. 3";
        QTest::newRow("hash and title") << "Saga #12 - The Will.cbz" << "Saga" << "12";
        QTest::newRow("number and title") << "Paper Girls 004 - Night Shift.cbz" << "Paper Girls" << "4";
        QTest::newRow("book") << "Bone Book 1 - Out from Boneville.cbz" << "Bone" << "Book 1";
        QTest::newRow("underscores, vol") << "theboys_vol1_thenameofthegame.cbz" << "theboys" << "Vol. 1";
        QTest::newRow("underscores, vol 2") << "theboys_vol2_getsome.cbz" << "theboys" << "Vol. 2";
        QTest::newRow("words, no number") << "The Last Man - Unmanned.cbz" << "" << "";
    }

    void parsesFileNames()
    {
        QFETCH(QString, fileName);
        QFETCH(QString, series);
        QFETCH(QString, number);
        QString s;
        QString n;
        BookMetadata::parseFileName(fileName, &s, &n);
        QCOMPARE(s, series);
        QCOMPARE(n, number);
    }

    void parsesTitlesFromFileNames()
    {
        QString s;
        QString n;
        QString t;
        BookMetadata::parseFileName(QStringLiteral("Y - THE LAST MAN - VOLUME 03 - ONE SMALL STEP (2004) (Pudgy-DCP).cbr"), &s, &n, &t);
        QCOMPARE(t, QStringLiteral("ONE SMALL STEP"));
        BookMetadata::parseFileName(QStringLiteral("Paper Girls 004 - Night Shift.cbz"), &s, &n, &t);
        QCOMPARE(t, QStringLiteral("Night Shift"));
        BookMetadata::parseFileName(QStringLiteral("theboys_vol2_getsome.cbz"), &s, &n, &t);
        QCOMPARE(t, QStringLiteral("getsome"));
        BookMetadata::parseFileName(QStringLiteral("Saga 012 (2013).cbz"), &s, &n, &t);
        QVERIFY(t.isEmpty());

        // Volumes sort in order, after plain issue numbers.
        QStringList numbers = {QStringLiteral("Vol. 10"), QStringLiteral("Vol. 2"), QStringLiteral("3"), QStringLiteral("Vol. 1")};
        std::sort(numbers.begin(), numbers.end(), [](const QString &a, const QString &b) {
            return BookMetadata::compareIssueNumbers(a, b) < 0;
        });
        QCOMPARE(numbers, QStringList({QStringLiteral("3"), QStringLiteral("Vol. 1"), QStringLiteral("Vol. 2"), QStringLiteral("Vol. 10")}));
    }

    void sortsIssueNumbers()
    {
        QStringList numbers = {QStringLiteral("10"), QStringLiteral("Annual 1"), QStringLiteral("2"), QString(), QStringLiteral("1.5"),
                               QStringLiteral("1"), QStringLiteral("Annual 10"), QStringLiteral("Annual 2"), QStringLiteral("0")};
        std::sort(numbers.begin(), numbers.end(), [](const QString &a, const QString &b) {
            return BookMetadata::compareIssueNumbers(a, b) < 0;
        });
        QCOMPARE(numbers,
                 QStringList({QStringLiteral("0"), QStringLiteral("1"), QStringLiteral("1.5"), QStringLiteral("2"), QStringLiteral("10"),
                              QStringLiteral("Annual 1"), QStringLiteral("Annual 2"), QStringLiteral("Annual 10"), QString()}));
    }

    void readsComicInfo()
    {
        const QString cbz = path(QStringLiteral("meta/whatever.cbz"));
        QVERIFY(writeComic(cbz, comicInfo(QStringLiteral("Saga"), QStringLiteral("007"), QStringLiteral("Chapter Seven"), 2)));
        const BookInfo info = BookMetadata::read(cbz);
        QCOMPARE(info.series, QStringLiteral("Saga"));
        QCOMPARE(info.number, QStringLiteral("7"));
        QCOMPARE(info.title, QStringLiteral("Chapter Seven"));
        QCOMPARE(info.volume, 2);
        QCOMPARE(info.year, 2013);
        QCOMPARE(info.writer, QStringLiteral("Ann Author"));
        QCOMPARE(info.pageCount, 3);
        QVERIFY(!info.broken);
        QCOMPARE(info.displayTitle(), QStringLiteral("Saga #7"));

        // Round-trips through the cache format.
        const BookInfo copy = BookInfo::fromJson(info.toJson());
        QCOMPARE(copy.series, info.series);
        QCOMPARE(copy.volume, 2);
        QCOMPARE(copy.modified, info.modified);
    }

    void fallsBackToFileName()
    {
        const QString cbz = path(QStringLiteral("meta/Paper Girls 004 (2016).cbz"));
        QVERIFY(writeComic(cbz));
        const BookInfo info = BookMetadata::read(cbz);
        QCOMPARE(info.series, QStringLiteral("Paper Girls"));
        QCOMPARE(info.number, QStringLiteral("4"));
        QCOMPARE(info.displayTitle(), QStringLiteral("Paper Girls #4"));

        const QString plain = path(QStringLiteral("meta/Maus.cbz"));
        QVERIFY(writeComic(plain));
        QCOMPARE(BookMetadata::read(plain).displayTitle(), QStringLiteral("Maus"));
    }

    void readsPdfAndEpubDetails()
    {
        const QString pdf = path(QStringLiteral("meta/report.pdf"));
        {
            QPdfWriter writer(pdf);
            writer.setTitle(QStringLiteral("A PDF Comic"));
            writer.setCreator(QStringLiteral("test"));
            QPainter painter(&writer);
            painter.fillRect(QRect(0, 0, 100, 100), Qt::blue);
            writer.newPage();
        }
        const BookInfo pdfInfo = BookMetadata::read(pdf);
        QCOMPARE(pdfInfo.title, QStringLiteral("A PDF Comic"));
        QCOMPARE(pdfInfo.pageCount, 2);
        QCOMPARE(pdfInfo.displayTitle(), QStringLiteral("A PDF Comic"));

        const QByteArray opf = QByteArrayLiteral(
            "<package xmlns=\"http://www.idpf.org/2007/opf\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
            "<metadata><dc:title>Ghost Stories</dc:title>"
            "<meta name=\"calibre:series\" content=\"Mushishi\"/><meta name=\"calibre:series_index\" content=\"3.0\"/></metadata>"
            "<manifest><item id=\"i\" href=\"p.png\" media-type=\"image/png\"/></manifest>"
            "<spine><itemref idref=\"i\"/></spine></package>");
        const QString epub = path(QStringLiteral("meta/book.epub"));
        QVERIFY(writeArchive(epub,
                             ARCHIVE_FORMAT_ZIP,
                             {
                                 {QStringLiteral("mimetype"), QByteArrayLiteral("application/epub+zip")},
                                 {QStringLiteral("META-INF/container.xml"),
                                  QByteArrayLiteral("<container><rootfiles><rootfile full-path=\"content.opf\"/></rootfiles></container>")},
                                 {QStringLiteral("content.opf"), opf},
                                 {QStringLiteral("p.png"), pngBytes(40, 60, Qt::green)},
                             }));
        const BookInfo epubInfo = BookMetadata::read(epub);
        QCOMPARE(epubInfo.title, QStringLiteral("Ghost Stories"));
        QCOMPARE(epubInfo.series, QStringLiteral("Mushishi"));
        QCOMPARE(epubInfo.number, QStringLiteral("3"));
        QCOMPARE(epubInfo.pageCount, 1);

        // Covers come from the first page of each format.
        QCOMPARE(BookMetadata::cover(epub, QSize(400, 400)).pixelColor(5, 5), QColor(Qt::green));
        const QImage pdfCover = BookMetadata::cover(pdf, QSize(200, 200));
        QVERIFY(!pdfCover.isNull());
        QVERIFY(pdfCover.width() <= 200 && pdfCover.height() <= 200);
    }

    void brokenFilesAreMarked()
    {
        const QString junk = path(QStringLiteral("meta/junk.cbz"));
        QFile file(junk);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("not a zip");
        file.close();
        QVERIFY(BookMetadata::read(junk).broken);
        QVERIFY(BookMetadata::cover(junk, QSize(100, 100)).isNull());
    }

    void coverProviderCachesCovers()
    {
        const QString cbz = path(QStringLiteral("covers/Book 1.cbz"));
        QVERIFY(writeComic(cbz, {}, Qt::blue));
        const QString cacheDir = path(QStringLiteral("cover-cache"));
        CoverImageProvider provider(cacheDir);

        BookInfo info = BookMetadata::read(cbz);
        const QString id = Library::coverUrl(info).mid(QStringLiteral("image://covers/").size());
        const QImage first = provider.cover(id);
        QCOMPARE(first.pixelColor(5, 5), QColor(Qt::blue));
        QCOMPARE(QDir(cacheDir).entryList(QDir::Files).size(), 1);

        // Same id: served from the cache, even if the book vanished.
        QFile::remove(cbz);
        QVERIFY(!provider.cover(id).isNull());
    }

    void scansFoldersAndKeepsUp()
    {
        const QString root = path(QStringLiteral("lib"));
        QVERIFY(writeComic(root + QStringLiteral("/Saga/Saga 001.cbz")));
        QVERIFY(writeComic(root + QStringLiteral("/Saga/Saga 002.cbz")));
        QVERIFY(writeComic(root + QStringLiteral("/Deep/er/still/Maus.cbz")));
        QVERIFY(writeComic(root + QStringLiteral("/.hidden/Secret 1.cbz")));
        QFile notes(root + QStringLiteral("/notes.txt"));
        QVERIFY(notes.open(QIODevice::WriteOnly));
        notes.close();

        const QString cache = path(QStringLiteral("library.json"));
        ProgressStore progress(path(QStringLiteral("lib-progress.ini")));
        {
            Library library(&progress, cache);
            QCOMPARE(library.count(), 0);
            QSignalSpy folders(&library, &Library::foldersChanged);
            library.addFolder(QUrl::fromLocalFile(root));
            QCOMPARE(folders.count(), 1);
            QVERIFY(waitForScan(library));
            QCOMPARE(library.count(), 3); // not the hidden folder or the .txt

            // Adding a sub-folder of a library folder changes nothing.
            library.addFolder(QUrl::fromLocalFile(root + QStringLiteral("/Saga")));
            QCOMPARE(library.folders(), QStringList{root});
            QVERIFY(waitForScan(library));

            // New, changed and deleted files are picked up by a rescan.
            QVERIFY(writeComic(root + QStringLiteral("/Saga/Saga 003.cbz")));
            QVERIFY(QFile::remove(root + QStringLiteral("/Deep/er/still/Maus.cbz")));
            QTest::qWait(1100); // let the modification time tick over
            QVERIFY(writeComic(root + QStringLiteral("/Saga/Saga 001.cbz"), comicInfo(QStringLiteral("Saga"), QStringLiteral("1"), QStringLiteral("Prologue"))));
            library.rescan();
            QVERIFY(waitForScan(library));
            QCOMPARE(library.count(), 3);
            QVERIFY(!library.book(root + QStringLiteral("/Deep/er/still/Maus.cbz")));
            QVERIFY(library.book(root + QStringLiteral("/Saga/Saga 003.cbz")));
            QCOMPARE(library.book(root + QStringLiteral("/Saga/Saga 001.cbz"))->title, QStringLiteral("Prologue"));
            library.saveNow();
        }

        // The cache brings everything back before any scan.
        Library reopened(&progress, cache);
        QCOMPARE(reopened.folders(), QStringList{root});
        QCOMPARE(reopened.count(), 3);

        // Removing the folder empties the library.
        reopened.removeFolder(root);
        QVERIFY(waitForScan(reopened));
        QCOMPARE(reopened.count(), 0);
    }

    void watchesFoldersForChanges()
    {
        const QString root = path(QStringLiteral("watched"));
        QVERIFY(writeComic(root + QStringLiteral("/One 1.cbz")));
        ProgressStore progress(path(QStringLiteral("watch-progress.ini")));
        Library library(&progress, path(QStringLiteral("watch.json")));
        library.addFolder(QUrl::fromLocalFile(root));
        QVERIFY(waitForScan(library));
        QCOMPARE(library.count(), 1);

        QSignalSpy finished(&library, &Library::scanFinished);
        QVERIFY(writeComic(root + QStringLiteral("/Two 2.cbz")));
        QVERIFY(finished.wait(10000));
        QCOMPARE(library.count(), 2);
    }

    void missingFolderKeepsItsBooks()
    {
        // A library folder on a drive that's been unplugged.
        const QString root = path(QStringLiteral("removable"));
        QVERIFY(writeComic(root + QStringLiteral("/Book 1.cbz")));
        ProgressStore progress(path(QStringLiteral("removable.ini")));
        Library library(&progress, path(QStringLiteral("removable.json")));
        library.addFolder(QUrl::fromLocalFile(root));
        QVERIFY(waitForScan(library));
        QCOMPARE(library.count(), 1);

        QVERIFY(QDir(root).removeRecursively());
        library.rescan();
        QVERIFY(waitForScan(library));
        QCOMPARE(library.count(), 1);
    }

    void tracksReadingState()
    {
        const QString root = path(QStringLiteral("state"));
        const QString book = root + QStringLiteral("/Book 1.cbz");
        QVERIFY(writeComic(book, {}, Qt::red, 5));
        ProgressStore progress(path(QStringLiteral("state.ini")));
        Library library(&progress, path(QStringLiteral("state.json")));
        library.addFolder(QUrl::fromLocalFile(root));
        QVERIFY(waitForScan(library));
        const QModelIndex index = library.index(0);
        QVERIFY(!index.data(Library::ReadRole).toBool());
        QVERIFY(!index.data(Library::InProgressRole).toBool());
        QCOMPARE(index.data(Library::ProgressRole).toDouble(), 0.0);

        // Reading in the viewer updates the library.
        ComicBook comic(nullptr, &progress);
        QSignalSpy changed(&library, &QAbstractItemModel::dataChanged);
        QVERIFY(comic.open(QUrl::fromLocalFile(book)));
        comic.setCurrentPage(2);
        QVERIFY(changed.count() > 0);
        QVERIFY(index.data(Library::InProgressRole).toBool());
        QCOMPARE(index.data(Library::CurrentPageRole).toInt(), 2);
        QCOMPARE(index.data(Library::ProgressRole).toDouble(), 0.5);
        QVERIFY(index.data(Library::LastReadRole).toDateTime().isValid());

        // Reaching the last page finishes it.
        comic.lastPage();
        QVERIFY(index.data(Library::ReadRole).toBool());
        QVERIFY(!index.data(Library::InProgressRole).toBool());

        // Marking it unread by hand starts it over.
        library.setRead(book, false);
        QVERIFY(!index.data(Library::ReadRole).toBool());
        QCOMPARE(index.data(Library::CurrentPageRole).toInt(), 0);
        QVERIFY(comic.open(QUrl::fromLocalFile(book)));
        QCOMPARE(comic.currentPage(), 0);
    }

    void searchesFiltersAndSorts()
    {
        const QString root = path(QStringLiteral("view"));
        QVERIFY(writeComic(root + QStringLiteral("/a.cbz"), comicInfo(QStringLiteral("Saga"), QStringLiteral("10"))));
        QVERIFY(writeComic(root + QStringLiteral("/b.cbz"), comicInfo(QStringLiteral("Saga"), QStringLiteral("2"))));
        QVERIFY(writeComic(root + QStringLiteral("/c.cbz"), comicInfo(QStringLiteral("Saga"), QStringLiteral("Annual 1"))));
        QVERIFY(writeComic(root + QStringLiteral("/d.cbz"), comicInfo(QStringLiteral("Saga"), QStringLiteral("1.5"))));
        QVERIFY(writeComic(root + QStringLiteral("/e.cbz"), comicInfo(QStringLiteral("Akira"), QStringLiteral("1"))));
        QVERIFY(writeComic(root + QStringLiteral("/Maus.cbz")));

        ProgressStore progress(path(QStringLiteral("view.ini")));
        Library library(&progress, path(QStringLiteral("view.json")));
        library.addFolder(QUrl::fromLocalFile(root));
        QVERIFY(waitForScan(library));

        LibraryFilter view;
        view.setSourceModel(&library);
        QCOMPARE(column(view, Library::DisplayTitleRole),
                 QStringList({QStringLiteral("Akira #1"), QStringLiteral("Maus"), QStringLiteral("Saga #1.5"), QStringLiteral("Saga #2"),
                              QStringLiteral("Saga #10"), QStringLiteral("Saga Annual 1")}));

        view.setSearchText(QStringLiteral("saga ANNUAL"));
        QCOMPARE(column(view, Library::DisplayTitleRole), QStringList{QStringLiteral("Saga Annual 1")});
        view.setSearchText(QStringLiteral("ann author")); // the writer
        QCOMPARE(view.rowCount(), 5);
        view.setSearchText({});

        progress.setRead(root + QStringLiteral("/e.cbz"), true);
        progress.savePage(root + QStringLiteral("/b.cbz"), 1, 3);
        view.setState(LibraryFilter::Read);
        QCOMPARE(column(view, Library::DisplayTitleRole), QStringList{QStringLiteral("Akira #1")});
        view.setState(LibraryFilter::InProgress);
        QCOMPARE(column(view, Library::DisplayTitleRole), QStringList{QStringLiteral("Saga #2")});
        view.setState(LibraryFilter::Unread);
        QCOMPARE(view.rowCount(), 4);
        view.setState(LibraryFilter::All);

        view.setSortOrder(LibraryFilter::RecentlyRead);
        QCOMPARE(view.pathAt(0), root + QStringLiteral("/b.cbz"));
        view.setSortOrder(LibraryFilter::ByTitle);
        QCOMPARE(column(view, Library::DisplayTitleRole).first(), QStringLiteral("Akira #1"));
        QCOMPARE(column(view, Library::DisplayTitleRole).last(), QStringLiteral("Saga Annual 1"));
    }
};

QTEST_MAIN(LibraryTest)
#include "librarytest.moc"
