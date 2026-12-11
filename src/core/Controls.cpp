#include "core/Controls.h"

#include <QJsonArray>

#include "core/Art.h"
#include "core/ButtonRenderer.h"
#include "core/ImageEffects.h"

#include <QJsonValue>
#include <QPainter>
#include <QPainterPath>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace bd {

namespace {

// ---------------------------------------------------------------- JSON helpers

QString cstr(const QColor& c) { return c.name(QColor::HexArgb); }
QColor rcol(const QJsonObject& o, const char* k, const QColor& d)
{
    const QColor c = QColor::fromString(o.value(QLatin1String(k)).toString());
    return c.isValid() ? c : d;
}
qreal rnum(const QJsonObject& o, const char* k, qreal d)
{
    const QJsonValue v = o.value(QLatin1String(k));
    return v.isDouble() ? v.toDouble() : d;
}
bool rbool(const QJsonObject& o, const char* k, bool d)
{
    const QJsonValue v = o.value(QLatin1String(k));
    return v.isBool() ? v.toBool() : d;
}
template <typename E> E renum(const QJsonObject& o, const char* k, E d, int max)
{
    const QJsonValue v = o.value(QLatin1String(k));
    return v.isDouble() ? E(std::clamp(v.toInt(), 0, max)) : d;
}

// ---------------------------------------------------------------- geometry helpers

// Angle in degrees clockwise from 12 o'clock -> point at radius r around c.
QPointF polar(QPointF c, qreal r, qreal deg)
{
    const qreal a = qDegreesToRadians(deg);
    return {c.x() + r * std::sin(a), c.y() - r * std::cos(a)};
}

// An arc path from angle a0 to a1 (clockwise-from-12 degrees).
QPainterPath arcPath(QPointF c, qreal r, qreal a0, qreal a1)
{
    QPainterPath p;
    const QRectF rect(c.x() - r, c.y() - r, 2 * r, 2 * r);
    p.arcMoveTo(rect, 90 - a0);
    p.arcTo(rect, 90 - a0, -(a1 - a0));
    return p;
}

QImage blankLike(const QImage& like)
{
    QImage img(like.size(), QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(like.devicePixelRatio());
    img.fill(Qt::transparent);
    return img;
}

QImage newCanvas(QSizeF logical, qreal scale)
{
    QImage img(QSize(int(std::ceil(logical.width() * scale)), int(std::ceil(logical.height() * scale))),
               QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(scale);
    img.fill(Qt::transparent);
    return img;
}

QColor faded(QColor c, qreal percent)
{
    c.setAlphaF(float(c.alphaF() * std::clamp<qreal>(percent, 0, 100) / 100.0));
    return c;
}

// ---------------------------------------------------------------- knob

struct KnobGeometry {
    ButtonStyle body;        // the knob body's style (see knobBodyStyle)
    QPointF pivot;           // where the body turns, within the body's layout canvas
    QSizeF canvas;
    QSizeF bodyCanvas;
    qreal bodyRadius = 0;    // pivot to the edge the pointer starts from
    qreal ringRadius = 0;    // pivot to the farthest point of the body: the arc and ticks go outside it
    qreal arcRadius = 0;
    qreal tickInner = 0;
};

qreal maxCornerDistance(QPointF p, QSizeF size)
{
    qreal d = 0;
    for (QPointF c : {QPointF(0, 0), QPointF(size.width(), 0), QPointF(0, size.height()),
                      QPointF(size.width(), size.height())})
        d = std::max(d, std::hypot(c.x() - p.x(), c.y() - p.y()));
    return d;
}

KnobGeometry knobGeometry(const ButtonStyle& s, const KnobSettings& k, const ArtSettings& art)
{
    KnobGeometry g;
    qreal outer;
    if (art.enabled) {
        const ArtPair a = loadArt(art, ArtRole::Knob, 1.0);
        const QSizeF sz = a.a.isNull() ? QSizeF(64, 64) : a.a.logical;
        g.bodyRadius = std::min(sz.width(), sz.height()) / 2.0;
        g.bodyCanvas = sz;
        g.ringRadius = g.bodyRadius;
        outer = maxCornerDistance(a.a.isNull() ? QPointF(32, 32) : a.pivot, sz) + artEffectMargin(art, s);
    } else {
        g.body = knobBodyStyle(s);
        const ButtonRenderer::Layout l = ButtonRenderer::layout(g.body);
        const QRectF br = l.buttonRect;
        g.bodyCanvas = l.canvas;
        g.pivot = ButtonRenderer::shapeCentre(br, g.body.shape);
        g.bodyRadius = g.body.shape.width / 2.0;
        if (g.body.shape.type == ShapeType::Triangle)
            g.bodyRadius = br.height() * 2.0 / 3.0; // centre to corner
        // Everything is laid out round the pivot: room for the canvas as placed there, and
        // for the corners of a turning body.
        outer = std::max({g.pivot.x(), l.canvas.width() - g.pivot.x(), g.pivot.y(), l.canvas.height() - g.pivot.y()});
        // A square's corners reach past its edges (a rounded corner a little less).
        g.ringRadius = g.bodyRadius;
        if (g.body.shape.type == ShapeType::Rectangle) {
            const qreal rr = std::clamp<qreal>(g.body.shape.radius, 0, br.width() / 2.0);
            g.ringRadius = (g.bodyRadius - rr) * std::sqrt(2.0) + rr;
        }
        if (k.rotateBody) {
            const qreal reach = g.ringRadius;
            const qreal margin = std::max(l.canvas.width() - br.width(), l.canvas.height() - br.height()) / 2.0;
            outer = std::max(outer, reach + margin);
        }
    }
    if (k.arc) {
        g.arcRadius = g.ringRadius + k.arcGap + k.arcWidth / 2.0;
        outer = std::max(outer, g.ringRadius + k.arcGap + k.arcWidth + (k.arcGlow ? k.arcWidth * 1.5 : 0));
    }
    if (k.ticks) {
        g.tickInner = (k.arc ? g.ringRadius + k.arcGap + k.arcWidth : g.ringRadius) + k.tickGap;
        outer = std::max(outer, g.tickInner + k.tickLength + k.tickWidth);
    }
    const qreal half = std::ceil(outer + 2);
    g.canvas = QSizeF(2 * half, 2 * half);
    return g;
}

} // namespace

namespace {
QColor mixColor(const QColor& a, const QColor& b, qreal t)
{
    t = std::clamp<qreal>(t, 0, 1);
    return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t), float(a.greenF() + (b.greenF() - a.greenF()) * t),
                            float(a.blueF() + (b.blueF() - a.blueF()) * t),
                            float(a.alphaF() + (b.alphaF() - a.alphaF()) * t));
}
} // namespace

