#include "core/ButtonStyle.h"

#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <algorithm>

namespace bd {

namespace {

QString colorStr(const QColor& c) { return c.name(QColor::HexArgb); }

QColor readColor(const QJsonObject& o, const char* key, const QColor& def)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (!v.isString())
        return def;
    QColor c = QColor::fromString(v.toString());
    return c.isValid() ? c : def;
}

qreal readNum(const QJsonObject& o, const char* key, qreal def)
{
    const QJsonValue v = o.value(QLatin1String(key));
    return v.isDouble() ? v.toDouble() : def;
}

bool readBool(const QJsonObject& o, const char* key, bool def)
{
    const QJsonValue v = o.value(QLatin1String(key));
    return v.isBool() ? v.toBool() : def;
}

QString readStr(const QJsonObject& o, const char* key, const QString& def)
{
    const QJsonValue v = o.value(QLatin1String(key));
    return v.isString() ? v.toString() : def;
}

QJsonObject sub(const QJsonObject& o, const char* key)
{
    return o.value(QLatin1String(key)).toObject();
}

// Enum <-> string tables
template <typename E> struct EnumName { E value; const char* name; };

constexpr EnumName<FillType> kFillTypes[] = {
    {FillType::Solid, "solid"},       {FillType::Horizontal, "horizontal"},
    {FillType::Vertical, "vertical"}, {FillType::Radial, "radial"},
    {FillType::Linear, "linear"},     {FillType::Image, "image"},
};
constexpr EnumName<ImageFit> kImageFits[] = {
    {ImageFit::Stretch, "stretch"}, {ImageFit::Cover, "cover"}, {ImageFit::Contain, "contain"},
};
constexpr EnumName<ShapeType> kShapeTypes[] = {
    {ShapeType::Rectangle, "rectangle"}, {ShapeType::Ellipse, "ellipse"},
    {ShapeType::Triangle, "triangle"},   {ShapeType::Diamond, "diamond"},
    {ShapeType::Pentagon, "pentagon"},   {ShapeType::Hexagon, "hexagon"},
    {ShapeType::Octagon, "octagon"},     {ShapeType::Star, "star"},
    {ShapeType::Custom, "custom"},
};
constexpr EnumName<SizeMode> kSizeModes[] = {
    {SizeMode::Fixed, "fixed"}, {SizeMode::FitText, "fit"},
};
constexpr EnumName<GlossType> kGlossTypes[] = {
    {GlossType::Highlight, "highlight"}, {GlossType::Band, "band"},
    {GlossType::Glass, "glass"},         {GlossType::Bevel, "bevel"},
    {GlossType::BottomGlow, "bottom-glow"},
};
constexpr EnumName<ShineType> kShineTypes[] = {
    {ShineType::Streak, "streak"}, {ShineType::Band, "band"}, {ShineType::Spot, "spot"},
};
constexpr EnumName<LedShape> kLedShapes[] = {
    {LedShape::Circle, "circle"}, {LedShape::Square, "square"},
    {LedShape::Bar, "bar"},       {LedShape::Diamond, "diamond"},
    {LedShape::Triangle, "triangle"}, {LedShape::Pentagon, "pentagon"},
    {LedShape::Hexagon, "hexagon"},   {LedShape::Octagon, "octagon"},
    {LedShape::Star, "star"},
};
constexpr EnumName<LedNotchShape> kLedNotchShapes[] = {
    {LedNotchShape::SameAsLed, "same"}, {LedNotchShape::Circle, "circle"},
    {LedNotchShape::Square, "square"},  {LedNotchShape::Bar, "bar"},
    {LedNotchShape::Diamond, "diamond"}, {LedNotchShape::Triangle, "triangle"},
    {LedNotchShape::Pentagon, "pentagon"}, {LedNotchShape::Hexagon, "hexagon"},
    {LedNotchShape::Octagon, "octagon"}, {LedNotchShape::Star, "star"},
};
constexpr EnumName<LedPosition> kLedPositions[] = {
    {LedPosition::InsideLeft, "inside-left"}, {LedPosition::InsideRight, "inside-right"},
    {LedPosition::Above, "above"},            {LedPosition::Below, "below"},
    {LedPosition::InsideTop, "inside-top"},   {LedPosition::InsideBottom, "inside-bottom"},
    {LedPosition::Centre, "centre"},
};
constexpr EnumName<IconPosition> kIconPositions[] = {
    {IconPosition::Before, "before"}, {IconPosition::After, "after"},
};

template <typename E, size_t N>
QString enumStr(const EnumName<E> (&table)[N], E v)
{
    for (const auto& e : table)
        if (e.value == v)
            return QLatin1String(e.name);
    return QLatin1String(table[0].name);
}

template <typename E, size_t N>
E readEnum(const QJsonObject& o, const char* key, const EnumName<E> (&table)[N], E def)
{
    const QString s = o.value(QLatin1String(key)).toString();
    for (const auto& e : table)
        if (s == QLatin1String(e.name))
            return e.value;
    return def;
}

QJsonObject shadowToJson(const ShadowStyle& s)
{
    return {{"enabled", s.enabled}, {"blur", s.blur},     {"color", colorStr(s.color)},
            {"opacity", s.opacity}, {"offsetX", s.offsetX}, {"offsetY", s.offsetY}};
}

ShadowStyle shadowFromJson(const QJsonObject& o, const ShadowStyle& d)
{
    ShadowStyle s;
    s.enabled = readBool(o, "enabled", d.enabled);
    s.blur = readNum(o, "blur", d.blur);
    s.color = readColor(o, "color", d.color);
    s.opacity = readNum(o, "opacity", d.opacity);
    s.offsetX = readNum(o, "offsetX", d.offsetX);
    s.offsetY = readNum(o, "offsetY", d.offsetY);
    return s;
}

} // namespace

