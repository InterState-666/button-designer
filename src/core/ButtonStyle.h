#pragma once

#include <QColor>
#include <QJsonObject>
#include <QString>

namespace bd {

// Every option a button can have. Mirrors the options of the web button
// generator, minus the hover state (this app renders Normal and Pressed only).

struct TextStyle {
    QString text = QStringLiteral("Button");   // may contain '\n' for multi-line
    QColor color = Qt::white;
    qreal size = 20;                            // pixels
    QString fontFamily = QStringLiteral("Helvetica Neue");
    bool bold = true;
    bool italic = false;
};

enum class IconPosition { Before, After };

struct IconStyle {
    QString svgPath;                            // empty = no icon; file path or :/qrc path
    IconPosition position = IconPosition::Before;
    qreal sizePercent = 100;                    // of text size
    qreal spacing = 8;                          // pixels between icon and text
};

struct OutlineStyle {
    bool enabled = false;
    qreal size = 1;
    QColor color = Qt::black;
};

struct ShadowStyle {
    bool enabled = false;
    qreal blur = 4;                             // pixels (CSS blur radius)
    QColor color = Qt::black;
    qreal opacity = 50;                         // 0..100
    qreal offsetX = 0;
    qreal offsetY = 2;
};

enum class FillType { Solid, Horizontal, Vertical, Radial, Linear, Image };
enum class ImageFit { Stretch, Cover, Contain };

struct FillStyle {
    FillType type = FillType::Vertical;
    QColor color1 = QColor("#4f8ef7");          // solid / top / left / center / start
    QColor color2 = QColor("#2563eb");          // bottom / right / edge / end
    qreal angle = 180;                          // degrees, Linear only (0 up, 90 right)
    bool useMiddle = false;
    QColor middleColor = QColor("#3b82f6");
    qreal middlePosition = 50;                  // percent
    qreal opacity = 100;                        // 0 gives a ghost button
    // Image fill: a PNG/JPG/SVG painted inside the shape (color1 shows where it does not reach).
    QString imagePath;
    ImageFit imageFit = ImageFit::Stretch;
    qreal imageScale = 100;                     // percent
    qreal imageOffsetX = 0;                     // pixels
    qreal imageOffsetY = 0;
};

enum class SizeMode { Fixed, FitText };

enum class ShapeType { Rectangle, Ellipse, Triangle, Diamond, Pentagon, Hexagon, Octagon, Star, Custom };

struct ShapeStyle {
    ShapeType type = ShapeType::Rectangle;
    SizeMode mode = SizeMode::FitText;
    qreal width = 200;
    qreal height = 50;
    qreal paddingX = 24;
    qreal paddingY = 12;
    bool pill = false;                          // Rectangle only
    qreal radius = 8;                           // corner rounding for every shape but Ellipse
    QString customPath;                         // Custom: SVG path data, stretched to the body
};

// Highlight: soft rounded top highlight. Band: straight top band. Glass: highlight with a
// curved lower edge. Bevel: a thin rim of light round the edge, brightest at the top.
// BottomGlow: light rising from the bottom, as if lit from inside.
enum class GlossType { Highlight, Band, Glass, Bevel, BottomGlow };

struct GlossStyle {
    bool enabled = false;
    GlossType type = GlossType::Highlight;
    qreal opacity = 40;                         // percent at the top, fades to a fifth
    qreal sizePercent = 50;                     // of button height
    qreal inset = 2;                            // pixels (Bevel: rim width)
    qreal curve = 50;                           // Glass / BottomGlow: how rounded the edge is, 0..100
    QColor color = Qt::white;
};

// A specular streak, band or spot across the body. Animate "position" from Start to End to
// sweep it across the button. On knobs it stays still while the body turns.
enum class ShineType { Streak, Band, Spot };

struct ShineStyle {
    bool enabled = false;
    ShineType type = ShineType::Streak;
    qreal angle = 25;                           // degrees from vertical (Streak)
    qreal position = 30;                        // percent across (Streak, Spot) or down (Band)
    qreal width = 22;                           // percent of the body width (or height for Band)
    qreal softness = 60;                        // 0 hard edges .. 100 fully soft
    QColor color = Qt::white;
    qreal opacity = 55;
};

// A faded mirror image of the whole frame below it, as if standing on a glossy floor.
struct ReflectionStyle {
    bool enabled = false;
    qreal gap = 2;                              // pixels between the control and its reflection
    qreal heightPercent = 40;                   // of the frame height
    qreal opacity = 35;                         // at the top of the reflection
    qreal fade = 100;                           // percent faded out by the bottom
    qreal blur = 0;                             // pixels
};

struct BorderStyle {
    bool enabled = false;
    qreal size = 1;
    QColor color = QColor("#1e40af");
};

struct EmbossStyle {
    bool enabled = false;
    qreal radius = 2;
    qreal intensity = 50;                       // 0..100
};

struct PressedStyle {
    qreal brightness = -10;                     // percent, negative darkens
    qreal offset = 2;                           // pixels the button moves down
    bool invertEmboss = true;
    bool insetShadows = false;                  // draw shadows inside when pressed
};

// Moves, turns or scales the whole button (used mostly by animations).
struct TransformStyle {
    qreal rotation = 0;                         // degrees, clockwise
    qreal scale = 100;                          // percent
    qreal offsetX = 0;
    qreal offsetY = 0;
    qreal opacity = 100;                        // whole-button opacity, percent
    bool isIdentity() const
    {
        return qFuzzyIsNull(rotation) && qFuzzyCompare(scale, 100.0) && qFuzzyIsNull(offsetX) &&
               qFuzzyIsNull(offsetY);
    }
};

// An LED lamp set into the button (or above / below it). It lights when the button is
// pressed, when a toggle is On, or at "level" for a steady glow (blended in animations).
enum class LedShape { Circle, Square, Bar, Diamond, Triangle, Pentagon, Hexagon, Octagon, Star };
// The notch's own outline: the LED's shape, or any LED shape (sized to hold the lamp).
enum class LedNotchShape { SameAsLed, Circle, Square, Bar, Diamond, Triangle, Pentagon, Hexagon, Octagon, Star };
// InsideTop / InsideBottom stack the LED above or below the label, inside the button;
// Centre puts it in the middle of the button, behind the label.
enum class LedPosition { InsideLeft, InsideRight, Above, Below, InsideTop, InsideBottom, Centre };

struct LedStyle {
    bool enabled = false;
    LedShape shape = LedShape::Circle;
    LedPosition position = LedPosition::InsideLeft;
    qreal width = 10;                           // pixels
    qreal height = 10;
    qreal spacing = 8;                          // to the label, or to the button edge outside
    qreal radius = 2;                           // corner rounding (all shapes but Circle)
    QColor onColor = QColor("#4ade80");
    QColor offColor = QColor("#1c2b22");
    bool notch = true;                          // recessed hole around the lamp
    qreal notchSize = 2;                        // pixels of bezel around the lamp
    LedNotchShape notchShape = LedNotchShape::SameAsLed;
    QColor notchColor = Qt::black;              // the shadowed side of the notch
    bool glow = true;
    qreal glowIntensity = 70;                   // 0..100
    qreal glowSize = 8;                         // pixels
    bool litWhenPressed = true;
    qreal level = 0;                            // 0..100, how lit it is when not pressed

    bool inside() const { return position != LedPosition::Above && position != LedPosition::Below; }
    bool stacked() const { return position == LedPosition::InsideTop || position == LedPosition::InsideBottom; }
};

QJsonObject ledToJson(const LedStyle& led);
LedStyle ledFromJson(const QJsonObject& o, const LedStyle& defaults = LedStyle());

struct ButtonStyle {
    TextStyle text;
    IconStyle icon;
    OutlineStyle textOutline;
    ShadowStyle textShadow;
    FillStyle fill;
    ShapeStyle shape;
    GlossStyle gloss;
    ShineStyle shine;
    BorderStyle border;
    ShadowStyle shadow;
    ShadowStyle shadow2;
    EmbossStyle emboss;
    PressedStyle pressed;
    TransformStyle transform;
    LedStyle led;
    ReflectionStyle reflection;

    QJsonObject toJson() const;
    static ButtonStyle fromJson(const QJsonObject& obj);

    bool saveToFile(const QString& path, QString* error = nullptr) const;
    static bool loadFromFile(const QString& path, ButtonStyle* out, QString* error = nullptr);
};

} // namespace bd
