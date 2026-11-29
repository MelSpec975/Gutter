// SPDX-License-Identifier: GPL-3.0-or-later
// Two-page spreads, right-to-left reading, and remembering progress.
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "comicbook.h"
#include "progressstore.h"
#include "testutils.h"

class ReadingModesTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QString m_book; // 7 pages; page 3 is a double-page spread
    QString m_short; // 3 pages

    static QList<int> pages(std::initializer_list<int> list)
    {
        return QList<int>(list);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        m_book = m_dir.filePath(QStringLiteral("book.cbz"));
        QList<std::pair<QString, QByteArray>> entries;
        for (int i = 0; i < 7; ++i) {
            const bool wide = i == 3;
            entries.append({QStringLiteral("%1.png").arg(i, 2, 10, QLatin1Char('0')), pngBytes(wide ? 200 : 100, 150, Qt::gray)});
        }
        QVERIFY(writeArchive(m_book, ARCHIVE_FORMAT_ZIP, entries));

        m_short = m_dir.filePath(QStringLiteral("short.cbz"));
        QVERIFY(writeArchive(m_short,
                             ARCHIVE_FORMAT_ZIP,
                             {{QStringLiteral("1.png"), pngBytes(10, 15, Qt::red)},
                              {QStringLiteral("2.png"), pngBytes(10, 15, Qt::red)},
                              {QStringLiteral("3.png"), pngBytes(10, 15, Qt::red)}}));
    }

    void singlePageMode()
    {
        ComicBook book;
        QVERIFY(book.open(QUrl::fromLocalFile(m_book)));
        QCOMPARE(book.visiblePages(), pages({0}));
        QCOMPARE(book.pageLabel(), QStringLiteral("1"));
        QVERIFY(book.atStart());
        QVERIFY(!book.isWidePage(0));
        QVERIFY(book.isWidePage(3));
        book.nextPage();
        QCOMPARE(book.visiblePages(), pages({1}));
    }

    void twoPageSpreads()
    {
        ComicBook book;
        book.setTwoPageMode(true);
        QVERIFY(book.open(QUrl::fromLocalFile(m_book)));

        // Cover alone, pairs, the wide page alone, then the odd page out.
        QCOMPARE(book.visiblePages(), pages({0}));
        book.nextPage();
        QCOMPARE(book.visiblePages(), pages({1, 2}));
        QCOMPARE(book.pageLabel(), QStringLiteral("2–3"));
        QCOMPARE(book.currentPage(), 1);
        book.nextPage();
        QCOMPARE(book.visiblePages(), pages({3}));
        book.nextPage();
        QCOMPARE(book.visiblePages(), pages({4, 5}));
        book.nextPage();
        QCOMPARE(book.visiblePages(), pages({6}));
        QVERIFY(book.atEnd());
        book.nextPage();
        QCOMPARE(book.visiblePages(), pages({6}));

        book.previousPage();
        QCOMPARE(book.visiblePages(), pages({4, 5}));

        // Jumping to the second half of a spread shows the whole spread.
        book.setCurrentPage(2);
        QCOMPARE(book.currentPage(), 1);
        QCOMPARE(book.visiblePages(), pages({1, 2}));

        book.lastPage();
        QCOMPARE(book.currentPage(), 6);
        book.firstPage();
        QVERIFY(book.atStart());
    }

    void togglingTwoPageModeKeepsPlace()
    {
        ComicBook book;
        QVERIFY(book.open(QUrl::fromLocalFile(m_book)));
        book.setCurrentPage(5);
        QSignalSpy changed(&book, &ComicBook::currentPageChanged);

        book.setTwoPageMode(true);
        QCOMPARE(book.visiblePages(), pages({4, 5}));
        QCOMPARE(changed.count(), 1);

        book.setTwoPageMode(false);
        QCOMPARE(book.visiblePages(), pages({4}));
    }

    void rightToLeftKeepsReadingOrder()
    {
        // Direction only changes how pages are placed on screen; the order
        // you read them in, and so navigation, stays the same.
        ComicBook book;
        book.setTwoPageMode(true);
        QVERIFY(book.open(QUrl::fromLocalFile(m_book)));
        QSignalSpy direction(&book, &ComicBook::rightToLeftChanged);
        book.setRightToLeft(true);
        QCOMPARE(direction.count(), 1);
        book.nextPage();
        QCOMPARE(book.visiblePages(), pages({1, 2}));
    }

    void remembersProgressPerBook()
    {
        const QString storeFile = m_dir.filePath(QStringLiteral("progress.ini"));
        {
            ProgressStore store(storeFile);
            ComicBook book(nullptr, &store);
            QVERIFY(book.open(QUrl::fromLocalFile(m_book)));
            QCOMPARE(book.currentPage(), 0);
            book.setCurrentPage(4);
            book.setRightToLeft(true);

            QVERIFY(book.open(QUrl::fromLocalFile(m_short)));
            QCOMPARE(book.currentPage(), 0);
            QVERIFY(!book.rightToLeft());
            book.lastPage();
        }

        // A fresh store reading the same file, as after a restart.
        ProgressStore store(storeFile);
        ComicBook book(nullptr, &store);
        QVERIFY(book.open(QUrl::fromLocalFile(m_book)));
        QCOMPARE(book.currentPage(), 4);
        QVERIFY(book.rightToLeft());
        QVERIFY(book.open(QUrl::fromLocalFile(m_short)));
        QCOMPARE(book.currentPage(), 2);
        QVERIFY(!book.rightToLeft());
    }

    void savedPageBeyondEndIsClamped()
    {
        // The book was replaced by a shorter one since it was last read.
        const QString storeFile = m_dir.filePath(QStringLiteral("clamp.ini"));
        ProgressStore store(storeFile);
        store.savePage(m_short, 50);

        ComicBook book(nullptr, &store);
        QVERIFY(book.open(QUrl::fromLocalFile(m_short)));
        QCOMPARE(book.currentPage(), 2);
    }

    void restoredPageSnapsToSpread()
    {
        const QString storeFile = m_dir.filePath(QStringLiteral("spread.ini"));
        ProgressStore store(storeFile);
        store.savePage(m_book, 5);

        ComicBook book(nullptr, &store);
        book.setTwoPageMode(true);
        QVERIFY(book.open(QUrl::fromLocalFile(m_book)));
        QCOMPARE(book.visiblePages(), pages({4, 5}));
    }
};

QTEST_GUILESS_MAIN(ReadingModesTest)
#include "readingmodestest.moc"
