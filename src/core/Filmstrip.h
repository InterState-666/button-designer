#pragma once

#include "core/Design.h"
#include "core/SpriteSheet.h"

#include <QImage>
#include <QTransform>
#include <QVector>

namespace bd {

// ---------------------------------------------------------------- importing strips

struct StripInfo {
    SheetLayout layout = SheetLayout::Vertical;
    int frames = 1;
    int columns = 1;     // Grid only
};

// A guess at an existing strip's layout: square frames if they divide evenly,
// otherwise the frame count whose frames are closest to square.
StripInfo detectStrip(const QImage& img);
QVector<QImage> sliceStrip(const QImage& img, const StripInfo& info);

// Changes the frame count. blend = mix neighbouring frames; otherwise pick the nearest.
QVector<QImage> resampleFrames(const QVector<QImage>& frames, int count, bool blend);

// Packs equally sized frames into a sheet (no Normal/Pressed grouping).
SpriteSheet assembleSheet(const QVector<QImage>& frames, const SheetOptions& options);

// ---------------------------------------------------------------- two-image tween

struct Motion {
    qreal dx = 0, dy = 0;    // pixels
    qreal rotation = 0;      // degrees
    qreal scale = 1;         // factor
};

// Estimates how image b is image a moved, turned and scaled (from their alpha shapes).
// Rotation is left at 0 when a shape is too round to tell its orientation.
Motion detectMotion(const QImage& a, const QImage& b);

struct TweenOptions {
    int frames = 32;
    Easing easing = Easing::EaseInOut;
    bool crossfade = true;   // fade a into b while moving; off = move a only
};

// Frames from a to b following the motion. Both images should be the same canvas size.
QVector<QImage> tweenImages(const QImage& a, const QImage& b, const Motion& m, const TweenOptions& o);

} // namespace bd
