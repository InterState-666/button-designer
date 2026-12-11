#include "core/Controls.h"

#include <QJsonArray>

#include "core/Art.h"
#include "core/ButtonRenderer.h"
#include "core/ImageEffects.h"

#include <QFont>
#include <QFontMetricsF>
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

QJsonArray colorArray(const QVector<QColor>& colors)
{
    QJsonArray a;
    for (const QColor& c : colors)
        a.append(cstr(c));
    return a;
}
QVector<QColor> readColorArray(const QJsonObject& o, const char* k)
{
    QVector<QColor> out;
    for (const QJsonValue& v : o.value(QLatin1String(k)).toArray())
        out.push_back(QColor::fromString(v.toString())); // invalid -> the main colour
    return out;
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
    qreal labelInner = 0;    // pivot to the labels' near edge
};

QFont knobLabelFont(const KnobSettings& k)
{
    QFont font;
    font.setPixelSize(std::max(4, int(std::lround(k.labelSize))));
    font.setBold(k.labelBold);
    return font;
}

// The knob's labels: position along the sweep (0..1), text and the tick they belong to.
struct KnobLabel { qreal t; QString text; int tick; };
QVector<KnobLabel> knobLabels(const KnobSettings& k)
{
    QVector<KnobLabel> out;
    const bool full = k.sweep >= 359.9;
    const int n = std::max(1, k.tickCount);
    auto tickT = [&](int i) { return n == 1 ? 0.5 : qreal(i) / (full ? n : n - 1); };
    if (k.labels == FaderLabels::Ends) {
        const int last = std::max(1, n - 1);
        out.push_back({0, k.labelAt(0, 2), 0});
        out.push_back({full ? qreal(last) / std::max(2, n) : 1.0, k.labelAt(1, 2), n - 1});
    } else if (k.labels == FaderLabels::EachTick) {
        for (int i = 0; i < n; ++i)
            out.push_back({tickT(i), k.labelAt(i, n), i});
    }
    return out;
}

