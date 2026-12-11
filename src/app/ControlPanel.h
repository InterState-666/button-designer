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

signals:
    void settingsChanged();

private:
    void buildKnob();
    void buildFader();
    void buildMeter();

    bd::ControlSettings m_settings;
    bd::ControlType m_type = bd::ControlType::Knob;
};
