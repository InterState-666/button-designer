#include "core/Filmstrip.h"

#include <QJsonArray>
#include <QPainter>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace bd {

StripInfo detectStrip(const QImage& img)
{
    StripInfo s;
    const int w = img.width(), h = img.height();
    if (w <= 0 || h <= 0)
        return s;
    if (h >= w) {
        s.layout = SheetLayout::Vertical;
        if (h % w == 0) { s.frames = h / w; return s; }
    } else {
        s.layout = SheetLayout::Horizontal;
        if (w % h == 0) { s.frames = w / h; return s; }
    }
    // Otherwise look for the frame length at which the strip best repeats itself:
    // neighbouring frames of a control look alike, half-frames do not.
    const bool vert = s.layout == SheetLayout::Vertical;
    const int len = vert ? h : w;
    const QImage g = img.convertToFormat(QImage::Format_ARGB32);
    auto sample = [&](int along, int across) {
        const QRgb px = vert ? g.pixel(across, along) : g.pixel(along, across);
        return (qGray(px) * qAlpha(px)) / 255 + qAlpha(px);
    };
    const int crossLen = vert ? w : h;
    const int stepA = std::max(1, len / 2048), stepC = std::max(1, crossLen / 32);
    qreal best = 1e18;
    s.frames = 1;
    for (int n = 2; n <= 1024 && n <= len; ++n) {
        if (len % n)
            continue;
        const int p = len / n;
        // Frames thinner than a fifth of the strip's width are implausible, and tiny shifts
        // always look alike, so stop there.
        if (p < std::max(4, crossLen / 5))
            break;
        double diff = 0;
        long count = 0;
        for (int a0 = 0; a0 + p < len; a0 += stepA)
            for (int c = 0; c < crossLen; c += stepC) {
                diff += std::abs(sample(a0, c) - sample(a0 + p, c));
                ++count;
            }
        const qreal score = count ? diff / count : 1e18;
        if (score < best * 0.98) { // prefer fewer frames unless clearly better
            best = score;
            s.frames = n;
        }
    }
    return s;
}

QVector<QImage> sliceStrip(const QImage& img, const StripInfo& info)
{
    QVector<QImage> out;
    const int n = std::max(1, info.frames);
    int cols = 1, rows = 1;
    switch (info.layout) {
    case SheetLayout::Vertical: rows = n; break;
    case SheetLayout::Horizontal: cols = n; break;
    case SheetLayout::Grid:
        cols = std::max(1, info.columns);
        rows = (n + cols - 1) / cols;
        break;
    }
    const int fw = img.width() / cols, fh = img.height() / rows;
    const QImage src = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (int i = 0; i < n; ++i)
        out.push_back(src.copy((i % cols) * fw, (i / cols) * fh, fw, fh));
    return out;
}

QVector<QImage> resampleFrames(const QVector<QImage>& frames, int count, bool blend)
{
    QVector<QImage> out;
    const int n = frames.size();
    if (n == 0 || count < 1)
        return out;
    for (int j = 0; j < count; ++j) {
        // (N-1)/(M-1) keeps the first and last frames on the ends.
        const qreal x = count == 1 ? 0 : qreal(j) * (n - 1) / (count - 1);
        const int i0 = int(std::floor(x)), i1 = std::min(n - 1, i0 + 1);
        const qreal f = x - i0;
        if (!blend) {
            out.push_back(frames[int(std::lround(x))]);
            continue;
        }
        if (f < 0.001 || i0 == i1) {
            out.push_back(frames[i0]);
            continue;
        }
        QImage a = frames[i0].convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QImage b = frames[i1].convertToFormat(QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < a.height(); ++y) {
            auto* pa = reinterpret_cast<QRgb*>(a.scanLine(y));
            const auto* pb = reinterpret_cast<const QRgb*>(b.constScanLine(y));
            for (int xx = 0; xx < a.width(); ++xx) {
                auto lerp = [f](int u, int v) { return int(std::lround(u + (v - u) * f)); };
                pa[xx] = qRgba(lerp(qRed(pa[xx]), qRed(pb[xx])), lerp(qGreen(pa[xx]), qGreen(pb[xx])),
                               lerp(qBlue(pa[xx]), qBlue(pb[xx])), lerp(qAlpha(pa[xx]), qAlpha(pb[xx])));
            }
        }
        out.push_back(a);
    }
    return out;
}

