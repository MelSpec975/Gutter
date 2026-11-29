// SPDX-License-Identifier: GPL-3.0-or-later
#include "paneldetector.h"

#include <QtGlobal>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <optional>
#include <vector>

namespace
{
// Pages are analysed at this height. Gutters are rarely thinner than 1/300
// of the page, so this keeps them at least three pixels wide.
constexpr int WorkHeight = 1000;

// How far from the background colour a pixel may be and still count as
// gutter, out of 255. Allows for paper texture and JPEG noise.
constexpr int Tolerance = 40;

// Pieces of art smaller than this share of the page are captions, page
// numbers or specks rather than panels.
constexpr double MinPanelArea = 0.012;
constexpr double MinPanelSide = 0.05;

// A row or column inside a merged piece counts as gutter if at least half of
// it is background reachable from the page edge (the rest is the balloon or
// art that crosses it).
constexpr double SplitGutterShare = 0.5;

// Above this share of the page, a single panel is the whole page.
constexpr double WholePageArea = 0.85;

struct Box {
    int x0, y0, x1, y1; // inclusive
    int width() const { return x1 - x0 + 1; }
    int height() const { return y1 - y0 + 1; }
    long long area() const { return static_cast<long long>(width()) * height(); }
};

class Analysis
{
public:
    explicit Analysis(const QImage &gray)
        : m_w(gray.width())
        , m_h(gray.height())
        , m_outside(static_cast<size_t>(m_w) * m_h, 0)
    {
        m_gray.resize(static_cast<size_t>(m_w) * m_h);
        for (int y = 0; y < m_h; ++y) {
            const uchar *line = gray.constScanLine(y);
            std::copy(line, line + m_w, m_gray.begin() + static_cast<ptrdiff_t>(y) * m_w);
        }
    }

    int width() const { return m_w; }
    int height() const { return m_h; }

    // Finds the background colour from the page's edges. Returns false if
    // the edges aren't mostly one colour (art that runs off the page).
    bool findBackground()
    {
        std::array<int, 32> buckets{};
        int samples = 0;
        const int band = std::max(2, std::min(m_w, m_h) / 100);
        auto sample = [&](int x, int y) {
            ++buckets[pixel(x, y) / 8];
            ++samples;
        };
        for (int y = 0; y < m_h; ++y) {
            for (int x = 0; x < band; ++x) {
                sample(x, y);
                sample(m_w - 1 - x, y);
            }
        }
        for (int x = band; x < m_w - band; ++x) {
            for (int y = 0; y < band; ++y) {
                sample(x, y);
                sample(x, m_h - 1 - y);
            }
        }
        const auto top = std::max_element(buckets.begin(), buckets.end());
        if (samples == 0 || *top < samples * 0.4) {
            return false;
        }
        // Average of the winning bucket and its neighbours.
        const int b = static_cast<int>(top - buckets.begin());
        long long sum = 0;
        long long count = 0;
        for (int i = std::max(0, b - 1); i <= std::min(31, b + 1); ++i) {
            sum += static_cast<long long>(buckets[i]) * (i * 8 + 4);
            count += buckets[i];
        }
        m_background = static_cast<int>(sum / count);
        return true;
    }

    // Marks every background pixel reachable from the page edge.
    void floodGutters()
    {
        std::vector<int> stack;
        stack.reserve(static_cast<size_t>(m_w + m_h) * 4);
        auto push = [&](int x, int y) {
            const size_t i = index(x, y);
            if (!m_outside[i] && isBackground(x, y)) {
                m_outside[i] = 1;
                stack.push_back(static_cast<int>(i));
            }
        };
        for (int x = 0; x < m_w; ++x) {
            push(x, 0);
            push(x, m_h - 1);
        }
        for (int y = 0; y < m_h; ++y) {
            push(0, y);
            push(m_w - 1, y);
        }
        while (!stack.empty()) {
            const int i = stack.back();
            stack.pop_back();
            const int x = i % m_w;
            const int y = i / m_w;
            if (x > 0) push(x - 1, y);
            if (x < m_w - 1) push(x + 1, y);
            if (y > 0) push(x, y - 1);
            if (y < m_h - 1) push(x, y + 1);
        }
    }

