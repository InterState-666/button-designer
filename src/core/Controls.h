#pragma once

#include "core/ButtonStyle.h"

#include <QImage>
#include <QJsonObject>
#include <QSizeF>
#include <QStringList>
#include <QVector>
#include <algorithm>

namespace bd {

// Settings for the value-driven controls. The body, cap or housing of each control is
// drawn with the ordinary ButtonStyle, so every fill, gloss, border, shadow and emboss
// option applies to it.

enum class PointerType { Line, Dot, Notch, Triangle, None };
// Labels at the ticks: none, one at every tick, or one at each end of the travel.
enum class FaderLabels { None, EachTick, Ends };
enum class ArcColoring { Solid, Gradient, Zones, MatchTicks };

struct KnobSettings {
    qreal sweep = 270;               // degrees of travel, centred on 12 o'clock
    PointerType pointer = PointerType::Line;
    QColor pointerColor = Qt::white;
    qreal pointerLength = 35;        // percent of the body radius
    qreal pointerWidth = 3;          // pixels (dot / triangle size)
    qreal pointerInset = 12;         // percent of radius from the edge
    bool ticks = true;               // draw the tick lines (labels use the ticks' positions either way)
    int tickCount = 11;
    qreal tickLength = 5;
    qreal tickWidth = 1.5;
    qreal tickGap = 4;               // from the body edge (or arc) outwards
    QColor tickColor = QColor("#9ca3af");
    bool tickColorsEnabled = false;  // use tickColors (one per tick) instead of tickColor
    QVector<QColor> tickColors;      // missing entries fall back to tickColor
    // Ticks that light up with the value: lit ticks use the tick colour(s), the rest the off colour.
    bool tickLightUp = false;
    bool tickNearestOnly = false;     // only the tick at the current value lights
    QColor tickOffColor = QColor("#4b5563");
    qreal tickOffOpacity = 100;       // percent
    QVector<QColor> tickOffColors;    // per tick (with tickColorsEnabled); missing -> tickOffColor
    bool tickGlow = false;            // soft glow round lit ticks
    QColor tickOffColorAt(int i) const
    {
        QColor c = tickColorsEnabled && i >= 0 && i < tickOffColors.size() && tickOffColors[i].isValid()
                       ? tickOffColors[i]
                       : tickOffColor;
        c.setAlphaF(float(c.alphaF() * std::clamp<qreal>(tickOffOpacity, 0, 100) / 100.0));
        return c;
    }
    // Whether tick i of n (at sweep position t) is lit at value v (0..1).
    bool tickLit(int i, int n, qreal t, qreal v) const;
    QColor tickColorAt(int i) const
    {
        return tickColorsEnabled && i >= 0 && i < tickColors.size() && tickColors[i].isValid() ? tickColors[i]
                                                                                              : tickColor;
    }
    bool arc = true;                 // value-arc ring around the body
    qreal arcWidth = 4;
    qreal arcGap = 4;                // between body and arc
    QColor arcTrack = QColor(255, 255, 255, 40);
    QColor arcFill = QColor("#f97316");
    bool arcBipolar = false;         // fill from 12 o'clock instead of the start
    bool arcGlow = true;
    // How the arc's fill is coloured along the sweep.
    ArcColoring arcColoring = ArcColoring::Solid;
    QColor arcGradStart = QColor("#22c55e");
    QColor arcGradMid = QColor("#eab308");
    QColor arcGradEnd = QColor("#ef4444");
    bool arcGradUseMid = false;
    QColor arcZoneLow = QColor("#22c55e");
    QColor arcZoneMid = QColor("#eab308");
    QColor arcZoneHigh = QColor("#ef4444");
    qreal arcZoneMidFrom = 60;       // percent of the sweep
    qreal arcZoneHighFrom = 85;
    bool arcZoneBlend = false;       // soft edges between zones instead of hard steps
    bool arcColorTrack = false;      // colour the unlit track the same way, faded
    qreal arcTrackOpacity = 25;      // percent
    // The fill colour at position t (0 = start of the sweep, 1 = end).
    QColor arcColorAt(qreal t) const;
    // Labels round the outside, at the ticks' angles (with or without the tick lines).
    FaderLabels labels = FaderLabels::None;
    QStringList tickLabels;          // per tick; empty -> a number from labelFrom..labelTo
    QString startLabel, endLabel;    // Ends mode; empty -> labelFrom / labelTo
    qreal labelFrom = 0;
    qreal labelTo = 10;
    int labelDecimals = 0;
    qreal labelSize = 11;
    QColor labelColor = QColor("#d1d5db");
    bool labelBold = false;
    qreal labelGap = 4;              // beyond the ticks (or arc, or body)
    bool labelTickColors = false;    // each label in its tick's colour, lit or off
    QString labelAt(int i, int n) const;
    bool rotateBody = true;          // the body (fill, border, grip, your art) turns with the value;
                                     // shadows, gloss, emboss and the label stay fixed
    bool grip = true;                // ridges round the body edge that turn with the knob
    int gripCount = 24;
    qreal gripDepth = 4;             // pixels in from the edge
    qreal gripWidth = 1.5;
    QColor gripColor = QColor(0, 0, 0, 120);
};

enum class FaderOrientation { Vertical, Horizontal };

// Which side of the track ticks (or labels) go on. First is above (horizontal) or left
// (vertical); Second is below or right.
enum class TickSides { Both, First, Second };
enum class CapLedMode { Steady, WithValue, TickColor };

struct FaderSettings {
    FaderOrientation orientation = FaderOrientation::Vertical;
    qreal length = 200;              // track length in pixels
    qreal trackThickness = 6;
    QColor trackColor = QColor("#1f2937");
    QColor trackEdge = QColor("#000000");
    bool fill = true;                // coloured track below the cap
    QColor fillColor = QColor("#f97316");
    qreal endMargin = 0;             // extra space at each end of the travel