QJsonObject ButtonStyle::toJson() const
{
    QJsonObject o;
    o["version"] = 1;
    o["text"] = QJsonObject{{"text", text.text},          {"color", colorStr(text.color)},
                            {"size", text.size},          {"fontFamily", text.fontFamily},
                            {"bold", text.bold},          {"italic", text.italic}};
    o["icon"] = QJsonObject{{"svgPath", icon.svgPath},
                            {"position", enumStr(kIconPositions, icon.position)},
                            {"sizePercent", icon.sizePercent},
                            {"spacing", icon.spacing}};
    o["textOutline"] = QJsonObject{{"enabled", textOutline.enabled},
                                   {"size", textOutline.size},
                                   {"color", colorStr(textOutline.color)}};
    o["textShadow"] = shadowToJson(textShadow);
    o["fill"] = QJsonObject{{"type", enumStr(kFillTypes, fill.type)},
                            {"color1", colorStr(fill.color1)},
                            {"color2", colorStr(fill.color2)},
                            {"angle", fill.angle},
                            {"useMiddle", fill.useMiddle},
                            {"middleColor", colorStr(fill.middleColor)},
                            {"middlePosition", fill.middlePosition},
                            {"opacity", fill.opacity}};
    if (!fill.imagePath.isEmpty() || fill.type == FillType::Image) {
        QJsonObject fo = o["fill"].toObject();
        fo["imagePath"] = fill.imagePath;
        fo["imageFit"] = enumStr(kImageFits, fill.imageFit);
        fo["imageScale"] = fill.imageScale;
        fo["imageOffsetX"] = fill.imageOffsetX;
        fo["imageOffsetY"] = fill.imageOffsetY;
        o["fill"] = fo;
    }
    o["shape"] = QJsonObject{{"type", enumStr(kShapeTypes, shape.type)},
                             {"mode", enumStr(kSizeModes, shape.mode)},
                             {"width", shape.width},
                             {"height", shape.height},
                             {"paddingX", shape.paddingX},
                             {"paddingY", shape.paddingY},
                             {"pill", shape.pill},
                             {"radius", shape.radius}};
    if (!shape.customPath.isEmpty()) {
        QJsonObject sh = o["shape"].toObject();
        sh["customPath"] = shape.customPath;
        o["shape"] = sh;
    }
    o["gloss"] = QJsonObject{{"enabled", gloss.enabled},
                             {"type", enumStr(kGlossTypes, gloss.type)},
                             {"opacity", gloss.opacity},
                             {"sizePercent", gloss.sizePercent},
                             {"inset", gloss.inset},
                             {"curve", gloss.curve},
                             {"color", colorStr(gloss.color)}};
    o["shine"] = QJsonObject{{"enabled", shine.enabled},
                             {"type", enumStr(kShineTypes, shine.type)},
                             {"angle", shine.angle},
                             {"position", shine.position},
                             {"width", shine.width},
                             {"softness", shine.softness},
                             {"color", colorStr(shine.color)},
                             {"opacity", shine.opacity}};
    o["reflection"] = QJsonObject{{"enabled", reflection.enabled},
                                  {"gap", reflection.gap},
                                  {"heightPercent", reflection.heightPercent},
                                  {"opacity", reflection.opacity},
                                  {"fade", reflection.fade},
                                  {"blur", reflection.blur}};
    o["border"] = QJsonObject{{"enabled", border.enabled},
                              {"size", border.size},
                              {"color", colorStr(border.color)}};
    o["shadow"] = shadowToJson(shadow);
    o["shadow2"] = shadowToJson(shadow2);
    o["emboss"] = QJsonObject{{"enabled", emboss.enabled},
                              {"radius", emboss.radius},
                              {"intensity", emboss.intensity}};
    o["pressed"] = QJsonObject{{"brightness", pressed.brightness},
                               {"offset", pressed.offset},
                               {"invertEmboss", pressed.invertEmboss},
                               {"insetShadows", pressed.insetShadows}};
    o["transform"] = QJsonObject{{"rotation", transform.rotation},
                                 {"scale", transform.scale},
                                 {"offsetX", transform.offsetX},
                                 {"offsetY", transform.offsetY},
                                 {"opacity", transform.opacity}};
    o["led"] = ledToJson(led);
    return o;
}