    // Bounding boxes of the separate pieces of art.
    std::vector<Box> pieces() const
    {
        std::vector<uint8_t> seen(m_outside);
        std::vector<Box> boxes;
        std::vector<int> stack;
        for (int start = 0; start < m_w * m_h; ++start) {
            if (seen[start]) {
                continue;
            }
            Box box{start % m_w, start / m_w, start % m_w, start / m_w};
            seen[start] = 1;
            stack.push_back(start);
            while (!stack.empty()) {
                const int i = stack.back();
                stack.pop_back();
                const int x = i % m_w;
                const int y = i / m_w;
                box.x0 = std::min(box.x0, x);
                box.x1 = std::max(box.x1, x);
                box.y0 = std::min(box.y0, y);
                box.y1 = std::max(box.y1, y);
                auto visit = [&](int nx, int ny) {
                    const size_t n = index(nx, ny);
                    if (!seen[n]) {
                        seen[n] = 1;
                        stack.push_back(static_cast<int>(n));
                    }
                };
                if (x > 0) visit(x - 1, y);
                if (x < m_w - 1) visit(x + 1, y);
                if (y > 0) visit(x, y - 1);
                if (y < m_h - 1) visit(x, y + 1);
            }
            boxes.push_back(box);
        }
        return boxes;
    }

    bool isPanelSized(const Box &box) const
    {
        return box.area() >= MinPanelArea * m_w * m_h && box.width() >= MinPanelSide * m_w && box.height() >= MinPanelSide * m_h;
    }

    // Splits a piece along gutters that art crosses, such as a balloon
    // overlapping two panels.
    void split(const Box &box, std::vector<Box> *out, int depth = 0) const
    {
        if (depth < 8) {
            if (const auto halves = splitAlong(box, true)) {
                split(halves->first, out, depth + 1);
                split(halves->second, out, depth + 1);
                return;
            }
            if (const auto halves = splitAlong(box, false)) {
                split(halves->first, out, depth + 1);
                split(halves->second, out, depth + 1);
                return;
            }
        }
        out->push_back(box);
    }

private:
    size_t index(int x, int y) const { return static_cast<size_t>(y) * m_w + x; }
    int pixel(int x, int y) const { return m_gray[index(x, y)]; }
    bool isBackground(int x, int y) const { return std::abs(pixel(x, y) - m_background) <= Tolerance; }
    bool outside(int x, int y) const { return m_outside[index(x, y)]; }

    // Shrinks @p box to the art inside it.
    std::optional<Box> trimmed(Box box) const
    {
        auto rowEmpty = [&](int y) {
            for (int x = box.x0; x <= box.x1; ++x) {
                if (!outside(x, y)) return false;
            }
            return true;
        };
        auto columnEmpty = [&](int x) {
            for (int y = box.y0; y <= box.y1; ++y) {
                if (!outside(x, y)) return false;
            }
            return true;
        };
        while (box.y0 <= box.y1 && rowEmpty(box.y0)) ++box.y0;
        while (box.y1 >= box.y0 && rowEmpty(box.y1)) --box.y1;
        if (box.y0 > box.y1) return std::nullopt;
        while (box.x0 <= box.x1 && columnEmpty(box.x0)) ++box.x0;
        while (box.x1 >= box.x0 && columnEmpty(box.x1)) --box.x1;
        if (box.x0 > box.x1) return std::nullopt;
        return box;
    }

    // Looks for the widest band of gutter rows (or columns) that cuts @p box
    // into two panel-sized parts.
    std::optional<std::pair<Box, Box>> splitAlong(const Box &box, bool horizontal) const
    {
        const int from = horizontal ? box.y0 : box.x0;
        const int to = horizontal ? box.y1 : box.x1;
        const int across = horizontal ? box.width() : box.height();
        auto isGutter = [&](int line) {
            int count = 0;
            for (int i = 0; i < across; ++i) {
                const bool out = horizontal ? outside(box.x0 + i, line) : outside(line, box.y0 + i);
                count += out ? 1 : 0;
            }
            return count >= across * SplitGutterShare;
        };

        int bestStart = -1;
        int bestLength = 0;
        int runStart = -1;
        for (int line = from; line <= to + 1; ++line) {
            const bool gutter = line <= to && isGutter(line);
            if (gutter && runStart < 0) {
                runStart = line;
            } else if (!gutter && runStart >= 0) {
                const int length = line - runStart;
                if (runStart > from && line <= to && length > bestLength) {
                    Box first = box;
                    Box second = box;
                    if (horizontal) {
                        first.y1 = runStart - 1;
                        second.y0 = line;
                    } else {
                        first.x1 = runStart - 1;
                        second.x0 = line;
                    }
                    const auto a = trimmed(first);
                    const auto b = trimmed(second);
                    if (a && b && isPanelSized(*a) && isPanelSized(*b)) {
                        bestStart = runStart;
                        bestLength = length;
                    }
                }
                runStart = -1;
            }
        }
        if (bestStart < 0 || bestLength < 2) {
            return std::nullopt;
        }
        Box first = box;
        Box second = box;
        if (horizontal) {
            first.y1 = bestStart - 1;
            second.y0 = bestStart + bestLength;
        } else {
            first.x1 = bestStart - 1;
            second.x0 = bestStart + bestLength;
        }
        return std::make_pair(*trimmed(first), *trimmed(second));
    }

