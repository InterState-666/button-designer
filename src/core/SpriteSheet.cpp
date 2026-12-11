#include "core/SpriteSheet.h"

#include "core/ButtonRenderer.h"

#include <QJsonArray>
#include <QPainter>
#include <QRegularExpression>
#include <cmath>

namespace bd {

QString layoutName(SheetLayout l)
{
    switch (l) {
    case SheetLayout::Horizontal: return QStringLiteral("horizontal");
    case SheetLayout::Vertical: return QStringLiteral("vertical");
    case SheetLayout::Grid: return QStringLiteral("grid");
    }
    return {};
}

QSizeF largestFrame(const QVector<Frame>& frames)
{
    QSizeF size;
    for (const Frame& f : frames)
        size = size.expandedTo(frameCanvas(f));
    return size;
}

QSizeF largestFrame(const Design& design, const QStringList& labels)
{
    QSizeF size;
    for (const QString& label : labels)
        size = size.expandedTo(largestFrame(buildFrames(design, &label)));
    return size;
}

SheetGrid sheetGrid(const QVector<Frame>& frames, const SheetOptions& o)
{
    SheetGrid grid;
    const int count = frames.size();
    if (count == 0)
        return grid;
    // Every frame shares one size so the sheet is a regular grid.
    grid.frame = largestFrame(frames).expandedTo(o.frameSize);
    int groups = 1;
    for (const Frame& f : frames)
        groups = std::max(groups, f.group + 1);
    QVector<QPoint>& cells = grid.cells;
    cells.resize(count);
    int cols = 1, rows = 1;
    if (o.layout == SheetLayout::Grid) {
        cols = o.columns > 0 ? std::min(o.columns, count) : int(std::ceil(std::sqrt(double(count))));
        rows = (count + cols - 1) / cols;
        for (int i = 0; i < count; ++i)
            cells[i] = QPoint(i % cols, i / cols);
    } else {
        QVector<int> indexInGroup(groups, 0);
        int perGroup = 0;
        for (int i = 0; i < count; ++i) {
            const int g = frames[i].group;
            const int k = indexInGroup[g]++;
            perGroup = std::max(perGroup, k + 1);
            cells[i] = o.layout == SheetLayout::Horizontal ? QPoint(k, g) : QPoint(g, k);
        }
        cols = o.layout == SheetLayout::Horizontal ? perGroup : groups;
        rows = o.layout == SheetLayout::Horizontal ? groups : perGroup;
        if (perGroup == 1 && groups > 1) {
            // One frame per group (a plain normal/pressed button): keep it a single strip
            // along the chosen direction, so a "vertical strip" really is one column.
            for (int i = 0; i < count; ++i)
                cells[i] = o.layout == SheetLayout::Horizontal ? QPoint(frames[i].group, 0) : QPoint(0, frames[i].group);
            cols = o.layout == SheetLayout::Horizontal ? groups : 1;
            rows = o.layout == SheetLayout::Horizontal ? 1 : groups;
        }
    }
    grid.columns = cols;
    grid.rows = rows;
    return grid;
}

SpriteSheet renderSheet(const QVector<Frame>& frames, const SheetOptions& o)
{
    SpriteSheet out;
    if (frames.isEmpty())
        return out;

    const SheetGrid grid = sheetGrid(frames, o);
    const QSizeF logical = grid.frame;
    const QSize fs(int(std::ceil(logical.width() * o.scale)), int(std::ceil(logical.height() * o.scale)));
    const int gap = int(std::lround(o.gap * o.scale));
    const int count = frames.size();
    const QVector<QPoint>& cells = grid.cells;
    const int cols = grid.columns, rows = grid.rows;

    out.image = QImage(QSize(cols * fs.width() + (cols - 1) * gap, rows * fs.height() + (rows - 1) * gap),
                       QImage::Format_ARGB32_Premultiplied);
    out.image.fill(Qt::transparent);
    QPainter p(&out.image);
    QJsonArray list;
    for (int i = 0; i < count; ++i) {
        QImage img = renderFrame(frames[i], o.scale, logical);
        img.setDevicePixelRatio(1.0); // compose in raw pixels
        const QPoint at(cells[i].x() * (fs.width() + gap), cells[i].y() * (fs.height() + gap));
        p.drawImage(at, img);
        list.append(QJsonObject{{"index", i},
                                {"name", frames[i].name},
                                {"state", frames[i].state == ButtonState::Pressed ? "pressed" : "normal"},
                                {"t", std::round(frames[i].t * 10000) / 10000},
                                {"value", std::round(frames[i].value * 10000) / 10000},
                                {"x", at.x()}, {"y", at.y()},
                                {"w", fs.width()}, {"h", fs.height()}});
    }
    p.end();

    out.meta = QJsonObject{{"generator", "Button Designer"},
                           {"layout", layoutName(o.layout)},
                           {"frameCount", count},
                           {"frameWidth", fs.width()},
                           {"frameHeight", fs.height()},
                           {"columns", cols},
                           {"rows", rows},
                           {"gap", gap},
                           {"scale", o.scale},
                           {"frames", list}};
    return out;
}

SpriteSheet renderSheet(const Design& design, const SheetOptions& options, const QString* label)
{
    return renderSheet(buildFrames(design, label), options);
}

QString fileStemForLabel(const QString& label)
{
    QString s = label.toLower();
    s.replace(QRegularExpression(QStringLiteral("[^\\p{L}\\p{N}]+")), QStringLiteral("-"));
    s.remove(QRegularExpression(QStringLiteral("^-+|-+$")));
    return s.isEmpty() ? QStringLiteral("button") : s;
}

} // namespace bd
