#pragma once

#include "core/Design.h"

#include <QImage>
#include <QJsonObject>
#include <QSizeF>
#include <QStringList>

namespace bd {

enum class SheetLayout {
    Horizontal, // frames left to right; pressed frames on a second row
                // (a plain normal/pressed button stays one row: normal, pressed)
    Vertical,   // frames top to bottom; pressed frames in a second column
                // (a plain normal/pressed button stays one column)
    Grid        // frames in reading order, wrapping after `columns`
};

struct SheetOptions {
    SheetLayout layout = SheetLayout::Horizontal;
    int columns = 0;        // Grid only; 0 = automatic, near-square
    qreal scale = 1.0;      // 1..4
    int gap = 0;            // logical pixels between frames
    QSizeF frameSize;       // optional minimum frame size (for uniform batches)
};

struct SpriteSheet {
    QImage image;
    QJsonObject meta;       // frame rectangles and settings, for the frame-data JSON
};

// Where each frame goes: one frame size (logical pixels, scale 1) and a (column, row) per frame.
struct SheetGrid {
    QSizeF frame;
    QVector<QPoint> cells;
    int columns = 1;
    int rows = 1;
};
SheetGrid sheetGrid(const QVector<Frame>& frames, const SheetOptions& options);

SpriteSheet renderSheet(const QVector<Frame>& frames, const SheetOptions& options);

// Convenience: all frames of a design (optionally relabelled).
SpriteSheet renderSheet(const Design& design, const SheetOptions& options, const QString* label = nullptr);

// The largest frame among the given frames, so every frame in a sheet (or batch) matches.
QSizeF largestFrame(const QVector<Frame>& frames);
QSizeF largestFrame(const Design& design, const QStringList& labels);

// Turns a label into a safe file name stem, e.g. "Play Now!" -> "play-now".
QString fileStemForLabel(const QString& label);

QString layoutName(SheetLayout l);

} // namespace bd
