#pragma once

#include "core/ButtonRenderer.h"
#include "core/ButtonStyle.h"
#include "core/Controls.h"

#include <QJsonObject>
#include <QVector>

namespace bd {

enum class ControlType { Button, Toggle, Knob, Fader, Slider, Meter, Strip };
enum class ValueCurve { Linear, Skew, Log };

inline bool isValueControl(ControlType t) { return t >= ControlType::Knob && t <= ControlType::Meter; }
// A row or column of option buttons, one selected (see OptionStrip.h).
inline bool isStrip(ControlType t) { return t == ControlType::Strip; }
enum class Easing { Linear, EaseIn, EaseOut, EaseInOut, PingPong };

struct AnimationSettings {
    // Button: animate Start -> End. Toggle: tween Off -> On.
    // Knob, fader, slider, meter: frames always follow the value; "enabled" also blends
    // the style from Start (value 0) to End (value 1).
    bool enabled = false;
    int frames = 32;            // 2..256
    Easing easing = Easing::Linear;
    bool includePressed = false; // add a Pressed copy of every frame
};

// Everything the app saves: the control type, Start (or Off) and End (or On) styles,
// and how frames are generated between them.
// A style pinned to one point of the Start -> End track (0 < pos < 1). Frames between two
// keyframes blend between them, or keep this one's style if `hold` is set.
struct Keyframe {
    qreal pos = 0.5;
    ButtonStyle style;
    bool hold = false;
};

struct Design {
    ControlType type = ControlType::Button;
    ButtonStyle start;
    ButtonStyle end;
    QVector<Keyframe> keyframes;             // between Start and End, sorted by pos (animated only)
    bool startHold = false;                  // Start keeps its style until the next keyframe

    // Keyframes are used for animated designs and value controls with an animated style.
    bool usesKeyframes() const { return animation.enabled; }
    // The style at track position t (0 = Start, 1 = End), through the keyframes.
    ButtonStyle styleAt(qreal t) const;
    // Index of the keyframe at t (within 1e-4), or -1.
    int keyframeAt(qreal t) const;
    // Adds or replaces the keyframe at t (kept sorted).
    void setKeyframe(qreal t, const ButtonStyle& style, bool hold);
    void removeKeyframe(qreal t);
    AnimationSettings animation;
    ControlSettings controls;
    ValueCurve curve = ValueCurve::Linear;   // value controls: frame index -> value
    qreal skew = 2.0;                        // Skew curve exponent; Log curve decades

    bool usesEndStyle() const { return animation.enabled || type == ControlType::Toggle || type == ControlType::Strip; }
    int frameCount() const;

    QJsonObject toJson() const;
    static Design fromJson(const QJsonObject& obj); // also reads v1 presets (a bare style)
    bool saveToFile(const QString& path, QString* error = nullptr) const;
    static bool loadFromFile(const QString& path, Design* out, QString* error = nullptr);
};

struct Frame {
    ControlType type = ControlType::Button;
    ControlSettings controls;   // value controls only
    qreal value = 0;            // value controls only, 0..1
    ButtonStyle style;
    ButtonState state = ButtonState::Normal;
    qreal t = 0;     // position between Start (0) and End (1), after easing
    int group = 0;   // 0 = normal frames, 1 = pressed frames (a separate row or column)
    QString name;    // e.g. "normal", "pressed", "off", "on", "frame-012"
    // Option strips: the selected style (style is the unselected one) and the selected option.
    ButtonStyle selectedStyle;
    int option = -1;  // -1: none selected
};

qreal applyEasing(Easing e, qreal x);
qreal applyCurve(ValueCurve c, qreal skew, qreal x);
ButtonStyle interpolate(const ButtonStyle& a, const ButtonStyle& b, qreal t);

// The frames of a design, in export order. label replaces the text when non-null.
QVector<Frame> buildFrames(const Design& d, const QString* label = nullptr);
// Track position (Frame::t) of each normal frame, without building the styles.
QVector<qreal> frameTrack(const Design& d);
// Moves each keyframe onto the nearest frame (after the frame count or easing changes),
// merging keyframes that land on the same frame. Returns the old -> new position of `follow`.
qreal snapKeyframes(Design& d, qreal follow = -1);

// Size and drawing of any frame (button, toggle or value control).
QSizeF frameCanvas(const Frame& f);
QImage renderFrame(const Frame& f, qreal scale, QSizeF minCanvas = {});
// The body centre in a rendered frame of the given canvas (always the canvas centre).
QPointF frameBodyCentre(const Frame& f, QSizeF canvas = {});

} // namespace bd
