// SPDX-License-Identifier: GPL-3.0-or-later
// Opening each supported format: page lists, sizes, reading direction and
// the errors for files Gutter can't show.
#include <QPainter>
#include <QPdfWriter>
#include <QTemporaryDir>
#include <QTest>

#include "archivesource.h"
#include "comicbook.h"
#include "pagesource.h"
#include "testutils.h"

namespace
{

const QByteArray Container = QByteArrayLiteral(
    "<?xml version=\"1.0\"?>"
    "<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">"
    "<rootfiles><rootfile full-path=\"OEBPS/content.opf\" media-type=\"application/oebps-package+xml\"/></rootfiles>"
    "</container>");

QByteArray xhtml(const QByteArray &body)
{
    // &nbsp; is deliberate: real EPUBs use HTML entities that strict XML
    // parsers reject.
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?><html xmlns=\"http://www.w3.org/1999/xhtml\"><head><title>p</title></head><body>&nbsp;"
        + body + "</body></html>";
}

// A comic EPUB with three pages reached three different ways: an <img> with a
// percent-encoded name, an SVG <image>, and an image listed in the spine.
QList<std::pair<QString, QByteArray>> comicEpubEntries()
{
    const QByteArray opf = QByteArrayLiteral(
        "<?xml version=\"1.0\"?>"
        "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\">"
        "<manifest>"
        "<item id=\"nav\" href=\"nav.xhtml\" media-type=\"application/xhtml+xml\" properties=\"nav\"/>"
        "<item id=\"p1\" href=\"text/p1.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"p2\" href=\"text/p2.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"p3\" href=\"images/c.png\" media-type=\"image/png\"/>"
        "<item id=\"a\" href=\"images/a%201.png\" media-type=\"image/png\"/>"
        "<item id=\"b\" href=\"images/b.png\" media-type=\"image/png\"/>"
        "</manifest>"
        "<spine page-progression-direction=\"rtl\"><itemref idref=\"p1\"/><itemref idref=\"p2\"/><itemref idref=\"p3\"/></spine>"
        "</package>");
    return {
        {QStringLiteral("mimetype"), QByteArrayLiteral("application/epub+zip")},
        {QStringLiteral("META-INF/container.xml"), Container},
        {QStringLiteral("OEBPS/content.opf"), opf},
        {QStringLiteral("OEBPS/nav.xhtml"), xhtml("<nav><img src=\"images/b.png\"/></nav>")},
        {QStringLiteral("OEBPS/text/p1.xhtml"), xhtml("<div><img alt=\"\" src=\"../images/a%201.png\"/></div>")},
        {QStringLiteral("OEBPS/text/p2.xhtml"),
         xhtml("<svg xmlns:xlink=\"http://www.w3.org/1999/xlink\"><image width=\"10\" xlink:href=\"../images/b.png\"/></svg>")},
        {QStringLiteral("OEBPS/images/a 1.png"), pngBytes(60, 90, Qt::red)},
        {QStringLiteral("OEBPS/images/b.png"), pngBytes(70, 100, Qt::green)},
        {QStringLiteral("OEBPS/images/c.png"), pngBytes(80, 110, Qt::blue)},
    };
}

} // namespace

