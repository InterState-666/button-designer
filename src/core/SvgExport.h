#pragma once

#include "core/SpriteSheet.h"

#include <QPainter>

namespace bd {

// Vector sprite sheets: the same frames and layout as the PNG sheets, drawn as SVG shapes
// (fills, gradients, borders, gloss, shine, text and icons as outlines, LEDs, ticks...).
// Blurred effects (shadows, emboss, glows, reflections) are left out; images (image fills,
// My Art) stay images.

// Draws one frame into cell (logical pixels), its body centred like the PNG frames.
// Paint through a VectorCanvas so clipped parts stay shapes.
void paintFrameVector(QPainter& p, const Frame& frame, const QRectF& cell);

// Writes the frames as one .svg sheet (scale 1; options.scale is ignored).
bool writeSvgSheet(const QVector<Frame>& frames, const SheetOptions& options, const QString& path,
                   QString* error = nullptr);

} // namespace bd
