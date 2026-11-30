// SPDX-License-Identifier: GPL-3.0-or-later
#include "paneldetector.h"

#include <QDebug>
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

// A row or column inside a merged piece counts as gutter if nearly all of it
// is background colour: gutter, or the inside of a speech balloon that
// crosses the gutter. Art crossing it (a panel overlapping another) doesn't.
constexpr double SplitGutterShare = 0.85;
// ...and at least this much of it must be real gutter, so a pale panel's
// insides don't count.
constexpr double SplitGutterMinimum = 0.5;
constexpr double SplitMaxSolid = 0.03;

// Above this share of the page, a single panel is the whole page.
constexpr double WholePageArea = 0.85;

// Panels drawn over each other have no gutter between them, only their
// borders. A pixel this far from the background colour (out of 255) is ink
// that could be a border: black on white pages, white on black ones.
constexpr int InkContrast = 150;

// Borders followed into overlapping art are searched for this many pixels
// in from the visible edge, and may have gaps this long.
constexpr int BorderBand = 3;
constexpr int BorderGap = 3;

// Visible panel edges shorter than this share of the page are ignored.
constexpr double MinEdge = 0.06;

// Two edges belong to the same panel if their ends are this close (as a
// share of the page).
constexpr double EdgeMatch = 0.03;

// Art left over around panels recovered from their borders counts as a
// panel of its own only if it is at least this big.
constexpr double MinLeftoverArea = 0.04;
constexpr double MinLeftoverSide = 0.10;
// Panels that touch: a line of ink across this share of the piece, no
// thicker than BorderReach, where the gutter share changes by BorderStep.
constexpr double BorderInk = 0.9;
constexpr int BorderReach = 6;
constexpr double BorderStep = 0.03;
// How far from the border to look for the gutter stopping, as a share of
// the page (a panel drawn slightly over another hides the end of it).
constexpr double BorderSearch = 0.03;

// A panel's frame: a rectangle drawn in ink, found even where other art
// touches it. Each side must be inked along FrameInk of its length (balloons
// may cover the rest), the lines no thicker than FrameThickness, and
// three sides must face the gutter along FrameGutter of their length.
constexpr double FrameInk = 0.65;
constexpr int FrameThickness = 8;
constexpr double FrameGutter = 0.5;

// An edge of a panel: a straight stretch of its border. pos is the column
// (vertical edges) or row (horizontal edges), from..to its extent, and
// inward is +1 if the panel lies on the higher side.
struct Edge {
    bool vertical;
    int pos;
    int from;
    int to;
    int inward;
};

