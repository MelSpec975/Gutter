// SPDX-License-Identifier: GPL-3.0-or-later
// Draws the panels Gutter detects on page images, for checking detection.
//
//   paneldebug [--rtl] <image>... [-o output-folder]
//
// Writes "<name>-panels.png" next to each image (or into the output folder)
// with each panel outlined and numbered in reading order, and prints the
// panels as page fractions.
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QTextStream>

#include "paneldetector.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QStringList args = app.arguments().mid(1);
    const bool rtl = args.removeAll(QStringLiteral("--rtl")) > 0;
    QString outDir;
    if (const int o = args.indexOf(QStringLiteral("-o")); o >= 0 && o + 1 < args.size()) {
        outDir = args.at(o + 1);
        args.remove(o, 2);
        QDir().mkpath(outDir);
    }
    QTextStream out(stdout);
    if (args.isEmpty()) {
        out << "usage: paneldebug [--rtl] <image>... [-o output-folder]\n";
        return 1;
    }
    for (const QString &file : args) {
        QImage image(file);
        if (image.isNull()) {
            out << file << ": can't read\n";
            continue;
        }
        const QList<QRectF> panels = PanelDetector::detect(image, rtl);
        out << file << ": " << panels.size() << " panels\n";
        image = image.convertToFormat(QImage::Format_ARGB32);
        QPainter p(&image);
        const qreal w = image.width();
        const qreal h = image.height();
        QFont font = p.font();
        font.setPixelSize(int(h / 25));
        font.setBold(true);
        p.setFont(font);
        for (int i = 0; i < panels.size(); ++i) {
            const QRectF &r = panels.at(i);
            out << QStringLiteral("  %1: x %2 y %3 w %4 h %5\n").arg(i + 1).arg(r.x(), 0, 'f', 3).arg(r.y(), 0, 'f', 3).arg(r.width(), 0, 'f', 3).arg(r.height(), 0, 'f', 3);
            const QRectF px(r.x() * w, r.y() * h, r.width() * w, r.height() * h);
            p.setPen(QPen(QColor(255, 0, 128), std::max(3.0, h / 300)));
            p.setBrush(QColor(255, 0, 128, 40));
            p.drawRect(px);
            const QRectF badge(px.topLeft() + QPointF(h / 100, h / 100), QSizeF(h / 18, h / 18));
            p.setBrush(QColor(255, 0, 128));
            p.drawEllipse(badge);
            p.setPen(Qt::white);
            p.drawText(badge, Qt::AlignCenter, QString::number(i + 1));
        }
        p.end();
        const QFileInfo info(file);
        const QString target = (outDir.isEmpty() ? info.absolutePath() : outDir) + QLatin1Char('/') + info.completeBaseName() + QStringLiteral("-panels.png");
        if (image.save(target)) {
            out << "  saved " << target << "\n";
        } else {
            out << "  couldn't save " << target << "\n";
        }
    }
    return 0;
}
