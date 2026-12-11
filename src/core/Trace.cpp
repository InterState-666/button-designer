#include "core/Trace.h"

#include <QHash>
#include <QPolygonF>
#include <QStringList>
#include <QVector>
#include <algorithm>
#include <cmath>
#include <deque>

namespace bd {

namespace {

using Loop = QVector<QPointF>;

qreal signedArea(const Loop& l)
{
    qreal a = 0;
    for (int i = 0, n = int(l.size()); i < n; ++i) {
        const QPointF& p = l[i];
        const QPointF& q = l[(i + 1) % n];
        a += p.x() * q.y() - q.x() * p.y();
    }
    return a / 2.0;
}

qreal distToSegment(QPointF p, QPointF a, QPointF b)
{
    const QPointF d = b - a;
    const qreal len2 = d.x() * d.x() + d.y() * d.y();
    if (len2 <= 1e-12)
        return std::hypot(p.x() - a.x(), p.y() - a.y());
    const qreal t = std::clamp(((p.x() - a.x()) * d.x() + (p.y() - a.y()) * d.y()) / len2, 0.0, 1.0);
    return std::hypot(p.x() - (a.x() + t * d.x()), p.y() - (a.y() + t * d.y()));
}

void douglasPeucker(const Loop& pts, int i0, int i1, qreal tol, QVector<bool>& keep)
{
    if (i1 <= i0 + 1)
        return;
    qreal worst = -1;
    int at = -1;
    for (int i = i0 + 1; i < i1; ++i) {
        const qreal d = distToSegment(pts[i], pts[i0], pts[i1]);
        if (d > worst) { worst = d; at = i; }
    }
    if (worst > tol) {
        keep[at] = true;
        douglasPeucker(pts, i0, at, tol, keep);
        douglasPeucker(pts, at, i1, tol, keep);
    }
}

// Closed-loop simplification: split at the point farthest from the first, simplify both halves.
Loop simplifyLoop(const Loop& l, qreal tol)
{
    const int n = int(l.size());
    if (n < 5 || tol <= 0)
        return l;
    int far = 0;
    qreal best = -1;
    for (int i = 1; i < n; ++i) {
        const qreal d = std::hypot(l[i].x() - l[0].x(), l[i].y() - l[0].y());
        if (d > best) { best = d; far = i; }
    }
    Loop ext = l;
    ext.push_back(l[0]);
    QVector<bool> keep(ext.size(), false);
    keep[0] = keep[far] = keep[n] = true;
    douglasPeucker(ext, 0, far, tol, keep);
    douglasPeucker(ext, far, n, tol, keep);
    Loop out;
    for (int i = 0; i < n; ++i)
        if (keep[i])
            out.push_back(ext[i]);
    return out.size() >= 4 ? out : l;
}

// Taubin smoothing (shrink-free Laplacian) on a closed loop.
Loop smoothLoop(Loop l, qreal amount)
{
    const int n = int(l.size());
    const int passes = int(std::round(std::clamp<qreal>(amount, 0, 100) / 100.0 * 12));
    if (n < 5 || passes <= 0)
        return l;
    Loop t(n);
    for (int k = 0; k < passes; ++k)
        for (qreal f : {0.5, -0.53}) {
            for (int i = 0; i < n; ++i) {
                const QPointF avg = (l[(i + n - 1) % n] + l[(i + 1) % n]) / 2.0;
                t[i] = l[i] + f * (avg - l[i]);
            }
            std::swap(l, t);
        }
    return l;
}

QString num(qreal v)
{
    QString s = QString::number(v, 'f', 2);
    while (s.contains(QLatin1Char('.')) && (s.endsWith(QLatin1Char('0')) || s.endsWith(QLatin1Char('.'))))
        s.chop(1);
    return s == QLatin1String("-0") ? QStringLiteral("0") : s;
}

QString pt(QPointF p) { return num(p.x()) + QLatin1Char(' ') + num(p.y()); }

QString loopPath(const Loop& l, bool smooth)
{
    const int n = int(l.size());
    QStringList parts;
    parts << QStringLiteral("M") + pt(l[0]);
    if (!smooth || n < 4) {
        for (int i = 1; i < n; ++i)
            parts << QStringLiteral("L") + pt(l[i]);
    } else {
        // Closed Catmull-Rom spline through the points, written as cubic Béziers.
        for (int i = 0; i < n; ++i) {
            const QPointF p0 = l[(i + n - 1) % n], p1 = l[i], p2 = l[(i + 1) % n], p3 = l[(i + 2) % n];
            const QPointF c1 = p1 + (p2 - p0) / 6.0, c2 = p2 - (p3 - p1) / 6.0;
            parts << QStringLiteral("C") + pt(c1) + QLatin1Char(' ') + pt(c2) + QLatin1Char(' ') + pt(p2);
        }
    }
    parts << QStringLiteral("Z");
    return parts.join(QLatin1Char(' '));
}

// Alpha sampled at pixel centres, lightly blurred (1-2-1 kernel), with a 1-sample empty border.
QVector<float> alphaField(const QImage& img, int& W, int& H)
{
    const int w = img.width(), h = img.height();
    W = w + 2;
    H = h + 2;
    QVector<float> a(W * H, 0.f), t(W * H, 0.f);
    for (int y = 0; y < h; ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < w; ++x)
            a[(y + 1) * W + x + 1] = float(qAlpha(row[x]));
    }
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const float l = x > 0 ? a[y * W + x - 1] : 0.f, r = x < W - 1 ? a[y * W + x + 1] : 0.f;
            t[y * W + x] = (l + 2 * a[y * W + x] + r) / 4.f;
        }
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const float u = y > 0 ? t[(y - 1) * W + x] : 0.f, d = y < H - 1 ? t[(y + 1) * W + x] : 0.f;
            a[y * W + x] = (u + 2 * t[y * W + x] + d) / 4.f;
        }
    // Keep the outermost samples empty so every contour closes.
    for (int x = 0; x < W; ++x) a[x] = a[(H - 1) * W + x] = 0.f;
    for (int y = 0; y < H; ++y) a[y * W] = a[y * W + W - 1] = 0.f;
    return a;
}