bool debugging()
{
    static const bool on = qEnvironmentVariableIsSet("GUTTER_DEBUG_PANELS");
    return on;
}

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
        if (samples == 0) {
            return false;
        }
        const auto top = std::max_element(buckets.begin(), buckets.end());
        int b = static_cast<int>(top - buckets.begin());
        if (*top < samples * 0.4) {
            // Art runs off much of the page. White paper is by far the most
            // common, so if enough of the edge is white, the gutters are.
            const int white = buckets[29] + buckets[30] + buckets[31];
            if (white < samples * 0.15) {
                return false;
            }
            b = static_cast<int>(std::max_element(buckets.begin() + 29, buckets.end()) - buckets.begin());
        }
        // Average of the winning bucket and its neighbours.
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

    // Bounding boxes of the separate pieces of art. Each pixel is labelled
    // with the index of its piece (-1 for gutter).
    std::vector<Box> pieces()
    {
        std::vector<uint8_t> seen(m_outside);
        m_label.assign(m_outside.size(), -1);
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
                m_label[i] = static_cast<int>(boxes.size());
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
            for (const bool horizontal : {true, false}) {
                if (const auto halves = splitAtBorder(box, horizontal)) {
                    split(halves->first, out, depth + 1);
                    split(halves->second, out, depth + 1);
                    return;
                }
            }
        }
        out->push_back(box);
    }

    // Separates panels drawn over each other, which share no gutter. Each
    // panel's edges that face the gutter are followed along its border into
    // the art it overlaps; two edges that face each other and end at the
    // same places outline a panel. Whatever is left between the panels found
    // this way, cut along the borders, gives the panels underneath.
    void splitOverlaps(const Box &region, int piece, std::vector<Box> *out) const
    {
        // A piece that fills its rectangle is a single panel (perhaps with a
        // balloon or a head poking out of it).
        // Unless it holds several drawn frames, joined by art that crosses
        // the gutter between them.
        // Then each must have gutter beyond all four sides, or lines in the
        // art would cut a panel up.
        const bool filled = coverage(region, piece) >= 0.95;
        const std::vector<Box> frames = findFrames(region, piece, filled ? 4 : 3);
        if (filled && frames.size() < 2) {
            out->push_back(region);
            return;
        }
        std::vector<Edge> edges;
        for (bool vertical : {true, false}) {
            for (int inward : {1, -1}) {
                if (!filled) {
                    findEdges(region, piece, vertical, inward, &edges);
                }
            }
        }

        if (debugging()) {
            qDebug("region %d,%d-%d,%d: %d edges", region.x0, region.y0, region.x1, region.y1, int(edges.size()));
            for (const Edge &e : edges) {
                qDebug("  %s at %d, %d..%d, inward %d", e.vertical ? "vertical" : "horizontal", e.pos, e.from, e.to, e.inward);
            }
        }
        std::vector<Box> outlined;
        size_t frameCount = 0;
        const int tolX = std::max(2, int(EdgeMatch * m_w));
        const int tolY = std::max(2, int(EdgeMatch * m_h));
        // fixedSides: which sides come from visible edges (left, top, right,
        // bottom bits); the others were found by following borders.
        auto consider = [&](Box box, int fixedSides) {
            box = tightened(box, fixedSides);
            if (box.x1 <= box.x0 || box.y1 <= box.y0 || !isPanelSized(box) || coverage(box, piece) < 0.85) {
                return;
            }
            // Borders followed into dark art can overshoot, so of two
            // outlines of the same panel the smaller is more likely right.
            for (size_t i = 0; i < outlined.size(); ++i) {
                Box &other = outlined[i];
                if (overlap(box, other) > 0.8 * std::min(box.area(), other.area())) {
                    // A drawn frame beats an outline pieced together from edges.
                    if (i >= frameCount && box.area() < other.area()) {
                        other = box;
                    }
                    return;
                }
            }
            outlined.push_back(box);
        };
        for (Box frame : frames) {
            // A frame that stops just short of the region, leaving a strip
            // of art too thin to be a panel, is a line inside the panel: the
            // panel runs on to the region's edge (cut along a shared border).
            const int nearX = int(MinPanelSide * m_w);
            const int nearY = int(MinPanelSide * m_h);
            auto artBetween = [&](const Box &strip) {
                return strip.x1 >= strip.x0 && strip.y1 >= strip.y0 && coverage(strip, piece) >= 0.5;
            };
            if (frame.y0 - region.y0 < nearY && artBetween(Box{frame.x0, region.y0, frame.x1, frame.y0 - 1})) frame.y0 = region.y0;
            if (region.y1 - frame.y1 < nearY && artBetween(Box{frame.x0, frame.y1 + 1, frame.x1, region.y1})) frame.y1 = region.y1;
            if (frame.x0 - region.x0 < nearX && artBetween(Box{region.x0, frame.y0, frame.x0 - 1, frame.y1})) frame.x0 = region.x0;
            if (region.x1 - frame.x1 < nearX && artBetween(Box{frame.x1 + 1, frame.y0, region.x1, frame.y1})) frame.x1 = region.x1;
            if (isPanelSized(frame) && coverage(frame, piece) >= 0.85) {
                bool duplicate = false;
                for (const Box &other : outlined) {
                    duplicate = duplicate || overlap(frame, other) > 0.8 * std::min(frame.area(), other.area());
                }
                if (!duplicate) {
                    outlined.push_back(frame);
                }
            }
        }
        frameCount = outlined.size();
        if (debugging()) {
            for (const Box &b : outlined) {
                qDebug("  frame %d,%d-%d,%d", b.x0, b.y0, b.x1, b.y1);
            }
        }
        for (const Edge &a : edges) {
            for (const Edge &b : edges) {
                // Opposite sides of a panel: facing each other, with ends that
                // match. Where one was followed further than the other, the
                // shorter is trusted.
                if (a.vertical == b.vertical && a.inward == 1 && b.inward == -1 && b.pos > a.pos) {
                    const int tol = a.vertical ? tolY : tolX;
                    if (std::abs(a.from - b.from) <= tol || std::abs(a.to - b.to) <= tol) {
                        const int from = std::max(a.from, b.from);
                        const int to = std::min(a.to, b.to);
                        consider(a.vertical ? Box{a.pos, from, b.pos, to} : Box{from, a.pos, to, b.pos}, a.vertical ? 0b0101 : 0b1010);
                    }
                }
                // Two sides meeting at a corner.
                if (a.vertical && !b.vertical) {
                    const bool left = a.inward == 1;
                    const bool top = b.inward == 1;
                    // The corner must be at the matching ends of both edges.
                    const int cornerV = top ? a.from : a.to;
                    const int cornerH = left ? b.from : b.to;
                    if (std::abs(cornerV - b.pos) > tolY || std::abs(cornerH - a.pos) > tolX) {
                        continue;
                    }
                    const int x0 = left ? a.pos : b.from;
                    const int x1 = left ? b.to : a.pos;
                    const int y0 = top ? b.pos : a.from;
                    const int y1 = top ? a.to : b.pos;
                    consider(Box{x0, y0, x1, y1}, (left ? 0b0001 : 0b0100) | (top ? 0b0010 : 0b1000));
                }
            }
        }
        if (debugging()) {
            for (const Box &b : outlined) {
                qDebug("  outlined %d,%d-%d,%d", b.x0, b.y0, b.x1, b.y1);
            }
        }
        if (outlined.empty()) {
            out->push_back(region);
            return;
        }

        // Cut the rest of the art along the borders found, and keep what's
        // left outside the outlined panels.
        std::vector<uint8_t> barrier(m_outside);
        auto block = [&](int x, int y) {
            if (x >= 0 && y >= 0 && x < m_w && y < m_h) {
                barrier[index(x, y)] = 1;
            }
        };
        for (const Edge &edge : edges) {
            for (int v = edge.from; v <= edge.to; ++v) {
                for (int i = 0; i <= 1; ++i) {
                    edge.vertical ? block(edge.pos + i * edge.inward, v) : block(v, edge.pos + i * edge.inward);
                }
            }
        }
        for (const Box &box : outlined) {
            for (int x = box.x0; x <= box.x1; ++x) {
                block(x, box.y0);
                block(x, box.y1);
            }
            for (int y = box.y0; y <= box.y1; ++y) {
                block(box.x0, y);
                block(box.x1, y);
            }
        }
        std::vector<uint8_t> insideOutlined(m_outside.size(), 0);
        for (const Box &b : outlined) {
            for (int y = b.y0; y <= b.y1; ++y) {
                std::fill_n(insideOutlined.begin() + static_cast<ptrdiff_t>(index(b.x0, y)), b.width(), uint8_t(1));
            }
        }
        auto inOutlined = [&](int x, int y) {
            return insideOutlined[index(x, y)] != 0;
        };

        std::vector<uint8_t> seen(barrier);
        std::vector<int> owner(m_outside.size(), -1);
        std::vector<int> stack;
        int component = 0;
        for (int y = region.y0; y <= region.y1; ++y) {
            for (int x = region.x0; x <= region.x1; ++x) {
                const size_t start = index(x, y);
                if (seen[start] || m_label[start] != piece) {
                    continue;
                }
                Box box{x, y, x, y};
                long long count = 0;
                long long covered = 0;
                seen[start] = 1;
                stack.push_back(static_cast<int>(start));
                while (!stack.empty()) {
                    const int i = stack.back();
                    stack.pop_back();
                    const int px = i % m_w;
                    const int py = i / m_w;
                    ++count;
                    owner[i] = component;
                    if (inOutlined(px, py)) {
                        ++covered;
                    } else {
                        box.x0 = std::min(box.x0, px);
                        box.x1 = std::max(box.x1, px);
                        box.y0 = std::min(box.y0, py);
                        box.y1 = std::max(box.y1, py);
                    }
                    auto visit = [&](int nx, int ny) {
                        if (nx < region.x0 || ny < region.y0 || nx > region.x1 || ny > region.y1) {
                            return;
                        }
                        const size_t n = index(nx, ny);
                        if (!seen[n] && m_label[n] == piece) {
                            seen[n] = 1;
                            stack.push_back(static_cast<int>(n));
                        }
                    };
                    visit(px - 1, py);
                    visit(px + 1, py);
                    visit(px, py - 1);
                    visit(px, py + 1);
                }
                ++component;
                const long long loose = count - covered;
                if (debugging() && count > 200) {
                    qDebug("  leftover %d,%d-%d,%d: %lld pixels, %lld in outlined panels", box.x0, box.y0, box.x1, box.y1, count, covered);
                }
                if (covered > count * 0.6 || loose < MinLeftoverArea * m_w * m_h) {
                    continue;
                }
                box = trimmedTo(box, component - 1, owner, insideOutlined);
                if (box.width() < MinLeftoverSide * m_w || box.height() < MinLeftoverSide * m_h) {
                    continue;
                }
                out->push_back(box);
            }
        }
        out->insert(out->end(), outlined.begin(), outlined.end());
    }