bool isKnobShape(ShapeType type)
{
    return type == ShapeType::Ellipse || type == ShapeType::Rectangle || type == ShapeType::Triangle;
}

ButtonStyle knobBodyStyle(const ButtonStyle& style)
{
    ButtonStyle b = style;
    ShapeStyle& sh = b.shape;
    qreal d = sh.width;
    if (sh.mode != SizeMode::Fixed) {
        const QSizeF body = ButtonRenderer::layout(style).buttonRect.size();
        d = std::max(body.width(), body.height());
    }
    d = std::max<qreal>(1, d);
    if (!isKnobShape(sh.type))
        sh.type = ShapeType::Ellipse;
    sh.mode = SizeMode::Fixed;
    sh.pill = false;
    sh.width = sh.height = d;
    if (sh.type == ShapeType::Triangle) {
        // Equilateral, its corners on the circle of diameter d, so it turns about its centre.
        sh.width = d * std::sqrt(3.0) / 2.0;
        sh.height = d * 0.75;
    }
    return b;
}

bool KnobSettings::tickLit(int i, int n, qreal t, qreal v) const
{
    if (!tickLightUp)
        return true;
    v = std::clamp<qreal>(v, 0, 1);
    const bool full = sweep >= 359.9;
    if (tickNearestOnly) {
        if (n <= 1)
            return true;
        const int nearest = full ? int(std::lround(v * n)) % n : int(std::lround(v * (n - 1)));
        return i == nearest;
    }
    const qreal eps = 1e-6;
    if (arc && arcBipolar)
        return v >= 0.5 ? (t >= 0.5 - eps && t <= v + eps) : (t <= 0.5 + eps && t >= v - eps);
    return t <= v + eps;
}

QColor KnobSettings::arcColorAt(qreal t) const
{
    t = std::clamp<qreal>(t, 0, 1);
    switch (arcColoring) {
    case ArcColoring::Solid:
        return arcFill;
    case ArcColoring::Gradient:
        if (!arcGradUseMid)
            return mixColor(arcGradStart, arcGradEnd, t);
        return t < 0.5 ? mixColor(arcGradStart, arcGradMid, t * 2) : mixColor(arcGradMid, arcGradEnd, t * 2 - 1);
    case ArcColoring::Zones: {
        const qreal m = std::clamp<qreal>(arcZoneMidFrom, 0, 100) / 100.0;
        const qreal h = std::max(m, std::clamp<qreal>(arcZoneHighFrom, 0, 100) / 100.0);
        if (!arcZoneBlend)
            return t >= h ? arcZoneHigh : t >= m ? arcZoneMid : arcZoneLow;
        const qreal w = 0.04; // blend width either side of a boundary
        if (t < m - w) return arcZoneLow;
        if (t < m + w) return mixColor(arcZoneLow, arcZoneMid, (t - (m - w)) / (2 * w));
        if (t < h - w) return arcZoneMid;
        if (t < h + w) return mixColor(arcZoneMid, arcZoneHigh, (t - (h - w)) / (2 * w));
        return arcZoneHigh;
    }
    case ArcColoring::MatchTicks: {
        if (!tickColorsEnabled || tickCount <= 1)
            return tickColor;
        const bool full = sweep >= 359.9;
        const qreal x = t * (full ? tickCount : tickCount - 1);
        const int i = std::clamp(int(std::floor(x)), 0, tickCount - 1);
        const int j = full ? (i + 1) % tickCount : std::min(i + 1, tickCount - 1);
        return mixColor(tickColorAt(i), tickColorAt(j), x - i);
    }
    }
    return arcFill;
}

namespace {

QImage renderKnob(const ButtonStyle& s, const KnobSettings& k, const ArtSettings& art, qreal v, qreal scale,
                  QSizeF minCanvas)
{
    const KnobGeometry g = knobGeometry(s, k, art);
    const QSizeF canvas = g.canvas.expandedTo(minCanvas);
    QImage out = newCanvas(canvas, scale);
    const QPointF c(canvas.width() / 2.0, canvas.height() / 2.0);
    const qreal a0 = -k.sweep / 2.0, a1 = k.sweep / 2.0;
    const qreal av = a0 + std::clamp<qreal>(v, 0, 1) * k.sweep;

    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);

    if (k.ticks && k.tickCount > 0) {
        QPen pen(k.tickColor, k.tickWidth, Qt::SolidLine, Qt::RoundCap);
        p.setPen(pen);
        const bool full = k.sweep >= 359.9;
        const int n = k.tickCount;
        if (k.tickLightUp && k.tickGlow) {
            // Soft glow behind the lit ticks.
            QImage glow = blankLike(out);
            {
                QPainter gp(&glow);
                gp.setRenderHint(QPainter::Antialiasing);
                for (int i = 0; i < n; ++i) {
                    const qreal t = n == 1 ? 0.5 : qreal(i) / (full ? n : n - 1);
                    if (!k.tickLit(i, n, t, v))
                        continue;
                    const qreal a = a0 + t * k.sweep;
                    gp.setPen(QPen(k.tickColorAt(i), k.tickWidth * 2.2, Qt::SolidLine, Qt::RoundCap));
                    gp.drawLine(polar(c, g.tickInner, a), polar(c, g.tickInner + k.tickLength, a));
                }
            }
            fx::gaussianBlur(glow, std::max<qreal>(1.5, k.tickWidth * 1.5) * scale);
            p.drawImage(QPointF(0, 0), glow);
        }
        for (int i = 0; i < n; ++i) {
            const qreal t = n == 1 ? 0.5 : qreal(i) / (full ? n : n - 1);
            const qreal a = a0 + t * k.sweep;
            pen.setColor(k.tickLit(i, n, t, v) ? k.tickColorAt(i) : k.tickOffColorAt(i));
            p.setPen(pen);
            p.drawLine(polar(c, g.tickInner, a), polar(c, g.tickInner + k.tickLength, a));
        }
    }

