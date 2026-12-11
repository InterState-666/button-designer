#pragma once

#include "core/ButtonStyle.h"

#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QRectF>
#include <QTransform>

namespace bd {

enum class ButtonState { Normal, Pressed };

class ButtonRenderer {
public:
    // Layers of a drawn button, so a knob can turn its body under fixed lighting and label.
    enum Part {
        Shadows = 1,    // outer drop shadows
        Body = 2,       // fill, inset shadows, border
        Lighting = 4,   // emboss and gloss
        Content = 8,    // icon, label and LED
        AllParts = 15
    };

    struct Layout {
        QSizeF canvas;      // full image size in logical pixels, including shadow margin
        QRectF buttonRect;  // the button body in the Normal state
        QSizeF content;     // icon + text block
    };

    // Computes sizes. Normal and Pressed share the same canvas so frames line up.
    static Layout layout(const ButtonStyle& style);

    // Renders one state. scale is the pixel ratio (1 = standard, 2 = Retina).
    // minCanvas lets a batch force every frame to the same size; the button
    // is centered within it. turn (degrees) turns the body about shapeCentre(): the fill
    // and border turn with it, while shadows, emboss and gloss are cast by the turned
    // outline under fixed light (so they keep matching the body, as on a knob).
    // The turned body may reach past the layout's canvas: pass a big enough minCanvas.
    static QImage render(const ButtonStyle& style, ButtonState state, qreal scale = 1.0,
                         QSizeF minCanvas = {}, int parts = AllParts, qreal turn = 0);

    // Draws the button as vector shapes, its body centred on bodyCentre (for SVG export:
    // paint through a VectorCanvas so clipped and stroked parts stay shapes). Fill, border,
    // gloss, shine, label, icon and LED are drawn; shadows, emboss, glows and text shadows
    // (blurs) are left out. An image fill stays an image.
    static void paintVector(QPainter& p, const ButtonStyle& style, ButtonState state, QPointF bodyCentre,
                            int parts = AllParts, qreal turn = 0);

    static QPainterPath buttonShape(const QRectF& rect, const ShapeStyle& shape);
    // The LED as drawn: scaled down (keeping its proportions) when it would not fit inside a
    // fixed-size body, or would be wider than the body above or below it.
    static LedStyle fittedLed(const ButtonStyle& style);
    // The shape's own centre within rect (a triangle's centroid sits below the rect's centre).
    static QPointF shapeCentre(const QRectF& rect, const ShapeStyle& shape);

    // The style's gloss and shine over rect, clipped to clip (used on My Art images too).
    static void paintLighting(QPainter& p, const ButtonStyle& style, const QRectF& rect, const QPainterPath& clip);
    // How far a drop shadow reaches beyond the body.
    static qreal shadowReach(const ShadowStyle& s);

private:
    // The button without its TransformStyle applied.
    static Layout baseLayout(const ButtonStyle& style);
    static QImage renderBase(const ButtonStyle& style, ButtonState state, qreal scale, int parts, qreal turn,
                             qreal pad);
    static QTransform transformFor(const TransformStyle& t, QPointF center);
};

} // namespace bd
