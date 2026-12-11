#pragma once

#include <QPainterPath>
#include <QString>

namespace bd {

// Parses SVG path data (the "d" attribute: M L H V C S Q T A Z, absolute or relative).
// Returns an empty path and sets *error when the data cannot be read.
QPainterPath parseSvgPath(const QString& d, QString* error = nullptr);

// Pulls the first <path d="..."> out of an SVG document, or returns text unchanged if it
// already looks like path data. Several paths are joined into one.
QString extractPathData(const QString& svgOrPath);

} // namespace bd