// Marching squares: closed contour loops of the field at `level`, in image coordinates.
QVector<Loop> contours(const QVector<float>& a, int W, int H, float level)
{
    auto v = [&](int x, int y) { return a[y * W + x]; };
    // Edge ids: horizontal edge from sample (x,y) to (x+1,y) = 2*(y*W+x); vertical to (x,y+1) = +1.
    auto hEdge = [&](int x, int y) { return 2 * (y * W + x); };
    auto vEdge = [&](int x, int y) { return 2 * (y * W + x) + 1; };
    auto edgePoint = [&](int e) {
        const int idx = e / 2, x = idx % W, y = idx / W;
        const bool horiz = (e % 2) == 0;
        const float v0 = v(x, y), v1 = horiz ? v(x + 1, y) : v(x, y + 1);
        const qreal t = std::clamp<qreal>((level - v0) / (v1 - v0), 0.0, 1.0);
        // Sample (x,y) sits at pixel centre (x - 1 + 0.5, y - 1 + 0.5) because of the border.
        const QPointF p0(x - 0.5, y - 0.5);
        return horiz ? p0 + QPointF(t, 0) : p0 + QPointF(0, t);
    };
    QHash<int, QVector<int>> links;
    auto seg = [&](int e1, int e2) {
        links[e1].push_back(e2);
        links[e2].push_back(e1);
    };
    for (int y = 0; y < H - 1; ++y)
        for (int x = 0; x < W - 1; ++x) {
            const bool tl = v(x, y) > level, tr = v(x + 1, y) > level;
            const bool br = v(x + 1, y + 1) > level, bl = v(x, y + 1) > level;
            const int c = (tl ? 8 : 0) | (tr ? 4 : 0) | (br ? 2 : 0) | (bl ? 1 : 0);
            if (c == 0 || c == 15)
                continue;
            const int top = hEdge(x, y), bottom = hEdge(x, y + 1), left = vEdge(x, y), right = vEdge(x + 1, y);
            const bool centre = (v(x, y) + v(x + 1, y) + v(x + 1, y + 1) + v(x, y + 1)) / 4.f > level;
            switch (c) {
            case 1: case 14: seg(left, bottom); break;
            case 2: case 13: seg(bottom, right); break;
            case 3: case 12: seg(left, right); break;
            case 4: case 11: seg(top, right); break;
            case 6: case 9: seg(top, bottom); break;
            case 7: case 8: seg(left, top); break;
            case 5: // tr and bl inside
                if (centre) { seg(left, top); seg(bottom, right); } else { seg(top, right); seg(left, bottom); }
                break;
            case 10: // tl and br inside
                if (centre) { seg(top, right); seg(left, bottom); } else { seg(left, top); seg(bottom, right); }
                break;
            }
        }
    QVector<Loop> loops;
    QHash<int, bool> used;
    for (auto it = links.cbegin(); it != links.cend(); ++it) {
        const int start = it.key();
        if (used.value(start))
            continue;
        Loop loop;
        int prev = -1, cur = start;
        while (true) {
            used[cur] = true;
            loop.push_back(edgePoint(cur));
            const QVector<int>& n = links[cur];
            int next = -1;
            for (int e : n)
                if (e != prev && !used.value(e)) { next = e; break; }
            if (next < 0)
                break;
            prev = cur;
            cur = next;
        }
        if (loop.size() >= 3)
            loops.push_back(loop);
    }
    return loops;
}

} // namespace