    if (k.arc) {
        p.setBrush(Qt::NoBrush);
        const bool solid = k.arcColoring == ArcColoring::Solid;
        // Position along the sweep (0..1) of an angle.
        auto along = [&](qreal a) { return std::abs(a1 - a0) < 1e-6 ? 0.0 : (a - a0) / (a1 - a0); };
        // Strokes the arc from `fromA` to `toA`, coloured along the sweep (short overlapping
        // segments, rounded ends in the end colours).
        auto stroke = [&](QPainter& q, qreal fromA, qreal toA, qreal width, qreal alpha) {
            if (solid) {
                QColor col = k.arcFill;
                col.setAlphaF(float(col.alphaF() * alpha));
                q.setPen(QPen(col, width, Qt::SolidLine, Qt::RoundCap));
                q.drawPath(arcPath(c, g.arcRadius, fromA, toA));
                return;
            }
            const qreal span = toA - fromA;
            const int n = std::max(1, int(std::ceil(std::abs(span) / 2.0)));
            auto colAt = [&](qreal a) {
                QColor col = k.arcColorAt(along(a));
                col.setAlphaF(float(col.alphaF() * alpha));
                return col;
            };
            for (int i = 0; i < n; ++i) {
                const qreal s0 = fromA + span * i / n, s1 = fromA + span * (i + 1) / n;
                const qreal pad = i + 1 < n ? 0.4 * (span > 0 ? 1 : -1) : 0; // overlap to hide seams
                q.setPen(QPen(colAt((s0 + s1) / 2.0), width, Qt::SolidLine, Qt::FlatCap));
                q.drawPath(arcPath(c, g.arcRadius, std::min(s0, s1 + pad), std::max(s0, s1 + pad)));
            }
            for (qreal endA : {fromA, toA}) {
                q.setPen(QPen(colAt(endA), width, Qt::SolidLine, Qt::RoundCap));
                const QPointF pt = polar(c, g.arcRadius, endA);
                q.drawLine(pt, pt);
            }
        };
        if (k.arcColorTrack && !solid) {
            // Drawn opaque on a layer, then faded, so overlapping segments leave no stripes.
            QImage track = blankLike(out);
            {
                QPainter tp(&track);
                tp.setRenderHint(QPainter::Antialiasing);
                stroke(tp, a0, a1, k.arcWidth, 1.0);
            }
            p.save();
            p.setOpacity(std::clamp<qreal>(k.arcTrackOpacity, 0, 100) / 100.0);
            p.drawImage(QPointF(0, 0), track);
            p.restore();
        } else {
            p.setPen(QPen(k.arcTrack, k.arcWidth, Qt::SolidLine, Qt::RoundCap));
            p.drawPath(arcPath(c, g.arcRadius, a0, a1));
        }
        const qreal from = k.arcBipolar ? 0.0 : a0;
        if (std::abs(av - from) > 0.01) {
            const qreal lo = std::min(from, av), hi = std::max(from, av);
            if (k.arcGlow) {
                QImage glow = blankLike(out);
                {
                    QPainter gp(&glow);
                    gp.setRenderHint(QPainter::Antialiasing);
                    stroke(gp, lo, hi, k.arcWidth * 1.6, 1.0);
                }
                fx::gaussianBlur(glow, k.arcWidth * 0.8 * scale);
                p.drawImage(QPointF(0, 0), glow);
            }
            stroke(p, lo, hi, k.arcWidth, 1.0);
        }
    }

    if (art.enabled) {
        // Your art: a body with a pointer layer, or one image, turned about the pivot (the
        // art's visible centre unless set by hand). The body turns too unless "Turn the
        // whole knob" is off. Gloss is added afterwards so the light stays put.
        const ArtPair a = loadArt(art, ArtRole::Knob, scale);
        if (!a.a.isNull()) {
            QImage layer = blankLike(out);
            {
                QPainter lp(&layer);
                lp.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
                auto drawTurned = [&](const QImage& img, bool turn) {
                    lp.save();
                    lp.translate(c);
                    if (turn)
                        lp.rotate(av + art.angleOffset);
                    lp.translate(-a.pivot);
                    lp.drawImage(QPointF(0, 0), img);
                    lp.restore();
                };
                drawTurned(a.a.image, a.b.isNull() || k.rotateBody);
                if (!a.b.isNull())
                    drawTurned(a.b.image, true);
            }
            if (art.gloss)
                fx::applyGloss(layer, art.glossType, art.glossOpacity, art.glossSize);
            applyArtLighting(layer, art, s);          // still while the art turns
            drawArtShadows(p, layer, QPointF(0, 0), art, s);
            p.drawImage(QPointF(0, 0), layer);
            if (art.fxLabel)
                drawArtLabel(p, c, g.bodyCanvas, art, s, false, scale);
        }
        p.end();
        return out;
    }

    // Body: the ordinary button renderer, its pivot on the knob's centre. When the body
    // turns, its fill, border and grip ridges turn; shadows, emboss and gloss are cast by
    // the turned outline under still light, the way light falls on a real knob.
    using BR = ButtonRenderer;
    const ButtonStyle& b = g.body;
    const BR::Layout l = BR::layout(b);
    // render() centres the layout canvas in `canvas`; shift so the pivot lands on c.
    const QSizeF drawn = canvas.expandedTo(l.canvas);
    const QPointF bodyOrigin((drawn.width() - l.canvas.width()) / 2.0, (drawn.height() - l.canvas.height()) / 2.0);
    const QPointF bodyAt = c - (bodyOrigin + g.pivot);
    const qreal turn = k.rotateBody ? av : 0.0;
    const bool gripped = k.grip && k.gripCount > 0 && k.gripDepth > 0;
    if (!gripped) {
        p.drawImage(bodyAt, BR::render(b, ButtonState::Normal, scale, canvas, BR::Shadows | BR::Body | BR::Lighting, turn));
    } else {
        p.drawImage(bodyAt, BR::render(b, ButtonState::Normal, scale, canvas, BR::Shadows | BR::Body, turn));
        p.save();
        p.translate(c);
        p.rotate(turn);
        p.translate(-c);
        const QRectF br = l.buttonRect.translated(c - g.pivot);
        p.setClipPath(BR::buttonShape(br, b.shape), Qt::IntersectClip);
        const qreal outerR = std::max(br.width(), br.height()) + 1;
        const qreal innerR = g.bodyRadius - k.gripDepth;
        QColor light(255, 255, 255, std::min(255, k.gripColor.alpha() / 2));
        const qreal step = 360.0 / k.gripCount;
        const qreal nudge = std::clamp<qreal>(k.gripWidth / std::max<qreal>(1, g.bodyRadius) * 57.3, 0.3, step / 3);
        for (int i = 0; i < k.gripCount; ++i) {
            const qreal ang = i * step;
            p.setPen(QPen(light, k.gripWidth * 0.7, Qt::SolidLine, Qt::FlatCap));
            p.drawLine(polar(c, innerR, ang + nudge), polar(c, outerR, ang + nudge));
            p.setPen(QPen(k.gripColor, k.gripWidth, Qt::SolidLine, Qt::FlatCap));
            p.drawLine(polar(c, innerR, ang), polar(c, outerR, ang));
        }
        p.restore();
        p.drawImage(bodyAt, BR::render(b, ButtonState::Normal, scale, canvas, BR::Lighting, turn));
    }

