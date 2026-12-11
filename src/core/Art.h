#pragma once

#include "core/Controls.h"

#include <QImage>
#include <QPainter>
#include <QPointF>
#include <QSizeF>

namespace bd {

// One loaded art layer. image has pixel ratio `scale`; logical is its size at @1x.
struct ArtLayer {
    QImage image;
    QSizeF logical;
    bool isNull() const { return image.isNull(); }
};

struct ArtPair {
    ArtLayer a;          // body / cap / normal / off
    ArtLayer b;          // pointer / pressed / on (may be null)
    QPointF pivot;       // logical, within a (knobs)
};

enum class ArtRole { Knob, Cap, Button, Toggle, Meter };

// Loads (and caches) the art for a role at the given pixel scale.
ArtPair loadArt(const ArtSettings& art, ArtRole role, qreal scale);

// Visible centre of an image: the centre of its non-transparent bounding box, as a
// fraction (0..1) of its size.
QPointF visibleCentre(const QImage& img);

// Art-based buttons and toggles (state frames) with the style's pressed and transform settings.
QSizeF artButtonCanvas(const ArtSettings& art, bool toggle, const ButtonStyle& style);
QImage renderArtButton(const ArtSettings& art, bool toggle, bool secondImage, const ButtonStyle& style,
                       bool pressed, qreal scale, QSizeF minCanvas);

// ---- Style effects on art (see ArtSettings::fx*)

// Extra space round the art for its shadows (0 when shadows are not applied).
qreal artEffectMargin(const ArtSettings& art, const ButtonStyle& style);
// Gloss / shine painted over img where it is opaque (img keeps its size).
void applyArtLighting(QImage& img, const ArtSettings& art, const ButtonStyle& style);
// Shadows cast by img's opaque pixels, drawn with img's top-left at `at` (logical units).
void drawArtShadows(QPainter& p, const QImage& img, QPointF at, const ArtSettings& art, const ButtonStyle& style);
// The Style tab's label / icon / LED centred on an art body of artSize centred at centre.
void drawArtLabel(QPainter& p, QPointF centre, QSizeF artSize, const ArtSettings& art, const ButtonStyle& style,
                  bool pressed, qreal scale);
// img padded by the margin, with shadows under it, lighting on it and (optionally) the label.
QImage decorateArt(const QImage& img, QSizeF logical, const ArtSettings& art, const ButtonStyle& style,
                   qreal scale, bool shadows, bool label, bool pressed);

// Layer ids recognised in a layered SVG.
QString layerIdA(ArtRole role);
QString layerIdB(ArtRole role);

} // namespace bd
