#include "ExportWriter.h"

#include "core/SvgExport.h"

QStringList writeSheets(const bd::Design& design, const QString* label, bd::SheetOptions o,
                        const QList<int>& scales, bool svg, const QString& stemPath, QStringList* errors)
{
    QStringList written;
    const QVector<bd::Frame> frames = bd::buildFrames(design, label);
    if (svg) {
        if (bd::writeSvgSheet(frames, o, stemPath + ".svg"))
            written << stemPath + ".svg";
        else if (errors)
            *errors << stemPath + ".svg";
        return written;
    }
    for (int k : scales) {
        o.scale = k;
        const QString base = stemPath + (k > 1 ? QStringLiteral("@%1x").arg(k) : QString());
        const bd::SpriteSheet sheet = bd::renderSheet(frames, o);
        if (sheet.image.save(base + ".png"))
            written << base + ".png";
        else if (errors)
            *errors << base + ".png";
    }
    return written;
}