    // Pointer, drawn pointing up and rotated to the value.
    if (k.pointer != PointerType::None) {
        qreal r = g.bodyRadius;
        if (b.shape.type == ShapeType::Triangle) {
            // From the top corner: start where its rounding leaves the tip.
            const qreal side = l.buttonRect.width();
            r -= std::min(std::max<qreal>(0, b.shape.radius), side / 2.0) * 0.5;
        }
        const qreal edge = r * (1.0 - std::clamp<qreal>(k.pointerInset, 0, 100) / 100.0);
        p.save();
        p.translate(c);
        p.rotate(av);
        p.setPen(Qt::NoPen);
        p.setBrush(k.pointerColor);
        switch (k.pointer) {
        case PointerType::Line: {
            const qreal len = r * std::clamp<qreal>(k.pointerLength, 0, 100) / 100.0;
            p.setPen(QPen(k.pointerColor, k.pointerWidth, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(0, -edge), QPointF(0, -edge + len));
            break;
        }
        case PointerType::Dot: {
            const qreal d = k.pointerWidth * 2.0;
            p.drawEllipse(QPointF(0, -edge + d / 2.0), d / 2.0, d / 2.0);
            break;
        }
        case PointerType::Notch: {
            const qreal len = r * std::clamp<qreal>(k.pointerLength, 0, 100) / 100.0;
            const qreal w = k.pointerWidth * 1.6;
            p.drawRoundedRect(QRectF(-w / 2.0, -r, w, len + (r - edge)), w / 3.0, w / 3.0);
            break;
        }
        case PointerType::Triangle: {
            const qreal h = k.pointerWidth * 3.0;
            QPolygonF tri;
            tri << QPointF(0, -edge) << QPointF(-h / 2.0, -edge + h) << QPointF(h / 2.0, -edge + h);
            p.drawPolygon(tri);
            break;
        }
        case PointerType::None: break;
        }
        p.restore();
    }
    // The label stays upright and still on top.
    p.drawImage(bodyAt, BR::render(b, ButtonState::Normal, scale, canvas, BR::Content));
    p.end();
    return out;
}

// ---------------------------------------------------------------- fader / slider

struct FaderGeometry {
    QSizeF canvas;
    QSizeF capCanvas;
    QSizeF capBody;      // along, across
    qreal along0 = 0;    // where the track starts along the axis
    qreal tickOffset = 0;
};

FaderGeometry faderGeometry(const ButtonStyle& s, const FaderSettings& f, const ArtSettings& art)
{
    FaderGeometry g;
    ButtonRenderer::Layout l;
    if (art.enabled) {
        const ArtPair a = loadArt(art, ArtRole::Cap, 1.0);
        const QSizeF sz = a.a.isNull() ? QSizeF(30, 46) : a.a.logical;
        const qreal m = artEffectMargin(art, s);
        l.canvas = sz + QSizeF(2 * m, 2 * m);
        l.buttonRect = QRectF(QPointF(m, m), sz);
    } else {
        l = ButtonRenderer::layout(s);
    }
    const bool vert = f.orientation == FaderOrientation::Vertical;
    g.capCanvas = l.canvas;
    const QSizeF body = l.buttonRect.size();
    g.capBody = vert ? QSizeF(body.height(), body.width()) : body;
    const QSizeF capC = vert ? QSizeF(l.canvas.height(), l.canvas.width()) : l.canvas;

    const qreal capMarginAlong = (capC.width() - g.capBody.width()) / 2.0;
    const qreal along = f.length + 2 * capMarginAlong;
    g.along0 = capMarginAlong;
    g.tickOffset = std::max(f.trackThickness, g.capBody.height()) / 2.0 + f.tickGap;
    qreal across = capC.height();
    if (f.ticks)
        across = std::max(across, 2 * (g.tickOffset + f.tickLength) + 4);
    across = std::max(across, f.trackThickness + 4);
    g.canvas = vert ? QSizeF(std::ceil(across), std::ceil(along)) : QSizeF(std::ceil(along), std::ceil(across));
    return g;
}

QImage renderFader(const ButtonStyle& s, const FaderSettings& f, const ArtSettings& art, qreal v, qreal scale,
                   QSizeF minCanvas)
{
    const FaderGeometry g = faderGeometry(s, f, art);
    const QSizeF canvas = g.canvas.expandedTo(minCanvas);
    QImage out = newCanvas(canvas, scale);
    const bool vert = f.orientation == FaderOrientation::Vertical;
    const QSizeF extra = (canvas - g.canvas) / 2.0;

    // Work in (along, across) and map to x/y. Value 0 is at the bottom (vertical) or left.
    const qreal acrossMid = (vert ? g.canvas.width() : g.canvas.height()) / 2.0;
    auto pt = [&](qreal along, qreal across) {
        return vert ? QPointF(extra.width() + across, extra.height() + g.canvas.height() - along)
                    : QPointF(extra.width() + along, extra.height() + across);
    };
    auto rect = [&](qreal a0, qreal a1, qreal c0, qreal c1) { return QRectF(pt(a0, c0), pt(a1, c1)).normalized(); };

    const qreal t0 = g.along0, t1 = g.along0 + f.length;
    const qreal travel0 = t0 + f.endMargin + g.capBody.width() / 2.0;
    const qreal travel1 = t1 - f.endMargin - g.capBody.width() / 2.0;
    const qreal pos = travel0 + (travel1 - travel0) * std::clamp<qreal>(v, 0, 1);
    const qreal th = f.trackThickness;

    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);

