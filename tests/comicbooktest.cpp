// SPDX-License-Identifier: GPL-3.0-or-later
#include <QBuffer>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <archive.h>
#include <archive_entry.h>

#include "archivereader.h"
#include "comicbook.h"
#include "pageimageprovider.h"

namespace
{

QByteArray pngBytes(int width, int height, QColor color, QImage::Format format = QImage::Format_RGB32)
{
    QImage image(width, height, format);
    image.fill(color);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

// Writes an archive in the given libarchive format with the named entries.
bool writeArchive(const QString &path, int format, const QList<std::pair<QString, QByteArray>> &entries)
{
    archive *a = archive_write_new();
    archive_write_set_format(a, format);
    if (archive_write_open_filename(a, QFile::encodeName(path).constData()) != ARCHIVE_OK) {
        archive_write_free(a);
        return false;
    }
    for (const auto &[name, data] : entries) {
        archive_entry *entry = archive_entry_new();
        archive_entry_set_pathname_utf8(entry, name.toUtf8().constData());
        archive_entry_set_size(entry, data.size());
        archive_entry_set_filetype(entry, AE_IFREG);
        archive_entry_set_perm(entry, 0644);
        archive_write_header(a, entry);
        archive_write_data(a, data.constData(), data.size());
        archive_entry_free(entry);
    }
    archive_write_close(a);
    archive_write_free(a);
    return true;
}

} // namespace

class ComicBookTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    QString m_cbz;

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        m_cbz = m_dir.filePath(QStringLiteral("Test Comic 001.cbz"));
        // Deliberately out of order, with junk that must be ignored.
        QVERIFY(writeArchive(m_cbz,
                             ARCHIVE_FORMAT_ZIP,
                             {
                                 {QStringLiteral("issue/page10.png"), pngBytes(100, 150, Qt::blue)},
                                 {QStringLiteral("issue/page2.png"), pngBytes(120, 160, Qt::green)},
                                 {QStringLiteral("ComicInfo.xml"), QByteArrayLiteral("<ComicInfo/>")},
                                 {QStringLiteral("issue/page1.PNG"), pngBytes(80, 60, Qt::red)},
                                 {QStringLiteral("issue/.thumb.png"), pngBytes(10, 10, Qt::black)},
                                 {QStringLiteral("__MACOSX/issue/._page1.png"), QByteArrayLiteral("junk")},
                             }));
    }

    void listsPagesInNaturalOrder()
    {
        QString error;
        const QStringList pages = ArchiveReader::listPages(m_cbz, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(pages,
                 QStringList({QStringLiteral("issue/page1.PNG"), QStringLiteral("issue/page2.png"), QStringLiteral("issue/page10.png")}));
    }

    void naturalCompare_data()
    {
        QTest::addColumn<QString>("left");
        QTest::addColumn<QString>("right");
        QTest::newRow("numbers by value") << QStringLiteral("page2.jpg") << QStringLiteral("page10.jpg");
        QTest::newRow("leading zeros") << QStringLiteral("p009.jpg") << QStringLiteral("p10.jpg");
        QTest::newRow("case-insensitive") << QStringLiteral("a.jpg") << QStringLiteral("B.jpg");
        QTest::newRow("prefix first") << QStringLiteral("cover") << QStringLiteral("cover2");
        QTest::newRow("folders") << QStringLiteral("ch2/01.jpg") << QStringLiteral("ch10/01.jpg");
    }

    void naturalCompare()
    {
        QFETCH(QString, left);
        QFETCH(QString, right);
        QVERIFY(ArchiveReader::naturalCompare(left, right) < 0);
        QVERIFY(ArchiveReader::naturalCompare(right, left) > 0);
        QCOMPARE(ArchiveReader::naturalCompare(left, left), 0);
    }

    void readsTarArchives()
    {
        const QString cbt = m_dir.filePath(QStringLiteral("tar.cbt"));
        QVERIFY(writeArchive(cbt, ARCHIVE_FORMAT_TAR_USTAR, {{QStringLiteral("01.png"), pngBytes(5, 5, Qt::red)}}));
        QCOMPARE(ArchiveReader::listPages(cbt), QStringList{QStringLiteral("01.png")});
    }

    void readsEntryBytes()
    {
        const QImage image = QImage::fromData(ArchiveReader::readEntry(m_cbz, QStringLiteral("issue/page2.png")));
        QCOMPARE(image.size(), QSize(120, 160));
        QVERIFY(ArchiveReader::readEntry(m_cbz, QStringLiteral("missing.png")).isEmpty());
    }

    void opensAndNavigates()
    {
        PageImageProvider provider;
        ComicBook book(&provider);
        QSignalSpy loaded(&book, &ComicBook::loaded);

        QVERIFY(book.open(QUrl::fromLocalFile(m_cbz)));
        QCOMPARE(loaded.count(), 1);
        QVERIFY(book.isOpen());
        QCOMPARE(book.title(), QStringLiteral("Test Comic 001"));
        QCOMPARE(book.pageCount(), 3);
        QCOMPARE(book.currentPage(), 0);

        book.previousPage();
        QCOMPARE(book.currentPage(), 0);
        book.nextPage();
        QCOMPARE(book.currentPage(), 1);
        book.lastPage();
        QCOMPARE(book.currentPage(), 2);
        book.nextPage();
        QCOMPARE(book.currentPage(), 2);
        book.setCurrentPage(-5);
        QCOMPARE(book.currentPage(), 0);

        QCOMPARE(book.pageUrl(1), QStringLiteral("image://pages/%1/1").arg(book.bookId()));
        QVERIFY(book.pageUrl(3).isEmpty());
    }

    void providerServesCurrentBookOnly()
    {
        PageImageProvider provider;
        ComicBook book(&provider);
        QVERIFY(book.open(QUrl::fromLocalFile(m_cbz)));

        const QString id = book.pageUrl(0).mid(QStringLiteral("image://pages/").size());
        QSize size;
        const QImage first = provider.requestImage(id, &size, QSize());
        QCOMPARE(first.size(), QSize(80, 60));
        QCOMPARE(size, QSize(80, 60));
        QCOMPARE(first.pixelColor(0, 0), QColor(Qt::red));

        const QImage scaled = provider.requestImage(id, &size, QSize(40, 40));
        QCOMPARE(scaled.size(), QSize(40, 30));
        QCOMPARE(size, QSize(80, 60)); // reports the original size

        // Reopening bumps the book id, so stale URLs stop resolving.
        QVERIFY(book.open(QUrl::fromLocalFile(m_cbz)));
        QVERIFY(provider.requestImage(id, &size, QSize()).isNull());
        QVERIFY(provider.requestImage(QStringLiteral("garbage"), &size, QSize()).isNull());
    }

    void providerHandlesHugeDeepPages()
    {
        // A 16-bit page wider than the texture limit comes back as an 8-bit
        // image no bigger than 8192 pixels on its longest side.
        const QString path = m_dir.filePath(QStringLiteral("huge.cbz"));
        QVERIFY(writeArchive(path, ARCHIVE_FORMAT_ZIP, {{QStringLiteral("wide.png"), pngBytes(9000, 300, Qt::red, QImage::Format_RGBX64)}}));

        PageImageProvider provider;
        ComicBook book(&provider);
        QVERIFY(book.open(QUrl::fromLocalFile(path)));

        const QString id = book.pageUrl(0).mid(QStringLiteral("image://pages/").size());
        QSize size;
        const QImage image = provider.requestImage(id, &size, QSize());
        QVERIFY(!image.isNull());
        QCOMPARE(size, QSize(9000, 300));
        QCOMPARE(image.width(), 8192);
        QVERIFY(image.depth() <= 32);
        QCOMPARE(image.pixelColor(10, 10), QColor(Qt::red));
    }

    void failedOpenKeepsPreviousBook()
    {
        ComicBook book;
        QVERIFY(book.open(QUrl::fromLocalFile(m_cbz)));

        QVERIFY(!book.open(QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("nope.cbz")))));
        QVERIFY(!book.errorString().isEmpty());

        const QString notArchive = m_dir.filePath(QStringLiteral("plain.cbz"));
        QFile file(notArchive);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("this is not a zip file");
        file.close();
        QVERIFY(!book.open(QUrl::fromLocalFile(notArchive)));

        const QString empty = m_dir.filePath(QStringLiteral("empty.cbz"));
        QVERIFY(writeArchive(empty, ARCHIVE_FORMAT_ZIP, {{QStringLiteral("readme.txt"), QByteArrayLiteral("hi")}}));
        QVERIFY(!book.open(QUrl::fromLocalFile(empty)));

        QCOMPARE(book.title(), QStringLiteral("Test Comic 001"));
        QCOMPARE(book.pageCount(), 3);

        QVERIFY(book.open(QUrl::fromLocalFile(m_cbz)));
        QVERIFY(book.errorString().isEmpty());
    }

    void recognisesComicFiles()
    {
        QVERIFY(ComicBook::canOpen(QUrl::fromLocalFile(QStringLiteral("/a/b.CBZ"))));
        QVERIFY(ComicBook::canOpen(QUrl::fromLocalFile(QStringLiteral("/a/b.cbr"))));
        QVERIFY(!ComicBook::canOpen(QUrl::fromLocalFile(QStringLiteral("/a/b.txt"))));
        QVERIFY(!ComicBook::canOpen(QUrl(QStringLiteral("https://example.com/b.cbz"))));
    }
};

QTEST_GUILESS_MAIN(ComicBookTest)
#include "comicbooktest.moc"
