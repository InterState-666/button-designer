#pragma once

#include "BoundPanel.h"
#include "core/ButtonStyle.h"
#include "core/Design.h"

// The left-hand style panel: one section per group of style options.
class StylePanel : public BoundPanel {
    Q_OBJECT
public:
    explicit StylePanel(QWidget* parent = nullptr);

    const bd::ButtonStyle& style() const { return m_style; }
    void setStyle(const bd::ButtonStyle& style);
    void setControlType(bd::ControlType type); // shows the LED section for buttons and toggles

signals:
    void styleChanged();

private:
    void buildText();
    void buildIcon();
    void buildFill();
    void buildShape();
    void buildEffects();
    void buildLed();
    void buildPressed();
    void buildTransform();

    bd::ButtonStyle m_style;
    bd::ControlType m_type = bd::ControlType::Button;
};
