#pragma once

#include <QImage>
#include <QPoint>
#include <QPolygonF>
#include <QRect>
#include <QVector>

// Selections on a single image (one frame of a sprite sheet) and extracting the selected part.
// A mask is a QImage::Format_Grayscale8 the size of the image: 0 = not selected, 255 = selected.
namespace bd::sel {

QImage emptyMask(QSize size);
QImage fullMask(QSize size);

// Region selection: a rectangle or the ellipse inside it.
QImage rectMask(QSize size, const QRect& r, bool ellipse = false);
// Lasso / magnetic selection: the inside of a closed polygon.
QImage polygonMask(QSize size, const QPolygonF& poly);

// Smart selection: pixels whose colour and alpha are within tolerance (0..255, the largest
// channel difference) of the clicked pixel. contiguous = only those connected to it.
QImage smartSelect(const QImage& img, QPoint seed, int tolerance, bool contiguous = true);

// The opaque object under the click: every pixel with alpha above alphaThreshold that is
// connected (8-way) to it. Clicking a transparent pixel picks the nearest object within 6 px.
QImage objectAt(const QImage& img, QPoint seed, int alphaThreshold = 16);

enum class Combine { Replace, Add, Subtract, Intersect };
QImage combine(const QImage& base, const QImage& m, Combine how);

QImage invert(const QImage& m);
QImage grow(const QImage& m, int px);       // negative px shrinks
QImage feather(const QImage& m, qreal px);  // soft edge
QRect bounds(const QImage& m);              // of selected pixels; null if empty
bool isEmpty(const QImage& m);

// The selected part of img with everything else transparent. trim crops to the selection
// (plus padding on every side); otherwise the full frame size is kept.
QImage extract(const QImage& img, const QImage& m, bool trim = true, int padding = 0);

// Magnetic edge selection ("intelligent scissors"): the cheapest path between two points on a
// cost map that is low along strong colour or alpha edges, so the path clings to outlines.
class EdgeMap {
public:
    EdgeMap() = default;
    explicit EdgeMap(const QImage& img);
    bool isNull() const { return m_w == 0; }
    QSize size() const { return QSize(m_w, m_h); }
    // Path from a to b inclusive, following edges. Searches a box around the two points.
    QVector<QPoint> path(QPoint a, QPoint b) const;
    // The strongest edge pixel within radius of p (p itself if there is none).
    QPoint snap(QPoint p, int radius) const;
    float edgeStrength(QPoint p) const; // 0..1

private:
    int m_w = 0, m_h = 0;
    QVector<float> m_edge;  // 0..1 gradient magnitude
};

} // namespace bd::sel