QJsonObject ledToJson(const LedStyle& led)
{
    return QJsonObject{{"enabled", led.enabled},
                       {"shape", enumStr(kLedShapes, led.shape)},
                       {"position", enumStr(kLedPositions, led.position)},
                       {"width", led.width},
                       {"height", led.height},
                       {"spacing", led.spacing},
                       {"radius", led.radius},
                       {"onColor", colorStr(led.onColor)},
                       {"offColor", colorStr(led.offColor)},
                       {"notch", led.notch},
                       {"notchSize", led.notchSize},
                       {"notchShape", enumStr(kLedNotchShapes, led.notchShape)},
                       {"notchColor", colorStr(led.notchColor)},
                       {"glow", led.glow},
                       {"glowIntensity", led.glowIntensity},
                       {"glowSize", led.glowSize},
                       {"litWhenPressed", led.litWhenPressed},
                       {"level", led.level}};
}

LedStyle ledFromJson(const QJsonObject& l, const LedStyle& d)
{
    LedStyle led;
    led.enabled = readBool(l, "enabled", d.enabled);
    led.shape = readEnum(l, "shape", kLedShapes, d.shape);
    led.position = readEnum(l, "position", kLedPositions, d.position);
    led.width = readNum(l, "width", d.width);
    led.height = readNum(l, "height", d.height);
    led.spacing = readNum(l, "spacing", d.spacing);
    led.radius = readNum(l, "radius", d.radius);
    led.onColor = readColor(l, "onColor", d.onColor);
    led.offColor = readColor(l, "offColor", d.offColor);
    led.notch = readBool(l, "notch", d.notch);
    led.notchSize = readNum(l, "notchSize", d.notchSize);
    led.notchShape = readEnum(l, "notchShape", kLedNotchShapes, d.notchShape);
    led.notchColor = readColor(l, "notchColor", d.notchColor);
    led.glow = readBool(l, "glow", d.glow);
    led.glowIntensity = readNum(l, "glowIntensity", d.glowIntensity);
    led.glowSize = readNum(l, "glowSize", d.glowSize);
    led.litWhenPressed = readBool(l, "litWhenPressed", d.litWhenPressed);
    led.level = readNum(l, "level", d.level);
    return led;
}