    if (f.ticks && f.tickCount > 0) {
        p.setPen(QPen(f.tickColor, 1.5, Qt::SolidLine, Qt::FlatCap));
        for (int i = 0; i < f.tickCount; ++i) {
            const qreal a = f.tickCount == 1 ? (travel0 + travel1) / 2
                                             : travel0 + (travel1 - travel0) * i / (f.tickCount - 1);
            const qreal len = (i == 0 || i == f.tickCount - 1 || i == f.tickCount / 2) ? f.tickLength
                                                                                       : f.tickLength * 0.6;
            for (int side : {-1, 1})
                p.drawLine(pt(a, acrossMid + side * g.tickOffset), pt(a, acrossMid + side * (g.tickOffset + len)));
        }
    }

    // Track with a darker edge, then the value fill.
    const QRectF track = rect(t0, t1, acrossMid - th / 2, acrossMid + th / 2);
    p.setPen(QPen(f.trackEdge, 1));
    p.setBrush(f.trackColor);
    p.drawRoundedRect(track.adjusted(0.5, 0.5, -0.5, -0.5), th / 2, th / 2);
    if (f.fill && pos > t0) {
        p.setPen(Qt::NoPen);
        p.setBrush(f.fillColor);
        p.drawRoundedRect(rect(t0, pos, acrossMid - th / 2 + 1, acrossMid + th / 2 - 1), th / 2, th / 2);
    }

    // Cap: the button renderer, centred at the value position.
    QImage cap;
    if (art.enabled) {
        const ArtLayer capArt = loadArt(art, ArtRole::Cap, scale).a;
        cap = capArt.image.copy();
        if (art.gloss)
            fx::applyGloss(cap, art.glossType, art.glossOpacity, art.glossSize);
        if (!cap.isNull())
            cap = decorateArt(cap, capArt.logical, art, s, scale, true, true, false);
    } else {
        cap = ButtonRenderer::render(s, ButtonState::Normal, scale);
    }
    const QPointF capCentre = pt(pos, acrossMid);
    p.drawImage(capCentre - QPointF(g.capCanvas.width() / 2.0, g.capCanvas.height() / 2.0), cap);
    if (f.capLine && !art.enabled) {
        p.setPen(QPen(f.capLineColor, 2, Qt::SolidLine, Qt::FlatCap));
        const qreal half = g.capBody.height() * 0.4;
        p.drawLine(pt(pos, acrossMid - half), pt(pos, acrossMid + half));
    }
    p.end();
    return out;
}

// ---------------------------------------------------------------- meter

ButtonStyle housingStyle(const ButtonStyle& s, const MeterSettings& m)
{
    ButtonStyle h = s;
    const bool vert = m.direction == MeterDirection::Up || m.direction == MeterDirection::Down;
    h.text.text.clear();
    h.icon.svgPath.clear();
    h.shape.type = ShapeType::Rectangle;
    h.shape.mode = SizeMode::Fixed;
    h.shape.width = (vert ? m.thickness : m.length) + 2 * m.housingPadding;
    h.shape.height = (vert ? m.length : m.thickness) + 2 * m.housingPadding;
    return h;
}

QSizeF meterCanvas(const ButtonStyle& s, const MeterSettings& m, const ArtSettings& art)
{
    if (art.enabled) {
        const ArtPair a = loadArt(art, ArtRole::Meter, 1.0);
        const QSizeF sz = a.a.logical.expandedTo(a.b.logical);
        const qreal m = artEffectMargin(art, s);
        return sz.isEmpty() ? QSizeF(20, 200)
                            : QSizeF(std::ceil(sz.width() + 2 * m), std::ceil(sz.height() + 2 * m));
    }
    const bool vert = m.direction == MeterDirection::Up || m.direction == MeterDirection::Down;
    const qreal glow = m.glow ? m.thickness * 0.6 : 0;
    QSizeF bare(vert ? m.thickness : m.length, vert ? m.length : m.thickness);
    bare += QSizeF(2 * (glow + 2), 2 * (glow + 2));
    if (m.housing)
        bare = bare.expandedTo(ButtonRenderer::layout(housingStyle(s, m)).canvas);
    return QSizeF(std::ceil(bare.width()), std::ceil(bare.height()));
}

