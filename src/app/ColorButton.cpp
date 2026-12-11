#include "ColorButton.h"

#include <QColorDialog>
#include <QPainter>

ColorButton::ColorButton(QWidget* parent) : QToolButton(parent)
{
    setFixedSize(56, 24);
    setIconSize(QSize(48, 16));
    connect(this, &QToolButton::clicked, this, [this] {
        const QColor c = QColorDialog::getColor(m_color, this, tr("Choose Color"),
                                                QColorDialog::ShowAlphaChannel);
        if (c.isValid() && c != m_color) {
            setColor(c);
            emit colorChanged(c);
        }
    });
    updateSwatch();
}

void ColorButton::setColor(const QColor& c)
{
    m_color = c;
    updateSwatch();
    setToolTip(c.name(c.alpha() < 255 ? QColor::HexArgb : QColor::HexRgb));
}

void ColorButton::updateSwatch()
{
    const QSize sz = iconSize();
    const qreal dpr = devicePixelRatioF();
    QPixmap pm(sz * dpr);
    pm.setDevicePixelRatio(dpr);
    QPainter p(&pm);
    const int cell = 4; // checkerboard shows transparency
    for (int y = 0; y < sz.height(); y += cell)
        for (int x = 0; x < sz.width(); x += cell)
            p.fillRect(x, y, cell, cell, ((x / cell + y / cell) % 2) ? QColor(200, 200, 200) : Qt::white);
    p.fillRect(QRect(QPoint(0, 0), sz), m_color);
    p.setPen(QColor(0, 0, 0, 90));
    p.drawRect(QRect(QPoint(0, 0), sz).adjusted(0, 0, -1, -1));
    p.end();
    setIcon(QIcon(pm));
}