    int m_w;
    int m_h;
    int m_background = 255;
    std::vector<uint8_t> m_gray;
    std::vector<uint8_t> m_outside;
};

bool contains(const QRectF &outer, const QRectF &inner)
{
    const QRectF overlap = outer.intersected(inner);
    return overlap.width() * overlap.height() >= 0.9 * inner.width() * inner.height();
}

// Panels a little apart still count as being in the same row or column,
// since hand-drawn borders are rarely straight.
constexpr qreal Slack = 0.02;

void orderInto(QList<QRectF> panels, bool rightToLeft, bool rowsFirst, int depth, QList<QRectF> *out)
{
    if (panels.size() <= 1 || depth > 12) {
        if (panels.size() > 1) {
            std::sort(panels.begin(), panels.end(), [rightToLeft](const QRectF &a, const QRectF &b) {
                if (std::abs(a.top() - b.top()) > Slack) {
                    return a.top() < b.top();
                }
                return rightToLeft ? a.right() > b.right() : a.left() < b.left();
            });
        }
        out->append(panels);
        return;
    }

    // Try to cut the panels into bands (rows, or columns) that no panel
    // straddles.
    auto groups = [&](bool rows) {
        QList<QRectF> sorted = panels;
        std::sort(sorted.begin(), sorted.end(), [rows, rightToLeft](const QRectF &a, const QRectF &b) {
            if (rows) return a.top() < b.top();
            return rightToLeft ? a.right() > b.right() : a.left() < b.left();
        });
        QList<QList<QRectF>> bands;
        qreal edge = 0;
        for (const QRectF &panel : sorted) {
            const bool startsBand = bands.isEmpty()
                || (rows ? panel.top() >= edge - Slack
                         : (rightToLeft ? panel.right() <= edge + Slack : panel.left() >= edge - Slack));
            if (startsBand) {
                bands.append(QList<QRectF>());
                edge = rows ? panel.bottom() : (rightToLeft ? panel.left() : panel.right());
            } else {
                edge = rows ? std::max(edge, panel.bottom()) : (rightToLeft ? std::min(edge, panel.left()) : std::max(edge, panel.right()));
            }
            bands.last().append(panel);
        }
        return bands;
    };

    for (bool rows : {rowsFirst, !rowsFirst}) {
        const QList<QList<QRectF>> bands = groups(rows);
        if (bands.size() > 1) {
            for (const QList<QRectF> &band : bands) {
                orderInto(band, rightToLeft, !rows, depth + 1, out);
            }
            return;
        }
    }
    // No clean cut: fall back to top to bottom, then across.
    orderInto(panels, rightToLeft, rowsFirst, 99, out);
}
} // namespace

QList<QRectF> PanelDetector::readingOrder(QList<QRectF> panels, bool rightToLeft)
{
    QList<QRectF> ordered;
    orderInto(std::move(panels), rightToLeft, true, 0, &ordered);
    return ordered;
}

QList<QRectF> PanelDetector::detect(const QImage &page, bool rightToLeft)
{
    if (page.isNull() || page.width() < 32 || page.height() < 32) {
        return {};
    }
    QImage gray = page.height() > WorkHeight ? page.scaledToHeight(WorkHeight, Qt::SmoothTransformation) : page;
    gray = gray.convertToFormat(QImage::Format_Grayscale8);

    Analysis analysis(gray);
    if (!analysis.findBackground()) {
        return {};
    }
    analysis.floodGutters();

    std::vector<Box> boxes;
    for (const Box &piece : analysis.pieces()) {
        if (analysis.isPanelSized(piece)) {
            analysis.split(piece, &boxes);
        }
    }

    const qreal w = analysis.width();
    const qreal h = analysis.height();
    QList<QRectF> panels;
    for (const Box &box : boxes) {
        if (!analysis.isPanelSized(box)) {
            continue;
        }
        // A pixel of breathing room so panel borders aren't cut off.
        const QRectF rect = QRectF((box.x0 - 1) / w, (box.y0 - 1) / h, (box.width() + 2) / w, (box.height() + 2) / h).intersected(QRectF(0, 0, 1, 1));
        panels.append(rect);
    }

    // Drop panels inside other panels (insets read as part of their panel).
    QList<QRectF> kept;
    for (int i = 0; i < panels.size(); ++i) {
        bool inside = false;
        for (int j = 0; j < panels.size() && !inside; ++j) {
            inside = i != j && contains(panels[j], panels[i]) && panels[j].width() * panels[j].height() > panels[i].width() * panels[i].height();
        }
        if (!inside) {
            kept.append(panels[i]);
        }
    }

    if (kept.size() == 1 && kept.first().width() * kept.first().height() >= WholePageArea) {
        return {};
    }
    return readingOrder(kept, rightToLeft);
}
