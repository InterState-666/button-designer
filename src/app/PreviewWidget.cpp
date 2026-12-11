#include "PreviewWidget.h"

#include "core/Design.h"
#include <algorithm>

#include <QEvent>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>

PreviewWidget::PreviewWidget(QWidget* parent) : QWidget(parent)
{
    setMinimumSize(320, 200);
}

void PreviewWidget::setItems(const QVector<Item>& items, QSizeF frameSize)
{
    m_items = items;
    m_frameSize = frameSize;
    rerender();
}

void PreviewWidget::setBackground(Background bg)
{
    m_bg = bg;
    update();
}

void PreviewWidget::setCustomBackground(const QColor& c)
{
    m_custom = c;
    update();
}

void PreviewWidget::setZoom(qreal zoom)
{
    m_zoom = zoom;
    rerender();
}

void PreviewWidget::changeEvent(QEvent* e)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    if (e->type() == QEvent::DevicePixelRatioChange)
        rerender();
#endif
    QWidget::changeEvent(e);
}

void PreviewWidget::showEvent(QShowEvent* e)
{
    QWidget::showEvent(e);
    rerender(); // the screen's pixel ratio is known once shown
}

void PreviewWidget::rerender()
{
    // Render at the screen's pixel ratio times zoom so zoomed views stay sharp.
    const qreal dpr = devicePixelRatioF();
    const qreal scale = dpr * m_zoom;
    m_images.clear();
    for (const Item& it : m_items) {
        QImage img = bd::renderFrame(it.frame, scale, m_frameSize);
        img.setDevicePixelRatio(dpr);
        m_images.push_back(img);
    }
    m_heldImage = QImage();
    if (!m_items.isEmpty() && !bd::isValueControl(m_items.first().frame.type) &&
        m_items.first().frame.state == bd::ButtonState::Normal) {
        bd::Frame held = m_items.first().frame;
        held.state = bd::ButtonState::Pressed;
        m_heldImage = bd::renderFrame(held, scale, m_frameSize);
        m_heldImage.setDevicePixelRatio(dpr);
    }
    update();
}

void PreviewWidget::paintBackground(QPainter& p)
{
    const QRect r = rect();
    switch (m_bg) {
    case Background::Checkerboard: {
        const int cell = 10;
        // Dim, low-contrast squares so they do not compete with the button.
        p.fillRect(r, QColor(88, 88, 92));
        for (int y = 0; y < r.height(); y += cell)
            for (int x = (y / cell % 2) * cell; x < r.width(); x += 2 * cell)
                p.fillRect(x, y, cell, cell, QColor(100, 100, 104));
        break;
    }
    case Background::White: p.fillRect(r, Qt::white); break;
    case Background::Gray: p.fillRect(r, QColor(128, 128, 128)); break;
    case Background::Black: p.fillRect(r, Qt::black); break;
    case Background::Colorful: {
        QLinearGradient g(r.topLeft(), r.bottomRight());
        g.setColorAt(0.0, QColor("#f59e0b"));
        g.setColorAt(0.35, QColor("#ec4899"));
        g.setColorAt(0.7, QColor("#6366f1"));
        g.setColorAt(1.0, QColor("#06b6d4"));
        p.fillRect(r, g);
        break;
    }
    case Background::ButtonColor:
        p.fillRect(r, m_items.isEmpty() ? QColor(Qt::gray) : m_items.first().frame.style.fill.color1);
        break;
    case Background::Custom: p.fillRect(r, m_custom); break;
    }
}

void PreviewWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    paintBackground(p);
    if (m_images.isEmpty())
        return;

    // Images already include the zoom; lay them out in a centred row.
    const qreal gap = 24, labelH = 20;
    qreal totalW = -gap, maxH = 0;
    for (const QImage& img : m_images) {
        totalW += img.deviceIndependentSize().width() + gap;
        maxH = std::max(maxH, img.deviceIndependentSize().height());
    }
    qreal x = (width() - totalW) / 2.0;
    const qreal y0 = (height() - maxH - labelH) / 2.0;

    const bool dark = m_bg == Background::Black || m_bg == Background::Gray || m_bg == Background::Checkerboard ||
                      m_bg == Background::Custom || m_bg == Background::ButtonColor;
    p.setPen(dark ? QColor(255, 255, 255, 200) : QColor(0, 0, 0, 160));
    for (int i = 0; i < m_images.size(); ++i) {
        const QImage& img = (i == 0 && m_mouseDown && !m_heldImage.isNull()) ? m_heldImage : m_images[i];
        const QSizeF sz = img.deviceIndependentSize();
        p.drawImage(QPointF(x, y0 + (maxH - sz.height()) / 2.0), img);
        p.drawText(QRectF(x, y0 + maxH + 4, sz.width(), labelH), Qt::AlignCenter, m_items[i].label);
        x += sz.width() + gap;
    }
}

void PreviewWidget::mousePressEvent(QMouseEvent* e)
{
    if (e->button() == Qt::LeftButton) {
        m_mouseDown = true;
        update();
    }
}

void PreviewWidget::mouseReleaseEvent(QMouseEvent* e)
{
    if (e->button() == Qt::LeftButton) {
        m_mouseDown = false;
        update();
    }
}
