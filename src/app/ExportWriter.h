#pragma once

#include "core/Skin.h"
#include "core/SpriteSheet.h"

#include <QList>
#include <QStringList>

// Writes one design (optionally relabelled) as sprite sheets at each scale:
//   <stem>.png, <stem>@2x.png ... and matching .json files when asked.
// Returns the paths written; failures are appended to *errors.
// When skin is given, its images are filled in (file names relative to the sheets' folder).
QStringList writeSheets(const bd::Design& design, const QString* label, bd::SheetOptions options,
                        const QList<int>& scales, bool json, const QString& stemPath, QStringList* errors,
                        bd::SkinControl* skin = nullptr);

// Merges the controls into <dir>/skin.json and writes the chosen loader code under <dir>/loaders.
QStringList writeSkin(const QString& dir, const QVector<bd::SkinControl>& controls,
                      const QList<bd::LoaderKind>& loaders, QStringList* errors);