ButtonStyle ButtonStyle::fromJson(const QJsonObject& o)
{
    const ButtonStyle d; // defaults for missing keys
    ButtonStyle s;

    const QJsonObject t = sub(o, "text");
    s.text.text = readStr(t, "text", d.text.text);
    s.text.color = readColor(t, "color", d.text.color);
    s.text.size = readNum(t, "size", d.text.size);
    s.text.fontFamily = readStr(t, "fontFamily", d.text.fontFamily);
    s.text.bold = readBool(t, "bold", d.text.bold);
    s.text.italic = readBool(t, "italic", d.text.italic);

    const QJsonObject i = sub(o, "icon");
    s.icon.svgPath = readStr(i, "svgPath", d.icon.svgPath);
    s.icon.position = readEnum(i, "position", kIconPositions, d.icon.position);
    s.icon.sizePercent = readNum(i, "sizePercent", d.icon.sizePercent);
    s.icon.spacing = readNum(i, "spacing", d.icon.spacing);

    const QJsonObject to = sub(o, "textOutline");
    s.textOutline.enabled = readBool(to, "enabled", d.textOutline.enabled);
    s.textOutline.size = readNum(to, "size", d.textOutline.size);
    s.textOutline.color = readColor(to, "color", d.textOutline.color);

    s.textShadow = shadowFromJson(sub(o, "textShadow"), d.textShadow);

    const QJsonObject f = sub(o, "fill");
    s.fill.type = readEnum(f, "type", kFillTypes, d.fill.type);
    s.fill.color1 = readColor(f, "color1", d.fill.color1);
    s.fill.color2 = readColor(f, "color2", d.fill.color2);
    s.fill.angle = readNum(f, "angle", d.fill.angle);
    s.fill.useMiddle = readBool(f, "useMiddle", d.fill.useMiddle);
    s.fill.middleColor = readColor(f, "middleColor", d.fill.middleColor);
    s.fill.middlePosition = readNum(f, "middlePosition", d.fill.middlePosition);
    s.fill.opacity = readNum(f, "opacity", d.fill.opacity);
    s.fill.imagePath = readStr(f, "imagePath", d.fill.imagePath);
    s.fill.imageFit = readEnum(f, "imageFit", kImageFits, d.fill.imageFit);
    s.fill.imageScale = std::clamp<qreal>(readNum(f, "imageScale", d.fill.imageScale), 1, 1000);
    s.fill.imageOffsetX = readNum(f, "imageOffsetX", d.fill.imageOffsetX);
    s.fill.imageOffsetY = readNum(f, "imageOffsetY", d.fill.imageOffsetY);

    const QJsonObject sh = sub(o, "shape");
    s.shape.type = readEnum(sh, "type", kShapeTypes, d.shape.type);
    s.shape.mode = readEnum(sh, "mode", kSizeModes, d.shape.mode);
    s.shape.width = readNum(sh, "width", d.shape.width);
    s.shape.height = readNum(sh, "height", d.shape.height);
    s.shape.paddingX = readNum(sh, "paddingX", d.shape.paddingX);
    s.shape.paddingY = readNum(sh, "paddingY", d.shape.paddingY);
    s.shape.pill = readBool(sh, "pill", d.shape.pill);
    s.shape.radius = readNum(sh, "radius", d.shape.radius);
    s.shape.customPath = readStr(sh, "customPath", d.shape.customPath);

    const QJsonObject g = sub(o, "gloss");
    s.gloss.enabled = readBool(g, "enabled", d.gloss.enabled);
    s.gloss.type = readEnum(g, "type", kGlossTypes, d.gloss.type);
    s.gloss.opacity = readNum(g, "opacity", d.gloss.opacity);
    s.gloss.sizePercent = readNum(g, "sizePercent", d.gloss.sizePercent);
    s.gloss.inset = readNum(g, "inset", d.gloss.inset);
    s.gloss.curve = readNum(g, "curve", d.gloss.curve);
    s.gloss.color = readColor(g, "color", d.gloss.color);

    const QJsonObject sn = sub(o, "shine");
    s.shine.enabled = readBool(sn, "enabled", d.shine.enabled);
    s.shine.type = readEnum(sn, "type", kShineTypes, d.shine.type);
    s.shine.angle = readNum(sn, "angle", d.shine.angle);
    s.shine.position = readNum(sn, "position", d.shine.position);
    s.shine.width = readNum(sn, "width", d.shine.width);
    s.shine.softness = readNum(sn, "softness", d.shine.softness);
    s.shine.color = readColor(sn, "color", d.shine.color);
    s.shine.opacity = readNum(sn, "opacity", d.shine.opacity);

    const QJsonObject rf = sub(o, "reflection");
    s.reflection.enabled = readBool(rf, "enabled", d.reflection.enabled);
    s.reflection.gap = std::max<qreal>(0, readNum(rf, "gap", d.reflection.gap));
    s.reflection.heightPercent = std::clamp<qreal>(readNum(rf, "heightPercent", d.reflection.heightPercent), 0, 100);
    s.reflection.opacity = std::clamp<qreal>(readNum(rf, "opacity", d.reflection.opacity), 0, 100);
    s.reflection.fade = std::clamp<qreal>(readNum(rf, "fade", d.reflection.fade), 0, 100);
    s.reflection.blur = std::clamp<qreal>(readNum(rf, "blur", d.reflection.blur), 0, 100);

    const QJsonObject b = sub(o, "border");
    s.border.enabled = readBool(b, "enabled", d.border.enabled);
    s.border.size = readNum(b, "size", d.border.size);
    s.border.color = readColor(b, "color", d.border.color);

    s.shadow = shadowFromJson(sub(o, "shadow"), d.shadow);
    s.shadow2 = shadowFromJson(sub(o, "shadow2"), d.shadow2);

    const QJsonObject e = sub(o, "emboss");
    s.emboss.enabled = readBool(e, "enabled", d.emboss.enabled);
    s.emboss.radius = readNum(e, "radius", d.emboss.radius);
    s.emboss.intensity = readNum(e, "intensity", d.emboss.intensity);

    const QJsonObject p = sub(o, "pressed");
    s.pressed.brightness = readNum(p, "brightness", d.pressed.brightness);
    s.pressed.offset = readNum(p, "offset", d.pressed.offset);
    s.pressed.invertEmboss = readBool(p, "invertEmboss", d.pressed.invertEmboss);
    s.pressed.insetShadows = readBool(p, "insetShadows", d.pressed.insetShadows);

    const QJsonObject tr = sub(o, "transform");
    s.transform.rotation = readNum(tr, "rotation", d.transform.rotation);
    s.transform.scale = readNum(tr, "scale", d.transform.scale);
    s.transform.offsetX = readNum(tr, "offsetX", d.transform.offsetX);
    s.transform.offsetY = readNum(tr, "offsetY", d.transform.offsetY);
    s.transform.opacity = readNum(tr, "opacity", d.transform.opacity);

    s.led = ledFromJson(sub(o, "led"), d.led);

    return s;
}

bool ButtonStyle::saveToFile(const QString& path, QString* error) const
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (error) *error = f.errorString();
        return false;
    }
    return true;
}

bool ButtonStyle::loadFromFile(const QString& path, ButtonStyle* out, QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = pe.error != QJsonParseError::NoError ? pe.errorString()
                                                                 : QStringLiteral("Not a JSON object");
        return false;
    }
    *out = fromJson(doc.object());
    return true;
}

} // namespace bd
