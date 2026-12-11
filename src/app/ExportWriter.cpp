#include "ExportWriter.h"

#include <QJsonDocument>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

QStringList writeSheets(const bd::Design& design, const QString* label, bd::SheetOptions o,
                        const QList<int>& scales, bool json, const QString& stemPath, QStringList* errors,
                        bd::SkinControl* skin)
{
    QStringList written;
    const QVector<bd::Frame> frames = bd::buildFrames(design, label);
    for (int k : scales) {
        o.scale = k;
        const QString base = stemPath + (k > 1 ? QStringLiteral("@%1x").arg(k) : QString());
        const bd::SpriteSheet sheet = bd::renderSheet(frames, o);
        if (skin)
            skin->images.push_back({k, QFileInfo(base + ".png").fileName(), sheet.meta});
        if (sheet.image.save(base + ".png"))
            written << base + ".png";
        else if (errors)
            *errors << base + ".png";
        if (json) {
            QSaveFile f(base + ".json");
            QJsonObject meta = sheet.meta;
            meta["image"] = QFileInfo(base + ".png").fileName();
            if (f.open(QIODevice::WriteOnly) &&
                f.write(QJsonDocument(meta).toJson(QJsonDocument::Indented)) >= 0 && f.commit())
                written << base + ".json";
            else if (errors)
                *errors << base + ".json";
        }
    }
    return written;
}

QStringList writeSkin(const QString& dir, const QVector<bd::SkinControl>& controls,
                      const QList<bd::LoaderKind>& loaders, QStringList* errors)
{
    return bd::writeSkinFiles(dir, controls, loaders, errors);
}