    bool ticks = true;               // draw the tick lines (labels use the ticks' positions either way)
    int tickCount = 11;
    qreal tickLength = 8;
    qreal tickWidth = 1.5;
    qreal tickGap = 6;               // from the track edge
    TickSides tickSides = TickSides::Both;
    QColor tickColor = QColor("#9ca3af");
    bool tickColorsEnabled = false;  // tickColors (one per tick) instead of tickColor
    QVector<QColor> tickColors;
    bool tickLightUp = false;        // ticks up to the value lit, the rest in the off colour
    bool tickNearestOnly = false;    // only the tick at the value lights
    QColor tickOffColor = QColor("#4b5563");
    qreal tickOffOpacity = 100;      // percent
    QVector<QColor> tickOffColors;
    bool tickGlow = false;
    QColor tickColorAt(int i) const
    {
        return tickColorsEnabled && i >= 0 && i < tickColors.size() && tickColors[i].isValid() ? tickColors[i]
                                                                                              : tickColor;
    }
    QColor tickOffColorAt(int i) const
    {
        QColor c = tickColorsEnabled && i >= 0 && i < tickOffColors.size() && tickOffColors[i].isValid()
                       ? tickOffColors[i]
                       : tickOffColor;
        c.setAlphaF(float(c.alphaF() * std::clamp<qreal>(tickOffOpacity, 0, 100) / 100.0));
        return c;
    }
    // Whether tick i of n is lit at value v (0..1).
    bool tickLit(int i, int n, qreal v) const;

    // Indicator on the cap, always at its middle.
    PointerType capPointer = PointerType::Line;
    QColor capLineColor = QColor(255, 255, 255, 220);
    qreal capPointerLength = 80;     // percent of the cap's thickness across the track
    qreal capPointerWidth = 2;       // pixels (dot / triangle size)

    // The cap's colour at each tick step (into the fill's first colour).
    bool capStepColors = false;
    QVector<QColor> capColors;       // per tick; missing -> the style's colour
    bool capStepBlend = false;       // blend between steps instead of jumping

    // A light set into the cap.
    LedStyle capLed = [] {
        LedStyle l;
        l.enabled = false;
        l.level = 100;
        return l;
    }();
    CapLedMode capLedMode = CapLedMode::WithValue;

    // Labels beside the ticks.
    FaderLabels labels = FaderLabels::None;
    QStringList tickLabels;          // per tick; empty -> a number from labelFrom..labelTo
    QString startLabel, endLabel;    // Ends mode; empty -> labelFrom / labelTo
    qreal labelFrom = 0;
    qreal labelTo = 10;
    int labelDecimals = 0;
    TickSides labelSide = TickSides::Second; // First or Second
    qreal labelSize = 11;
    QColor labelColor = QColor("#d1d5db");
    bool labelBold = false;
    qreal labelGap = 4;
    bool labelTickColors = false;    // each label in its tick's colour, lit or off
    // The text at tick i of n (Ends mode: only the first and last have text).
    QString labelAt(int i, int n) const;
    bool tickOnSide(int side) const  // side -1 (first) or +1 (second)
    {
        return tickSides == TickSides::Both || (side < 0) == (tickSides == TickSides::First);
    }
};

enum class MeterDirection { Up, Down, Right, Left };

struct MeterSettings {
    MeterDirection direction = MeterDirection::Up;
    qreal length = 200;
    qreal thickness = 16;
    int segments = 20;
    qreal gap = 2;
    qreal segmentRadius = 2;
    bool stepped = true;             // whole segments light; otherwise the last one fills partially
    QColor lowColor = QColor("#22c55e");
    QColor midColor = QColor("#facc15");
    QColor highColor = QColor("#ef4444");
    qreal midFrom = 60;              // percent of the length where the mid zone starts
    qreal highFrom = 85;
    qreal offOpacity = 15;           // unlit segments: their zone colour at this opacity
    bool glow = true;
    bool housing = true;             // draw the ButtonStyle body behind the segments
    qreal housingPadding = 6;
};

// A row or column of option buttons where one is selected (a radio / multi-step toggle).
// The buttons use the Start style (unselected) and End style (selected).
enum class StripShape { Rectangle, Round, Triangle };
enum class StripTriangle { Up, Down, Left, Right, Alternate };
// Before = above / left, After = below / right; None = no labels at all.
enum class StripLabelPlace { OnButton, Before, After, None };

struct StripSettings {
    FaderOrientation orientation = FaderOrientation::Horizontal;
    int count = 4;
    qreal gap = 8;                   // between buttons (negative overlaps them)
    StripShape shape = StripShape::Rectangle;
    StripTriangle triangle = StripTriangle::Up; // Alternate flips every other one
    bool useStyleSize = true;        // button size from the Style tab's size; else width/height below
    qreal width = 48;
    qreal height = 32;

