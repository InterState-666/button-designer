#pragma once

#include "core/Controls.h"

#include <QDialog>
#include <functional>

class QGridLayout;
class QWidget;
class ColorButton;

// Knob > Ticks > Individual Tick Colours…: a colour for every tick, with quick fills.
// Changes apply live through colorsChanged().
class TickColorsDialog : public QDialog {
    Q_OBJECT
public:
    TickColorsDialog(const bd::KnobSettings& knob, QWidget* parent = nullptr);
    const QVector<QColor>& colors() const { return m_colors; }

signals:
    // Lit colours and off colours, one per tick.
    void colorsChanged(const QVector<QColor>& colors, const QVector<QColor>& offColors);

private:
    void rebuildRows();
    void setAll(const std::function<QColor(int, qreal)>& colorFor);

    bd::KnobSettings m_knob;
    QVector<QColor> m_colors;
    QVector<QColor> m_off;
    bool m_fillOff = false;         // quick fills apply to the off column
    QWidget* m_rows = nullptr;
    QGridLayout* m_grid = nullptr;
    QVector<ColorButton*> m_buttons;
    QVector<ColorButton*> m_offButtons;
};