private:
    size_t index(int x, int y) const { return static_cast<size_t>(y) * m_w + x; }
    bool isInk(int x, int y) const { return std::abs(pixel(x, y) - m_background) >= InkContrast; }
    bool inPiece(int x, int y, int piece) const
    {
        return x >= 0 && y >= 0 && x < m_w && y < m_h && m_label[index(x, y)] == piece;
    }
    bool isOutside(int x, int y) const { return x >= 0 && y >= 0 && x < m_w && y < m_h && m_outside[index(x, y)]; }

    static long long overlap(const Box &a, const Box &b)
    {
        const int w = std::min(a.x1, b.x1) - std::max(a.x0, b.x0) + 1;
        const int h = std::min(a.y1, b.y1) - std::max(a.y0, b.y0) + 1;
        return w > 0 && h > 0 ? static_cast<long long>(w) * h : 0;
    }

public:
    // Finds rectangles drawn in ink inside @p region: two parallel lines with
    // matching ends, joined at both ends by lines across. Sides may be
    // broken where a balloon or a figure crosses the frame.
    std::vector<Box> findFrames(const Box &region, int piece, int gutterSides) const
    {
        struct Line {
            int pos, from, to;
        };
        // u runs across the lines, v along them.
        auto lines = [&](bool vertical) {
            std::vector<Line> found;
            const int u0 = vertical ? region.x0 : region.y0;
            const int u1 = vertical ? region.x1 : region.y1;
            const int v0 = vertical ? region.y0 : region.x0;
            const int v1 = vertical ? region.y1 : region.x1;
            const int minLength = int(MinEdge * (vertical ? m_h : m_w));
            auto ink = [&](int u, int v) {
                const int x = vertical ? u : v;
                const int y = vertical ? v : u;
                return u >= u0 && u <= u1 && inPiece(x, y, piece) && isInk(x, y);
            };
            for (int u = u0; u <= u1; ++u) {
                int start = -1;
                int gap = 0;
                for (int v = v0; v <= v1 + 1; ++v) {
                    // A border is a thin line: clear on at least one side.
                    const bool on = v <= v1 && ink(u, v) && (!ink(u - FrameThickness, v) || !ink(u + FrameThickness, v));
                    if (on) {
                        if (start < 0) start = v;
                        gap = 0;
                    } else if (start >= 0 && (++gap > 2 || v > v1)) {
                        const int end = v - gap;
                        if (end - start + 1 >= minLength) {
                            // Keep one of the rows that make up a thick line.
                            const bool same = !found.empty() && found.back().pos >= u - FrameThickness && std::abs(found.back().from - start) <= 3
                                && std::abs(found.back().to - end) <= 3;
                            if (!same) found.push_back({u, start, end});
                        }
                        start = -1;
                        gap = 0;
                    }
                }
            }
            return found;
        };
        // Share of a line across (rows if !vertical) near pos inked, best of a
        // few neighbouring lines.
        auto inkAcross = [&](bool vertical, int pos, int from, int to, int reach = 3) {
            double best = 0;
            for (int d = -reach; d <= reach; ++d) {
                int n = 0;
                for (int v = from; v <= to; ++v) {
                    const int x = vertical ? pos + d : v;
                    const int y = vertical ? v : pos + d;
                    n += (inPiece(x, y, piece) && isInk(x, y)) ? 1 : 0;
                }
                best = std::max(best, double(n) / std::max(1, to - from + 1));
            }
            return best;
        };
        // A frame drawn on the page has gutter beyond most of at least
        // @p gutterSides of its sides; lines in the art that happen to form
        // a rectangle rarely do.
        auto facesGutter = [&](const Box &b) {
            auto share = [&](bool vertical, int pos, int from, int to, int out) {
                int facing = 0;
                for (int v = from; v <= to; ++v) {
                    for (int i = 1; i <= FrameThickness; ++i) {
                        if (vertical ? isOutside(pos + out * i, v) : isOutside(v, pos + out * i)) {
                            ++facing;
                            break;
                        }
                    }
                }
                return double(facing) / std::max(1, to - from + 1);
            };
            const int sides = (share(true, b.x0, b.y0, b.y1, -1) >= FrameGutter) + (share(true, b.x1, b.y0, b.y1, 1) >= FrameGutter)
                + (share(false, b.y0, b.x0, b.x1, -1) >= FrameGutter) + (share(false, b.y1, b.x0, b.x1, 1) >= FrameGutter);
            return sides >= gutterSides;
        };

        std::vector<Box> frames;
        const int tolX = std::max(2, int(EdgeMatch * m_w));
        const int tolY = std::max(2, int(EdgeMatch * m_h));
        for (const bool vertical : {true, false}) {
            const std::vector<Line> found = lines(vertical);
            const int tol = vertical ? tolY : tolX;
            const int minGap = int(MinPanelSide * (vertical ? m_w : m_h));
            for (size_t i = 0; i < found.size(); ++i) {
                for (size_t j = i + 1; j < found.size(); ++j) {
                    const Line &a = found[i];
                    const Line &b = found[j];
                    // One end must match; the other side may be broken
                    // where art crosses it.
                    if (b.pos - a.pos < minGap || (std::abs(a.from - b.from) > tol && std::abs(a.to - b.to) > tol)) {
                        continue;
                    }
                    for (const Line *extent : {&a, &b}) {
                        const int from = extent->from;
                        const int to = extent->to;
                        if (inkAcross(vertical, a.pos, from, to) < FrameInk || inkAcross(vertical, b.pos, from, to) < FrameInk
                            || inkAcross(!vertical, from, a.pos, b.pos) < FrameInk || inkAcross(!vertical, to, a.pos, b.pos) < FrameInk) {
                            continue;
                        }
                        Box box = vertical ? Box{a.pos, from, b.pos, to} : Box{from, a.pos, to, b.pos};
                        // Out to the outer edge of a thick border.
                        for (int i = 0; i < FrameThickness && box.x0 > region.x0 && inkAcross(true, box.x0 - 1, box.y0, box.y1, 0) >= FrameInk; ++i) --box.x0;
                        for (int i = 0; i < FrameThickness && box.x1 < region.x1 && inkAcross(true, box.x1 + 1, box.y0, box.y1, 0) >= FrameInk; ++i) ++box.x1;
                        for (int i = 0; i < FrameThickness && box.y0 > region.y0 && inkAcross(false, box.y0 - 1, box.x0, box.x1, 0) >= FrameInk; ++i) --box.y0;
                        for (int i = 0; i < FrameThickness && box.y1 < region.y1 && inkAcross(false, box.y1 + 1, box.x0, box.x1, 0) >= FrameInk; ++i) ++box.y1;
                        if (!isPanelSized(box) || !facesGutter(box)) {
                            continue;
                        }
                        // Of two frames nearly the same, the smaller is right:
                        // the larger reaches across a gutter to the next panel.
                        bool duplicate = false;
                        for (Box &other : frames) {
                            if (overlap(box, other) > 0.8 * std::max(box.area(), other.area())) {
                                duplicate = true;
                                if (box.area() < other.area()) {
                                    other = box;
                                }
                                break;
                            }
                        }
                        if (!duplicate) {
                            frames.push_back(box);
                        }
                    }
                }
            }
        }
        // A frame holding two or more smaller ones is lines that happen to
        // run around a group of panels; keep the panels.
        std::vector<Box> kept;
        for (const Box &f : frames) {
            int holds = 0;
            for (const Box &g : frames) {
                holds += (&f != &g && g.area() < f.area() * 0.8 && overlap(f, g) > 0.9 * g.area()) ? 1 : 0;
            }
            if (holds < 2) kept.push_back(f);
        }
        return kept;
    }

