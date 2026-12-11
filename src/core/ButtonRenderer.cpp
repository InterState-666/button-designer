#include "core/ButtonRenderer.h"
#include "core/SvgPath.h"
#include "core/ImageEffects.h"

#include <QCache>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QDateTime>
#include <QFont>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPathStroker>
#include <QPolygonF>
#include <QVector>
#include <QRadialGradient>
#include <QStringList>
#include <QSvgRenderer>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace bd {

namespace {

// ---------------------------------------------------------------- helpers

QColor withOpacity(QColor c, qreal percent)
{
    c.setAlphaF(float(c.alphaF() * std::clamp<qreal>(percent, 0, 100) / 100.0));
    return c;
}

QFont makeFont(const TextStyle& t)
{
    QFont f(t.fontFamily);
    f.setPixelSize(std::max(1, int(std::lround(t.size))));
    f.setBold(t.bold);
    f.setItalic(t.italic);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

struct TextBlock {
    QPainterPath path; // origin at the block's top-left
    QSizeF size;
};

TextBlock buildText(const TextStyle& t)
{
    TextBlock b;
    if (t.text.isEmpty())
        return b;
    const QFont font = makeFont(t);
    const QFontMetricsF fm(font);
    const QStringList lines = t.text.split(QLatin1Char('\n'));
    qreal width = 0;
    for (const QString& line : lines)
        width = std::max(width, fm.horizontalAdvance(line));
    for (int i = 0; i < lines.size(); ++i) {
        const qreal x = (width - fm.horizontalAdvance(lines[i])) / 2.0;
        const qreal baseline = fm.ascent() + i * fm.lineSpacing();
        b.path.addText(x, baseline, font, lines[i]);
    }
    b.size = QSizeF(width, fm.height() + (lines.size() - 1) * fm.lineSpacing());
    return b;
}

qreal iconPixelSize(const ButtonStyle& s)
{
    return s.icon.svgPath.isEmpty() ? 0.0 : s.text.size * s.icon.sizePercent / 100.0;
}

qreal effectiveRadius(const QRectF& r, const ShapeStyle& shape)
{
    const qreal maxR = std::min(r.width(), r.height()) / 2.0;
    return shape.pill ? maxR : std::clamp<qreal>(shape.radius, 0, maxR);
}

QPainterPath roundedPath(const QRectF& r, qreal radius)
{
    QPainterPath p;
    if (radius <= 0)
        p.addRect(r);
    else
        p.addRoundedRect(r, radius, radius);
    return p;
}

// Unit-space outline of a polygon shape, before it is stretched to the button rect.
QVector<QPointF> unitPolygon(ShapeType type)
{
    auto regular = [](int n, qreal startDeg) {
        QVector<QPointF> pts;
        for (int i = 0; i < n; ++i) {
            const qreal a = qDegreesToRadians(startDeg + 360.0 * i / n);
            pts << QPointF(std::cos(a), std::sin(a));
        }
        return pts;
    };
    switch (type) {
    case ShapeType::Triangle: return regular(3, -90);
    case ShapeType::Diamond: return regular(4, -90);
    case ShapeType::Pentagon: return regular(5, -90);
    case ShapeType::Hexagon: return regular(6, 0);      // points left and right
    case ShapeType::Octagon: return regular(8, 22.5);   // flat top and bottom
    case ShapeType::Star: {
        QVector<QPointF> pts;
        for (int i = 0; i < 10; ++i) {
            const qreal a = qDegreesToRadians(-90.0 + 36.0 * i);
            const qreal r = (i % 2) ? 0.48 : 1.0;
            pts << QPointF(r * std::cos(a), r * std::sin(a));
        }
        return pts;
    }
    default: return {};
    }
}

// Stretches unit points so their bounding box fills rect.
QVector<QPointF> fitToRect(const QVector<QPointF>& unit, const QRectF& rect)
{
    QRectF bb = QPolygonF(unit).boundingRect();
    QVector<QPointF> out;
    for (const QPointF& p : unit)
        out << QPointF(rect.left() + (p.x() - bb.left()) / bb.width() * rect.width(),
                       rect.top() + (p.y() - bb.top()) / bb.height() * rect.height());
    return out;
}

// Polygon with each corner rounded by cutting back up to `radius` along both edges.
QPainterPath roundedPolygon(const QVector<QPointF>& pts, qreal radius)
{
    QPainterPath path;
    const int n = pts.size();
    if (n < 3)
        return path;
    if (radius <= 0) {
        path.addPolygon(QPolygonF(pts));
        path.closeSubpath();
        return path;
    }
    for (int i = 0; i < n; ++i) {
        const QPointF v = pts[i], prev = pts[(i + n - 1) % n], next = pts[(i + 1) % n];
        const QPointF toPrev = prev - v, toNext = next - v;
        const qreal lp = std::hypot(toPrev.x(), toPrev.y());
        const qreal ln = std::hypot(toNext.x(), toNext.y());
        const qreal d = std::min({radius, lp / 2.0, ln / 2.0});
        const QPointF a = v + toPrev / lp * d;
        const QPointF b = v + toNext / ln * d;
        if (i == 0)
            path.moveTo(a);
        else
            path.lineTo(a);
        path.quadTo(v, b);
    }
    path.closeSubpath();
    return path;
}

// How much bigger than the content a fit-to-text body must be so the label sits inside.
QSizeF fitFactor(ShapeType t)
{
    switch (t) {
    case ShapeType::Rectangle: return {1.0, 1.0};
    case ShapeType::Ellipse: return {1.42, 1.42};
    case ShapeType::Triangle: return {2.2, 1.9};
    case ShapeType::Diamond: return {2.0, 2.0};
    case ShapeType::Pentagon: return {1.35, 1.5};
    case ShapeType::Hexagon: return {1.35, 1.1};
    case ShapeType::Octagon: return {1.15, 1.15};
    case ShapeType::Star: return {2.4, 2.4};
    case ShapeType::Custom: return {1.5, 1.5};
    }
    return {1.0, 1.0};
}

// Where the label is centered: the polygon's centroid (lower for a triangle).
QPointF contentCenter(const QRectF& rect, const ShapeStyle& shape)
{
    const QVector<QPointF> unit = unitPolygon(shape.type);
    if (shape.type == ShapeType::Star || unit.isEmpty())
        return rect.center();
    const QVector<QPointF> pts = fitToRect(unit, rect);
    QPointF c;
    for (const QPointF& p : pts)
        c += p;
    return c / pts.size();
}

qreal shadowExtent(const ShadowStyle& s)
{
    if (!s.enabled)
        return 0;
    // 1.5 x blur radius = 3 sigma, enough for the blur to fade out completely.
    return s.blur * 1.5 + std::max(std::abs(s.offsetX), std::abs(s.offsetY));
}

QImage blankLayer(const QImage& like)
{
    QImage img(like.size(), QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(like.devicePixelRatio());
    img.fill(Qt::transparent);
    return img;
}

// ---------------------------------------------------------------- effects

void drawDropShadow(QPainter& p, const QImage& like, const QPainterPath& shape,
                    const ShadowStyle& s, QPointF extraOffset)
{
    QImage layer = blankLayer(like);
    {
        QPainter lp(&layer);
        lp.setRenderHint(QPainter::Antialiasing);
        lp.fillPath(shape.translated(QPointF(s.offsetX, s.offsetY) + extraOffset),
                    withOpacity(s.color, s.opacity));
    }
    fx::gaussianBlur(layer, s.blur / 2.0 * like.devicePixelRatio());
    p.drawImage(QPointF(0, 0), layer);
}

void drawInnerShadow(QPainter& p, const QImage& like, const QPainterPath& shape,
                     const QColor& color, qreal blur, QPointF offset)
{
    QImage layer = blankLayer(like);
    {
        QPainter lp(&layer);
        lp.setRenderHint(QPainter::Antialiasing);
        lp.fillRect(QRectF(QPointF(0, 0), layer.deviceIndependentSize()), color);
        lp.setCompositionMode(QPainter::CompositionMode_Clear);
        lp.fillPath(shape.translated(offset), Qt::black);
    }
    fx::gaussianBlur(layer, blur / 2.0 * like.devicePixelRatio());
    {
        QPainter lp(&layer);
        lp.setRenderHint(QPainter::Antialiasing);
        // Clear everything outside the shape (DestinationIn would only touch
        // pixels under the path, leaving the rest of the layer filled).
        QPainterPath outside;
        outside.setFillRule(Qt::OddEvenFill);
        outside.addRect(QRectF(QPointF(0, 0), layer.deviceIndependentSize()));
        outside.addPath(shape);
        lp.setCompositionMode(QPainter::CompositionMode_Clear);
        lp.fillPath(outside, Qt::black);
    }
    p.drawImage(QPointF(0, 0), layer);
}

QBrush fillBrush(const FillStyle& f, const QRectF& r)
{
    auto applyStops = [&](QGradient& g) {
        g.setColorAt(0.0, f.color1);
        if (f.useMiddle)
            g.setColorAt(std::clamp<qreal>(f.middlePosition, 0, 100) / 100.0, f.middleColor);
        g.setColorAt(1.0, f.color2);
    };

    switch (f.type) {
    case FillType::Solid:
    case FillType::Image: // the image is painted separately; color1 shows behind it
        return QBrush(f.color1);
    case FillType::Horizontal: {
        QLinearGradient g(r.left(), r.center().y(), r.right(), r.center().y());
        applyStops(g);
        return QBrush(g);
    }
    case FillType::Vertical: {
        QLinearGradient g(r.center().x(), r.top(), r.center().x(), r.bottom());
        applyStops(g);
        return QBrush(g);
    }
    case FillType::Radial: {
        // Ellipse reaching the farthest corner, like CSS radial-gradient().
        QRadialGradient g(QPointF(0, 0), 1.0);
        applyStops(g);
        QBrush b(g);
        QTransform t;
        t.translate(r.center().x(), r.center().y());
        t.scale(r.width() / 2.0 * M_SQRT2, r.height() / 2.0 * M_SQRT2);
        b.setTransform(t);
        return b;
    }
    case FillType::Linear: {
        // CSS angle convention: 0 = towards top, 90 = towards right.
        const qreal a = qDegreesToRadians(f.angle);
        const QPointF dir(std::sin(a), -std::cos(a));
        const qreal len = std::abs(r.width() * std::sin(a)) + std::abs(r.height() * std::cos(a));
        const QPointF c = r.center();
        QLinearGradient g(c - dir * len / 2.0, c + dir * len / 2.0);
        applyStops(g);
        return QBrush(g);
    }
    }
    return QBrush(f.color1);
}

// Raster images for image fills, cached by path and modification time.
QImage cachedRaster(const QString& path)
{
    static QMutex mutex;
    static QCache<QString, QImage> cache(64 * 1024); // KB
    const QString key = path + QLatin1Char('|') +
                        QString::number(QFileInfo(path).lastModified().toMSecsSinceEpoch());
    QMutexLocker lock(&mutex);
    if (QImage* hit = cache.object(key))
        return *hit;
    QImage img(path);
    if (!img.isNull())
        img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    cache.insert(key, new QImage(img), std::max<qsizetype>(1, img.sizeInBytes() / 1024));
    return img;
}

void drawImageFill(QPainter& p, const FillStyle& f, const QRectF& br, const QPainterPath& shape)
{
    if (f.imagePath.isEmpty() || !QFileInfo::exists(f.imagePath))
        return;
    const bool svg = f.imagePath.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive) ||
                     f.imagePath.endsWith(QLatin1String(".svgz"), Qt::CaseInsensitive);
    QSizeF natural;
    QImage raster;
    QSvgRenderer renderer;
    if (svg) {
        if (!renderer.load(f.imagePath))
            return;
        natural = renderer.viewBoxF().isEmpty() ? QSizeF(renderer.defaultSize()) : renderer.viewBoxF().size();
    } else {
        raster = cachedRaster(f.imagePath);
        natural = raster.size();
    }
    if (natural.isEmpty())
        return;
    QSizeF size = br.size();
    if (f.imageFit != ImageFit::Stretch) {
        const qreal sx = br.width() / natural.width(), sy = br.height() / natural.height();
        const qreal k = f.imageFit == ImageFit::Cover ? std::max(sx, sy) : std::min(sx, sy);
        size = natural * k;
    }
    size *= std::max<qreal>(0.01, f.imageScale / 100.0);
    const QRectF target(br.center().x() - size.width() / 2.0 + f.imageOffsetX,
                        br.center().y() - size.height() / 2.0 + f.imageOffsetY, size.width(), size.height());
    // Paint into a layer and cut it with an antialiased mask of the shape (a clip path
    // would give hard, jagged edges).
    const QRectF area = shape.boundingRect().adjusted(-1, -1, 1, 1);
    const qreal dpr = std::max<qreal>(1.0, p.device() ? p.device()->devicePixelRatioF() : 1.0);
    const QTransform wt = p.worldTransform();
    const qreal k = dpr * std::sqrt(std::abs(wt.determinant()));
    QImage layer(QSize(int(std::ceil(area.width() * k)) + 1, int(std::ceil(area.height() * k)) + 1),
                 QImage::Format_ARGB32_Premultiplied);
    layer.fill(Qt::transparent);
    {
        QPainter lp(&layer);
        lp.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        lp.scale(k, k);
        lp.translate(-area.topLeft());
        if (svg)
            renderer.render(&lp, target);
        else
            lp.drawImage(target, raster);
        // DestinationIn only touches pixels it paints, so cut with a full-size mask image.
        QImage mask(layer.size(), QImage::Format_ARGB32_Premultiplied);
        mask.fill(Qt::transparent);
        {
            QPainter mp(&mask);
            mp.setRenderHint(QPainter::Antialiasing);
            mp.scale(k, k);
            mp.translate(-area.topLeft());
            mp.fillPath(shape, Qt::black);
        }
        lp.resetTransform();
        lp.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        lp.drawImage(0, 0, mask);
    }
    layer.setDevicePixelRatio(k);
    p.save();
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.setOpacity(p.opacity() * std::clamp<qreal>(f.opacity, 0, 100) / 100.0);
    p.drawImage(area.topLeft(), layer);
    p.restore();
}

QColor tone(QColor c, qreal percent)
{
    c.setAlphaF(float(c.alphaF() * std::clamp<qreal>(percent, 0, 100) / 100.0));
    return c;
}

// The outline pulled in by `inset` pixels all round.
QPainterPath insetPath(const QPainterPath& shape, qreal inset)
{
    if (inset <= 0)
        return shape;
    QPainterPathStroker st;
    st.setWidth(2 * inset);
    st.setJoinStyle(Qt::RoundJoin);
    return shape.subtracted(st.createStroke(shape));
}

// followShape: br is the bounds of a turned body (a knob), so the gloss is cut from the
// outline itself, inset along its edges, rather than from a rectangle that would not match it.
void drawGloss(QPainter& p, const GlossStyle& g, const QRectF& br, qreal radius,
               const QPainterPath& shape, bool followShape = false)
{
    const qreal height = br.height() * std::clamp<qreal>(g.sizePercent, 0, 100) / 100.0;
    if (height <= 0)
        return;
    const qreal curve = std::clamp<qreal>(g.curve, 0, 100) / 100.0;
    p.save();
    p.setClipPath(shape, Qt::IntersectClip);
    p.setPen(Qt::NoPen);

    switch (g.type) {
    case GlossType::Highlight:
    case GlossType::Band: {
        QPainterPath area;
        QRectF rect;
        if (g.type == GlossType::Highlight && followShape) {
            rect = QRectF(br.left(), br.top(), br.width(), height);
            QPainterPath band;
            band.addRect(rect);
            area = insetPath(shape, g.inset).intersected(band);
        } else if (g.type == GlossType::Highlight) {
            rect = QRectF(br.left() + g.inset, br.top() + g.inset, br.width() - 2 * g.inset, height - g.inset);
            if (rect.width() <= 0 || rect.height() <= 0)
                break;
            const qreal r = std::min(std::max<qreal>(0, radius - g.inset), std::min(rect.width(), rect.height()) / 2.0);
            area = roundedPath(rect, r);
        } else {
            rect = QRectF(br.left(), br.top(), br.width(), height);
            area.addRect(rect);
        }
        QLinearGradient grad(rect.topLeft(), rect.bottomLeft());
        grad.setColorAt(0, tone(g.color, g.opacity));
        // On a turned body the light fades out completely, leaving no line across it.
        grad.setColorAt(1, tone(g.color, followShape ? 0.0 : g.opacity / 5.0));
        p.fillPath(area, grad);
        break;
    }
    case GlossType::Glass: {
        // An ellipse wider than the body whose lower edge bows down across it.
        const qreal top = br.top() + g.inset;
        const qreal spread = br.width() * (0.05 + 0.6 * curve);
        const qreal bulge = height * (0.15 + 0.85 * curve);
        QPainterPath area;
        area.moveTo(br.left() - spread, top - br.height());
        area.lineTo(br.right() + spread, top - br.height());
        area.lineTo(br.right() + spread, top + height - bulge);
        area.quadTo(br.center().x(), top + height + bulge, br.left() - spread, top + height - bulge);
        area.closeSubpath();
        QPainterPath inner;
        if (followShape)
            inner = insetPath(shape, g.inset);
        else
            inner.addRect(br.adjusted(g.inset, g.inset, -g.inset, 0));
        QLinearGradient grad(QPointF(0, top), QPointF(0, top + height + bulge / 2));
        grad.setColorAt(0, tone(g.color, g.opacity));
        grad.setColorAt(1, tone(g.color, g.opacity * 0.25));
        p.fillPath(area.intersected(inner), grad);
        break;
    }
    case GlossType::Bevel: {
        // A rim of light inside the edge: bright at the top, fading by "size", faint at the bottom.
        const qreal w = std::max<qreal>(1, g.inset);
        QLinearGradient grad(br.topLeft(), br.bottomLeft());
        const qreal fadeAt = std::clamp<qreal>(g.sizePercent / 100.0, 0.05, 1.0);
        grad.setColorAt(0, tone(g.color, g.opacity));
        grad.setColorAt(fadeAt, tone(g.color, 0));
        grad.setColorAt(1, tone(g.color, g.opacity * 0.3));
        p.strokePath(shape, QPen(QBrush(grad), w * 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        break;
    }
    case GlossType::BottomGlow: {
        // A soft oval of light rising from the bottom edge.
        const qreal rx = br.width() / 2.0 * (0.5 + 0.7 * curve);
        const qreal ry = std::max<qreal>(1, height);
        p.translate(br.center().x(), br.bottom() - g.inset);
        p.scale(rx / ry, 1.0);
        QRadialGradient grad(QPointF(0, 0), ry);
        grad.setColorAt(0, tone(g.color, g.opacity));
        grad.setColorAt(0.6, tone(g.color, g.opacity * 0.35));
        grad.setColorAt(1, tone(g.color, 0));
        p.setBrush(grad);
        p.drawEllipse(QPointF(0, 0), ry, ry);
        break;
    }
    }
    p.restore();
}

void drawShine(QPainter& p, const ShineStyle& s, const QRectF& br, const QPainterPath& shape)
{
    if (s.opacity <= 0 || s.width <= 0)
        return;
    const qreal soft = std::clamp<qreal>(s.softness, 0, 100) / 100.0;
    const QColor full = tone(s.color, s.opacity);
    const QColor none = tone(s.color, 0);
    p.save();
    p.setClipPath(shape, Qt::IntersectClip);
    p.setPen(Qt::NoPen);
    const qreal pos = std::clamp<qreal>(s.position, -50, 150) / 100.0;

    if (s.type == ShineType::Spot) {
        const qreal r = std::max<qreal>(1, std::max(br.width(), br.height()) * s.width / 100.0 / 2.0);
        const QPointF c(br.left() + br.width() * pos, br.top() + br.height() * 0.3);
        QRadialGradient g(c, r);
        g.setColorAt(0, full);
        g.setColorAt(std::max(0.01, 1.0 - soft), tone(s.color, s.opacity * (soft > 0 ? 0.6 : 1.0)));
        g.setColorAt(1, none);
        p.setBrush(g);
        p.drawEllipse(c, r, r);
        p.restore();
        return;
    }

    // A long stripe across the body, soft at its sides.
    const bool band = s.type == ShineType::Band;
    const qreal span = band ? br.height() : br.width();
    const qreal w = std::max<qreal>(1, span * s.width / 100.0);
    const qreal along = (band ? br.top() : br.left()) - w / 2.0 + pos * (span + w);
    const qreal reach = std::hypot(br.width(), br.height());
    if (band) {
        p.translate(br.center().x(), along);
        p.rotate(90);
    } else {
        p.translate(along, br.center().y());
        p.rotate(s.angle);
    }
    QLinearGradient g(QPointF(-w / 2.0, 0), QPointF(w / 2.0, 0));
    const qreal edge = 0.5 * soft;
    g.setColorAt(0, soft > 0 ? none : full);
    g.setColorAt(std::max(0.001, edge), full);
    g.setColorAt(std::min(0.999, 1.0 - edge), full);
    g.setColorAt(1, soft > 0 ? none : full);
    p.fillRect(QRectF(-w / 2.0, -reach, w, 2 * reach), g);
    p.restore();
}


QPainterPath ledShapePath(const QRectF& r, LedShape shape, qreal radius)
{
    QPainterPath path;
    const qreal rad = std::clamp<qreal>(radius, 0, std::min(r.width(), r.height()) / 2.0);
    ShapeType poly = ShapeType::Triangle;
    switch (shape) {
    case LedShape::Circle: path.addEllipse(r); return path;
    case LedShape::Square:
    case LedShape::Bar: path.addRoundedRect(r, rad, rad); return path;
    case LedShape::Diamond: {
        QPolygonF d;
        d << QPointF(r.center().x(), r.top()) << QPointF(r.right(), r.center().y())
          << QPointF(r.center().x(), r.bottom()) << QPointF(r.left(), r.center().y());
        path.addPolygon(d);
        path.closeSubpath();
        return path;
    }
    case LedShape::Triangle: poly = ShapeType::Triangle; break;
    case LedShape::Pentagon: poly = ShapeType::Pentagon; break;
    case LedShape::Hexagon: poly = ShapeType::Hexagon; break;
    case LedShape::Octagon: poly = ShapeType::Octagon; break;
    case LedShape::Star: poly = ShapeType::Star; break;
    }
    return roundedPolygon(fitToRect(unitPolygon(poly), r), rad);
}

QPainterPath ledPath(const QRectF& r, const LedStyle& led) { return ledShapePath(r, led.shape, led.radius); }

LedShape notchShapeOf(const LedStyle& led)
{
    return led.notchShape == LedNotchShape::SameAsLed ? led.shape : LedShape(int(led.notchShape) - 1);
}

// The notch's outline rect round a lamp: the bezel all round, and for a notch shaped
// unlike the lamp, first grown (about the lamp's centre) until it holds the whole lamp.
QRectF ledHoleRect(const QRectF& lamp, const LedStyle& led)
{
    const qreal bezel = led.notch ? std::max<qreal>(0, led.notchSize) : 0;
    if (bezel <= 0)
        return lamp;
    QRectF hole = lamp;
    const LedShape ns = notchShapeOf(led);
    if (ns != led.shape) {
        // Points just inside the lamp's outline; grow the notch until it contains them all.
        const QPolygonF pts = ledPath(lamp, led).toFillPolygon();
        auto holds = [&](qreal k) {
            QRectF r(0, 0, lamp.width() * k, lamp.height() * k);
            r.moveCenter(lamp.center());
            const QPainterPath n = ledShapePath(r, ns, led.radius);
            for (const QPointF& p : pts)
                if (!n.contains(lamp.center() + (p - lamp.center()) * 0.98))
                    return false;
            return true;
        };
        qreal lo = 1, hi = 4;
        if (!holds(lo)) {
            for (int i = 0; i < 14; ++i) {
                const qreal mid = (lo + hi) / 2;
                (holds(mid) ? hi : lo) = mid;
            }
            hole.setSize(lamp.size() * hi);
            hole.moveCenter(lamp.center());
        }
    }
    return hole.adjusted(-bezel, -bezel, bezel, bezel);
}

// Lamp plus notch: the room an LED takes.
QSizeF ledSlot(const LedStyle& led)
{
    const QSizeF lamp(std::max<qreal>(1, led.width), std::max<qreal>(1, led.height));
    return ledHoleRect(QRectF(QPointF(0, 0), lamp), led).size();
}

QColor mixColor(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t),
                            float(a.greenF() + (b.greenF() - a.greenF()) * t),
                            float(a.blueF() + (b.blueF() - a.blueF()) * t),
                            float(a.alphaF() + (b.alphaF() - a.alphaF()) * t));
}

// An LED lamp: a recessed notch, the lens (off colour blended to on colour) and a glow.
void drawLed(QPainter& p, const QImage& like, const QRectF& lamp, const LedStyle& led, qreal lit, qreal scale)
{
    const qreal bezel = led.notch ? std::max<qreal>(0, led.notchSize) : 0;
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    if (bezel > 0) {
        // The notch: darker at the top (in shadow), catching light at the bottom edge.
        const QRectF hole = ledHoleRect(lamp, led);
        QLinearGradient g(hole.topLeft(), hole.bottomLeft());
        QColor shade = led.notchColor;
        const qreal a = shade.alphaF();
        shade.setAlphaF(float(a * 170 / 255.0));
        g.setColorAt(0, shade);
        shade.setAlphaF(float(a * 110 / 255.0));
        g.setColorAt(0.6, shade);
        g.setColorAt(1, QColor(255, 255, 255, 70));
        p.fillPath(ledShapePath(hole, notchShapeOf(led), led.radius + bezel), g);
    }

    const QPainterPath lens = ledPath(lamp, led);
    const QColor colour = mixColor(led.offColor, led.onColor, lit);

    if (led.glow && lit > 0.001 && led.glowIntensity > 0) {
        QImage glow = blankLayer(like);
        {
            QPainter gp(&glow);
            gp.setRenderHint(QPainter::Antialiasing);
            QColor gc = led.onColor;
            gc.setAlphaF(1.0f);
            const qreal grow = std::max<qreal>(0, led.glowSize) * 0.5;
            gp.fillPath(ledPath(lamp.adjusted(-grow, -grow, grow, grow), led), gc);
        }
        fx::gaussianBlur(glow, std::max<qreal>(0.5, led.glowSize / 2.0) * scale);
        const qreal strength = std::clamp<qreal>(led.glowIntensity, 0, 100) / 100.0 * lit;
        // Above 50 % the halo is drawn twice for a hotter, wider glow.
        p.setOpacity(std::min<qreal>(1.0, strength * 2.0));
        p.drawImage(QPointF(0, 0), glow);
        if (strength > 0.5) {
            p.setOpacity((strength - 0.5) * 2.0);
            p.drawImage(QPointF(0, 0), glow);
        }
        p.setOpacity(1.0);
    }

    p.fillPath(lens, colour);
    // Lens shading: a bright core when lit, a soft highlight at the top-left either way.
    if (lit > 0.001) {
        QRadialGradient core(lamp.center(), std::max(lamp.width(), lamp.height()) * 0.6);
        core.setColorAt(0, QColor::fromRgbF(1, 1, 1, float(0.55 * lit)));
        core.setColorAt(1, QColor::fromRgbF(1, 1, 1, 0));
        p.fillPath(lens, core);
    }
    QRadialGradient hi(QPointF(lamp.left() + lamp.width() * 0.35, lamp.top() + lamp.height() * 0.3),
                       std::max(lamp.width(), lamp.height()) * 0.45);
    hi.setColorAt(0, QColor(255, 255, 255, 110));
    hi.setColorAt(1, QColor(255, 255, 255, 0));
    p.fillPath(lens, hi);
    p.setPen(QPen(QColor(0, 0, 0, 90), 0.75));
    p.setBrush(Qt::NoBrush);
    p.drawPath(lens);
    p.restore();
}

} // namespace

// ---------------------------------------------------------------- public

void ButtonRenderer::paintLighting(QPainter& p, const ButtonStyle& s, const QRectF& rect, const QPainterPath& clip)
{
    if (s.gloss.enabled)
        drawGloss(p, s.gloss, rect, effectiveRadius(rect, s.shape), clip);
    if (s.shine.enabled)
        drawShine(p, s.shine, rect, clip);
}

qreal ButtonRenderer::shadowReach(const ShadowStyle& s) { return shadowExtent(s); }

LedStyle ButtonRenderer::fittedLed(const ButtonStyle& s)
{
    LedStyle led = s.led;
    if (!led.enabled)
        return led;
    QSizeF room;
    if (led.inside()) {
        // Inside: within the part of the body a label can use, clear of the border.
        if (s.shape.mode != SizeMode::Fixed)
            return led; // the body grows round the LED
        const QSizeF k = fitFactor(s.shape.type);
        const qreal edge = 2 * ((s.border.enabled ? s.border.size : 0) + 1);
        room = QSizeF(s.shape.width / k.width() - edge, s.shape.height / k.height() - edge);
        if (led.stacked()) {
            // Above or below the label: what the label leaves free.
            const qreal labelH = std::max(buildText(s.text).size.height(), iconPixelSize(s));
            if (labelH > 0)
                room.setHeight(room.height() - labelH - std::max<qreal>(0, led.spacing));
        }
    } else {
        // Above or below: no wider than the body.
        ButtonStyle bare = s;
        bare.led.enabled = false;
        room = QSizeF(baseLayout(bare).buttonRect.width(), 1e9);
    }
    const QSizeF slot = ledSlot(led);
    const qreal k = std::min({1.0, std::max<qreal>(1, room.width()) / slot.width(),
                              std::max<qreal>(1, room.height()) / slot.height()});
    if (k < 1) {
        led.width = std::max<qreal>(1, led.width * k);
        led.height = std::max<qreal>(1, led.height * k);
        led.notchSize *= k;
        led.radius *= k;
    }
    return led;
}

QPointF ButtonRenderer::shapeCentre(const QRectF& rect, const ShapeStyle& shape) { return contentCenter(rect, shape); }

QPainterPath ButtonRenderer::buttonShape(const QRectF& rect, const ShapeStyle& shape)
{
    switch (shape.type) {
    case ShapeType::Rectangle:
        return roundedPath(rect, effectiveRadius(rect, shape));
    case ShapeType::Ellipse: {
        QPainterPath p;
        p.addEllipse(rect);
        return p;
    }
    case ShapeType::Custom: {
        // Stretch the path's bounding box to the body. Bad or empty data draws a rectangle.
        const QPainterPath src = parseSvgPath(shape.customPath);
        const QRectF bb = src.boundingRect();
        if (src.isEmpty() || bb.width() <= 0 || bb.height() <= 0)
            return roundedPath(rect, effectiveRadius(rect, shape));
        QTransform t;
        t.translate(rect.left(), rect.top());
        t.scale(rect.width() / bb.width(), rect.height() / bb.height());
        t.translate(-bb.left(), -bb.top());
        return t.map(src);
    }
    default:
        return roundedPolygon(fitToRect(unitPolygon(shape.type), rect), std::max<qreal>(0, shape.radius));
    }
}

ButtonRenderer::Layout ButtonRenderer::baseLayout(const ButtonStyle& s)
{
    const TextBlock text = buildText(s.text);
    const qreal icon = iconPixelSize(s);

    qreal contentW = text.size.width();
    if (icon > 0)
        contentW += icon + (text.size.width() > 0 ? s.icon.spacing : 0);
    qreal contentH = std::max(text.size.height(), icon);
    const LedStyle led = fittedLed(s);
    const QSizeF slot = ledSlot(led);
    if (led.enabled && led.position == LedPosition::Centre) {
        // Behind the label: the content only has to be big enough for either.
        contentW = std::max(contentW, slot.width());
        contentH = std::max(contentH, slot.height());
    } else if (led.enabled && led.stacked()) {
        contentH += slot.height() + (contentW > 0 ? led.spacing : 0);
        contentW = std::max(contentW, slot.width());
    } else if (led.enabled && led.inside()) {
        contentW += slot.width() + (contentW > 0 ? led.spacing : 0);
        contentH = std::max(contentH, slot.height());
    }

    QSizeF body;
    if (s.shape.mode == SizeMode::Fixed) {
        body = QSizeF(s.shape.width, s.shape.height);
    } else {
        const qreal b = s.border.enabled ? s.border.size : 0;
        const QSizeF k = fitFactor(s.shape.type);
        body = QSizeF(std::ceil(contentW * k.width() + 2 * (s.shape.paddingX + b)),
                      std::ceil(contentH * k.height() + 2 * (s.shape.paddingY + b)));
    }
    body = body.expandedTo(QSizeF(1, 1));

    qreal margin = std::max({shadowExtent(s.shadow), shadowExtent(s.shadow2),
                             shadowExtent(s.textShadow)});
    if (s.emboss.enabled)
        margin = std::max(margin, s.emboss.radius * 2);
    if (led.enabled && led.glow)
        margin = std::max(margin, led.glowSize * 1.5);
    margin += std::abs(s.pressed.offset) + 2;
    margin = std::ceil(margin);

    // An LED above or below sits outside the body, on its own strip.
    qreal top = 0, bottom = 0;
    if (led.enabled && !led.inside()) {
        const qreal strip = std::ceil(slot.height() + std::max<qreal>(0, led.spacing));
        (led.position == LedPosition::Above ? top : bottom) = strip;
    }

    Layout l;
    l.canvas = QSizeF(body.width() + 2 * margin, body.height() + 2 * margin + top + bottom);
    l.buttonRect = QRectF(QPointF(margin, margin + top), body);
    l.content = QSizeF(contentW, contentH);
    return l;
}

QTransform ButtonRenderer::transformFor(const TransformStyle& t, QPointF c)
{
    QTransform m;
    m.translate(c.x() + t.offsetX, c.y() + t.offsetY);
    m.rotate(t.rotation);
    const qreal k = std::max<qreal>(0.01, t.scale / 100.0);
    m.scale(k, k);
    m.translate(-c.x(), -c.y());
    return m;
}

ButtonRenderer::Layout ButtonRenderer::layout(const ButtonStyle& s)
{
    Layout l = baseLayout(s);
    if (s.transform.isIdentity())
        return l;
    // Grow the canvas to hold the moved, turned or scaled button, keeping it symmetric
    // around the button's resting centre so animation frames line up.
    const QRectF base(QPointF(0, 0), l.canvas);
    const QPointF c = l.buttonRect.center();
    const QRectF moved = transformFor(s.transform, c).mapRect(base);
    const qreal dx = std::ceil(std::max({0.0, base.left() - moved.left(), moved.right() - base.right()}));
    const qreal dy = std::ceil(std::max({0.0, base.top() - moved.top(), moved.bottom() - base.bottom()}));
    l.canvas += QSizeF(2 * dx, 2 * dy);
    l.buttonRect.translate(dx, dy);
    return l;
}

QImage ButtonRenderer::render(const ButtonStyle& s, ButtonState state, qreal scale, QSizeF minCanvas, int parts,
                             qreal turn)
{
    const Layout base = baseLayout(s);
    const Layout full = layout(s);
    const QSizeF canvas = full.canvas.expandedTo(minCanvas);

    QImage out(QSize(int(std::ceil(canvas.width() * scale)), int(std::ceil(canvas.height() * scale))),
               QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(scale);
    out.fill(Qt::transparent);

    // A turned body needs room round it for its corners.
    qreal pad = 0;
    if (std::abs(turn) > 1e-9) {
        const QRectF r = base.buttonRect;
        const QPointF piv = contentCenter(r, s.shape);
        qreal reach = 0;
        for (QPointF c : {r.topLeft(), r.topRight(), r.bottomLeft(), r.bottomRight()})
            reach = std::max(reach, std::hypot(c.x() - piv.x(), c.y() - piv.y()));
        pad = std::ceil(std::max<qreal>(0, reach - std::min({piv.x() - r.left(), r.right() - piv.x(),
                                                             piv.y() - r.top(), r.bottom() - piv.y()})));
    }
    const QImage img = renderBase(s, state, scale, parts, turn, pad);
    // Where the untransformed button's centre lands in the output.
    const QPointF centre = full.buttonRect.center() +
                           QPointF((canvas.width() - full.canvas.width()) / 2.0,
                                   (canvas.height() - full.canvas.height()) / 2.0);
    const QPointF baseCentre = base.buttonRect.center();

    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.setOpacity(std::clamp<qreal>(s.transform.opacity, 0, 100) / 100.0);
    p.translate(centre - baseCentre);
    if (!s.transform.isIdentity())
        p.setTransform(transformFor(s.transform, baseCentre), true);
    p.drawImage(QPointF(-pad, -pad), img);
    p.end();
    return out;
}

namespace {
// The label, icon and LED, centred in the body. like is the raster canvas (for blurred
// text shadows and LED glows); null paints vectors only.
void paintContent(QPainter& p, const QImage* like, const ButtonStyle& s, const ButtonRenderer::Layout& l,
                  const QRectF& br, QPointF centering, bool pressed, qreal scale)
{
    // 3. Content: LED, icon + text, centered in the body.
    const TextBlock text = buildText(s.text);
    const qreal iconSize = iconPixelSize(s);
    const qreal spacing = (iconSize > 0 && !text.path.isEmpty()) ? s.icon.spacing : 0;
    const QPointF center = contentCenter(br, s.shape);
    QPointF origin(center.x() - l.content.width() / 2.0,
                   center.y() - l.content.height() / 2.0);
    // Vertical centre of the label row (moves when the LED is stacked above or below it).
    qreal rowY = center.y();

    if (s.led.enabled) {
        const LedStyle led = ButtonRenderer::fittedLed(s);
        const QSizeF lamp(std::max<qreal>(1, led.width), std::max<qreal>(1, led.height));
        const QSizeF slot = ledSlot(led);
        const qreal slotW = slot.width();
        const qreal padX = (slot.width() - lamp.width()) / 2.0, padY = (slot.height() - lamp.height()) / 2.0;
        const bool otherContent = iconSize > 0 || !text.path.isEmpty();
        QRectF ledRect;
        if (led.position == LedPosition::Centre) {
            ledRect = QRectF(QPointF(center.x() - lamp.width() / 2.0, center.y() - lamp.height() / 2.0), lamp);
        } else if (led.stacked()) {
            // The label row and the LED, one above the other, centred as a block.
            const qreal labelW = text.size.width() + (iconSize > 0 ? iconSize + spacing : 0);
            const qreal labelH = std::max(text.size.height(), iconSize);
            const qreal gap = otherContent ? led.spacing : 0;
            const bool ledFirst = led.position == LedPosition::InsideTop;
            qreal y = ledFirst ? origin.y() : origin.y() + l.content.height() - slot.height();
            // Kept inside the body even when the label is too tall for it.
            const QSizeF k = fitFactor(s.shape.type);
            const qreal edge = (s.border.enabled ? s.border.size : 0) + 1;
            const qreal roomH = br.height() / k.height() - 2 * edge;
            const qreal lo = center.y() - roomH / 2.0, hi = center.y() + roomH / 2.0 - slot.height();
            if (hi >= lo)
                y = std::clamp(y, lo, hi);
            ledRect = QRectF(QPointF(center.x() - lamp.width() / 2.0, y + padY), lamp);
            if (otherContent) {
                rowY = ledFirst ? origin.y() + slot.height() + gap + labelH / 2.0 : origin.y() + labelH / 2.0;
                origin.setX(center.x() - labelW / 2.0);
            }
        } else if (led.inside()) {
            qreal x = origin.x();
            if (led.position == LedPosition::InsideRight)
                x = origin.x() + l.content.width() - slotW;
            else if (otherContent)
                origin.rx() += slotW + led.spacing;
            // Kept inside the body even when the label is too wide for it.
            const QSizeF k = fitFactor(s.shape.type);
            const qreal edge = (s.border.enabled ? s.border.size : 0) + 1;
            const qreal roomW = br.width() / k.width() - 2 * edge;
            const qreal lo = center.x() - roomW / 2.0, hi = center.x() + roomW / 2.0 - slotW;
            if (hi >= lo)
                x = std::clamp(x, lo, hi);
            ledRect = QRectF(QPointF(x + padX, center.y() - lamp.height() / 2.0), lamp);
        } else {
            // Outside: fixed on the panel, so it does not move when the button is pressed.
            const QRectF rest = l.buttonRect.translated(centering);
            const qreal y = led.position == LedPosition::Above
                                ? rest.top() - std::max<qreal>(0, led.spacing) - padY - lamp.height()
                                : rest.bottom() + std::max<qreal>(0, led.spacing) + padY;
            ledRect = QRectF(QPointF(rest.center().x() - lamp.width() / 2.0, y), lamp);
        }
        qreal lit = std::clamp<qreal>(led.level, 0, 100) / 100.0;
        if (pressed && led.litWhenPressed)
            lit = 1.0;
        if (like) {
            drawLed(p, *like, ledRect, led, lit, scale);
        } else {
            LedStyle flat = led; // vector: no glow (it is a blur)
            flat.glow = false;
            drawLed(p, QImage(), ledRect, flat, lit, scale);
        }
    }

    QPointF textPos = origin;
    QRectF iconRect;
    if (iconSize > 0) {
        if (s.icon.position == IconPosition::Before) {
            iconRect = QRectF(origin.x(), 0, iconSize, iconSize);
            textPos.rx() += iconSize + spacing;
        } else {
            iconRect = QRectF(origin.x() + text.size.width() + spacing, 0, iconSize, iconSize);
        }
        iconRect.moveTop(rowY - iconSize / 2.0);
    }
    textPos.setY(rowY - text.size.height() / 2.0);

    const QPainterPath glyphs = text.path.translated(textPos);
    QPainterPath outline;
    if (s.textOutline.enabled && s.textOutline.size > 0 && !glyphs.isEmpty()) {
        QPainterPathStroker stroker;
        stroker.setWidth(s.textOutline.size * 2);
        stroker.setJoinStyle(Qt::RoundJoin);
        stroker.setCapStyle(Qt::RoundCap);
        outline = stroker.createStroke(glyphs);
    }

    QImage iconImg;
    if (iconSize > 0 && !like) {
        // Vector: the icon's own SVG, recoloured to the text colour.
        QFile file(s.icon.svgPath);
        if (file.open(QIODevice::ReadOnly)) {
            QString svgText = QString::fromUtf8(file.readAll());
            const QString col = s.text.color.name(QColor::HexRgb);
            svgText.replace(QStringLiteral("currentColor"), col);
            QSvgRenderer svg(svgText.toUtf8());
            if (svg.isValid()) {
                svg.setAspectRatioMode(Qt::KeepAspectRatio);
                p.save();
                p.setOpacity(p.opacity() * s.text.color.alphaF());
                svg.render(&p, iconRect);
                p.restore();
            }
        }
    } else if (iconSize > 0) {
        QSvgRenderer svg(s.icon.svgPath);
        if (svg.isValid()) {
            const int px = std::max(1, int(std::ceil(iconSize * scale)));
            QImage raw(px, px, QImage::Format_ARGB32_Premultiplied);
            raw.fill(Qt::transparent);
            QPainter ip(&raw);
            ip.setRenderHint(QPainter::Antialiasing);
            svg.setAspectRatioMode(Qt::KeepAspectRatio);
            svg.render(&ip, QRectF(0, 0, px, px));
            ip.end();
            iconImg = fx::tinted(raw, s.text.color);
            iconImg.setDevicePixelRatio(scale);
        }
    }

    // Text shadow: silhouette of everything in the content, tinted and blurred.
    if (s.textShadow.enabled && like) {
        QImage layer = blankLayer(*like);
        {
            QPainter lp(&layer);
            lp.setRenderHint(QPainter::Antialiasing);
            const QColor c = withOpacity(s.textShadow.color, s.textShadow.opacity);
            const QPointF off(s.textShadow.offsetX, s.textShadow.offsetY);
            if (!outline.isEmpty())
                lp.fillPath(outline.translated(off), c);
            lp.fillPath(glyphs.translated(off), c);
            if (!iconImg.isNull())
                lp.drawImage(iconRect.translated(off), fx::tinted(iconImg, c));
        }
        fx::gaussianBlur(layer, s.textShadow.blur / 2.0 * scale);
        p.drawImage(QPointF(0, 0), layer);
    }

    if (!outline.isEmpty())
        p.fillPath(outline, s.textOutline.color);
    p.fillPath(glyphs, s.text.color);
    if (!iconImg.isNull())
        p.drawImage(iconRect, iconImg);

}
} // namespace

void ButtonRenderer::paintVector(QPainter& p, const ButtonStyle& s, ButtonState state, QPointF bodyCentre,
                                 int parts, qreal turn)
{
    const Layout l = baseLayout(s);
    const QPointF restCentre = l.buttonRect.center();
    p.save();
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.translate(bodyCentre - restCentre);
    if (!s.transform.isIdentity())
        p.setTransform(transformFor(s.transform, restCentre), true);
    p.setOpacity(p.opacity() * std::clamp<qreal>(s.transform.opacity, 0, 100) / 100.0);

    const bool pressed = state == ButtonState::Pressed;
    const QRectF br = l.buttonRect.translated(0, pressed ? s.pressed.offset : 0);
    const qreal radius = effectiveRadius(br, s.shape);
    const QPainterPath bodyShape = buttonShape(br, s.shape);
    QTransform turnT;
    if (std::abs(turn) > 1e-9) {
        const QPointF piv = contentCenter(br, s.shape);
        turnT.translate(piv.x(), piv.y());
        turnT.rotate(turn);
        turnT.translate(-piv.x(), -piv.y());
    }
    const QPainterPath shape = turnT.map(bodyShape);
    const bool turned = !turnT.isIdentity() &&
                        !(s.shape.type == ShapeType::Ellipse && std::abs(br.width() - br.height()) < 0.01);

    if (parts & Body) {
        const bool image = s.fill.type == FillType::Image && QFileInfo::exists(s.fill.imagePath);
        p.save();
        p.setTransform(turnT, true);
        p.setOpacity(p.opacity() * std::clamp<qreal>(s.fill.opacity, 0, 100) / 100.0);
        if (!image)
            p.fillPath(bodyShape, fillBrush(s.fill, br));
        p.restore();
        if (image) {
            p.save();
            p.setTransform(turnT, true);
            drawImageFill(p, s.fill, br, bodyShape);
            p.restore();
        }
    }
    if (parts & Lighting) {
        if (s.gloss.enabled)
            drawGloss(p, s.gloss, turned ? shape.boundingRect() : br, radius, shape, turned);
        if (s.shine.enabled)
            drawShine(p, s.shine, turned ? shape.boundingRect() : br, shape);
    }
    if ((parts & Body) && s.border.enabled && s.border.size > 0) {
        // The border sits inside the outline: the outline minus the outline pulled in.
        p.fillPath(shape.subtracted(insetPath(shape, s.border.size)), s.border.color);
    }
    if (pressed && (parts & Body) && !qFuzzyIsNull(s.pressed.brightness)) {
        // Pressed brightness as a dark or light veil over the body.
        const qreal b = s.pressed.brightness / 100.0;
        p.fillPath(shape, b < 0 ? QColor::fromRgbF(0, 0, 0, float(std::min<qreal>(1, -b)))
                                : QColor::fromRgbF(1, 1, 1, float(std::min<qreal>(1, b) * 0.5)));
    }
    if (parts & Content)
        paintContent(p, nullptr, s, l, br, QPointF(0, 0), pressed, 1.0);
    p.restore();
}

QImage ButtonRenderer::renderBase(const ButtonStyle& s, ButtonState state, qreal scale, int parts, qreal turn,
                                  qreal pad)
{
    const Layout l = baseLayout(s);
    const QSizeF canvas = l.canvas + QSizeF(2 * pad, 2 * pad);
    const QPointF centering(pad, pad);

    QImage out(QSize(int(std::ceil(canvas.width() * scale)), int(std::ceil(canvas.height() * scale))),
               QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(scale);
    out.fill(Qt::transparent);

    const bool pressed = state == ButtonState::Pressed;
    const QPointF pressShift(0, pressed ? s.pressed.offset : 0);
    const QRectF br = l.buttonRect.translated(centering + pressShift);
    const qreal radius = effectiveRadius(br, s.shape);
    // The body's own outline (fill and border, drawn turned) and the turned outline that
    // casts the shadows and takes the emboss and gloss.
    const QPainterPath bodyShape = buttonShape(br, s.shape);
    QTransform turnT;
    if (std::abs(turn) > 1e-9) {
        const QPointF piv = contentCenter(br, s.shape);
        turnT.translate(piv.x(), piv.y());
        turnT.rotate(turn);
        turnT.translate(-piv.x(), -piv.y());
    }
    const QPainterPath shape = turnT.map(bodyShape);
    // A turned body takes its gloss and shine from where its outline is now, under still light.
    // (A circle looks the same at every angle, so its gloss stays as it always was.)
    const bool turned = !turnT.isIdentity() &&
                        !(s.shape.type == ShapeType::Ellipse && std::abs(br.width() - br.height()) < 0.01);
    const bool insetShadows = pressed && s.pressed.insetShadows;

    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);

    // 1. Outer shadows. When pressed they stay where they were, so the button
    //    appears to sink onto them.
    if (!insetShadows && (parts & Shadows)) {
        for (const ShadowStyle* sh : {&s.shadow2, &s.shadow})
            if (sh->enabled)
                drawDropShadow(p, out, shape, *sh, -pressShift);
    }

    // 2. Button body on its own layer so Pressed brightness affects only the body.
    QImage body = blankLayer(out);
    {
        QPainter bp(&body);
        bp.setRenderHints(QPainter::Antialiasing);

        if (parts & Body) {
            // An image fill replaces the colour; color1 is only used if the image is missing.
            const bool image = s.fill.type == FillType::Image && QFileInfo::exists(s.fill.imagePath);
            bp.save();
            bp.setTransform(turnT, true); // the fill turns with the body
            bp.setOpacity(std::clamp<qreal>(s.fill.opacity, 0, 100) / 100.0);
            if (!image)
                bp.fillPath(bodyShape, fillBrush(s.fill, br));
            bp.setOpacity(1.0);
            if (image)
                drawImageFill(bp, s.fill, br, bodyShape);
            bp.restore();
        }

        if (insetShadows && (parts & Body)) {
            for (const ShadowStyle* sh : {&s.shadow2, &s.shadow})
                if (sh->enabled)
                    drawInnerShadow(bp, body, shape, withOpacity(sh->color, sh->opacity), sh->blur,
                                    QPointF(sh->offsetX, sh->offsetY));
        }

        if (s.emboss.enabled && s.emboss.radius > 0 && (parts & Lighting)) {
            const bool invert = pressed && s.pressed.invertEmboss;
            const QColor light = withOpacity(Qt::white, s.emboss.intensity);
            const QColor dark = withOpacity(Qt::black, s.emboss.intensity);
            const qreal d = s.emboss.radius / 2.0;
            // Light from the top-left: highlight on top-left edges, shade bottom-right.
            drawInnerShadow(bp, body, shape, invert ? dark : light, s.emboss.radius, QPointF(d, d));
            drawInnerShadow(bp, body, shape, invert ? light : dark, s.emboss.radius, QPointF(-d, -d));
        }

        if (s.gloss.enabled && (parts & Lighting))
            drawGloss(bp, s.gloss, turned ? shape.boundingRect() : br, radius, shape, turned);
        if (s.shine.enabled && (parts & Lighting))
            drawShine(bp, s.shine, turned ? shape.boundingRect() : br, shape);

        if (s.border.enabled && s.border.size > 0 && (parts & Body)) {
            // Stroke twice as wide and clip to the shape: the border sits inside.
            QPen pen(s.border.color, s.border.size * 2);
            pen.setJoinStyle(Qt::RoundJoin);
            bp.save();
            bp.setClipPath(shape, Qt::IntersectClip);
            bp.strokePath(shape, pen);
            bp.restore();
        }
    }
    if (pressed)
        fx::adjustBrightness(body, s.pressed.brightness);
    p.drawImage(QPointF(0, 0), body);
    if (!(parts & Content)) {
        p.end();
        return out;
    }

    // 3. Content: LED, icon + text, centered in the body.
    paintContent(p, &out, s, l, br, centering, pressed, scale);
    p.end();
    return out;
}

} // namespace bd
