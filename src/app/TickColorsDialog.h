#pragma once

#include "core/Controls.h"

#include <QDialog>
#include <functional>

class QGridLayout;
class QWidget;
class ColorButton;

// A colour for every tick (knob ticks, slider ticks, slider cap steps), with quick fills.
// Changes apply live through colorsChanged().
class TickColorsDialog : public QDialog {
    Q_OBJECT
public:
    struct Spec {
        QString title;
        int count = 1;
        QColor color;                     // the main colour: missing entries and "Reset"
        QVector<QColor> colors;
        bool withOff = true;              // a second column of off colours
        QColor offColor;
        QVector<QColor> offColors;
        QString whereHeader;              // optional column, e.g. "Angle"
        std::function<QString(int)> where;
        QString valueHeader = QObject::tr("Value");
        QString litHeader = QObject::tr("Lit");
        QString offHeader = QObject::tr("Off");
        QString rowHeader = QObject::tr("Tick");
        QString litFill = QObject::tr("Lit (on) colours");   // quick-fill targets
        QString offFill = QObject::tr("Off colours");
        bool wraps = false;               // a full-circle knob: the last tick is not at 100 %
    };
    TickColorsDialog(const Spec& spec, QWidget* parent = nullptr);
    // Knob ticks, with the angle of each tick.
    static Spec knobSpec(const bd::KnobSettings& knob);
    const QVector<QColor>& colors() const { return m_colors; }

signals:
    // Lit colours and off colours, one per tick.
    void colorsChanged(const QVector<QColor>& colors, const QVector<QColor>& offColors);

private:
    void rebuildRows();
    void setAll(const std::function<QColor(int, qreal)>& colorFor);

    Spec m_spec;
    QVector<QColor> m_colors;
    QVector<QColor> m_off;
    bool m_fillOff = false;         // quick fills apply to the off column
    QWidget* m_rows = nullptr;
    QGridLayout* m_grid = nullptr;
    QVector<ColorButton*> m_buttons;
    QVector<ColorButton*> m_offButtons;
};
