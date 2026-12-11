#pragma once

#include <QColor>
#include <QImage>

namespace bd::fx {

// All functions expect QImage::Format_ARGB32_Premultiplied.

// Approximate Gaussian blur (three box-blur passes). sigma is in device pixels.
void gaussianBlur(QImage& img, qreal sigma);

// Multiplies RGB by (1 + percent / 100), like CSS brightness(). Negative darkens.
void adjustBrightness(QImage& img, qreal percent);

// Returns a copy of src with every pixel recolored to c, keeping src's alpha.
QImage tinted(const QImage& src, const QColor& c);

// Paints a gloss highlight over the visible (non-transparent) part of img, only where img
// already has pixels. type 0: soft fade from the top. type 1: glass, a curved highlight with
// a sharp lower edge. opacity 0..100, sizePercent of the visible height.
void applyGloss(QImage& img, int type, qreal opacity, qreal sizePercent);

} // namespace bd::fx
