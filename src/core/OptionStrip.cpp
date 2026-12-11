#include "core/OptionStrip.h"

#include "core/ButtonRenderer.h"

#include <QFont>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QtMath>
#include <algorithm>
#include <cmath>

namespace bd {

namespace {

bool horizontal(const StripSettings& t) { return t.orientation == FaderOrientation::Horizontal; }
int optionCount(const StripSettings& t) { return std::clamp(t.count, 2, 16); }

// Degrees a triangle is turned from pointing up.
qreal turnFor(const StripSettings& t, int i)
{
    if (t.shape != StripShape::Triangle)
        return 0;
    switch (t.triangle) {
    case StripTriangle::Up: return 0;
    case StripTriangle::Right: return 90;
    case StripTriangle::Down: return 180;
    case StripTriangle::Left: return 270;
    case StripTriangle::Alternate:
        if (horizontal(t))
            return i % 2 ? 180 : 0;
        return i % 2 ? 270 : 90;
    }
    return 0;
}

QColor shifted(const QColor& c, const QColor& base1, const QColor& like)
{
    // c with like's lightness difference from base1 (keeps a gradient's shading).
    float h, s, l, a;
    c.getHslF(&h, &s, &l, &a);
    const float dl = float(like.lightnessF() - base1.lightnessF());
    QColor out = QColor::fromHslF(h < 0 ? 0 : h, s, std::clamp(l + dl, 0.0f, 1.0f));
    out.setAlphaF(like.alphaF());
    return out;
}

// The body size shared by every option: from the Style tab (the largest label when the
// style fits its text) or from the strip's own width and height.
QSizeF bodySize(const ButtonStyle& off, const ButtonStyle& on, const StripSettings& t)
{
    const ShapeType type = t.shape == StripShape::Round      ? ShapeType::Ellipse
                           : t.shape == StripShape::Triangle ? ShapeType::Triangle
                                                             : ShapeType::Rectangle;
    QSizeF size;
    if (!t.useStyleSize) {
        size = QSizeF(t.width, t.height);
    } else {
        for (const ButtonStyle* base : {&off, &on}) {
            if (base->shape.mode == SizeMode::Fixed) {
                size = size.expandedTo(QSizeF(base->shape.width, base->shape.height));
                continue;
            }
            for (int i = 0; i < optionCount(t); ++i) {
                ButtonStyle s = *base;
                s.shape.type = type;
                s.shape.pill = false;
                s.text.text = t.buttonLabel(i);
                if (t.ledCentre)
                    s.icon.svgPath.clear();
                s.transform = TransformStyle();
                size = size.expandedTo(ButtonRenderer::layout(s).buttonRect.size());
            }
        }
    }
    size = size.expandedTo(QSizeF(4, 4));
    if (type == ShapeType::Ellipse) {
        const qreal d = std::max(size.width(), size.height());
        return {d, d};
    }
    if (type == ShapeType::Triangle) {
        // Equilateral, with its corners on a circle of diameter d (as knob triangles).
        const qreal d = std::max(size.width() / (std::sqrt(3.0) / 2.0), size.height() / 0.75);
        return {d * std::sqrt(3.0) / 2.0, d * 0.75};
    }
    return size;
}

ButtonStyle sizedStyle(const ButtonStyle& off, const ButtonStyle& on, const StripSettings& t, int i, bool selected,
                       QSizeF body);

struct Geometry {
    QSizeF canvas;
    QSizeF body;                 // every button's body, unturned
    QSizeF cell;                 // canvas each button is rendered into
    QVector<QPointF> rest;       // where each button's unturned body centre goes
    QVector<QRectF> bodies;      // each button's (turned) body
    QVector<QRectF> labels;      // labels beside the buttons
    QRectF housing;
};

// The unturned body centre for a button whose turned outline is centred on `slot`. The
// body turns about its label centre (a triangle's centroid); rounded corners trim the
// point more than the base, so the drawn outline is what gets centred.
QPointF restCentre(QPointF slot, const ShapeStyle& shape, qreal turn)
{
    if (shape.type != ShapeType::Triangle)
        return slot;
    const QRectF rect(QPointF(0, 0), QSizeF(shape.width, shape.height));
    const QPointF pivot = ButtonRenderer::shapeCentre(rect, shape);
    const QPointF drawn = ButtonRenderer::buttonShape(rect, shape).boundingRect().center();
    QTransform r;
    r.rotate(turn);
    const QPointF centroid = slot - r.map(drawn - pivot);
    return centroid + (rect.center() - pivot);
}

QFont labelFont(const StripSettings& t)
{
    QFont f;
    f.setPixelSize(std::max(4, int(std::lround(t.labelSize))));
    f.setBold(t.labelBold);
    return f;
}

Geometry geometry(const ButtonStyle& off, const ButtonStyle& on, const StripSettings& t)
{
    Geometry g;
    const int n = optionCount(t);
    const bool hor = horizontal(t);
    const QSizeF body = bodySize(off, on, t);
    g.body = body;

    // Every button renders into one cell, big enough for any option, state and turn.
    QSizeF cell;
    for (int i = 0; i < n; ++i)
        for (bool sel : {false, true})
            cell = cell.expandedTo(ButtonRenderer::layout(sizedStyle(off, on, t, i, sel, body)).canvas);
    if (t.shape == StripShape::Triangle) {
        const qreal pad = std::ceil(std::max(body.width(), body.height()) / 2.0);
        cell += QSizeF(2 * pad, 2 * pad);
    }
    g.cell = QSizeF(std::ceil(cell.width()), std::ceil(cell.height()));

    // Slots along the strip, spaced by the largest (turned) body.
    qreal along = 0;
    for (int i = 0; i < n; ++i) {
        const bool sideways = std::fmod(std::abs(turnFor(t, i)), 180.0) > 1;
        const QSizeF b = sideways ? body.transposed() : body;
        along = std::max(along, hor ? b.width() : b.height());
    }
    const qreal pitch = along + t.gap;
    QRectF bounds;
    const QFontMetricsF fm(labelFont(t));
    for (int i = 0; i < n; ++i) {
        const QPointF slot = hor ? QPointF(i * pitch, 0) : QPointF(0, i * pitch);
        const qreal turn = turnFor(t, i);
        const bool sideways = std::fmod(std::abs(turn), 180.0) > 1;
        const QSizeF b = sideways ? body.transposed() : body;
        const QRectF bodyRect(slot - QPointF(b.width() / 2, b.height() / 2), b);
        g.bodies << bodyRect;
        // The cell is centred on the button's layout, whose body may sit off-centre.
        const ButtonStyle s = sizedStyle(off, on, t, i, false, body);
        const QPointF rest = restCentre(slot, s.shape, turn);
        g.rest << rest;
        const ButtonRenderer::Layout l = ButtonRenderer::layout(s);
        const QPointF inCell = l.buttonRect.center() + QPointF((g.cell.width() - l.canvas.width()) / 2.0,
                                                               (g.cell.height() - l.canvas.height()) / 2.0);
        bounds |= QRectF(rest - inCell, g.cell);
    }
    // The strip's bodies together, for the housing and the labels.
    QRectF all;
    for (const QRectF& r : g.bodies)
        all |= r;
    if (t.labelsBeside()) {
        const bool before = t.labelPlace == StripLabelPlace::Before;
        for (int i = 0; i < n; ++i) {
            const QString text = t.labelAt(i);
            const qreal w = fm.horizontalAdvance(text) + 2, h = fm.height();
            const QRectF& b = g.bodies[i];
            QRectF r;
            if (hor)
                r = QRectF(b.center().x() - w / 2, before ? all.top() - t.labelGap - h : all.bottom() + t.labelGap, w, h);
            else
                r = QRectF(before ? all.left() - t.labelGap - w : all.right() + t.labelGap, b.center().y() - h / 2, w, h);
            g.labels << r;
            bounds |= r.adjusted(-1, -1, 1, 1);
        }
    }
    if (t.housing) {
        QRectF h = all;
        for (const QRectF& r : g.labels)
            h |= r;
        const qreal pad = std::max<qreal>(0, t.housingPadding);
        g.housing = h.adjusted(-pad, -pad, pad, pad);
        bounds |= g.housing.adjusted(-1, -1, 1, 1);
    }

    // Centre the strip in a canvas symmetric about the bodies' centre.
    const QPointF mid = all.center();
    const qreal hw = std::max(mid.x() - bounds.left(), bounds.right() - mid.x());
    const qreal hh = std::max(mid.y() - bounds.top(), bounds.bottom() - mid.y());
    g.canvas = QSizeF(std::ceil(2 * hw), std::ceil(2 * hh));
    const QPointF shift = QPointF(g.canvas.width() / 2.0, g.canvas.height() / 2.0) - mid;
    for (QPointF& p : g.rest)
        p += shift;
    for (QRectF& r : g.bodies)
        r.translate(shift);
    for (QRectF& r : g.labels)
        r.translate(shift);
    g.housing.translate(shift);
    return g;
}

ButtonState stateFor(const StripSettings& t, int i, int selected, int pressed)
{
    return (i == pressed || (i == selected && t.selectedPressed)) ? ButtonState::Pressed : ButtonState::Normal;
}

void paintHousing(QPainter& p, const StripSettings& t, const QRectF& r)
{
    if (!t.housing || r.isEmpty())
        return;
    p.save();
    p.setPen(QPen(t.housingBorder, 1));
    p.setBrush(t.housingColor);
    p.drawRoundedRect(r.adjusted(0.5, 0.5, -0.5, -0.5), t.housingRadius, t.housingRadius);
    p.restore();
}

void paintLabels(QPainter& p, const StripSettings& t, const Geometry& g, int selected)
{
    if (g.labels.isEmpty())
        return;
    p.save();
    p.setFont(labelFont(t));
    for (int i = 0; i < g.labels.size(); ++i) {
        p.setPen(i == selected ? t.labelSelectedColor : t.labelColor);
        p.drawText(g.labels[i], Qt::AlignCenter, t.labelAt(i));
    }
    p.restore();
}

} // namespace

namespace {
ButtonStyle sizedStyle(const ButtonStyle& off, const ButtonStyle& on, const StripSettings& t, int i, bool selected,
                       QSizeF body)
{
    ButtonStyle s = selected && t.selectedUsesEnd ? on : off;
    const QVector<QColor>& fills = selected ? t.selectedColors : t.unselectedColors;
    if (t.optionColorsEnabled && i < fills.size() && fills[i].isValid()) {
        const QColor c = fills[i];
        const QColor base = s.fill.color1;
        s.fill.color2 = shifted(c, base, s.fill.color2);
        s.fill.middleColor = shifted(c, base, s.fill.middleColor);
        s.fill.color1 = c;
    }
    s.text.text = t.buttonLabel(i);
    if (t.ledCentre) {
        // The LED alone in the middle of the button.
        s.icon.svgPath.clear();
        s.led.position = LedPosition::InsideLeft; // with nothing else on the button it sits in the middle
    }
    s.transform = TransformStyle();
    s.reflection.enabled = false; // the whole strip gets the reflection
    if (s.led.enabled) {
        if (t.selectedLed) {
            s.led.level = selected ? 100 : 0;
            s.led.litWhenPressed = false;
        }
        if (t.optionColorsEnabled && i < t.ledColors.size() && t.ledColors[i].isValid())
            s.led.onColor = t.ledColors[i];
        if (t.optionColorsEnabled && i < t.ledOffColors.size() && t.ledOffColors[i].isValid())
            s.led.offColor = t.ledOffColors[i];
    }
    s.shape.type = t.shape == StripShape::Round      ? ShapeType::Ellipse
                   : t.shape == StripShape::Triangle ? ShapeType::Triangle
                                                     : ShapeType::Rectangle;
    s.shape.mode = SizeMode::Fixed;
    s.shape.pill = false;
    s.shape.width = body.width();
    s.shape.height = body.height();
    return s;
}
} // namespace

ButtonStyle stripButtonStyle(const ButtonStyle& off, const ButtonStyle& on, const StripSettings& t, int i, bool selected)
{
    return sizedStyle(off, on, t, i, selected, bodySize(off, on, t));
}

QSizeF stripCanvas(const ButtonStyle& off, const ButtonStyle& on, const StripSettings& t)
{
    return geometry(off, on, t).canvas;
}

QImage renderStrip(const ButtonStyle& off, const ButtonStyle& on, const StripSettings& t, int selected, int pressed,
                   qreal scale, QSizeF minCanvas)
{
    const Geometry g = geometry(off, on, t);
    const QSizeF canvas = g.canvas.expandedTo(minCanvas);
    const QPointF extra((canvas.width() - g.canvas.width()) / 2.0, (canvas.height() - g.canvas.height()) / 2.0);
    QImage out(QSize(int(std::ceil(canvas.width() * scale)), int(std::ceil(canvas.height() * scale))),
               QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(scale);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.translate(extra);
    paintHousing(p, t, g.housing);

    const int n = optionCount(t);
    // Shadows first, all of them, so no button's shadow falls on its neighbour.
    for (int pass : {int(ButtonRenderer::Shadows),
                     int(ButtonRenderer::Body | ButtonRenderer::Lighting | ButtonRenderer::Content)}) {
        for (int i = 0; i < n; ++i) {
            const ButtonStyle s = sizedStyle(off, on, t, i, i == selected, g.body);
            const ButtonRenderer::Layout l = ButtonRenderer::layout(s);
            const QPointF inCell = l.buttonRect.center() + QPointF((g.cell.width() - l.canvas.width()) / 2.0,
                                                                   (g.cell.height() - l.canvas.height()) / 2.0);
            QImage img = ButtonRenderer::render(s, stateFor(t, i, selected, pressed), scale, g.cell, pass, turnFor(t, i));
            // Whole device pixels keep the buttons sharp.
            const QPointF at = g.rest[i] - inCell;
            p.drawImage(QPointF(std::round((at.x() + extra.x()) * scale) / scale - extra.x(),
                                std::round((at.y() + extra.y()) * scale) / scale - extra.y()),
                        img);
        }
    }
    paintLabels(p, t, g, selected);
    p.end();
    return out;
}

void paintStripVector(QPainter& p, const ButtonStyle& off, const ButtonStyle& on, const StripSettings& t, int selected,
                      int pressed, QPointF centre)
{
    const Geometry g = geometry(off, on, t);
    p.save();
    p.translate(centre - QPointF(g.canvas.width() / 2.0, g.canvas.height() / 2.0));
    paintHousing(p, t, g.housing);
    for (int i = 0; i < optionCount(t); ++i) {
        const ButtonStyle s = sizedStyle(off, on, t, i, i == selected, g.body);
        ButtonRenderer::paintVector(p, s, stateFor(t, i, selected, pressed), g.rest[i], ButtonRenderer::AllParts,
                                    turnFor(t, i));
    }
    paintLabels(p, t, g, selected);
    p.restore();
}

} // namespace bd
