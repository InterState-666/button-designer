#include "core/Selection.h"

#include "core/ImageEffects.h"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include <limits>
#include <queue>
#include <vector>

namespace bd::sel {

namespace {

QImage argb(const QImage& img)
{
    return img.format() == QImage::Format_ARGB32 ? img : img.convertToFormat(QImage::Format_ARGB32);
}

inline bool inside(QSize s, int x, int y) { return x >= 0 && y >= 0 && x < s.width() && y < s.height(); }

int channelDiff(QRgb a, QRgb b)
{
    return std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)),
                     std::abs(qBlue(a) - qBlue(b)), std::abs(qAlpha(a) - qAlpha(b))});
}

// Flood fill from seed over pixels accepted by ok(x, y), 8-way when diagonal is set.
template <typename Ok>
QImage flood(QSize size, QPoint seed, bool diagonal, Ok ok)
{
    QImage m = emptyMask(size);
    if (!inside(size, seed.x(), seed.y()) || !ok(seed.x(), seed.y()))
        return m;
    std::vector<QPoint> stack{seed};
    m.scanLine(seed.y())[seed.x()] = 255;
    while (!stack.empty()) {
        const QPoint p = stack.back();
        stack.pop_back();
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                if ((dx == 0 && dy == 0) || (!diagonal && dx != 0 && dy != 0))
                    continue;
                const int x = p.x() + dx, y = p.y() + dy;
                if (!inside(size, x, y))
                    continue;
                uchar& v = m.scanLine(y)[x];
                if (v || !ok(x, y))
                    continue;
                v = 255;
                stack.push_back(QPoint(x, y));
            }
    }
    return m;
}

} // namespace

QImage emptyMask(QSize size)
{
    QImage m(size, QImage::Format_Grayscale8);
    m.fill(0);
    return m;
}

QImage fullMask(QSize size)
{
    QImage m(size, QImage::Format_Grayscale8);
    m.fill(255);
    return m;
}

QImage rectMask(QSize size, const QRect& r, bool ellipse)
{
    QImage m = emptyMask(size);
    const QRect nr = r.normalized();
    if (nr.isEmpty())
        return m;
    if (!ellipse) {
        const QRect c = nr.intersected(QRect(QPoint(0, 0), size));
        for (int y = c.top(); y <= c.bottom(); ++y)
            std::fill_n(m.scanLine(y) + c.left(), c.width(), uchar(255));
        return m;
    }
    QPainter p(&m);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawEllipse(QRectF(nr));
    return m;
}

QImage polygonMask(QSize size, const QPolygonF& poly)
{
    QImage m = emptyMask(size);
    if (poly.size() < 3)
        return m;
    QPainterPath path;
    path.addPolygon(poly);
    path.closeSubpath();
    QPainter p(&m);
    p.setRenderHint(QPainter::Antialiasing);
    // Pixel (x, y) covers [x, x+1): shift so the outline runs through pixel centres.
    p.translate(0.5, 0.5);
    p.fillPath(path, Qt::white);
    p.setPen(QPen(Qt::white, 1.0));
    p.drawPath(path); // keep the outline pixels themselves
    return m;
}

QImage smartSelect(const QImage& image, QPoint seed, int tolerance, bool contiguous)
{
    const QImage img = argb(image);
    if (!inside(img.size(), seed.x(), seed.y()))
        return emptyMask(img.size());
    const QRgb ref = img.pixel(seed);
    const int tol = std::clamp(tolerance, 0, 255);
    auto ok = [&](int x, int y) {
        return channelDiff(reinterpret_cast<const QRgb*>(img.constScanLine(y))[x], ref) <= tol;
    };
    if (contiguous)
        return flood(img.size(), seed, false, ok);
    QImage m = emptyMask(img.size());
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            if (ok(x, y))
                m.scanLine(y)[x] = 255;
    return m;
}

QImage objectAt(const QImage& image, QPoint seed, int alphaThreshold)
{
    const QImage img = argb(image);
    auto opaque = [&](int x, int y) {
        return qAlpha(reinterpret_cast<const QRgb*>(img.constScanLine(y))[x]) > alphaThreshold;
    };
    if (inside(img.size(), seed.x(), seed.y()) && !opaque(seed.x(), seed.y())) {
        // Find the nearest opaque pixel close to the click.
        int best = std::numeric_limits<int>::max();
        QPoint found(-1, -1);
        for (int dy = -6; dy <= 6; ++dy)
            for (int dx = -6; dx <= 6; ++dx) {
                const int x = seed.x() + dx, y = seed.y() + dy;
                if (inside(img.size(), x, y) && opaque(x, y) && dx * dx + dy * dy < best) {
                    best = dx * dx + dy * dy;
                    found = QPoint(x, y);
                }
            }
        if (found.x() < 0)
            return emptyMask(img.size());
        seed = found;
    }
    return flood(img.size(), seed, true, opaque);
}