    // Labels: one per option; empty -> its number.
    QStringList labels;
    StripLabelPlace labelPlace = StripLabelPlace::OnButton;
    qreal labelSize = 12;            // labels beside the buttons
    QColor labelColor = QColor("#d1d5db");
    QColor labelSelectedColor = QColor("#ffffff");
    bool labelBold = false;
    qreal labelGap = 6;
    QString labelAt(int i) const
    {
        return i >= 0 && i < labels.size() && !labels[i].isEmpty() ? labels[i] : QString::number(i + 1);
    }
    bool labelsBeside() const { return labelPlace == StripLabelPlace::Before || labelPlace == StripLabelPlace::After; }
    // The label drawn on button i (none when the LED takes the centre).
    QString buttonLabel(int i) const
    {
        return labelPlace == StripLabelPlace::OnButton && !ledCentre ? labelAt(i) : QString();
    }
    bool ledCentre = false;          // each button's LED in its centre (no label or icon on the button)

    // How the selected option shows (any combination).
    bool selectedUsesEnd = true;     // the End style
    bool selectedPressed = false;    // pressed in (the Style tab's pressed settings)
    bool selectedLed = true;         // its LED lit, the others off
    bool noneFrame = false;          // an extra first frame with nothing selected

    // Per-option colours: each button's fill when unselected (off) and selected (on), and
    // its LED's off and on colours. Missing entries keep the style's colours.
    bool optionColorsEnabled = false;
    QVector<QColor> unselectedColors; // into the Start style's first fill colour
    QVector<QColor> selectedColors;   // into the End style's first fill colour
    QVector<QColor> ledOffColors;     // the LED's off colour
    QVector<QColor> ledColors;        // the LED's on colour

    // A panel behind the strip.
    bool housing = false;
    QColor housingColor = QColor("#111827");
    QColor housingBorder = QColor("#000000");
    qreal housingPadding = 8;
    qreal housingRadius = 8;
};

// Your own artwork in place of the drawn body, cap or housing.
// A layered SVG can hold both images as groups: knob "body" + "pointer", button
// "normal" + "pressed", toggle and meter "off" + "on", fader/slider "cap".
struct ArtSettings {
    bool enabled = false;
    QString image;          // knob body (or whole knob), cap, button normal, toggle/meter off
    QString image2;         // knob pointer, button pressed, toggle/meter on (optional)
    bool autoPivot = true;  // knob: rotate about the art's visible centre
    qreal pivotX = 50;      // percent of the image width / height
    qreal pivotY = 50;
    qreal scale = 100;      // percent: image pixels -> output pixels at @1x
    qreal angleOffset = 0;  // knob: degrees, if the art does not point at 12 o'clock
    bool gloss = false;     // a light-catching highlight over the art (stays fixed on knobs)
    int glossType = 0;      // 0 soft fade, 1 glass (curved, sharp edge)
    qreal glossOpacity = 40;
    qreal glossSize = 50;   // percent of the art's visible height
    // Style tab effects applied to the art (all off by default so old designs look the same).
    bool fxShadows = false;      // Shadow and Second Shadow, cast by the art's outline
    bool fxGloss = false;        // Style gloss, clipped to the art
    bool fxShine = false;        // Style shine, clipped to the art
    bool fxReflection = false;   // Style reflection under the frame
    bool fxLabel = false;        // the Style tab's label, icon (and LED) drawn on the art
    bool labelMovesWithPress = true;
    qreal labelOffsetX = 0;      // nudges the label on the art (pixels)
    qreal labelOffsetY = 0;
};

struct ControlSettings {
    ArtSettings art;
    KnobSettings knob;
    FaderSettings fader;
    MeterSettings meter;
    StripSettings strip;

    QJsonObject toJson() const;
    static ControlSettings fromJson(const QJsonObject& o);
};

enum class ControlKind { Knob, Fader, Meter };

// Knob bodies are circles, squares or equilateral triangles, sized by shape.width (the
// diameter of the circle the body fits in). Other shapes become circles. A triangle turns
// about its centre, with its pointer running in from one corner.
ButtonStyle knobBodyStyle(const ButtonStyle& style);
bool isKnobShape(ShapeType type);

// Logical canvas size of a control frame (independent of the value, so frames line up).
QSizeF controlCanvas(ControlKind kind, const ButtonStyle& style, const ControlSettings& c);

// Draws a control at value 0..1.
QImage renderControl(ControlKind kind, const ButtonStyle& style, const ControlSettings& c, qreal value,
                     qreal scale, QSizeF minCanvas = {});

} // namespace bd