QImage renderMeter(const ButtonStyle& s, const MeterSettings& m, const ArtSettings& art, qreal v, qreal scale,
                   QSizeF minCanvas)
{
    const QSizeF canvas = meterCanvas(s, m, art).expandedTo(minCanvas);
    QImage out = newCanvas(canvas, scale);
    if (art.enabled) {
        // Layered meter art: the "off" image, with the "on" image revealed up to the value.
        // With a single image, it is shown dimmed and revealed at full strength.
        const ArtPair a = loadArt(art, ArtRole::Meter, scale);
        if (a.a.isNull())
            return out;
        const ArtLayer& on = a.b.isNull() ? a.a : a.b;
        const QPointF o((canvas.width() - a.a.logical.width()) / 2.0, (canvas.height() - a.a.logical.height()) / 2.0);
        const QRectF r(o, on.logical);
        const qreal vv = std::clamp<qreal>(v, 0, 1);
        QRectF lit;
        switch (m.direction) {
        case MeterDirection::Up: lit = QRectF(r.left(), r.bottom() - r.height() * vv, r.width(), r.height() * vv); break;
        case MeterDirection::Down: lit = QRectF(r.left(), r.top(), r.width(), r.height() * vv); break;
        case MeterDirection::Right: lit = QRectF(r.left(), r.top(), r.width() * vv, r.height()); break;
        case MeterDirection::Left: lit = QRectF(r.right() - r.width() * vv, r.top(), r.width() * vv, r.height()); break;
        }
        QPainter p(&out);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        if (a.b.isNull())
            p.setOpacity(std::clamp<qreal>(m.offOpacity, 0, 100) / 100.0);
        QImage offImg = a.a.image.copy(), onImg = on.image.copy();
        if (art.gloss) {
            fx::applyGloss(offImg, art.glossType, art.glossOpacity, art.glossSize);
            fx::applyGloss(onImg, art.glossType, art.glossOpacity, art.glossSize);
        }
        applyArtLighting(offImg, art, s);
        applyArtLighting(onImg, art, s);
        drawArtShadows(p, offImg, o, art, s);
        p.drawImage(o, offImg);
        p.setOpacity(1.0);
        p.setClipRect(lit);
        p.drawImage(o, onImg);
        return out;
    }
    const bool vert = m.direction == MeterDirection::Up || m.direction == MeterDirection::Down;
    const QPointF c(canvas.width() / 2.0, canvas.height() / 2.0);
    const QRectF area(c.x() - (vert ? m.thickness : m.length) / 2.0, c.y() - (vert ? m.length : m.thickness) / 2.0,
                      vert ? m.thickness : m.length, vert ? m.length : m.thickness);

    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    if (m.housing) {
        const ButtonStyle h = housingStyle(s, m);
        const QImage img = ButtonRenderer::render(h, ButtonState::Normal, scale);
        const QSizeF hs = ButtonRenderer::layout(h).canvas;
        p.drawImage(QPointF(c.x() - hs.width() / 2.0, c.y() - hs.height() / 2.0), img);
    }

    const int n = std::max(1, m.segments);
    const qreal segLen = (m.length - (n - 1) * m.gap) / n;
    // Rect for the part [f0, f1] (0..1 within the segment) of segment i, from the start end.
    auto segRect = [&](int i, qreal f0, qreal f1) {
        const qreal s0 = i * (segLen + m.gap) + f0 * segLen;
        const qreal s1 = i * (segLen + m.gap) + f1 * segLen;
        switch (m.direction) {
        case MeterDirection::Up: return QRectF(area.left(), area.bottom() - s1, area.width(), s1 - s0);
        case MeterDirection::Down: return QRectF(area.left(), area.top() + s0, area.width(), s1 - s0);
        case MeterDirection::Right: return QRectF(area.left() + s0, area.top(), s1 - s0, area.height());
        case MeterDirection::Left: return QRectF(area.right() - s1, area.top(), s1 - s0, area.height());
        }
        return QRectF();
    };
    auto zoneColor = [&](int i) {
        const qreal at = (i + 0.5) / n * 100.0;
        return at >= m.highFrom ? m.highColor : at >= m.midFrom ? m.midColor : m.lowColor;
    };
    const qreal lit = std::clamp<qreal>(v, 0, 1) * n;
    const int litWhole = m.stepped ? int(std::lround(lit)) : int(std::floor(lit));
    const qreal partial = m.stepped ? 0 : lit - litWhole;
    const qreal r = std::min({m.segmentRadius, segLen / 2, m.thickness / 2});

    p.setPen(Qt::NoPen);
    for (int i = 0; i < n; ++i) {
        p.setBrush(faded(zoneColor(i), m.offOpacity));
        p.drawRoundedRect(segRect(i, 0, 1), r, r);
    }
    auto drawLit = [&](QPainter& pp) {
        pp.setPen(Qt::NoPen);
        for (int i = 0; i < n; ++i) {
            const qreal amount = i < litWhole ? 1.0 : (i == litWhole ? partial : 0.0);
            if (amount <= 0.001)
                continue;
            pp.setBrush(zoneColor(i));
            pp.drawRoundedRect(segRect(i, 0, amount), r, r);
        }
    };
    if (m.glow) {
        QImage glow = blankLike(out);
        {
            QPainter gp(&glow);
            gp.setRenderHint(QPainter::Antialiasing);
            drawLit(gp);
        }
        fx::gaussianBlur(glow, m.thickness * 0.3 * scale);
        p.drawImage(QPointF(0, 0), glow);
    }
    drawLit(p);
    p.end();
    return out;
}

} // namespace

// ---------------------------------------------------------------- public

QSizeF controlCanvas(ControlKind kind, const ButtonStyle& style, const ControlSettings& c)
{
    ButtonStyle s = style;
    s.led.enabled = false; // LEDs belong to buttons and toggles
    switch (kind) {
    case ControlKind::Knob: return knobGeometry(s, c.knob, c.art).canvas;
    case ControlKind::Fader: return faderGeometry(s, c.fader, c.art).canvas;
    case ControlKind::Meter: return meterCanvas(s, c.meter, c.art);
    }
    return {};
}

QImage renderControl(ControlKind kind, const ButtonStyle& style, const ControlSettings& c, qreal value, qreal scale,
                     QSizeF minCanvas)
{
    ButtonStyle s = style;
    s.led.enabled = false;
    switch (kind) {
    case ControlKind::Knob: return renderKnob(s, c.knob, c.art, value, scale, minCanvas);
    case ControlKind::Fader: return renderFader(s, c.fader, c.art, value, scale, minCanvas);
    case ControlKind::Meter: return renderMeter(s, c.meter, c.art, value, scale, minCanvas);
    }
    return {};
}

