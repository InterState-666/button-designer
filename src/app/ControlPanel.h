#pragma once

#include "BoundPanel.h"
#include "core/Design.h"

// Settings for knobs, faders, sliders and meters. Shows only the sections for the
// current control type.
class ControlPanel : public BoundPanel {
    Q_OBJECT
public:
    explicit ControlPanel(QWidget* parent = nullptr);

    const bd::ControlSettings& settings() const { return m_settings; }
    void setSettings(const bd::ControlSettings& s, bd::ControlType type);
    // The cap's own colour (the Style tab's first fill colour), shown for ticks with no step colour.
    void setCapBaseColor(const QColor& c) { m_capBaseColor = c; }
    // Option strips: the styles' fill and LED colours, for options with no colour of their own.
    void setOptionBaseColors(const QColor& unselected, const QColor& selected, const QColor& ledOff,
                             const QColor& ledOn)
    {
        m_unselectedBaseColor = unselected;
        m_selectedBaseColor = selected;
        m_ledOffBaseColor = ledOff;
        m_ledBaseColor = ledOn;
    }

signals:
    void settingsChanged();

private:
    void buildKnob();
    void buildFader();
    void buildMeter();
    void buildStrip();
    void editStripLabels();
    void editOptionColors(bool led);  // button fills, else LED colours
    void editTickLabels(bool knob);  // the knob's labels, else the fader's

    bd::ControlSettings m_settings;
    bd::ControlType m_type = bd::ControlType::Knob;
    QColor m_capBaseColor = QColor("#e5e7eb");
    QColor m_unselectedBaseColor = QColor("#4b5563");
    QColor m_selectedBaseColor = QColor("#3b82f6");
    QColor m_ledOffBaseColor = QColor("#1c2b22");
    QColor m_ledBaseColor = QColor("#4ade80");
};