private:
    // Finds the straight stretches of a piece's outline that face the gutter
    // (vertical or horizontal, with the piece on the @p inward side), and
    // follows each along its border as far as the border goes.
    void findEdges(const Box &region, int piece, bool vertical, int inward, std::vector<Edge> *edges) const
    {
        // u runs across the edges, v along them.
        const int u0 = vertical ? region.x0 : region.y0;
        const int u1 = vertical ? region.x1 : region.y1;
        const int v0 = vertical ? region.y0 : region.x0;
        const int v1 = vertical ? region.y1 : region.x1;
        const int minLength = int(MinEdge * (vertical ? m_h : m_w));
        auto at = [vertical](int u, int v) {
            return vertical ? std::pair(u, v) : std::pair(v, u);
        };
        auto isEdge = [&](int u, int v) {
            const auto [x, y] = at(u, v);
            const auto [ox, oy] = at(u - inward, v);
            return inPiece(x, y, piece) && isOutside(ox, oy);
        };
        auto isBorder = [&](int u, int v) {
            for (int i = 0; i <= BorderBand; ++i) {
                const auto [x, y] = at(u + i * inward, v);
                if (inPiece(x, y, piece) && isInk(x, y)) {
                    return true;
                }
            }
            return false;
        };

        std::vector<int> counts(u1 - u0 + 1, 0);
        for (int u = u0; u <= u1; ++u) {
            for (int v = v0; v <= v1; ++v) {
                counts[u - u0] += isEdge(u, v) ? 1 : 0;
            }
        }
        for (int u = u0; u <= u1; ++u) {
            const int c = counts[u - u0];
            // Antialiasing smears an edge over neighbouring lines; keep the
            // strongest.
            if (c < minLength || (u > u0 && counts[u - u0 - 1] > c) || (u < u1 && counts[u - u0 + 1] >= c)) {
                continue;
            }
            int runStart = -1;
            int lastHit = -1;
            int exact = 0;
            auto finish = [&] {
                // Mostly on this exact line, so straight rather than curved.
                if (runStart >= 0 && lastHit - runStart + 1 >= minLength && exact >= (lastHit - runStart + 1) * 0.6) {
                    Edge edge{vertical, u, runStart, lastHit, inward};
                    // Follow the border beyond the visible stretch, where
                    // another panel is drawn over it or it runs on into art.
                    for (int step : {-1, 1}) {
                        int v = step < 0 ? edge.from : edge.to;
                        int gap = 0;
                        int last = v;
                        while (gap <= BorderGap && v + step >= v0 && v + step <= v1) {
                            v += step;
                            if (isBorder(u, v)) {
                                last = v;
                                gap = 0;
                            } else {
                                ++gap;
                            }
                        }
                        (step < 0 ? edge.from : edge.to) = last;
                    }
                    edges->push_back(edge);
                }
                runStart = -1;
                exact = 0;
            };
            for (int v = v0; v <= v1; ++v) {
                const bool onLine = isEdge(u, v);
                const bool hit = onLine || isEdge(u - 1, v) || isEdge(u + 1, v);
                if (hit) {
                    if (runStart < 0 || v - lastHit > BorderGap + 1) {
                        finish();
                        runStart = v;
                    }
                    lastHit = v;
                    exact += onLine ? 1 : 0;
                }
            }
            finish();
        }
    }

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
        // Art may cross a gutter only as thin lines, like a balloon's
        // outline; something solid crossing it (a plane flying out of one
        // panel past another) joins what it crosses.
        const int maxSolid = std::max(6, int(across * SplitMaxSolid));
        auto isGutter = [&](int line) {
            int gutter = 0;
            int pale = 0;
            int solid = 0;
            int longestSolid = 0;
            for (int i = 0; i < across; ++i) {
                const int x = horizontal ? box.x0 + i : line;
                const int y = horizontal ? line : box.y0 + i;
                if (outside(x, y)) {
                    ++gutter;
                    solid = 0;
                } else if (isBackground(x, y)) {
                    ++pale;
                    solid = 0;
                } else {
                    longestSolid = std::max(longestSolid, ++solid);
                }
            }
            return gutter >= across * SplitGutterMinimum && gutter + pale >= across * SplitGutterShare && longestSolid <= maxSolid;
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

    // Looks for panels that touch with no gutter between them, sharing a
    // border: a line of ink right across @p box where the gutter on one
    // side stops, such as the margin beside a panel that sits under one
    // running off the page.
    std::optional<std::pair<Box, Box>> splitAtBorder(const Box &box, bool horizontal) const
    {
        // Both sides must be big enough to be panels of their own, not a
        // strip of art bleeding off the page beside a panel's border.
        auto bigEnough = [&](const Box &b) {
            return isPanelSized(b) && b.width() >= MinLeftoverSide * m_w && b.height() >= MinLeftoverSide * m_h;
        };
        const int from = horizontal ? box.y0 : box.x0;
        const int to = horizontal ? box.y1 : box.x1;
        const int across = horizontal ? box.width() : box.height();
        auto at = [&](int line, int i) {
            return horizontal ? std::make_pair(box.x0 + i, line) : std::make_pair(line, box.y0 + i);
        };
        auto inkShare = [&](int line) {
            int ink = 0;
            for (int i = 0; i < across; ++i) {
                const auto [x, y] = at(line, i);
                ink += isInk(x, y) ? 1 : 0;
            }
            return double(ink) / across;
        };
        auto gutterShare = [&](int line) {
            int gutter = 0;
            for (int i = 0; i < across; ++i) {
                const auto [x, y] = at(line, i);
                gutter += outside(x, y) ? 1 : 0;
            }
            return double(gutter) / across;
        };

        int best = -1;
        int bestEnd = -1;
        double bestStep = BorderStep;
        for (int line = from + BorderReach; line <= to - BorderReach; ++line) {
            if (inkShare(line) < BorderInk) {
                continue;
            }
            // The border may be a few pixels thick.
            int end = line;
            while (end < to - BorderReach && inkShare(end + 1) >= BorderInk) {
                ++end;
            }
            if (end - line < BorderReach) {
                // The most gutter found beside the border, counting only
                // gutter at least BorderReach wide (not a speck of white).
                const int search = std::max(BorderReach, int(BorderSearch * (horizontal ? m_h : m_w)));
                auto besideBorder = [&](int start, int step) {
                    double most = 0;
                    for (int d = 0; d + BorderReach <= search; ++d) {
                        double least = 1;
                        for (int k = 0; k < BorderReach && least > 0; ++k) {
                            const int at = start + step * (d + k);
                            least = (at < from || at > to) ? 0 : std::min(least, gutterShare(at));
                        }
                        most = std::max(most, least);
                    }
                    return most;
                };
                const double before = besideBorder(line - 1, -1);
                const double after = besideBorder(end + 1, 1);
                // Art must lie right against the border on both sides; a
                // border with gutter along one side is just a panel's edge.
                bool artBothSides = true;
                for (int d = 1; d <= BorderReach && artBothSides; ++d) {
                    artBothSides = (line - d < from || gutterShare(line - d) <= 0.5) && (end + d > to || gutterShare(end + d) <= 0.5);
                }
                const double step = std::abs(before - after);
                if (artBothSides && step > bestStep) {
                    Box first = box;
                    Box second = box;
                    if (horizontal) {
                        first.y1 = end;
                        second.y0 = line;
                    } else {
                        first.x1 = end;
                        second.x0 = line;
                    }
                    const auto a = trimmed(first);
                    const auto b = trimmed(second);
                    if (a && b && bigEnough(*a) && bigEnough(*b)) {
                        best = line;
                        bestEnd = end;
                        bestStep = step;
                    }
                }
            }
            line = end;
        }
        if (best < 0) {
            return std::nullopt;
        }
        Box first = box;
        Box second = box;
        if (horizontal) {
            first.y1 = bestEnd;
            second.y0 = best;
        } else {
            first.x1 = bestEnd;
            second.x0 = best;
        }
        if (debugging()) {
            qDebug("border split %s at %d-%d (step %.2f)", horizontal ? "across" : "down", best, bestEnd, bestStep);
        }
        return std::make_pair(*trimmed(first), *trimmed(second));
    }

    // Moves the sides of @p box that weren't seen against the gutter in to
    // the panel's border. A border followed into dark art runs on past the
    // corner; if the side then isn't on a line, the nearest line further in
    // that runs the whole length of the side is the real border.
    Box tightened(Box box, int fixedSides) const
    {
        auto inkShare = [&](bool vertical, int pos, int from, int to) {
            int ink = 0;
            for (int v = from; v <= to; ++v) {
                ink += (vertical ? isInk(pos, v) : isInk(v, pos)) ? 1 : 0;
            }
            return double(ink) / std::max(1, to - from + 1);
        };
        const int maxX = box.width() * 3 / 10;
        const int maxY = box.height() * 3 / 10;
        auto tighten = [&](int &side, int step, bool vertical, int limit) {
            const int from = vertical ? box.y0 : box.x0;
            const int to = vertical ? box.y1 : box.x1;
            if (inkShare(vertical, side, from, to) >= 0.9) {
                return;
            }
            for (int moved = 1; moved <= limit; ++moved) {
                if (inkShare(vertical, side + step * moved, from, to) >= 0.9) {
                    side += step * moved;
                    return;
                }
            }
        };
        if (!(fixedSides & 0b0001)) tighten(box.x0, 1, true, maxX);
        if (!(fixedSides & 0b0100)) tighten(box.x1, -1, true, maxX);
        if (!(fixedSides & 0b0010)) tighten(box.y0, 1, false, maxY);
        if (!(fixedSides & 0b1000)) tighten(box.y1, -1, false, maxY);
        return box;
    }

    // Shrinks @p box past rows and columns at its edges that hold only a
    // few stray pixels of @p component.
    Box trimmedTo(Box box, int component, const std::vector<int> &owner, const std::vector<uint8_t> &skip) const
    {
        auto count = [&](bool row, int pos) {
            int n = 0;
            const int from = row ? box.x0 : box.y0;
            const int to = row ? box.x1 : box.y1;
            for (int v = from; v <= to; ++v) {
                const size_t i = row ? index(v, pos) : index(pos, v);
                n += (owner[i] == component && !skip[i]) ? 1 : 0;
            }
            return n;
        };
        const int minRow = std::max(3, box.width() / 50);
        const int minColumn = std::max(3, box.height() / 50);
        while (box.y0 < box.y1 && count(true, box.y0) < minRow) ++box.y0;
        while (box.y1 > box.y0 && count(true, box.y1) < minRow) --box.y1;
        while (box.x0 < box.x1 && count(false, box.x0) < minColumn) ++box.x0;
        while (box.x1 > box.x0 && count(false, box.x1) < minColumn) --box.x1;
        return box;
    }

    // Share of @p box covered by @p piece.
    double coverage(const Box &box, int piece) const
    {
        long long inside = 0;
        for (int y = box.y0; y <= box.y1; ++y) {
            for (int x = box.x0; x <= box.x1; ++x) {
                inside += m_label[index(x, y)] == piece ? 1 : 0;
            }
        }
        return double(inside) / box.area();
    }

    int m_w;
    int m_h;
    int m_background = 255;
    std::vector<uint8_t> m_gray;
    std::vector<uint8_t> m_outside;
    std::vector<int> m_label;
};