// Centre of a w x h label whose near edge sits at radius r, at angle a (0 = 12 o'clock).
QPointF knobLabelCentre(QPointF c, qreal r, qreal a, qreal w, qreal h)
{
    const qreal rad = qDegreesToRadians(a);
    const QPointF u(std::sin(rad), -std::cos(rad));
    const qreal extent = std::abs(u.x()) * w / 2.0 + std::abs(u.y()) * h / 2.0;
    return c + u * (r + extent);
}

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
    const qreal ringOut = k.arc ? g.ringRadius + k.arcGap + k.arcWidth : g.ringRadius;
    g.tickInner = ringOut + k.tickGap;
    if (k.ticks)
        outer = std::max(outer, g.tickInner + k.tickLength + k.tickWidth);
    const QVector<KnobLabel> labels = knobLabels(k);
    if (!labels.isEmpty()) {
        g.labelInner = (k.ticks && k.tickCount > 0 ? g.tickInner + k.tickLength + k.tickWidth / 2.0 : ringOut) + k.labelGap;
        const QFontMetricsF fm(knobLabelFont(k));
        for (const KnobLabel& lb : labels) {
            if (lb.text.isEmpty())
                continue;
            const qreal w = fm.horizontalAdvance(lb.text) + 2, h = fm.height();
            const QPointF at = knobLabelCentre(QPointF(0, 0), g.labelInner, -k.sweep / 2.0 + lb.t * k.sweep, w, h);
            outer = std::max({outer, std::abs(at.x()) + w / 2.0, std::abs(at.y()) + h / 2.0});
        }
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

bool FaderSettings::tickLit(int i, int n, qreal v) const
{
    if (!tickLightUp)
        return true;
    v = std::clamp<qreal>(v, 0, 1);
    if (tickNearestOnly)
        return n <= 1 || i == int(std::lround(v * (n - 1)));
    const qreal t = n == 1 ? 0.5 : qreal(i) / (n - 1);
    return t <= v + 1e-6;
}

namespace {
template <typename S> QString tickLabelText(const S& s, int i, int n)
{
    auto number = [&s](qreal x) { return QString::number(x, 'f', std::clamp(s.labelDecimals, 0, 6)); };
    if (s.labels == FaderLabels::Ends) {
        if (i == 0)
            return s.startLabel.isEmpty() ? number(s.labelFrom) : s.startLabel;
        if (i == n - 1)
            return s.endLabel.isEmpty() ? number(s.labelTo) : s.endLabel;
        return {};
    }
    if (i >= 0 && i < s.tickLabels.size() && !s.tickLabels[i].isEmpty())
        return s.tickLabels[i];
    return number(n <= 1 ? s.labelFrom : s.labelFrom + (s.labelTo - s.labelFrom) * i / (n - 1));
}
} // namespace

QString FaderSettings::labelAt(int i, int n) const { return tickLabelText(*this, i, n); }
QString KnobSettings::labelAt(int i, int n) const { return tickLabelText(*this, i, n); }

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

    const QVector<KnobLabel> labels = knobLabels(k);
    if (!labels.isEmpty()) {
        const QFont font = knobLabelFont(k);
        const QFontMetricsF fm(font);
        p.setFont(font);
        const int n = std::max(1, k.tickCount);
        for (const KnobLabel& lb : labels) {
            if (lb.text.isEmpty())
                continue;
            const qreal w = fm.horizontalAdvance(lb.text) + 2, h = fm.height();
            const QPointF at = knobLabelCentre(c, g.labelInner, a0 + lb.t * k.sweep, w, h);
            p.setPen(!k.labelTickColors ? k.labelColor
                     : k.tickLit(lb.tick, n, lb.t, v) ? k.tickColorAt(lb.tick) : k.tickOffColorAt(lb.tick));
            p.drawText(QRectF(at.x() - w / 2, at.y() - h / 2, w, h), Qt::AlignCenter, lb.text);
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
    qreal labelStart = 0;  // from the track's centre line to the labels' near edge
};

QFont labelFont(const FaderSettings& f)
{
    QFont font;
    font.setPixelSize(std::max(4, int(std::lround(f.labelSize))));
    font.setBold(f.labelBold);
    return font;
}

// The labels to draw: position along the travel (0..1), text and the tick whose colour it may take.
struct FaderLabel { qreal t; QString text; int tick; };
QVector<FaderLabel> faderLabels(const FaderSettings& f)
{
    QVector<FaderLabel> out;
    if (f.labels == FaderLabels::Ends) {
        out.push_back({0, f.labelAt(0, 2), 0});
        out.push_back({1, f.labelAt(1, 2), std::max(0, f.tickCount - 1)});
    } else if (f.labels == FaderLabels::EachTick) {
        const int n = std::max(1, f.tickCount);
        for (int i = 0; i < n; ++i)
            out.push_back({n == 1 ? 0.5 : qreal(i) / (n - 1), f.labelAt(i, n), i});
    }
    return out;
}

// A colour with `like`'s lightness offset from `base1` applied to `c` (keeps a gradient's shading).
QColor shiftedLike(const QColor& c, const QColor& base1, const QColor& like)
{
    float h, sat, l, a;
    c.getHslF(&h, &sat, &l, &a);
    const float dl = like.lightnessF() - base1.lightnessF();
    QColor out = QColor::fromHslF(h < 0 ? 0 : h, sat, std::clamp(l + dl, 0.0f, 1.0f));
    out.setAlphaF(like.alphaF());
    return out;
}

// Colour from a per-tick list at value v: the nearest step, or blended between steps.
QColor stepColor(const QVector<QColor>& list, const QColor& fallback, int n, qreal v, bool blend)
{
    auto at = [&](int i) { return i >= 0 && i < list.size() && list[i].isValid() ? list[i] : fallback; };
    if (n <= 1)
        return at(0);
    const qreal x = std::clamp<qreal>(v, 0, 1) * (n - 1);
    if (!blend)
        return at(int(std::lround(x)));
    const int i = std::min(int(std::floor(x)), n - 2);
    return mixColor(at(i), at(i + 1), x - i);
}

// The cap as drawn at value v: its step colour and its light.
ButtonStyle faderCapStyle(const ButtonStyle& s, const FaderSettings& f, qreal v)
{
    ButtonStyle c = s;
    const int n = std::max(1, f.tickCount);
    if (f.capStepColors && c.fill.type != FillType::Image) {
        const QColor col = stepColor(f.capColors, s.fill.color1, n, v, f.capStepBlend);
        c.fill.color1 = col;
        c.fill.color2 = shiftedLike(col, s.fill.color1, s.fill.color2);
        c.fill.middleColor = shiftedLike(col, s.fill.color1, s.fill.middleColor);
    }
    if (f.capLed.enabled) {
        c.led = f.capLed;
        c.led.position = LedPosition::InsideLeft; // with no label, the light sits in the middle
        c.led.litWhenPressed = false;
        switch (f.capLedMode) {
        case CapLedMode::Steady: break;
        case CapLedMode::WithValue: c.led.level = std::clamp<qreal>(v, 0, 1) * 100.0; break;
        case CapLedMode::TickColor:
            c.led.level = 100;
            c.led.onColor = stepColor(f.tickColorsEnabled ? f.tickColors : QVector<QColor>(), f.tickColor, n, v,
                                      f.capStepBlend);
            break;
        }
    }
    return c;
}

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
        l = ButtonRenderer::layout(faderCapStyle(s, f, 0));
    }
    const bool vert = f.orientation == FaderOrientation::Vertical;
    g.capCanvas = l.canvas;
    const QSizeF body = l.buttonRect.size();
    g.capBody = vert ? QSizeF(body.height(), body.width()) : body;
    const QSizeF capC = vert ? QSizeF(l.canvas.height(), l.canvas.width()) : l.canvas;

    const qreal capMarginAlong = (capC.width() - g.capBody.width()) / 2.0;
    g.tickOffset = std::max(f.trackThickness, g.capBody.height()) / 2.0 + f.tickGap;
    const bool ticks = f.ticks && f.tickCount > 0;

    // How far each side of the track reaches (the canvas stays centred on the track).
    qreal reach[2] = {capC.height() / 2.0, capC.height() / 2.0};
    for (int k = 0; k < 2; ++k) {
        reach[k] = std::max(reach[k], f.trackThickness / 2.0 + 2);
        if (ticks && f.tickOnSide(k ? 1 : -1))
            reach[k] = std::max(reach[k], g.tickOffset + f.tickLength + 2);
    }
    qreal alongPad = 0;
    const QVector<FaderLabel> labels = faderLabels(f);
    if (!labels.isEmpty()) {
        const QFontMetricsF fm(labelFont(f));
        qreal w = 0;
        for (const FaderLabel& lb : labels)
            w = std::max(w, fm.horizontalAdvance(lb.text) + 2);
        const qreal h = fm.height();
        const int side = f.labelSide == TickSides::First ? -1 : 1;
        g.labelStart = (ticks && f.tickOnSide(side) ? g.tickOffset + f.tickLength : g.tickOffset) + f.labelGap;
        const int k = side < 0 ? 0 : 1;
        reach[k] = std::max(reach[k], g.labelStart + (vert ? w : h) + 2);
        // End labels hang past the ends of the travel by half their size.
        const qreal toTravel = capMarginAlong + f.endMargin + g.capBody.width() / 2.0;
        alongPad = std::max<qreal>(0, (vert ? h : w) / 2.0 + 1 - toTravel);
    }
    g.along0 = capMarginAlong + alongPad;
    const qreal along = f.length + 2 * g.along0;
    const qreal across = 2 * std::max(reach[0], reach[1]);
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
    v = std::clamp<qreal>(v, 0, 1);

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
    const qreal pos = travel0 + (travel1 - travel0) * v;
    const qreal th = f.trackThickness;
    const int n = f.tickCount;
    auto tickAlong = [&](int i) { return n == 1 ? (travel0 + travel1) / 2 : travel0 + (travel1 - travel0) * i / (n - 1); };

    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);

    if (f.ticks && n > 0) {
        auto drawTicks = [&](QPainter& q, bool glowPass) {
            for (int i = 0; i < n; ++i) {
                const bool lit = f.tickLit(i, n, v);
                if (glowPass && !lit)
                    continue;
                const qreal a = tickAlong(i);
                const qreal len = (i == 0 || i == n - 1 || i == n / 2) ? f.tickLength : f.tickLength * 0.6;
                q.setPen(QPen(lit ? f.tickColorAt(i) : f.tickOffColorAt(i), f.tickWidth * (glowPass ? 2.2 : 1.0),
                              Qt::SolidLine, Qt::FlatCap));
                for (int side : {-1, 1})
                    if (f.tickOnSide(side))
                        q.drawLine(pt(a, acrossMid + side * g.tickOffset),
                                   pt(a, acrossMid + side * (g.tickOffset + len)));
            }
        };
        if (f.tickLightUp && f.tickGlow) {
            QImage glow = blankLike(out);
            {
                QPainter gp(&glow);
                gp.setRenderHint(QPainter::Antialiasing);
                drawTicks(gp, true);
            }
            fx::gaussianBlur(glow, std::max<qreal>(1.5, f.tickWidth * 1.5) * scale);
            p.drawImage(QPointF(0, 0), glow);
        }
        drawTicks(p, false);
    }

    const QVector<FaderLabel> labels = faderLabels(f);
    if (!labels.isEmpty()) {
        const QFont font = labelFont(f);
        const QFontMetricsF fm(font);
        p.setFont(font);
        const int side = f.labelSide == TickSides::First ? -1 : 1;
        for (const FaderLabel& lb : labels) {
            if (lb.text.isEmpty())
                continue;
            const QPointF at = pt(travel0 + (travel1 - travel0) * lb.t, acrossMid + side * g.labelStart);
            const qreal w = fm.horizontalAdvance(lb.text) + 2, h = fm.height();
            QRectF r;
            int align;
            if (vert) {
                r = side > 0 ? QRectF(at.x(), at.y() - h / 2, w, h) : QRectF(at.x() - w, at.y() - h / 2, w, h);
                align = (side > 0 ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter;
            } else {
                r = side > 0 ? QRectF(at.x() - w / 2, at.y(), w, h) : QRectF(at.x() - w / 2, at.y() - h, w, h);
                align = Qt::AlignHCenter | (side > 0 ? Qt::AlignTop : Qt::AlignBottom);
            }
            p.setPen(!f.labelTickColors ? f.labelColor
                     : f.tickLit(lb.tick, std::max(1, f.tickCount), v) ? f.tickColorAt(lb.tick)
                                                                         : f.tickOffColorAt(lb.tick));
            p.drawText(r, align, lb.text);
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

    // Cap: the button renderer (with its step colour and light), centred at the value position.
    QImage cap;
    if (art.enabled) {
        const ArtLayer capArt = loadArt(art, ArtRole::Cap, scale).a;
        cap = capArt.image.copy();
        if (art.gloss)
            fx::applyGloss(cap, art.glossType, art.glossOpacity, art.glossSize);
        if (!cap.isNull())
            cap = decorateArt(cap, capArt.logical, art, s, scale, true, true, false);
    } else {
        cap = ButtonRenderer::render(faderCapStyle(s, f, v), ButtonState::Normal, scale);
    }
    const QPointF capCentre = pt(pos, acrossMid);
    p.drawImage(capCentre - QPointF(g.capCanvas.width() / 2.0, g.capCanvas.height() / 2.0), cap);

    // Indicator, at the middle of the cap.
    if (f.capPointer != PointerType::None && !art.enabled) {
        const qreal capHalf = g.capBody.height() / 2.0;
        const qreal half = capHalf * std::clamp<qreal>(f.capPointerLength, 1, 100) / 100.0;
        const qreal w = std::max<qreal>(0.5, f.capPointerWidth);
        p.setPen(Qt::NoPen);
        p.setBrush(f.capLineColor);
        switch (f.capPointer) {
        case PointerType::Line:
            p.setPen(QPen(f.capLineColor, w, Qt::SolidLine, Qt::FlatCap));
            p.drawLine(pt(pos, acrossMid - half), pt(pos, acrossMid + half));
            break;
        case PointerType::Notch: {
            const qreal nw = w * 1.6;
            p.drawRoundedRect(rect(pos - nw / 2, pos + nw / 2, acrossMid - half, acrossMid + half), nw / 3, nw / 3);
            break;
        }
        case PointerType::Dot:
            p.drawEllipse(capCentre, w, w);
            break;
        case PointerType::Triangle: {
            // At the cap's edges, pointing out to the ticks (both edges with no ticks).
            const qreal h = w * 3;
            for (int side : {-1, 1}) {
                if (f.ticks && f.tickCount > 0 && !f.tickOnSide(side))
                    continue;
                const qreal tip = acrossMid + side * (half - 1);
                const qreal base = acrossMid + side * (half - 1 - h);
                QPolygonF tri;
                tri << pt(pos, tip) << pt(pos - h / 2, base) << pt(pos + h / 2, base);
                p.drawPolygon(tri);
            }
            break;
        }
        case PointerType::None: break;
        }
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
                             {"labels", int(k.labels)}, {"tickLabels", QJsonArray::fromStringList(k.tickLabels)},
                             {"startLabel", k.startLabel}, {"endLabel", k.endLabel}, {"labelFrom", k.labelFrom},
                             {"labelTo", k.labelTo}, {"labelDecimals", k.labelDecimals},
                             {"labelSize", k.labelSize}, {"labelColor", cstr(k.labelColor)},
                             {"labelBold", k.labelBold}, {"labelGap", k.labelGap},
                             {"labelTickColors", k.labelTickColors},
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
                              {"tickLength", f.tickLength}, {"tickWidth", f.tickWidth}, {"tickGap", f.tickGap},
                              {"tickSides", int(f.tickSides)}, {"tickColor", cstr(f.tickColor)},
                              {"tickColorsEnabled", f.tickColorsEnabled}, {"tickColors", colorArray(f.tickColors)},
                              {"tickLightUp", f.tickLightUp}, {"tickNearestOnly", f.tickNearestOnly},
                              {"tickOffColor", cstr(f.tickOffColor)}, {"tickOffOpacity", f.tickOffOpacity},
                              {"tickOffColors", colorArray(f.tickOffColors)}, {"tickGlow", f.tickGlow},
                              // capLine is still written for older versions of the app.
                              {"capLine", f.capPointer != PointerType::None}, {"capPointer", int(f.capPointer)},
                              {"capLineColor", cstr(f.capLineColor)}, {"capPointerLength", f.capPointerLength},
                              {"capPointerWidth", f.capPointerWidth}, {"capStepColors", f.capStepColors},
                              {"capColors", colorArray(f.capColors)}, {"capStepBlend", f.capStepBlend},
                              {"capLed", ledToJson(f.capLed)}, {"capLedMode", int(f.capLedMode)},
                              {"labels", int(f.labels)}, {"tickLabels", QJsonArray::fromStringList(f.tickLabels)},
                              {"startLabel", f.startLabel}, {"endLabel", f.endLabel}, {"labelFrom", f.labelFrom},
                              {"labelTo", f.labelTo}, {"labelDecimals", f.labelDecimals},
                              {"labelSide", int(f.labelSide)}, {"labelSize", f.labelSize},
                              {"labelColor", cstr(f.labelColor)}, {"labelBold", f.labelBold},
                              {"labelGap", f.labelGap}, {"labelTickColors", f.labelTickColors}}},
        {"meter", QJsonObject{{"direction", int(m.direction)}, {"length", m.length}, {"thickness", m.thickness},
                              {"segments", m.segments}, {"gap", m.gap}, {"segmentRadius", m.segmentRadius},
                              {"stepped", m.stepped}, {"lowColor", cstr(m.lowColor)}, {"midColor", cstr(m.midColor)},
                              {"highColor", cstr(m.highColor)}, {"midFrom", m.midFrom}, {"highFrom", m.highFrom},
                              {"offOpacity", m.offOpacity}, {"glow", m.glow}, {"housing", m.housing},
                              {"housingPadding", m.housingPadding}}},
        {"strip", [this] {
             const StripSettings& t = strip;
             return QJsonObject{{"orientation", int(t.orientation)}, {"count", t.count}, {"gap", t.gap},
                                {"shape", int(t.shape)}, {"triangle", int(t.triangle)},
                                {"useStyleSize", t.useStyleSize}, {"width", t.width}, {"height", t.height},
                                {"labels", QJsonArray::fromStringList(t.labels)},
                                {"labelPlace", int(t.labelPlace)}, {"labelSize", t.labelSize},
                                {"ledCentre", t.ledCentre},
                                {"labelColor", cstr(t.labelColor)}, {"labelSelectedColor", cstr(t.labelSelectedColor)},
                                {"labelBold", t.labelBold}, {"labelGap", t.labelGap},
                                {"selectedUsesEnd", t.selectedUsesEnd}, {"selectedPressed", t.selectedPressed},
                                {"selectedLed", t.selectedLed}, {"noneFrame", t.noneFrame},
                                {"optionColorsEnabled", t.optionColorsEnabled},
                                {"selectedColors", colorArray(t.selectedColors)}, {"ledColors", colorArray(t.ledColors)},
                                {"unselectedColors", colorArray(t.unselectedColors)},
                                {"ledOffColors", colorArray(t.ledOffColors)},
                                {"housing", t.housing}, {"housingColor", cstr(t.housingColor)},
                                {"housingBorder", cstr(t.housingBorder)}, {"housingPadding", t.housingPadding},
                                {"housingRadius", t.housingRadius}};
         }()},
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
    c.knob.labels = renum(k, "labels", d.knob.labels, 2);
    c.knob.tickLabels.clear();
    for (const QJsonValue& v : k.value("tickLabels").toArray())
        c.knob.tickLabels.push_back(v.toString());
    c.knob.startLabel = k.value("startLabel").toString();
    c.knob.endLabel = k.value("endLabel").toString();
    c.knob.labelFrom = rnum(k, "labelFrom", d.knob.labelFrom);
    c.knob.labelTo = rnum(k, "labelTo", d.knob.labelTo);
    c.knob.labelDecimals = std::clamp(int(rnum(k, "labelDecimals", d.knob.labelDecimals)), 0, 6);
    c.knob.labelSize = rnum(k, "labelSize", d.knob.labelSize);
    c.knob.labelColor = rcol(k, "labelColor", d.knob.labelColor);
    c.knob.labelBold = rbool(k, "labelBold", d.knob.labelBold);
    c.knob.labelGap = rnum(k, "labelGap", d.knob.labelGap);
    c.knob.labelTickColors = rbool(k, "labelTickColors", d.knob.labelTickColors);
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
    FaderSettings& fs = c.fader;
    const FaderSettings& fd = d.fader;
    fs.tickWidth = rnum(f, "tickWidth", fd.tickWidth);
    fs.tickSides = renum(f, "tickSides", fd.tickSides, 2);
    fs.tickColorsEnabled = rbool(f, "tickColorsEnabled", fd.tickColorsEnabled);
    fs.tickColors = readColorArray(f, "tickColors");
    fs.tickLightUp = rbool(f, "tickLightUp", fd.tickLightUp);
    fs.tickNearestOnly = rbool(f, "tickNearestOnly", fd.tickNearestOnly);
    fs.tickOffColor = rcol(f, "tickOffColor", fd.tickOffColor);
    fs.tickOffOpacity = std::clamp<qreal>(rnum(f, "tickOffOpacity", fd.tickOffOpacity), 0, 100);
    fs.tickOffColors = readColorArray(f, "tickOffColors");
    fs.tickGlow = rbool(f, "tickGlow", fd.tickGlow);
    // Files from before the indicator choice only say whether the cap line is drawn.
    fs.capPointer = f.contains("capPointer") ? renum(f, "capPointer", fd.capPointer, 4)
                    : rbool(f, "capLine", true) ? PointerType::Line : PointerType::None;
    fs.capLineColor = rcol(f, "capLineColor", fd.capLineColor);
    fs.capPointerLength = std::clamp<qreal>(rnum(f, "capPointerLength", fd.capPointerLength), 1, 100);
    fs.capPointerWidth = rnum(f, "capPointerWidth", fd.capPointerWidth);
    fs.capStepColors = rbool(f, "capStepColors", fd.capStepColors);
    fs.capColors = readColorArray(f, "capColors");
    fs.capStepBlend = rbool(f, "capStepBlend", fd.capStepBlend);
    fs.capLed = ledFromJson(f.value("capLed").toObject(), fd.capLed);
    fs.capLedMode = renum(f, "capLedMode", fd.capLedMode, 2);
    fs.labels = renum(f, "labels", fd.labels, 2);
    fs.tickLabels.clear();
    for (const QJsonValue& v : f.value("tickLabels").toArray())
        fs.tickLabels.push_back(v.toString());
    fs.startLabel = f.value("startLabel").toString();
    fs.endLabel = f.value("endLabel").toString();
    fs.labelFrom = rnum(f, "labelFrom", fd.labelFrom);
    fs.labelTo = rnum(f, "labelTo", fd.labelTo);
    fs.labelDecimals = std::clamp(int(rnum(f, "labelDecimals", fd.labelDecimals)), 0, 6);
    fs.labelSide = renum(f, "labelSide", fd.labelSide, 2);
    fs.labelSize = rnum(f, "labelSize", fd.labelSize);
    fs.labelColor = rcol(f, "labelColor", fd.labelColor);
    fs.labelBold = rbool(f, "labelBold", fd.labelBold);
    fs.labelGap = rnum(f, "labelGap", fd.labelGap);
    fs.labelTickColors = rbool(f, "labelTickColors", fd.labelTickColors);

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

    const QJsonObject t = o.value("strip").toObject();
    StripSettings& st = c.strip;
    const StripSettings& sd = d.strip;
    st.orientation = renum(t, "orientation", sd.orientation, 1);
    st.count = std::clamp(int(rnum(t, "count", sd.count)), 2, 16);
    st.gap = rnum(t, "gap", sd.gap);
    st.shape = renum(t, "shape", sd.shape, 2);
    st.triangle = renum(t, "triangle", sd.triangle, 4);
    st.useStyleSize = rbool(t, "useStyleSize", sd.useStyleSize);
    st.width = rnum(t, "width", sd.width);
    st.height = rnum(t, "height", sd.height);
    st.labels.clear();
    for (const QJsonValue& v : t.value("labels").toArray())
        st.labels.push_back(v.toString());
    st.labelPlace = renum(t, "labelPlace", sd.labelPlace, 3);
    st.ledCentre = rbool(t, "ledCentre", sd.ledCentre);
    st.labelSize = rnum(t, "labelSize", sd.labelSize);
    st.labelColor = rcol(t, "labelColor", sd.labelColor);
    st.labelSelectedColor = rcol(t, "labelSelectedColor", sd.labelSelectedColor);
    st.labelBold = rbool(t, "labelBold", sd.labelBold);
    st.labelGap = rnum(t, "labelGap", sd.labelGap);
    st.selectedUsesEnd = rbool(t, "selectedUsesEnd", sd.selectedUsesEnd);
    st.selectedPressed = rbool(t, "selectedPressed", sd.selectedPressed);
    st.selectedLed = rbool(t, "selectedLed", sd.selectedLed);
    st.noneFrame = rbool(t, "noneFrame", sd.noneFrame);
    st.optionColorsEnabled = rbool(t, "optionColorsEnabled", sd.optionColorsEnabled);
    st.selectedColors = readColorArray(t, "selectedColors");
    st.ledColors = readColorArray(t, "ledColors");
    st.unselectedColors = readColorArray(t, "unselectedColors");
    st.ledOffColors = readColorArray(t, "ledOffColors");
    st.housing = rbool(t, "housing", sd.housing);
    st.housingColor = rcol(t, "housingColor", sd.housingColor);
    st.housingBorder = rcol(t, "housingBorder", sd.housingBorder);
    st.housingPadding = rnum(t, "housingPadding", sd.housingPadding);
    st.housingRadius = rnum(t, "housingRadius", sd.housingRadius);
    return c;
}

} // namespace bd