SpriteSheet assembleSheet(const QVector<QImage>& frames, const SheetOptions& o)
{
    SpriteSheet out;
    if (frames.isEmpty())
        return out;
    QSize fs;
    for (const QImage& f : frames)
        fs = fs.expandedTo(f.size());
    const int n = frames.size();
    const int gap = o.gap;
    int cols = 1, rows = 1;
    switch (o.layout) {
    case SheetLayout::Horizontal: cols = n; break;
    case SheetLayout::Vertical: rows = n; break;
    case SheetLayout::Grid:
        cols = o.columns > 0 ? std::min(o.columns, n) : int(std::ceil(std::sqrt(double(n))));
        rows = (n + cols - 1) / cols;
        break;
    }
    out.image = QImage(QSize(cols * fs.width() + (cols - 1) * gap, rows * fs.height() + (rows - 1) * gap),
                       QImage::Format_ARGB32_Premultiplied);
    out.image.fill(Qt::transparent);
    QPainter p(&out.image);
    QJsonArray list;
    for (int i = 0; i < n; ++i) {
        const QPoint at((i % cols) * (fs.width() + gap), (i / cols) * (fs.height() + gap));
        QImage f = frames[i];
        f.setDevicePixelRatio(1.0);
        p.drawImage(at + QPoint((fs.width() - f.width()) / 2, (fs.height() - f.height()) / 2), f);
        list.append(QJsonObject{{"index", i}, {"x", at.x()}, {"y", at.y()}, {"w", fs.width()}, {"h", fs.height()}});
    }
    p.end();
    out.meta = QJsonObject{{"generator", "Button Designer"}, {"layout", layoutName(o.layout)},
                           {"frameCount", n}, {"frameWidth", fs.width()}, {"frameHeight", fs.height()},
                           {"columns", cols}, {"rows", rows}, {"gap", gap}, {"frames", list}};
    return out;
}

// ---------------------------------------------------------------- tween

namespace {
struct Moments {
    qreal mass = 0, cx = 0, cy = 0, mu20 = 0, mu02 = 0, mu11 = 0;
};
Moments moments(const QImage& img)
{
    Moments m;
    const QImage a = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    double s = 0, sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0;
    for (int y = 0; y < a.height(); ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            const double w = qAlpha(row[x]) / 255.0;
            if (w <= 0) continue;
            s += w; sx += w * x; sy += w * y; sxx += w * x * x; syy += w * y * y; sxy += w * x * y;
        }
    }
    if (s <= 0)
        return m;
    m.mass = s;
    m.cx = sx / s; m.cy = sy / s;
    m.mu20 = sxx / s - m.cx * m.cx;
    m.mu02 = syy / s - m.cy * m.cy;
    m.mu11 = sxy / s - m.cx * m.cy;
    return m;
}
qreal orientation(const Moments& m) { return 0.5 * std::atan2(2 * m.mu11, m.mu20 - m.mu02); }
bool elongated(const Moments& m)
{
    const qreal common = std::sqrt(std::pow(m.mu20 - m.mu02, 2) + 4 * m.mu11 * m.mu11);
    return common > 0.08 * (m.mu20 + m.mu02);
}

QTransform motionAt(const Motion& m, QPointF c, qreal t)
{
    QTransform tr;
    tr.translate(c.x() + m.dx * t, c.y() + m.dy * t);
    tr.rotate(m.rotation * t);
    const qreal k = 1 + (m.scale - 1) * t;
    tr.scale(k, k);
    tr.translate(-c.x(), -c.y());
    return tr;
}
} // namespace

Motion detectMotion(const QImage& a, const QImage& b)
{
    Motion mo;
    const Moments ma = moments(a), mb = moments(b);
    if (ma.mass <= 0 || mb.mass <= 0)
        return mo;
    mo.dx = mb.cx - ma.cx;
    mo.dy = mb.cy - ma.cy;
    mo.scale = std::sqrt(mb.mass / ma.mass);
    if (elongated(ma) && elongated(mb)) {
        qreal d = qRadiansToDegrees(orientation(mb) - orientation(ma));
        while (d > 90) d -= 180;
        while (d < -90) d += 180;
        mo.rotation = d;
    }
    return mo;
}

QVector<QImage> tweenImages(const QImage& a0, const QImage& b0, const Motion& m, const TweenOptions& o)
{
    QVector<QImage> out;
    const QImage a = a0.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const QImage b = b0.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const Moments ma = moments(a);
    const QPointF c = ma.mass > 0 ? QPointF(ma.cx, ma.cy) : QRectF(a.rect()).center();

    // A canvas big enough for every in-between position.
    QRectF bounds = QRectF(a.rect()).united(QRectF(b.rect()));
    for (int i = 0; i <= 20; ++i)
        bounds = bounds.united(motionAt(m, c, i / 20.0).mapRect(QRectF(a.rect())));
    const QPointF origin = -bounds.topLeft();
    const QSize size(int(std::ceil(bounds.width())), int(std::ceil(bounds.height())));
    const QTransform full = motionAt(m, c, 1.0);
    const QTransform fullInv = full.inverted();

    const int n = std::max(2, o.frames);
    for (int i = 0; i < n; ++i) {
        const qreal t = applyEasing(o.easing, qreal(i) / (n - 1));
        QImage f(size, QImage::Format_ARGB32_Premultiplied);
        f.fill(Qt::transparent);
        QPainter p(&f);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        p.translate(origin);
        const QTransform base = p.transform();
        const QTransform at = motionAt(m, c, t);
        if (!o.crossfade) {
            p.setTransform(at * base);
            p.drawImage(0, 0, a);
        } else {
            p.setTransform(at * base);
            p.setOpacity(1 - t);
            p.drawImage(0, 0, a);
            // b, carried back along the same path so the two meet in the middle.
            p.setTransform(fullInv * at * base);
            p.setOpacity(t);
            // Plus keeps full opacity where the two images overlap, instead of a mid-fade dip.
            p.setCompositionMode(QPainter::CompositionMode_Plus);
            p.drawImage(0, 0, b);
        }
        p.end();
        out.push_back(f);
    }
    return out;
}

} // namespace bd
