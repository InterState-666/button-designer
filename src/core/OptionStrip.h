#pragma once

#include "core/ButtonStyle.h"
#include "core/Controls.h"

#include <QImage>
#include <QPainter>

namespace bd {

// Option strips: a row or column of buttons, one of them selected. Each button is drawn by
// ButtonRenderer from the Start style (unselected) or End style (selected), so every Style
// tab option applies.

// The style of option i, shaped and sized for the strip.
ButtonStyle stripButtonStyle(const ButtonStyle& off, const ButtonStyle& on, const StripSettings& t, int i,
                             bool selected);

// Logical size of a strip frame (the same whichever option is selected).
QSizeF stripCanvas(const ButtonStyle& off, const ButtonStyle& on, const StripSettings& t);

// Draws the strip with option `selected` selected (-1: none) and option `pressed` held
// down (-1: none). The strip is centred in the canvas.
QImage renderStrip(const ButtonStyle& off, const ButtonStyle& on, const StripSettings& t, int selected,
                   int pressed, qreal scale, QSizeF minCanvas = {});

// The same as vector shapes (for SVG): the strip centred on centre. Blurred effects are
// left out, as for buttons.
void paintStripVector(QPainter& p, const ButtonStyle& off, const ButtonStyle& on, const StripSettings& t,
                      int selected, int pressed, QPointF centre);

} // namespace bd
