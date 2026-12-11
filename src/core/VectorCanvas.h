#pragma once

#include <QPaintDevice>
#include <QPainter>
#include <memory>

namespace bd {

// A paint device that forwards drawing to another painter (e.g. one on a QSvgGenerator) as
// plain filled shapes: every fill and stroke is turned into a path, cut to the current clip
// and transformed, so clipping and stroking survive in formats that do not support them.
// Images are passed through as images.
class VectorCanvas : public QPaintDevice {
public:
    VectorCanvas(QPainter* target, QSize size);
    ~VectorCanvas() override;

    QPaintEngine* paintEngine() const override;
    QPainter* target() const { return m_target; }

protected:
    int metric(PaintDeviceMetric m) const override;

private:
    QPainter* m_target;
    QSize m_size;
    std::unique_ptr<QPaintEngine> m_engine;
};

} // namespace bd