class FormatsTest : public QObject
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

    void archiveReadsPageSizes()
    {
        const QString cbz = path(QStringLiteral("sizes.cbz"));
        QVERIFY(writeArchive(cbz,
                             ARCHIVE_FORMAT_ZIP,
                             {
                                 {QStringLiteral("01.png"), pngBytes(80, 60, Qt::red)},
                                 {QStringLiteral("02.png"), pngBytes(120, 160, Qt::green)},
                                 {QStringLiteral("03.png"), QByteArrayLiteral("not an image")},
                             }));
        QString error;
        auto source = PageSource::open(cbz, &error);
        QVERIFY2(source, qPrintable(error));
        QCOMPARE(source->pageCount(), 3);
        QCOMPARE(source->pageSize(0), QSize(80, 60));
        QCOMPARE(source->pageSize(1), QSize(120, 160));
        QVERIFY(source->pageSize(2).isValid()); // falls back to a typical page
        QVERIFY(!source->isScalable());
        QVERIFY(!source->prefersRightToLeft());
        QVERIFY(source->image(2, QSize(), nullptr).isNull());
    }

    void comicInfoMangaMeansRightToLeft()
    {
        const QString cbz = path(QStringLiteral("manga.cbz"));
        QVERIFY(writeArchive(cbz,
                             ARCHIVE_FORMAT_ZIP,
                             {
                                 {QStringLiteral("ComicInfo.xml"),
                                  QByteArrayLiteral("<?xml version=\"1.0\"?><ComicInfo><Series>X</Series><Manga>YesAndRightToLeft</Manga></ComicInfo>")},
                                 {QStringLiteral("01.png"), pngBytes(10, 15, Qt::red)},
                             }));
        auto source = PageSource::open(cbz, nullptr);
        QVERIFY(source);
        QVERIFY(source->prefersRightToLeft());

        ComicBook book;
        QVERIFY(book.open(QUrl::fromLocalFile(cbz)));
        QVERIFY(book.rightToLeft());
    }

    void opensPdf()
    {
        const QString pdf = path(QStringLiteral("book.pdf"));
        {
            QPdfWriter writer(pdf);
            writer.setResolution(72);
            writer.setPageSize(QPageSize(QPageSize::A4));
            QPainter painter(&writer);
            painter.fillRect(QRect(0, 0, 595, 842), Qt::red);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setPageOrientation(QPageLayout::Landscape);
            writer.newPage();
            painter.fillRect(QRect(0, 0, 842, 595), Qt::blue);
        }

        QString error;
        auto source = PageSource::open(pdf, &error);
        QVERIFY2(source, qPrintable(error));
        QVERIFY(source->isScalable());
        QCOMPARE(source->pageCount(), 2);
        // A4 at 96 dpi is about 794 x 1123.
        QVERIFY(qAbs(source->pageSize(0).width() - 794) <= 1);
        QVERIFY(qAbs(source->pageSize(0).height() - 1123) <= 1);
        QVERIFY(source->pageSize(1).width() > source->pageSize(1).height());

        // Renders at the requested size rather than stretching a bitmap.
        QSize full;
        const QImage small = source->image(0, QSize(397, 562), &full);
        QCOMPARE(full, source->pageSize(0));
        QVERIFY(qAbs(small.width() - 397) <= 1);
        const QImage big = source->image(0, QSize(1588, 2246), nullptr);
        QVERIFY(qAbs(big.width() - 1588) <= 1);
        const QColor centre = big.pixelColor(big.width() / 2, big.height() / 2);
        QVERIFY2(centre.red() > 200 && centre.green() < 60, qPrintable(centre.name()));

        const QColor landscape = source->image(1, QSize(200, 200), nullptr).pixelColor(50, 50);
        QVERIFY(landscape.blue() > 200 && landscape.red() < 60);
    }

    void rejectsDamagedPdf()
    {
        const QString pdf = path(QStringLiteral("damaged.pdf"));
        QFile file(pdf);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("%PDF-1.7\nthis is not really a pdf\n");
        file.close();

        QString error;
        QVERIFY(!PageSource::open(pdf, &error));
        QVERIFY(error.contains(QLatin1String("damaged")));
    }

    void opensComicEpub()
    {
        const QString epub = path(QStringLiteral("comic.epub"));
        QVERIFY(writeArchive(epub, ARCHIVE_FORMAT_ZIP, comicEpubEntries()));

        QString error;
        auto source = PageSource::open(epub, &error);
        QVERIFY2(source, qPrintable(error));
        auto archive = std::dynamic_pointer_cast<ArchiveSource>(source);
        QVERIFY(archive);
        QCOMPARE(archive->entries(),
                 QStringList({QStringLiteral("OEBPS/images/a 1.png"), QStringLiteral("OEBPS/images/b.png"), QStringLiteral("OEBPS/images/c.png")}));
        QCOMPARE(source->pageSize(0), QSize(60, 90));
        QCOMPARE(source->pageSize(2), QSize(80, 110));
        QVERIFY(source->prefersRightToLeft());
        QCOMPARE(source->image(1, QSize(), nullptr).pixelColor(1, 1), QColor(Qt::green));
    }

    void detectsEpubByContent()
    {
        // Renamed to .zip but stored the way the EPUB spec requires.
        const QString renamed = path(QStringLiteral("renamed.zip"));
        QVERIFY(writeArchive(renamed, ARCHIVE_FORMAT_ZIP, comicEpubEntries(), "zip:compression=store"));
        auto source = std::dynamic_pointer_cast<ArchiveSource>(PageSource::open(renamed, nullptr));
        QVERIFY(source);
        // Spine order, not natural order (which would also include nav's picture).
        QCOMPARE(source->pageCount(), 3);
        QCOMPARE(source->entries().first(), QStringLiteral("OEBPS/images/a 1.png"));
    }

    void rejectsTextEpub()
    {
        const QByteArray opf = QByteArrayLiteral(
            "<package xmlns=\"http://www.idpf.org/2007/opf\"><manifest>"
            "<item id=\"c1\" href=\"c1.xhtml\" media-type=\"application/xhtml+xml\"/>"
            "</manifest><spine><itemref idref=\"c1\"/></spine></package>");
        const QString epub = path(QStringLiteral("novel.epub"));
        QVERIFY(writeArchive(epub,
                             ARCHIVE_FORMAT_ZIP,
                             {
                                 {QStringLiteral("mimetype"), QByteArrayLiteral("application/epub+zip")},
                                 {QStringLiteral("META-INF/container.xml"), Container},
                                 {QStringLiteral("OEBPS/content.opf"), opf},
                                 {QStringLiteral("OEBPS/c1.xhtml"), xhtml("<p>It was a dark and stormy night.</p>")},
                             }));
        QString error;
        QVERIFY(!PageSource::open(epub, &error));
        QVERIFY2(error.contains(QLatin1String("text book")), qPrintable(error));
    }

    void rejectsDrmEpub()
    {
        auto entries = comicEpubEntries();
        entries.append({QStringLiteral("META-INF/encryption.xml"),
                        QByteArrayLiteral("<encryption xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\" "
                                          "xmlns:enc=\"http://www.w3.org/2001/04/xmlenc#\">"
                                          "<enc:EncryptedData><enc:CipherData>"
                                          "<enc:CipherReference URI=\"OEBPS/images/b.png\"/>"
                                          "</enc:CipherData></enc:EncryptedData></encryption>")});
        const QString epub = path(QStringLiteral("drm.epub"));
        QVERIFY(writeArchive(epub, ARCHIVE_FORMAT_ZIP, entries));
        QString error;
        QVERIFY(!PageSource::open(epub, &error));
        QVERIFY2(error.contains(QLatin1String("DRM")), qPrintable(error));
    }

    void obfuscatedFontsAreNotDrm()
    {
        auto entries = comicEpubEntries();
        entries.append({QStringLiteral("META-INF/encryption.xml"),
                        QByteArrayLiteral("<encryption xmlns:enc=\"http://www.w3.org/2001/04/xmlenc#\">"
                                          "<enc:EncryptedData><enc:CipherData>"
                                          "<enc:CipherReference URI=\"OEBPS/fonts/body.otf\"/>"
                                          "</enc:CipherData></enc:EncryptedData></encryption>")});
        const QString epub = path(QStringLiteral("fonts.epub"));
        QVERIFY(writeArchive(epub, ARCHIVE_FORMAT_ZIP, entries));
        QVERIFY(PageSource::open(epub, nullptr));
    }

    void canOpenNewFormats()
    {
        QVERIFY(ComicBook::canOpen(QUrl::fromLocalFile(QStringLiteral("/a/b.PDF"))));
        QVERIFY(ComicBook::canOpen(QUrl::fromLocalFile(QStringLiteral("/a/b.epub"))));
    }
};

QTEST_MAIN(FormatsTest)
#include "formatstest.moc"
