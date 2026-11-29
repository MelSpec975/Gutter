// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>
#include <QList>
#include <QRectF>

/**
 * Finds the panels on a comic page.
 *
 * Panels are found from the gutters around them: the page's background
 * colour is read from its edges and flooded inwards, and whatever the flood
 * can't reach is art. Each separate piece of art is a panel. Pieces joined by
 * a speech balloon that crosses a gutter are split again along the gutter.
 *
 * Results are rectangles in page fractions (0 to 1), so they fit the page at
 * any size. An empty list means the page has no separate panels (a splash
 * page or art that runs to the edges) and should be read whole.
 */
namespace PanelDetector
{
/// Detects panels on @p page and returns them in reading order.
QList<QRectF> detect(const QImage &page, bool rightToLeft = false);

/**
 * Puts @p panels in reading order: rows top to bottom, and panels within a
 * row left to right (right to left for manga). A panel that spans several
 * rows, such as a tall panel beside a stack of small ones, is read before
 * the stack on its side.
 */
QList<QRectF> readingOrder(QList<QRectF> panels, bool rightToLeft = false);
}