bool contains(const QRectF &outer, const QRectF &inner)
{
    const QRectF overlap = outer.intersected(inner);
    return overlap.width() * overlap.height() >= 0.9 * inner.width() * inner.height();
}

// Panels a little apart still count as being in the same row or column,
// since hand-drawn borders are rarely straight.
constexpr qreal Slack = 0.02;
// Without a clean cut, a cut may pass through a panel if less than this
// share of it lies on the far side from its centre.
constexpr qreal LooseCut = 0.4;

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
    // No clean cut, as when a panel drawn over a big one pokes out of it.
    // Cut where each panel lies mostly on its own side, rows first.
    for (bool rows : {true, false}) {
        qreal bestCut = -1;
        qreal bestStraddle = LooseCut;
        for (const QRectF &at : panels) {
            const qreal cut = rows ? at.top() : at.left();
            int before = 0;
            qreal straddle = 0;
            for (const QRectF &p : panels) {
                const qreal from = rows ? p.top() : p.left();
                const qreal to = rows ? p.bottom() : p.right();
                const qreal centre = (from + to) / 2;
                const qreal wrongSide = centre < cut ? to - cut : cut - from;
                straddle = std::max(straddle, std::max<qreal>(0, wrongSide) / std::max<qreal>(to - from, 1e-6));
                before += centre < cut ? 1 : 0;
            }
            if (before > 0 && before < panels.size() && straddle < bestStraddle) {
                bestCut = cut;
                bestStraddle = straddle;
            }
        }
        if (bestCut >= 0) {
            QList<QRectF> first;
            QList<QRectF> second;
            for (const QRectF &p : panels) {
                const bool isBefore = (rows ? p.center().y() : p.center().x()) < bestCut;
                // Across a row, right to left reading puts the right side first.
                (isBefore != (!rows && rightToLeft) ? first : second).append(p);
            }
            orderInto(first, rightToLeft, !rows, depth + 1, out);
            orderInto(second, rightToLeft, !rows, depth + 1, out);
            return;
        }
    }
    // Still no cut: fall back to top to bottom, then across.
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
    const std::vector<Box> pieces = analysis.pieces();
    for (int i = 0; i < int(pieces.size()); ++i) {
        if (debugging()) {
            qDebug("piece %d: %d,%d-%d,%d", i, pieces[i].x0, pieces[i].y0, pieces[i].x1, pieces[i].y1);
        }
        if (!analysis.isPanelSized(pieces[i])) {
            continue;
        }
        std::vector<Box> parts;
        analysis.split(pieces[i], &parts);
        for (const Box &part : parts) {
            analysis.splitOverlaps(part, i, &boxes);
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