QJsonObject ControlSettings::toJson() const
{
    const KnobSettings& k = knob;
    const FaderSettings& f = fader;
    const MeterSettings& m = meter;
    const ArtSettings& a = art;
    return {
        {"art", QJsonObject{{"enabled", a.enabled}, {"image", a.image}, {"image2", a.image2},
                            {"autoPivot", a.autoPivot}, {"pivotX", a.pivotX}, {"pivotY", a.pivotY},
                            {"scale", a.scale}, {"angleOffset", a.angleOffset}, {"gloss", a.gloss},
                            {"glossType", a.glossType}, {"glossOpacity", a.glossOpacity},
                            {"glossSize", a.glossSize}, {"fxShadows", a.fxShadows}, {"fxGloss", a.fxGloss},
                            {"fxShine", a.fxShine}, {"fxReflection", a.fxReflection}, {"fxLabel", a.fxLabel},
                            {"labelMovesWithPress", a.labelMovesWithPress},
                            {"labelOffsetX", a.labelOffsetX}, {"labelOffsetY", a.labelOffsetY}}},
        {"knob", QJsonObject{{"sweep", k.sweep}, {"pointer", int(k.pointer)}, {"pointerColor", cstr(k.pointerColor)},
                             {"pointerLength", k.pointerLength}, {"pointerWidth", k.pointerWidth},
                             {"pointerInset", k.pointerInset}, {"ticks", k.ticks}, {"tickCount", k.tickCount},
                             {"tickLength", k.tickLength}, {"tickWidth", k.tickWidth}, {"tickGap", k.tickGap},
                             {"tickColor", cstr(k.tickColor)}, {"tickColorsEnabled", k.tickColorsEnabled},
                             {"tickColors", [&] {
                                  QJsonArray a;
                                  for (const QColor& c : k.tickColors)
                                      a.append(cstr(c));
                                  return a;
                              }()},
                             {"tickLightUp", k.tickLightUp}, {"tickNearestOnly", k.tickNearestOnly},
                             {"tickOffColor", cstr(k.tickOffColor)}, {"tickOffOpacity", k.tickOffOpacity},
                             {"tickGlow", k.tickGlow},
                             {"tickOffColors", [&] {
                                  QJsonArray a;
                                  for (const QColor& c : k.tickOffColors)
                                      a.append(cstr(c));
                                  return a;
                              }()},
                             {"arcColoring", int(k.arcColoring)}, {"arcGradStart", cstr(k.arcGradStart)},
                             {"arcGradMid", cstr(k.arcGradMid)}, {"arcGradEnd", cstr(k.arcGradEnd)},
                             {"arcGradUseMid", k.arcGradUseMid}, {"arcZoneLow", cstr(k.arcZoneLow)},
                             {"arcZoneMid", cstr(k.arcZoneMid)}, {"arcZoneHigh", cstr(k.arcZoneHigh)},
                             {"arcZoneMidFrom", k.arcZoneMidFrom}, {"arcZoneHighFrom", k.arcZoneHighFrom},
                             {"arcZoneBlend", k.arcZoneBlend}, {"arcColorTrack", k.arcColorTrack},
                             {"arcTrackOpacity", k.arcTrackOpacity},
                             {"arc", k.arc}, {"arcWidth", k.arcWidth},
                             {"arcGap", k.arcGap}, {"arcTrack", cstr(k.arcTrack)}, {"arcFill", cstr(k.arcFill)},
                             {"arcBipolar", k.arcBipolar}, {"arcGlow", k.arcGlow},
                             {"rotateBody", k.rotateBody}, {"grip", k.grip}, {"gripCount", k.gripCount},
                             {"gripDepth", k.gripDepth}, {"gripWidth", k.gripWidth},
                             {"gripColor", cstr(k.gripColor)}}},
        {"fader", QJsonObject{{"orientation", int(f.orientation)}, {"length", f.length},
                              {"trackThickness", f.trackThickness}, {"trackColor", cstr(f.trackColor)},
                              {"trackEdge", cstr(f.trackEdge)}, {"fill", f.fill}, {"fillColor", cstr(f.fillColor)},
                              {"endMargin", f.endMargin}, {"ticks", f.ticks}, {"tickCount", f.tickCount},
                              {"tickLength", f.tickLength}, {"tickGap", f.tickGap}, {"tickColor", cstr(f.tickColor)},
                              {"capLine", f.capLine}, {"capLineColor", cstr(f.capLineColor)}}},
        {"meter", QJsonObject{{"direction", int(m.direction)}, {"length", m.length}, {"thickness", m.thickness},
                              {"segments", m.segments}, {"gap", m.gap}, {"segmentRadius", m.segmentRadius},
                              {"stepped", m.stepped}, {"lowColor", cstr(m.lowColor)}, {"midColor", cstr(m.midColor)},
                              {"highColor", cstr(m.highColor)}, {"midFrom", m.midFrom}, {"highFrom", m.highFrom},
                              {"offOpacity", m.offOpacity}, {"glow", m.glow}, {"housing", m.housing},
                              {"housingPadding", m.housingPadding}}},
    };
}

