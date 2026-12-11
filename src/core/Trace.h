#pragma once

#include <QImage>
#include <QRectF>
#include <QString>

namespace bd {

struct TraceOptions {
    int alphaThreshold = 128;   // pixels with more alpha than this are inside
    qreal simplify = 1.0;       // Douglas-Peucker tolerance in pixels
    bool keepHoles = false;     // holes become even-odd subpaths
    bool smooth = true;         // curves through the simplified points instead of straight lines
    qreal minArea = 12;         // drop specks (islands) smaller than this (square pixels)
    qreal edgeSmoothing = 40;   // 0..100: how much the traced edge is smoothed before fitting curves
    bool fillPinholes = true;   // with keepHoles: holes smaller than minHoleArea are filled in
    qreal minHoleArea = 30;     // square pixels
};

struct TraceResult {
    QString pathData;           // SVG path data in image pixel coordinates; empty if nothing traced
    QRectF bounds;              // bounds of the traced outline
    int loops = 0;
};

// Traces the outline of an image's opaque part into SVG path data. The edge is found at
// sub-pixel precision (marching squares on a lightly blurred alpha), smoothed, simplified and
// fitted with curves, so it has no pixel stair-steps.
TraceResult traceOutline(const QImage& img, const TraceOptions& options = {});

// Cleans an image's edge: removes specks (islands under minSpeck pixels) and defringes
// semi-transparent edge pixels by taking the colour of the nearest solid pixel, so no
// light or dark halo shows. When `bleed` > 0, colour is also spread that many pixels
// into the transparent area (alpha unchanged) so a vector clip never shows a fringe.
QImage cleanEdges(const QImage& img, int minSpeck = 12, int bleed = 0);

} // namespace bd