QImage combine(const QImage& base, const QImage& m, Combine how)
{
    if (how == Combine::Replace || base.isNull() || base.size() != m.size())
        return m.copy();
    QImage out = base.copy();
    for (int y = 0; y < out.height(); ++y) {
        uchar* o = out.scanLine(y);
        const uchar* s = m.constScanLine(y);
        for (int x = 0; x < out.width(); ++x) {
            switch (how) {
            case Combine::Add: o[x] = std::max(o[x], s[x]); break;
            case Combine::Subtract: o[x] = uchar(o[x] * (255 - s[x]) / 255); break;
            case Combine::Intersect: o[x] = std::min(o[x], s[x]); break;
            case Combine::Replace: break;
            }
        }
    }
    return out;
}

QImage invert(const QImage& m)
{
    QImage out = m.copy();
    for (int y = 0; y < out.height(); ++y) {
        uchar* o = out.scanLine(y);
        for (int x = 0; x < out.width(); ++x)
            o[x] = uchar(255 - o[x]);
    }
    return out;
}

QImage grow(const QImage& m, int px)
{
    QImage cur = m.copy();
    const bool dilate = px > 0;
    for (int step = 0; step < std::abs(px); ++step) {
        QImage next = cur.copy();
        for (int y = 0; y < cur.height(); ++y) {
            uchar* o = next.scanLine(y);
            for (int x = 0; x < cur.width(); ++x) {
                uchar v = cur.constScanLine(y)[x];
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int xx = x + dx, yy = y + dy;
                        // Outside the image counts as unselected (so shrinking pulls in from the edge).
                        const uchar n = inside(cur.size(), xx, yy) ? cur.constScanLine(yy)[xx] : 0;
                        v = dilate ? std::max(v, n) : std::min(v, n);
                    }
                o[x] = v;
            }
        }
        cur = next;
    }
    return cur;
}

QImage feather(const QImage& m, qreal px)
{
    if (px <= 0)
        return m.copy();
    QImage a(m.size(), QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < m.height(); ++y) {
        auto* d = reinterpret_cast<QRgb*>(a.scanLine(y));
        const uchar* s = m.constScanLine(y);
        for (int x = 0; x < m.width(); ++x)
            d[x] = qRgba(s[x], s[x], s[x], s[x]);
    }
    fx::gaussianBlur(a, px / 2.0);
    QImage out = emptyMask(m.size());
    for (int y = 0; y < m.height(); ++y) {
        const auto* s = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        uchar* o = out.scanLine(y);
        for (int x = 0; x < m.width(); ++x)
            o[x] = uchar(qAlpha(s[x]));
    }
    return out;
}

QRect bounds(const QImage& m)
{
    int x0 = m.width(), y0 = m.height(), x1 = -1, y1 = -1;
    for (int y = 0; y < m.height(); ++y) {
        const uchar* s = m.constScanLine(y);
        for (int x = 0; x < m.width(); ++x)
            if (s[x]) {
                x0 = std::min(x0, x); x1 = std::max(x1, x);
                y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
    }
    return x1 < 0 ? QRect() : QRect(QPoint(x0, y0), QPoint(x1, y1));
}

bool isEmpty(const QImage& m) { return bounds(m).isNull(); }

QImage extract(const QImage& image, const QImage& m, bool trim, int padding)
{
    const QImage img = argb(image);
    QImage full(img.size(), QImage::Format_ARGB32);
    for (int y = 0; y < img.height(); ++y) {
        const auto* s = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        const uchar* k = m.size() == img.size() ? m.constScanLine(y) : nullptr;
        auto* d = reinterpret_cast<QRgb*>(full.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const int a = k ? qAlpha(s[x]) * k[x] / 255 : 0;
            d[x] = qRgba(qRed(s[x]), qGreen(s[x]), qBlue(s[x]), a);
        }
    }
    if (!trim)
        return full;
    const QRect b = bounds(m);
    if (b.isNull())
        return QImage();
    const int pad = std::max(0, padding);
    QImage out(b.size() + QSize(2 * pad, 2 * pad), QImage::Format_ARGB32);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.drawImage(QPoint(pad, pad), full, b);
    p.end();
    return out;
}

// ---------------------------------------------------------------- magnetic edges

EdgeMap::EdgeMap(const QImage& image)
{
    const QImage img = argb(image);
    m_w = img.width();
    m_h = img.height();
    if (m_w == 0 || m_h == 0) {
        m_w = m_h = 0;
        return;
    }
    // Luminance over a mid grey (so colour edges against transparency count) plus alpha.
    std::vector<float> lum(size_t(m_w) * m_h), alpha(size_t(m_w) * m_h);
    for (int y = 0; y < m_h; ++y) {
        const auto* s = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < m_w; ++x) {
            const float a = qAlpha(s[x]) / 255.0f;
            const float l = (0.299f * qRed(s[x]) + 0.587f * qGreen(s[x]) + 0.114f * qBlue(s[x])) / 255.0f;
            lum[size_t(y) * m_w + x] = l * a + 0.5f * (1 - a);
            alpha[size_t(y) * m_w + x] = a;
        }
    }
    auto at = [&](const std::vector<float>& v, int x, int y) {
        return v[size_t(std::clamp(y, 0, m_h - 1)) * m_w + std::clamp(x, 0, m_w - 1)];
    };
    auto sobel = [&](const std::vector<float>& v, int x, int y) {
        const float gx = at(v, x + 1, y - 1) + 2 * at(v, x + 1, y) + at(v, x + 1, y + 1) -
                         at(v, x - 1, y - 1) - 2 * at(v, x - 1, y) - at(v, x - 1, y + 1);
        const float gy = at(v, x - 1, y + 1) + 2 * at(v, x, y + 1) + at(v, x + 1, y + 1) -
                         at(v, x - 1, y - 1) - 2 * at(v, x, y - 1) - at(v, x + 1, y - 1);
        return std::sqrt(gx * gx + gy * gy);
    };
    m_edge.resize(m_w * m_h);
    float mx = 0;
    for (int y = 0; y < m_h; ++y)
        for (int x = 0; x < m_w; ++x) {
            const float g = std::max(sobel(lum, x, y), sobel(alpha, x, y));
            m_edge[y * m_w + x] = g;
            mx = std::max(mx, g);
        }
    if (mx > 0)
        for (float& g : m_edge)
            g /= mx;
}

