// SPDX-License-Identifier: GPL-3.0-or-later
#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QPainter>
#include <QRandomGenerator>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "comicbook.h"
#include "paneldetector.h"
#include "panels.h"
#include "testutils.h"

namespace
{
// Pages are drawn 700 x 1000, with panels given in page fractions.
constexpr int PageWidth = 700;
constexpr int PageHeight = 1000;


QRect toPixels(const QRectF &r)
{
    return QRect(qRound(r.x() * PageWidth), qRound(r.y() * PageHeight), qRound(r.width() * PageWidth), qRound(r.height() * PageHeight));
}

// Fills @p rect with grey speckles, standing in for artwork.
void drawArt(QPainter &p, const QRect &rect, quint32 seed)
{
    QRandomGenerator random(seed);
    for (int y = rect.top(); y < rect.bottom(); y += 6) {
        for (int x = rect.left(); x < rect.right(); x += 6) {
            const int v = 40 + random.bounded(150);
            p.fillRect(QRect(x, y, 6, 6).intersected(rect), QColor(v, v, v));
        }
    }
}

// Draws bordered panels on a page. With @p emptyInside the panels are white
// inside their borders, like a sky.
QImage drawPage(const QList<QRectF> &panels, QColor gutter = Qt::white, QColor border = Qt::black, bool emptyInside = false)
{
    QImage image(PageWidth, PageHeight, QImage::Format_RGB32);
    image.fill(gutter);
    QPainter p(&image);
    quint32 seed = 1;
    for (const QRectF &panel : panels) {
        const QRect r = toPixels(panel);
        if (emptyInside) {
            p.fillRect(r, Qt::white);
        } else {
            drawArt(p, r, seed++);
        }
        p.setPen(QPen(border, 4));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r.adjusted(2, 2, -2, -2));
    }
    return image;
}

QByteArray png(const QImage &image)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

// A classic layout: one wide panel, two side by side, then three.
const QList<QRectF> Classic = {
    {0.05, 0.04, 0.90, 0.28},
    {0.05, 0.35, 0.43, 0.28},
    {0.52, 0.35, 0.43, 0.28},
    {0.05, 0.66, 0.27, 0.30},
    {0.365, 0.66, 0.27, 0.30},
    {0.68, 0.66, 0.27, 0.30},
};

bool near(const QRectF &a, const QRectF &b, qreal slack = 0.015)
{
    return std::abs(a.left() - b.left()) <= slack && std::abs(a.top() - b.top()) <= slack && std::abs(a.right() - b.right()) <= slack
        && std::abs(a.bottom() - b.bottom()) <= slack;
}

QString describe(const QList<QRectF> &rects)
{
    QStringList parts;
    for (const QRectF &r : rects) {
        parts << QStringLiteral("(%1,%2 %3x%4)").arg(r.x(), 0, 'f', 3).arg(r.y(), 0, 'f', 3).arg(r.width(), 0, 'f', 3).arg(r.height(), 0, 'f', 3);
    }
    return parts.join(QLatin1Char(' '));
}

// Checks that @p found matches @p expected, in the given order.
bool matches(const QList<QRectF> &found, const QList<QRectF> &expected)
{
    if (found.size() != expected.size()) {
        qWarning() << "found" << found.size() << "panels:" << describe(found);
        return false;
    }
    for (int i = 0; i < found.size(); ++i) {
        if (!near(found[i], expected[i])) {
            qWarning() << "panel" << i << "found" << describe({found[i]}) << "expected" << describe({expected[i]});
            return false;
        }
    }
    return true;
}

QList<QRectF> pick(const QList<QRectF> &list, std::initializer_list<int> order)
{
    QList<QRectF> out;
    for (int i : order) {
        out.append(list[i]);
    }
    return out;
}
} // namespace

class PanelsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void classicGrid()
    {
        const QImage image = drawPage(Classic);
        QVERIFY(matches(PanelDetector::detect(image), Classic));
    }

    void mangaOrder()
    {
        const QImage image = drawPage(Classic);
        QVERIFY(matches(PanelDetector::detect(image, true), pick(Classic, {0, 2, 1, 5, 4, 3})));
    }

    void tallPanelBesideStack()
    {
        const QList<QRectF> layout = {
            {0.05, 0.05, 0.40, 0.90}, // tall, on the left
            {0.50, 0.05, 0.45, 0.43},
            {0.50, 0.52, 0.45, 0.43},
        };
        const QImage image = drawPage(layout);
        QVERIFY(matches(PanelDetector::detect(image), layout));
        // Right to left reads the stack on the right first.
        QVERIFY(matches(PanelDetector::detect(image, true), pick(layout, {1, 2, 0})));
    }

    void balloonAcrossGutter()
    {
        const QList<QRectF> layout = {{0.05, 0.05, 0.90, 0.43}, {0.05, 0.52, 0.90, 0.43}};
        QImage image = drawPage(layout);
        // A speech balloon straddling the gutter joins the two panels.
        QPainter p(&image);
        p.setPen(QPen(Qt::black, 3));
        p.setBrush(Qt::white);
        p.drawEllipse(QRect(180, 430, 260, 140));
        p.end();
        QVERIFY(matches(PanelDetector::detect(image), layout));
    }

    void overlappingPanels()
    {
        // Panels drawn over each other with no gutter between them, only
        // their borders: an inset over the big panel's right side, a panel
        // over its bottom edge, and one butting up against it. The big panel
        // runs off the top and left of the page.
        const QList<QRectF> layout = {
            {0.00, 0.00, 0.77, 0.475},
            {0.58, 0.095, 0.38, 0.33},
            {0.05, 0.455, 0.40, 0.31},
            {0.50, 0.475, 0.45, 0.50},
        };
        const QList<QRectF> found = PanelDetector::detect(drawPage(layout));
        QCOMPARE(found.size(), layout.size());
        for (int i = 0; i < layout.size(); ++i) {
            QVERIFY2(near(found[i], layout[i], 0.025), qPrintable(describe({found[i]})));
        }
    }

    void panelsOverBleedingPanel()
    {
        // A panel running off the top and sides of the page, with a row of
        // panels drawn slightly over its bottom edge, so nothing but their
        // border lies between them.
        const QList<QRectF> layout = {
            {0.00, 0.00, 1.00, 0.42},
            {0.05, 0.40, 0.42, 0.26},
            {0.53, 0.40, 0.42, 0.26},
            {0.05, 0.70, 0.90, 0.26},
        };
        const QList<QRectF> expected = {
            {0.00, 0.00, 1.00, 0.405},
            layout[1],
            layout[2],
            layout[3],
        };
        const QList<QRectF> found = PanelDetector::detect(drawPage(layout));
        QVERIFY2(found.size() == expected.size(), qPrintable(describe(found)));
        for (int i = 0; i < expected.size(); ++i) {
            QVERIFY2(near(found[i], expected[i], 0.025), qPrintable(describe({found[i]})));
        }
    }

    void artJoiningFramedPanels()
    {
        // Something solid with no frame of its own (a plane, say) runs
        // across the gutter between two framed panels and touches both.
        const QList<QRectF> layout = {
            {0.05, 0.05, 0.42, 0.40},
            {0.53, 0.05, 0.42, 0.40},
            {0.05, 0.55, 0.90, 0.40},
        };
        QImage image = drawPage(layout);
        QPainter p(&image);
        drawArt(p, toPixels({0.45, 0.15, 0.10, 0.15}), 99);
        p.end();
        QVERIFY(matches(PanelDetector::detect(image), layout));
    }

    void artBleedingBesidePanel()
    {
        // Black art bleeding off the left edge, beside the lower panel's
        // border, belongs to that panel; it isn't a thin panel of its own.
        const QList<QRectF> layout = {
            {0.05, 0.05, 0.90, 0.40},
            {0.05, 0.50, 0.90, 0.45},
        };
        QImage image = drawPage(layout);
        QPainter p(&image);
        p.fillRect(toPixels({0.00, 0.30, 0.055, 0.70}), Qt::black);
        p.end();
        const QList<QRectF> found = PanelDetector::detect(image);
        QVERIFY2(found.size() == 2, qPrintable(describe(found)));
        QVERIFY2(near(found[0], layout[0], 0.06), qPrintable(describe(found)));
    }

    void blackGutters()
    {
        const QImage image = drawPage(Classic, Qt::black, Qt::white);
        QVERIFY(matches(PanelDetector::detect(image), Classic));
    }

    void emptyPanelsWithBorders()
    {
        // Mostly white panels are still found, thanks to their borders.
        const QImage image = drawPage(Classic, Qt::white, Qt::black, true);
        QVERIFY(matches(PanelDetector::detect(image), Classic));
    }

    void captionsAndPageNumbersIgnored()
    {
        QImage image = drawPage(Classic);
        QPainter p(&image);
        p.fillRect(QRect(340, 975, 20, 12), Qt::black); // page number
        p.fillRect(QRect(40, 12, 120, 10), Qt::black); // caption line
        p.end();
        QVERIFY(matches(PanelDetector::detect(image), Classic));
    }

    void splashPageReadWhole()
    {
        // One big panel, or art right up to the edges, has nothing to step through.
        QVERIFY(PanelDetector::detect(drawPage({{0.03, 0.03, 0.94, 0.94}})).isEmpty());
        QImage bleed(PageWidth, PageHeight, QImage::Format_RGB32);
        QPainter p(&bleed);
        drawArt(p, bleed.rect(), 7);
        p.end();
        QVERIFY(PanelDetector::detect(bleed).isEmpty());
        QVERIFY(PanelDetector::detect(QImage()).isEmpty());
    }

    void largeAndSmallPages()
    {
        const QImage page = drawPage(Classic);
        QVERIFY(matches(PanelDetector::detect(page.scaled(2100, 3000)), Classic));
        QVERIFY(matches(PanelDetector::detect(page.scaled(350, 500)), Classic));
    }

    void readingOrderOfRects()
    {
        // A wide panel spanning two columns splits the page into rows.
        const QList<QRectF> rects = {{0.5, 0.5, 0.5, 0.5}, {0, 0, 1, 0.45}, {0, 0.5, 0.45, 0.5}};
        QCOMPARE(PanelDetector::readingOrder(rects), pick(rects, {1, 2, 0}));
        QCOMPARE(PanelDetector::readingOrder(rects, true), pick(rects, {1, 0, 2}));

        // Art without a frame poking up beside the panels above it still
        // comes after the panel beside it, and before the splash below.
        const QList<QRectF> loose = {
            {0.04, 0.08, 0.25, 0.18}, // top left
            {0.29, 0.08, 0.36, 0.18}, // top right
            {0.38, 0.15, 0.62, 0.31}, // a plane, reaching up between rows
            {0.01, 0.26, 0.37, 0.27}, // beside the plane
            {0.00, 0.44, 1.00, 0.56}, // the city under them all
        };
        QCOMPARE(PanelDetector::readingOrder(loose), pick(loose, {0, 1, 3, 2, 4}));
    }

    void init()
    {
        QVERIFY(m_dir.isValid());
        m_book = m_dir.filePath(QStringLiteral("book.cbz"));
        const QList<QRectF> pair = {{0.05, 0.05, 0.90, 0.43}, {0.05, 0.52, 0.90, 0.43}};
        QVERIFY(writeArchive(m_book, ARCHIVE_FORMAT_ZIP,
                             {
                                 {QStringLiteral("1.png"), png(drawPage(Classic))},
                                 {QStringLiteral("2.png"), png(drawPage(pair))},
                                 {QStringLiteral("3.png"), png(drawPage({{0.03, 0.03, 0.94, 0.94}}))},
                             }));
    }

    void readingThroughPanels()
    {
        ComicBook comic;
        QVERIFY(comic.open(QUrl::fromLocalFile(m_book)));
        Panels panels(&comic, cacheDir(), dataDir());
        comic.setTwoPageMode(true);

        panels.setEnabled(true);
        QCOMPARE(comic.visiblePages(), QList<int>{0}); // one page at a time
        QVERIFY(waitForPanels(panels, 0));
        QCOMPARE(panels.count(), 6);
        QCOMPARE(panels.current(), 0);
        QVERIFY(near(panels.currentRect(), Classic[0]));
        QVERIFY(panels.atStart());

        for (int i = 1; i < 6; ++i) {
            panels.next();
            QCOMPARE(panels.current(), i);
        }
        panels.next(); // past the last panel turns the page
        QCOMPARE(comic.currentPage(), 1);
        QVERIFY(waitForPanels(panels, 1));
        QCOMPARE(panels.current(), 0);
        QCOMPARE(panels.count(), 2);

        panels.previous(); // back to the last panel of page 1
        QCOMPARE(comic.currentPage(), 0);
        QCOMPARE(panels.current(), 5);

        panels.setWholePage(true);
        QCOMPARE(panels.currentRect(), QRectF(0, 0, 1, 1));
        panels.next(); // leaves the overview without moving
        QCOMPARE(panels.current(), 5);
        QVERIFY(!panels.wholePage());

        panels.next();
        panels.next();
        panels.next(); // page 3 is a splash page: no panels, shown whole
        QCOMPARE(comic.currentPage(), 2);
        QVERIFY(waitForPanels(panels, 2));
        QCOMPARE(panels.count(), 0);
        QCOMPARE(panels.current(), -1);
        QCOMPARE(panels.currentRect(), QRectF(0, 0, 1, 1));
        QVERIFY(panels.atEnd());

        // Manga order swaps the panels within a row.
        comic.setCurrentPage(0);
        comic.setRightToLeft(true);
        QVERIFY(near(panels.panels().at(1), Classic[2]));

        panels.setEnabled(false);
        QCOMPARE(panels.current(), -1);
        panels.next(); // plain page turning, with spreads back
        QCOMPARE(comic.visiblePages(), (QList<int>{1, 2}));
    }

    void detectedPanelsAreCached()
    {
        {
            ComicBook comic;
            QVERIFY(comic.open(QUrl::fromLocalFile(m_book)));
            Panels panels(&comic, cacheDir(), dataDir());
            panels.setEnabled(true);
            QVERIFY(waitForPanels(panels, 0));
            QVERIFY(QFile::exists(panels.cacheFile()));
        }
        ComicBook comic;
        QVERIFY(comic.open(QUrl::fromLocalFile(m_book)));
        Panels panels(&comic, cacheDir(), dataDir());
        // Known straight away, without detecting again.
        QVERIFY(panels.panelsFor(0).has_value());
        QCOMPARE(panels.panelsFor(0)->size(), 6);
        panels.setEnabled(true);
        QVERIFY(!panels.detecting());
        QCOMPARE(panels.current(), 0);

        // Changing the file throws the cache away.
        const QString cache = panels.cacheFile();
        QFile file(m_book);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(QDateTime::currentDateTime().addSecs(60), QFileDevice::FileModificationTime));
        file.close();
        QVERIFY(comic.open(QUrl::fromLocalFile(m_book)));
        QVERIFY(!panels.panelsFor(0).has_value());
        QVERIFY(QFile::exists(cache)); // replaced once detection runs
    }

    void correctionsAreSavedAndUndone()
    {
        const QList<QRectF> mine = {{0.1, 0.1, 0.8, 0.3}, {0.1, 0.5, 0.8, 0.4}};
        {
            ComicBook comic;
            QVERIFY(comic.open(QUrl::fromLocalFile(m_book)));
            Panels panels(&comic, cacheDir(), dataDir());
            panels.setEnabled(true);
            QVERIFY(waitForPanels(panels, 0));
            QVERIFY(!panels.canUndo());

            panels.setPanels(QVariantList{mine[0], mine[1]});
            QVERIFY(panels.edited());
            QCOMPARE(panels.panels(), mine);
            QVERIFY(panels.canUndo());

            panels.undo();
            QVERIFY(!panels.edited());
            QCOMPARE(panels.count(), 6);

            panels.setPanels(mine);
            // Deleting every panel is allowed: the page is then read whole.
            panels.setPanels(QList<QRectF>());
            QCOMPARE(panels.count(), 0);
            panels.undo();
            QCOMPARE(panels.panels(), mine);
            QVERIFY(QFile::exists(panels.editsFile()));
        }
        ComicBook comic;
        QVERIFY(comic.open(QUrl::fromLocalFile(m_book)));
        Panels panels(&comic, cacheDir(), dataDir());
        panels.setEnabled(true);
        QCOMPARE(panels.panels(), mine);
        QVERIFY(panels.edited());

        // Manga mode doesn't reorder panels you placed by hand.
        comic.setRightToLeft(true);
        QCOMPARE(panels.panels(), mine);

        panels.resetPanels();
        QVERIFY(!panels.edited());
        QCOMPARE(panels.count(), 6);
        QVERIFY(!QFile::exists(panels.editsFile())); // nothing left to keep
    }

    void correctionsAreSharedAsFiles()
    {
        const QList<QRectF> mine = {{0.1, 0.1, 0.8, 0.3}, {0.1, 0.5, 0.8, 0.4}};
        const QUrl shared = QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("book.gut")));
        {
            ComicBook comic;
            QVERIFY(comic.open(QUrl::fromLocalFile(m_book)));
            Panels panels(&comic, cacheDir(), m_dir.filePath(QStringLiteral("mine")));
            QVERIFY(!panels.exportPanels(shared)); // nothing corrected yet
            QVERIFY(!panels.lastError().isEmpty());
            comic.setCurrentPage(1);
            panels.setPanels(mine);
            QCOMPARE(panels.editedPages(), 1);
            QVERIFY2(panels.exportPanels(shared), qPrintable(panels.lastError()));
        }

        // Someone else's copy: same contents, another name and place.
        QDir().mkpath(m_dir.filePath(QStringLiteral("theirs")));
        const QString copy = m_dir.filePath(QStringLiteral("theirs/Renamed.cbz"));
        QVERIFY(QFile::copy(m_book, copy));
        ComicBook comic;
        QVERIFY(comic.open(QUrl::fromLocalFile(copy)));
        Panels panels(&comic, cacheDir(), m_dir.filePath(QStringLiteral("theirs-data")));
        panels.setEnabled(true);
        QVERIFY(panels.isPanelFile(shared));
        QCOMPARE(panels.importPanels(shared), Panels::Imported);
        QCOMPARE(panels.lastImportCount(), 1);
        QCOMPARE(panels.panelsFor(1).value_or(QList<QRectF>()), mine);
        QVERIFY(QFile::exists(panels.editsFile())); // kept like their own corrections
        panels.undo();
        QVERIFY(!panels.panelsFor(1).has_value() || panels.panelsFor(1).value() != mine);

        // A different book is refused unless asked.
        const QString other = m_dir.filePath(QStringLiteral("theirs/Other.cbz"));
        QVERIFY(writeArchive(other, ARCHIVE_FORMAT_ZIP, {{QStringLiteral("1.png"), png(drawPage(Classic))}, {QStringLiteral("2.png"), png(drawPage(Classic))}}));
        QVERIFY(comic.open(QUrl::fromLocalFile(other)));
        QCOMPARE(panels.importPanels(shared), Panels::OtherBook);
        QVERIFY(panels.lastError().contains(QStringLiteral("book.cbz")));
        QCOMPARE(panels.importPanels(shared, true), Panels::Imported);
        QCOMPARE(panels.panelsFor(1).value_or(QList<QRectF>()), mine);

        // Anything else isn't a panel file.
        QFile junk(m_dir.filePath(QStringLiteral("junk.gut")));
        QVERIFY(junk.open(QIODevice::WriteOnly));
        junk.write("{\"pages\": {}}");
        junk.close();
        QCOMPARE(panels.importPanels(QUrl::fromLocalFile(junk.fileName())), Panels::Unreadable);
        QCOMPARE(panels.importPanels(QUrl::fromLocalFile(m_dir.filePath(QStringLiteral("missing.gut")))), Panels::Unreadable);
    }

private:
    QString cacheDir() const { return m_dir.filePath(QStringLiteral("cache")); }
    QString dataDir() const { return m_dir.filePath(QStringLiteral("data")); }

    static bool waitForPanels(Panels &panels, int page)
    {
        return QTest::qWaitFor([&] { return panels.panelsFor(page).has_value() && panels.page() == page; }, 10000);
    }

    QTemporaryDir m_dir;
    QString m_book;
};

QTEST_MAIN(PanelsTest)
#include "panelstest.moc"
