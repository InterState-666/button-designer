#pragma once

#include "core/SpriteSheet.h"

#include <QList>
#include <QStringList>

// Writes one design (optionally relabelled) as sprite sheets at each scale:
//   <stem>.png, <stem>@2x.png ...   or, with svg, one vector <stem>.svg
// Returns the paths written; failures are appended to *errors.
QStringList writeSheets(const bd::Design& design, const QString* label, bd::SheetOptions options,
                        const QList<int>& scales, bool svg, const QString& stemPath, QStringList* errors);