TraceResult traceOutline(const QImage& image, const TraceOptions& o)
{
    TraceResult res;
    const QImage img = image.convertToFormat(QImage::Format_ARGB32);
    if (img.width() == 0 || img.height() == 0)
        return res;
    int W = 0, H = 0;
    const QVector<float> field = alphaField(img, W, H);
    const QVector<Loop> raw = contours(field, W, H, float(std::clamp(o.alphaThreshold, 1, 254)));

    // Nesting depth decides outline (even) or hole (odd).
    struct Item { Loop loop; qreal area; int depth; };
    QVector<Item> items;
    for (const Loop& l : raw) {
        const qreal a = std::abs(signedArea(l));
        if (a > 0.5)
            items.push_back({l, a, 0});
    }
    for (Item& it : items) {
        const QPointF probe = it.loop[0];
        for (const Item& other : items)
            if (&other != &it && other.area > it.area && QPolygonF(other.loop).containsPoint(probe, Qt::OddEvenFill))
                ++it.depth;
    }

    QStringList paths;
    QRectF bounds;
    int count = 0;
    for (const Item& it : items) {
        const bool hole = it.depth % 2 == 1;
        if (!hole && it.area < o.minArea)
            continue; // speck
        if (hole && (!o.keepHoles || (o.fillPinholes && it.area < o.minHoleArea)))
            continue; // filled in
        if (!hole && it.depth > 0 && !o.keepHoles)
            continue; // an island inside a hole that was filled
        Loop l = smoothLoop(it.loop, o.edgeSmoothing);
        l = simplifyLoop(l, std::max<qreal>(0.05, o.simplify));
        // Outlines clockwise on screen (positive area, y down), holes the other way (winding fill).
        if ((signedArea(l) > 0) == hole)
            std::reverse(l.begin(), l.end());
        paths << loopPath(l, o.smooth);
        if (!hole)
            bounds = bounds.united(QPolygonF(l).boundingRect());
        ++count;
    }
    res.pathData = paths.join(QLatin1Char(' '));
    res.bounds = bounds;
    res.loops = count;
    return res;
}

QImage cleanEdges(const QImage& image, int minSpeck, int bleed)
{
    QImage img = image.convertToFormat(QImage::Format_ARGB32);
    const int w = img.width(), h = img.height();
    if (w == 0 || h == 0)
        return img;
    auto px = [&](int x, int y) -> QRgb& { return reinterpret_cast<QRgb*>(img.scanLine(y))[x]; };

    // 1. Remove specks: 8-connected islands of visible pixels smaller than minSpeck.
    if (minSpeck > 0) {
        QVector<int> label(w * h, 0);
        int next = 0;
        for (int sy = 0; sy < h; ++sy)
            for (int sx = 0; sx < w; ++sx) {
                if (label[sy * w + sx] || qAlpha(px(sx, sy)) <= 16)
                    continue;
                ++next;
                QVector<int> members;
                std::deque<int> q{sy * w + sx};
                label[sy * w + sx] = next;
                while (!q.empty()) {
                    const int i = q.front();
                    q.pop_front();
                    members.push_back(i);
                    const int x = i % w, y = i / w;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx) {
                            const int nx = x + dx, ny = y + dy;
                            if (nx < 0 || ny < 0 || nx >= w || ny >= h || label[ny * w + nx] ||
                                qAlpha(px(nx, ny)) <= 16)
                                continue;
                            label[ny * w + nx] = next;
                            q.push_back(ny * w + nx);
                        }
                }
                if (members.size() < minSpeck)
                    for (int i : members)
                        px(i % w, i / w) = 0;
            }
    }

    // 2. Defringe: partly transparent pixels (and, with bleed, transparent ones nearby) take the
    //    colour of the nearest solid pixel, found by growing outwards from the solid area.
    const int solidAlpha = 230;
    QVector<int> src(w * h, -1);
    std::deque<int> q;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (qAlpha(px(x, y)) >= solidAlpha) {
                src[y * w + x] = y * w + x;
                q.push_back(y * w + x);
            }
    QVector<int> dist(w * h, 0);
    const int reach = 3 + std::max(0, bleed);
    while (!q.empty()) {
        const int i = q.front();
        q.pop_front();
        if (dist[i] >= reach)
            continue;
        const int x = i % w, y = i / w;
        for (int k = 0; k < 4; ++k) {
            const int nx = x + (k == 0) - (k == 1), ny = y + (k == 2) - (k == 3);
            if (nx < 0 || ny < 0 || nx >= w || ny >= h || src[ny * w + nx] >= 0)
                continue;
            src[ny * w + nx] = src[i];
            dist[ny * w + nx] = dist[i] + 1;
            q.push_back(ny * w + nx);
        }
    }
    const QImage before = img.copy();
    for (int i = 0; i < w * h; ++i) {
        if (src[i] < 0 || src[i] == i)
            continue;
        const QRgb s = reinterpret_cast<const QRgb*>(before.constScanLine(src[i] / w))[src[i] % w];
        QRgb& d = px(i % w, i / w);
        const int a = qAlpha(d);
        if (a == 0 && dist[i] > bleed)
            continue;
        d = qRgba(qRed(s), qGreen(s), qBlue(s), a);
    }
    return img;
}

} // namespace bd