ControlSettings ControlSettings::fromJson(const QJsonObject& o)
{
    ControlSettings c;
    const ControlSettings d;
    const QJsonObject ar = o.value("art").toObject();
    c.art.enabled = rbool(ar, "enabled", d.art.enabled);
    c.art.image = ar.value("image").toString();
    c.art.image2 = ar.value("image2").toString();
    c.art.autoPivot = rbool(ar, "autoPivot", d.art.autoPivot);
    c.art.pivotX = rnum(ar, "pivotX", d.art.pivotX);
    c.art.pivotY = rnum(ar, "pivotY", d.art.pivotY);
    c.art.scale = rnum(ar, "scale", d.art.scale);
    c.art.angleOffset = rnum(ar, "angleOffset", d.art.angleOffset);
    c.art.gloss = rbool(ar, "gloss", d.art.gloss);
    c.art.glossType = std::clamp(int(rnum(ar, "glossType", d.art.glossType)), 0, 1);
    c.art.glossOpacity = std::clamp<qreal>(rnum(ar, "glossOpacity", d.art.glossOpacity), 0, 100);
    c.art.glossSize = std::clamp<qreal>(rnum(ar, "glossSize", d.art.glossSize), 1, 100);
    c.art.fxShadows = rbool(ar, "fxShadows", d.art.fxShadows);
    c.art.fxGloss = rbool(ar, "fxGloss", d.art.fxGloss);
    c.art.fxShine = rbool(ar, "fxShine", d.art.fxShine);
    c.art.fxReflection = rbool(ar, "fxReflection", d.art.fxReflection);
    c.art.fxLabel = rbool(ar, "fxLabel", d.art.fxLabel);
    c.art.labelMovesWithPress = rbool(ar, "labelMovesWithPress", d.art.labelMovesWithPress);
    c.art.labelOffsetX = rnum(ar, "labelOffsetX", d.art.labelOffsetX);
    c.art.labelOffsetY = rnum(ar, "labelOffsetY", d.art.labelOffsetY);

    const QJsonObject k = o.value("knob").toObject();
    c.knob.sweep = rnum(k, "sweep", d.knob.sweep);
    c.knob.pointer = renum(k, "pointer", d.knob.pointer, 4);
    c.knob.pointerColor = rcol(k, "pointerColor", d.knob.pointerColor);
    c.knob.pointerLength = rnum(k, "pointerLength", d.knob.pointerLength);
    c.knob.pointerWidth = rnum(k, "pointerWidth", d.knob.pointerWidth);
    c.knob.pointerInset = rnum(k, "pointerInset", d.knob.pointerInset);
    c.knob.ticks = rbool(k, "ticks", d.knob.ticks);
    c.knob.tickCount = int(rnum(k, "tickCount", d.knob.tickCount));
    c.knob.tickLength = rnum(k, "tickLength", d.knob.tickLength);
    c.knob.tickWidth = rnum(k, "tickWidth", d.knob.tickWidth);
    c.knob.tickGap = rnum(k, "tickGap", d.knob.tickGap);
    c.knob.tickColor = rcol(k, "tickColor", d.knob.tickColor);
    c.knob.tickColorsEnabled = rbool(k, "tickColorsEnabled", d.knob.tickColorsEnabled);
    c.knob.tickLightUp = rbool(k, "tickLightUp", d.knob.tickLightUp);
    c.knob.tickNearestOnly = rbool(k, "tickNearestOnly", d.knob.tickNearestOnly);
    c.knob.tickOffColor = rcol(k, "tickOffColor", d.knob.tickOffColor);
    c.knob.tickOffOpacity = std::clamp<qreal>(rnum(k, "tickOffOpacity", d.knob.tickOffOpacity), 0, 100);
    c.knob.tickGlow = rbool(k, "tickGlow", d.knob.tickGlow);
    c.knob.tickOffColors.clear();
    for (const QJsonValue& v : k.value("tickOffColors").toArray()) {
        const QColor col = QColor::fromString(v.toString());
        c.knob.tickOffColors.push_back(col.isValid() ? col : c.knob.tickOffColor);
    }
    c.knob.arcColoring = ArcColoring(std::clamp(int(rnum(k, "arcColoring", 0)), 0, 3));
    c.knob.arcGradStart = rcol(k, "arcGradStart", d.knob.arcGradStart);
    c.knob.arcGradMid = rcol(k, "arcGradMid", d.knob.arcGradMid);
    c.knob.arcGradEnd = rcol(k, "arcGradEnd", d.knob.arcGradEnd);
    c.knob.arcGradUseMid = rbool(k, "arcGradUseMid", d.knob.arcGradUseMid);
    c.knob.arcZoneLow = rcol(k, "arcZoneLow", d.knob.arcZoneLow);
    c.knob.arcZoneMid = rcol(k, "arcZoneMid", d.knob.arcZoneMid);
    c.knob.arcZoneHigh = rcol(k, "arcZoneHigh", d.knob.arcZoneHigh);
    c.knob.arcZoneMidFrom = std::clamp<qreal>(rnum(k, "arcZoneMidFrom", d.knob.arcZoneMidFrom), 0, 100);
    c.knob.arcZoneHighFrom = std::clamp<qreal>(rnum(k, "arcZoneHighFrom", d.knob.arcZoneHighFrom), 0, 100);
    c.knob.arcZoneBlend = rbool(k, "arcZoneBlend", d.knob.arcZoneBlend);
    c.knob.arcColorTrack = rbool(k, "arcColorTrack", d.knob.arcColorTrack);
    c.knob.arcTrackOpacity = std::clamp<qreal>(rnum(k, "arcTrackOpacity", d.knob.arcTrackOpacity), 0, 100);
    c.knob.tickColors.clear();
    for (const QJsonValue& v : k.value("tickColors").toArray()) {
        const QColor col = QColor::fromString(v.toString());
        c.knob.tickColors.push_back(col.isValid() ? col : c.knob.tickColor);
    }
    c.knob.arc = rbool(k, "arc", d.knob.arc);
    c.knob.arcWidth = rnum(k, "arcWidth", d.knob.arcWidth);
    c.knob.arcGap = rnum(k, "arcGap", d.knob.arcGap);
    c.knob.arcTrack = rcol(k, "arcTrack", d.knob.arcTrack);
    c.knob.arcFill = rcol(k, "arcFill", d.knob.arcFill);
    c.knob.arcBipolar = rbool(k, "arcBipolar", d.knob.arcBipolar);
    c.knob.arcGlow = rbool(k, "arcGlow", d.knob.arcGlow);
    c.knob.rotateBody = rbool(k, "rotateBody", d.knob.rotateBody);
    c.knob.grip = rbool(k, "grip", d.knob.grip);
    c.knob.gripCount = std::clamp(int(rnum(k, "gripCount", d.knob.gripCount)), 1, 360);
    c.knob.gripDepth = rnum(k, "gripDepth", d.knob.gripDepth);
    c.knob.gripWidth = rnum(k, "gripWidth", d.knob.gripWidth);
    c.knob.gripColor = rcol(k, "gripColor", d.knob.gripColor);

    const QJsonObject f = o.value("fader").toObject();
    c.fader.orientation = renum(f, "orientation", d.fader.orientation, 1);
    c.fader.length = rnum(f, "length", d.fader.length);
    c.fader.trackThickness = rnum(f, "trackThickness", d.fader.trackThickness);
    c.fader.trackColor = rcol(f, "trackColor", d.fader.trackColor);
    c.fader.trackEdge = rcol(f, "trackEdge", d.fader.trackEdge);
    c.fader.fill = rbool(f, "fill", d.fader.fill);
    c.fader.fillColor = rcol(f, "fillColor", d.fader.fillColor);
    c.fader.endMargin = rnum(f, "endMargin", d.fader.endMargin);
    c.fader.ticks = rbool(f, "ticks", d.fader.ticks);
    c.fader.tickCount = int(rnum(f, "tickCount", d.fader.tickCount));
    c.fader.tickLength = rnum(f, "tickLength", d.fader.tickLength);
    c.fader.tickGap = rnum(f, "tickGap", d.fader.tickGap);
    c.fader.tickColor = rcol(f, "tickColor", d.fader.tickColor);
    c.fader.capLine = rbool(f, "capLine", d.fader.capLine);
    c.fader.capLineColor = rcol(f, "capLineColor", d.fader.capLineColor);

    const QJsonObject m = o.value("meter").toObject();
    c.meter.direction = renum(m, "direction", d.meter.direction, 3);
    c.meter.length = rnum(m, "length", d.meter.length);
    c.meter.thickness = rnum(m, "thickness", d.meter.thickness);
    c.meter.segments = int(rnum(m, "segments", d.meter.segments));
    c.meter.gap = rnum(m, "gap", d.meter.gap);
    c.meter.segmentRadius = rnum(m, "segmentRadius", d.meter.segmentRadius);
    c.meter.stepped = rbool(m, "stepped", d.meter.stepped);
    c.meter.lowColor = rcol(m, "lowColor", d.meter.lowColor);
    c.meter.midColor = rcol(m, "midColor", d.meter.midColor);
    c.meter.highColor = rcol(m, "highColor", d.meter.highColor);
    c.meter.midFrom = rnum(m, "midFrom", d.meter.midFrom);
    c.meter.highFrom = rnum(m, "highFrom", d.meter.highFrom);
    c.meter.offOpacity = rnum(m, "offOpacity", d.meter.offOpacity);
    c.meter.glow = rbool(m, "glow", d.meter.glow);
    c.meter.housing = rbool(m, "housing", d.meter.housing);
    c.meter.housingPadding = rnum(m, "housingPadding", d.meter.housingPadding);
    return c;
}

} // namespace bd
