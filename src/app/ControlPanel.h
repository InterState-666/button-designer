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

signals:
    void settingsChanged();

private:
    void buildKnob();
    void buildFader();
    void buildMeter();
    void editTickLabels(bool knob);  // the knob's labels, else the fader's

    bd::ControlSettings m_settings;
    bd::ControlType m_type = bd::ControlType::Knob;
    QColor m_capBaseColor = QColor("#e5e7eb");
};
