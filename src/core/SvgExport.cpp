#include "core/SvgExport.h"

#include "core/ButtonRenderer.h"
#include "core/OptionStrip.h"
#include "core/VectorCanvas.h"

#include <QSvgGenerator>
#include <cmath>

namespace bd {

void paintFrameVector(QPainter& p, const Frame& f, const QRectF& cell)
{
    const QPointF centre = cell.center();
    if (isStrip(f.type)) {
        // Strips are buttons: all vector.
        paintStripVector(p, f.style, f.selectedStyle, f.controls.strip, f.option,
                         f.state == ButtonState::Pressed ? f.option : -1, centre);
        return;
    }
    if (isValueControl(f.type) || f.controls.art.enabled) {
        // Not drawn as shapes: the frame as an image, at twice the size for sharpness.
        QImage img = renderFrame(f, 2.0, cell.size());
        p.drawImage(QRectF(cell.topLeft(), img.deviceIndependentSize()), img);
        return;
    }
    ButtonStyle s = f.style;
    if (f.type == ControlType::Toggle && s.led.enabled)
        s.led.level = std::max<qreal>(s.led.level, std::clamp<qreal>(f.t, 0, 1) * 100.0);
    ButtonRenderer::paintVector(p, s, f.state, centre);
}

bool writeSvgSheet(const QVector<Frame>& frames, const SheetOptions& o, const QString& path, QString* error)
{
    if (frames.isEmpty()) {
        if (error)
            *error = QStringLiteral("No frames");
        return false;
    }
    const SheetGrid grid = sheetGrid(frames, o);
    const QSizeF fs(std::ceil(grid.frame.width()), std::ceil(grid.frame.height()));
    const qreal gap = std::max(0, o.gap);
    const QSize size(int(grid.columns * fs.width() + (grid.columns - 1) * gap),
                     int(grid.rows * fs.height() + (grid.rows - 1) * gap));

    QSvgGenerator gen;
    gen.setFileName(path);
    gen.setSize(size);
    gen.setViewBox(QRectF(QPointF(0, 0), size));
    gen.setResolution(72);
    gen.setTitle(QStringLiteral("Button Designer sprite sheet"));
    gen.setDescription(QStringLiteral("%1 frames of %2 x %3, %4 x %5 cells")
                           .arg(frames.size()).arg(fs.width()).arg(fs.height()).arg(grid.columns).arg(grid.rows));
    QPainter out;
    if (!out.begin(&gen)) {
        if (error)
            *error = QStringLiteral("Cannot write %1").arg(path);
        return false;
    }
    out.setRenderHint(QPainter::Antialiasing);
    {
        VectorCanvas canvas(&out, size);
        QPainter vp(&canvas);
        for (int i = 0; i < frames.size(); ++i) {
            const QPointF at(grid.cells[i].x() * (fs.width() + gap), grid.cells[i].y() * (fs.height() + gap));
            paintFrameVector(vp, frames[i], QRectF(at, fs));
        }
    }
    out.end();
    return true;
}

} // namespace bd