float EdgeMap::edgeStrength(QPoint p) const
{
    if (p.x() < 0 || p.y() < 0 || p.x() >= m_w || p.y() >= m_h)
        return 0;
    return m_edge[p.y() * m_w + p.x()];
}

QPoint EdgeMap::snap(QPoint p, int radius) const
{
    QPoint best = p;
    float strongest = edgeStrength(p);
    for (int dy = -radius; dy <= radius; ++dy)
        for (int dx = -radius; dx <= radius; ++dx) {
            if (dx * dx + dy * dy > radius * radius)
                continue;
            const QPoint q(p.x() + dx, p.y() + dy);
            // Prefer nearer pixels when strengths are close.
            const float s = edgeStrength(q) - 0.01f * std::sqrt(float(dx * dx + dy * dy));
            if (s > strongest + 1e-4f) {
                strongest = s;
                best = q;
            }
        }
    return best;
}

QVector<QPoint> EdgeMap::path(QPoint a, QPoint b) const
{
    QVector<QPoint> out;
    if (isNull())
        return out;
    auto clampPt = [&](QPoint p) { return QPoint(std::clamp(p.x(), 0, m_w - 1), std::clamp(p.y(), 0, m_h - 1)); };
    a = clampPt(a);
    b = clampPt(b);
    if (a == b)
        return {a};
    // Search a box around both points with some room to go round corners.
    const int margin = std::max(24, int(std::hypot(a.x() - b.x(), a.y() - b.y()) / 2));
    const QRect box = QRect(a, b).normalized().adjusted(-margin, -margin, margin, margin)
                          .intersected(QRect(0, 0, m_w, m_h));
    const int bw = box.width(), bh = box.height();
    auto idx = [&](int x, int y) { return (y - box.top()) * bw + (x - box.left()); };
    std::vector<float> dist(size_t(bw) * bh, std::numeric_limits<float>::infinity());
    std::vector<int> prev(size_t(bw) * bh, -1);
    using Node = std::pair<float, int>;
    std::priority_queue<Node, std::vector<Node>, std::greater<Node>> q;
    dist[idx(a.x(), a.y())] = 0;
    q.push({0.f, idx(a.x(), a.y())});
    const int target = idx(b.x(), b.y());
    while (!q.empty()) {
        const auto [d, i] = q.top();
        q.pop();
        if (d > dist[i])
            continue;
        if (i == target)
            break;
        const int x = box.left() + i % bw, y = box.top() + i / bw;
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                if (!dx && !dy)
                    continue;
                const int nx = x + dx, ny = y + dy;
                if (!box.contains(nx, ny))
                    continue;
                // Cheap along strong edges, expensive across flat areas.
                const float step = (dx && dy) ? 1.41421f : 1.0f;
                const float cost = step * (0.05f + 1.0f - m_edge[ny * m_w + nx]);
                const int j = idx(nx, ny);
                if (d + cost < dist[j]) {
                    dist[j] = d + cost;
                    prev[j] = i;
                    q.push({dist[j], j});
                }
            }
    }
    for (int i = target; i >= 0; i = prev[i]) {
        out.push_back(QPoint(box.left() + i % bw, box.top() + i / bw));
        if (i == idx(a.x(), a.y()))
            break;
    }
    std::reverse(out.begin(), out.end());
    if (out.isEmpty() || out.first() != a)
        return {a, b}; // unreachable (should not happen): straight line
    return out;
}

} // namespace bd::sel
