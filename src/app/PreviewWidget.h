#pragma once

#include "core/Design.h"

#include <QImage>
#include <QVector>
#include <QWidget>

// Shows a few rendered frames side by side (for example Normal and Pressed, or Off and On)
// on a chosen background. Holding the mouse down shows the first frame pressed.
class PreviewWidget : public QWidget {
    Q_OBJECT
public:
    enum class Background { Checkerboard, White, Gray, Black, Colorful, ButtonColor, Custom };
    struct Item {
        bd::Frame frame;
        QString label;
    };

    explicit PreviewWidget(QWidget* parent = nullptr);
    void setItems(const QVector<Item>& items, QSizeF frameSize = {});
    void setBackground(Background bg);
    void setCustomBackground(const QColor& c);
    void setZoom(qreal zoom);
    QSize sizeHint() const override { return {560, 320}; }

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void changeEvent(QEvent*) override;
    void showEvent(QShowEvent*) override;

private:
    void rerender();
    void paintBackground(QPainter& p);

    QVector<Item> m_items;
    QSizeF m_frameSize;
    QVector<QImage> m_images;
    QImage m_heldImage; // first item, pressed
    Background m_bg = Background::Checkerboard;
    QColor m_custom = QColor(40, 44, 52);
    qreal m_zoom = 1.0;
    bool m_mouseDown = false;
};
