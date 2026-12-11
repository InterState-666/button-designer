#include "core/VectorCanvas.h"

#include <QPaintEngine>
#include <QPainterPath>
#include <QPainterPathStroker>

namespace bd {

namespace {

class FlatteningEngine : public QPaintEngine {
public:
    explicit FlatteningEngine(QPainter* target) : QPaintEngine(QPaintEngine::AllFeatures), m_target(target) {}

    bool begin(QPaintDevice*) override { return true; }
    bool end() override { return true; }
    void updateState(const QPaintEngineState&) override {}
    Type type() const override { return QPaintEngine::User; }

    void drawPath(const QPainterPath& path) override
    {
        QPainter* p = painter();
        const QTransform t = p->transform();
        if (p->brush().style() != Qt::NoBrush)
            fill(t.map(path), p->brush(), t);
        const QPen pen = p->pen();
        if (pen.style() != Qt::NoPen && pen.widthF() >= 0) {
            QPainterPathStroker st(pen);
            st.setWidth(pen.widthF() > 0 ? pen.widthF() : 1.0);
            fill(t.map(st.createStroke(path)), pen.brush(), t);
        }
    }

    void drawPolygon(const QPointF* points, int count, PolygonDrawMode mode) override
    {
        QPainterPath path;
        path.setFillRule(mode == WindingMode ? Qt::WindingFill : Qt::OddEvenFill);
        path.addPolygon(QPolygonF(QList<QPointF>(points, points + count)));
        if (mode != PolylineMode)
            path.closeSubpath();
        if (mode == PolylineMode) {
            // A polyline is only stroked.
            const QBrush keep = painter()->brush();
            painter()->setBrush(Qt::NoBrush);
            drawPath(path);
            painter()->setBrush(keep);
            return;
        }
        drawPath(path);
    }

    void drawRects(const QRectF* rects, int count) override
    {
        for (int i = 0; i < count; ++i) {
            QPainterPath path;
            path.addRect(rects[i]);
            drawPath(path);
        }
    }

    void drawEllipse(const QRectF& r) override
    {
        QPainterPath path;
        path.addEllipse(r);
        drawPath(path);
    }

    void drawLines(const QLineF* lines, int count) override
    {
        const QBrush keep = painter()->brush();
        painter()->setBrush(Qt::NoBrush);
        for (int i = 0; i < count; ++i) {
            QPainterPath path(lines[i].p1());
            path.lineTo(lines[i].p2());
            drawPath(path);
        }
        painter()->setBrush(keep);
    }

    void drawPixmap(const QRectF& r, const QPixmap& pm, const QRectF& sr) override
    {
        m_target->save();
        m_target->setTransform(painter()->transform(), true);
        m_target->setOpacity(painter()->opacity());
        m_target->drawPixmap(r, pm, sr);
        m_target->restore();
    }

    void drawImage(const QRectF& r, const QImage& img, const QRectF& sr, Qt::ImageConversionFlags) override
    {
        m_target->save();
        m_target->setTransform(painter()->transform(), true);
        m_target->setOpacity(painter()->opacity());
        m_target->drawImage(r, img, sr);
        m_target->restore();
    }

private:
    // Fills a device-space path with a brush given in the painter's (logical) coordinates.
    void fill(QPainterPath area, QBrush brush, const QTransform& t)
    {
        QPainter* p = painter();
        if (p->hasClipping())
            area = area.intersected(t.map(p->clipPath()));
        if (area.isEmpty())
            return;
        if (brush.gradient() || brush.style() == Qt::TexturePattern)
            brush.setTransform(brush.transform() * t);
        m_target->save();
        m_target->setOpacity(p->opacity());
        m_target->setPen(Qt::NoPen);
        m_target->fillPath(area, brush);
        m_target->restore();
    }

    QPainter* m_target;
};

} // namespace

VectorCanvas::VectorCanvas(QPainter* target, QSize size)
    : m_target(target), m_size(size), m_engine(std::make_unique<FlatteningEngine>(target))
{
}

VectorCanvas::~VectorCanvas() = default;

QPaintEngine* VectorCanvas::paintEngine() const { return m_engine.get(); }

int VectorCanvas::metric(PaintDeviceMetric m) const
{
    switch (m) {
    case PdmWidth: return m_size.width();
    case PdmHeight: return m_size.height();
    case PdmWidthMM: return int(m_size.width() * 25.4 / 72);
    case PdmHeightMM: return int(m_size.height() * 25.4 / 72);
    case PdmNumColors: return 0x7fffffff;
    case PdmDepth: return 32;
    case PdmDpiX:
    case PdmDpiY:
    case PdmPhysicalDpiX:
    case PdmPhysicalDpiY: return 72;
    case PdmDevicePixelRatio: return 1;
    case PdmDevicePixelRatioScaled: return int(QPaintDevice::devicePixelRatioFScale());
    default: return 0;
    }
}

} // namespace bd
