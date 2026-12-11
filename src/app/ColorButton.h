#pragma once

#include <QColor>
#include <QToolButton>

// A swatch button that opens a color picker (with alpha) when clicked.
class ColorButton : public QToolButton {
    Q_OBJECT
public:
    explicit ColorButton(QWidget* parent = nullptr);
    QColor color() const { return m_color; }
    void setColor(const QColor& c);

signals:
    void colorChanged(const QColor& c);

private:
    void updateSwatch();
    QColor m_color = Qt::white;
};
