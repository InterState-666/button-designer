#include "core/Design.h"
#include "core/OptionStrip.h"

#include "core/Art.h"
#include <QLinearGradient>
#include <QPainter>
#include "core/ImageEffects.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <algorithm>
#include <cmath>

namespace bd {

namespace {

qreal lerp(qreal a, qreal b, qreal t) { return a + (b - a) * t; }

QColor lerp(const QColor& a, const QColor& b, qreal t)
{
    return QColor::fromRgbF(float(lerp(a.redF(), b.redF(), t)), float(lerp(a.greenF(), b.greenF(), t)),
                            float(lerp(a.blueF(), b.blueF(), t)), float(lerp(a.alphaF(), b.alphaF(), t)));
}

template <typename T> T pick(const T& a, const T& b, qreal t) { return t < 0.5 ? a : b; }

// An effect switched on at only one end fades in or out instead of popping:
// the "off" end borrows the other end's settings at zero strength.
ShadowStyle blendShadow(ShadowStyle a, ShadowStyle b, qreal t)
{
    if (!a.enabled && !b.enabled) return a;
    if (!a.enabled) { a = b; a.opacity = 0; }
    if (!b.enabled) { b = a; b.opacity = 0; }
    ShadowStyle r;
    r.enabled = true;
    r.blur = lerp(a.blur, b.blur, t);
    r.color = lerp(a.color, b.color, t);
    r.opacity = lerp(a.opacity, b.opacity, t);
    r.offsetX = lerp(a.offsetX, b.offsetX, t);
    r.offsetY = lerp(a.offsetY, b.offsetY, t);
    return r;
}

const char* easingName(Easing e)
{
    switch (e) {
    case Easing::Linear: return "linear";
    case Easing::EaseIn: return "ease-in";
    case Easing::EaseOut: return "ease-out";
    case Easing::EaseInOut: return "ease-in-out";
    case Easing::PingPong: return "ping-pong";
    }
    return "linear";
}

} // namespace

qreal applyCurve(ValueCurve c, qreal k, qreal x)
{
    x = std::clamp<qreal>(x, 0, 1);
    switch (c) {
    case ValueCurve::Linear: return x;
    case ValueCurve::Skew: return std::pow(x, 1.0 / std::max<qreal>(0.05, k)); // k > 1 spreads the low end
    case ValueCurve::Log: {
        const qreal decades = std::max<qreal>(0.1, k);
        return std::log10(1 + x * (std::pow(10.0, decades) - 1)) / decades;
    }
    }
    return x;
}

int Design::frameCount() const
{
    if (isValueControl(type))
        return std::clamp(animation.frames, 2, 256);
    return buildFrames(*this).size();
}

namespace {
ControlKind kindFor(ControlType t)
{
    return t == ControlType::Knob ? ControlKind::Knob : t == ControlType::Meter ? ControlKind::Meter : ControlKind::Fader;
}
ControlSettings settingsFor(const Frame& f)
{
    ControlSettings c = f.controls;
    if (f.type == ControlType::Fader) c.fader.orientation = FaderOrientation::Vertical;
    if (f.type == ControlType::Slider) c.fader.orientation = FaderOrientation::Horizontal;
    return c;
}
} // namespace

namespace {
QSizeF baseCanvas(const Frame& f)
{
    if (isValueControl(f.type))
        return controlCanvas(kindFor(f.type), f.style, settingsFor(f));
    if (isStrip(f.type))
        return stripCanvas(f.style, f.selectedStyle, f.controls.strip);
    if (f.controls.art.enabled)
        return artButtonCanvas(f.controls.art, f.type == ControlType::Toggle, f.style);
    return ButtonRenderer::layout(f.style).canvas;
}

QImage renderBase(const Frame& f, qreal scale, QSizeF minCanvas)
{
    if (isValueControl(f.type))
        return renderControl(kindFor(f.type), f.style, settingsFor(f), f.value, scale, minCanvas);
    if (isStrip(f.type))
        return renderStrip(f.style, f.selectedStyle, f.controls.strip, f.option,
                           f.state == ButtonState::Pressed ? f.option : -1, scale, minCanvas);
    if (f.controls.art.enabled)
        return renderArtButton(f.controls.art, f.type == ControlType::Toggle, f.t >= 0.5, f.style,
                               f.state == ButtonState::Pressed, scale, minCanvas);
    if (f.type == ControlType::Toggle && f.style.led.enabled) {
        // A toggle's LED follows the switch: off at Off, lit at On, fading in between.
        ButtonStyle s = f.style;
        s.led.level = std::max<qreal>(s.led.level, std::clamp<qreal>(f.t, 0, 1) * 100.0);
        return ButtonRenderer::render(s, f.state, scale, minCanvas);
    }
    return ButtonRenderer::render(f.style, f.state, scale, minCanvas);
}

// Extra height below a frame of height h for its reflection.
qreal reflectionExtra(const ReflectionStyle& r, qreal h)
{
    if (!r.enabled || r.heightPercent <= 0)
        return 0;
    return std::ceil(std::max<qreal>(0, r.gap) + h * std::clamp<qreal>(r.heightPercent, 0, 100) / 100.0);
}
} // namespace

namespace {
// My Art frames only get a reflection when "Apply to My Art: Reflection" is on.
ReflectionStyle reflectionFor(const Frame& f)
{
    ReflectionStyle r = f.style.reflection;
    if (f.controls.art.enabled && !f.controls.art.fxReflection)
        r.enabled = false;
    return r;
}
} // namespace

namespace {
QSizeF naturalCanvas(const Frame& f)
{
    const QSizeF base = baseCanvas(f);
    return QSizeF(base.width(), base.height() + reflectionExtra(reflectionFor(f), base.height()));
}

// Where the control's body centre sits in its natural (unpadded) frame.
QPointF bodyCentre(const Frame& f)
{
    const QSizeF base = baseCanvas(f);
    if (!isValueControl(f.type) && !isStrip(f.type) && !f.controls.art.enabled)
        return ButtonRenderer::layout(f.style).buttonRect.center();
    return QPointF(base.width() / 2.0, base.height() / 2.0);
}

// The natural frame padded so the body centre is the frame centre.
QSizeF centredCanvas(const Frame& f)
{
    const QSizeF n = naturalCanvas(f);
    const QPointF c = bodyCentre(f);
    return QSizeF(std::ceil(2 * std::max(c.x(), n.width() - c.x()) - 1e-6),
                  std::ceil(2 * std::max(c.y(), n.height() - c.y()) - 1e-6));
}

QImage renderNatural(const Frame& f, qreal scale, QSizeF minCanvas);
} // namespace

QSizeF frameCanvas(const Frame& f)
{
    return centredCanvas(f);
}

QPointF frameBodyCentre(const Frame& f, QSizeF canvas)
{
    const QSizeF c = canvas.isEmpty() ? frameCanvas(f) : canvas.expandedTo(frameCanvas(f));
    return QPointF(c.width() / 2.0, c.height() / 2.0);
}

QImage renderFrame(const Frame& f, qreal scale, QSizeF minCanvas)
{
    // Every frame is centred on the control's body, so frames line up and the body sits in
    // the middle even when shadows, an LED strip or a reflection extend one side only.
    const QImage natural = renderNatural(f, scale, {});
    const QSizeF canvas = centredCanvas(f).expandedTo(minCanvas);
    const QPointF c = bodyCentre(f);
    QImage out(QSize(int(std::ceil(canvas.width() * scale)), int(std::ceil(canvas.height() * scale))),
               QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(scale);
    out.fill(Qt::transparent);
    QPainter p(&out);
    // Whole device pixels keep the frame sharp.
    const QPointF at(std::round((canvas.width() / 2.0 - c.x()) * scale) / scale,
                     std::round((canvas.height() / 2.0 - c.y()) * scale) / scale);
    p.drawImage(at, natural);
    p.end();
    return out;
}

namespace {
QImage renderNatural(const Frame& f, qreal scale, QSizeF minCanvas)
{
    const ReflectionStyle r = reflectionFor(f);
    if (!r.enabled || r.heightPercent <= 0)
        return renderBase(f, scale, minCanvas);

    // The frame itself fills the top; its height is what is left of the cell after the reflection.
    const qreal k = std::clamp<qreal>(r.heightPercent, 0, 100) / 100.0;
    QSizeF baseMin = minCanvas;
    if (!minCanvas.isEmpty())
        baseMin.setHeight(std::floor((minCanvas.height() - std::max<qreal>(0, r.gap) - 1) / (1 + k)));
    const QImage base = renderBase(f, scale, baseMin);
    const QSizeF bs = base.deviceIndependentSize();
    const qreal extra = reflectionExtra(r, bs.height());
    const QSizeF canvas = QSizeF(bs.width(), bs.height() + extra).expandedTo(minCanvas);

    QImage out(QSize(int(std::ceil(canvas.width() * scale)), int(std::ceil(canvas.height() * scale))),
               QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(scale);
    out.fill(Qt::transparent);

    // Transparent rows at the bottom of the frame: the reflection starts below the visible part.
    int emptyRows = 0;
    const QImage pm = base.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (int y = pm.height() - 1; y >= 0; --y) {
        const auto* row = reinterpret_cast<const QRgb*>(pm.constScanLine(y));
        bool empty = true;
        for (int x = 0; x < pm.width() && empty; ++x)
            empty = qAlpha(row[x]) < 8;
        if (!empty) break;
        ++emptyRows;
    }
    const qreal visibleBottom = bs.height() - emptyRows / scale;
    const qreal reflH = bs.height() * k;
    const qreal x0 = (canvas.width() - bs.width()) / 2.0;

    // Mirror, fade and (optionally) blur the reflection on its own layer.
    QImage refl(out.size(), QImage::Format_ARGB32_Premultiplied);
    refl.setDevicePixelRatio(scale);
    refl.fill(Qt::transparent);
    {
        QPainter rp(&refl);
        rp.setRenderHint(QPainter::SmoothPixmapTransform);
        const qreal top = visibleBottom + std::max<qreal>(0, r.gap);
        rp.setClipRect(QRectF(0, top, canvas.width(), reflH));
        rp.translate(x0, top + visibleBottom);
        rp.scale(1, -1); // row visibleBottom-1 lands just below `top`
        rp.drawImage(QPointF(0, 0), base);
        rp.resetTransform();
        rp.setClipping(false);
        rp.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        QLinearGradient g(QPointF(0, top), QPointF(0, top + reflH));
        const qreal a0 = std::clamp<qreal>(r.opacity, 0, 100) / 100.0;
        const qreal a1 = a0 * (1 - std::clamp<qreal>(r.fade, 0, 100) / 100.0);
        g.setColorAt(0, QColor::fromRgbF(0, 0, 0, float(a0)));
        g.setColorAt(1, QColor::fromRgbF(0, 0, 0, float(a1)));
        rp.fillRect(QRectF(0, 0, canvas.width(), canvas.height()), g);
    }
    if (r.blur > 0)
        fx::gaussianBlur(refl, r.blur / 2.0 * scale);

    QPainter p(&out);
    p.drawImage(QPointF(0, 0), refl);
    p.drawImage(QPointF(x0, 0), base);
    p.end();
    return out;
}
} // namespace

qreal applyEasing(Easing e, qreal x)
{
    x = std::clamp<qreal>(x, 0, 1);
    switch (e) {
    case Easing::Linear: return x;
    case Easing::EaseIn: return x * x * x;
    case Easing::EaseOut: return 1 - std::pow(1 - x, 3);
    case Easing::EaseInOut: return x < 0.5 ? 4 * x * x * x : 1 - std::pow(-2 * x + 2, 3) / 2;
    case Easing::PingPong: {
        const qreal y = 1 - std::abs(1 - 2 * x); // 0 -> 1 -> 0
        return y < 0.5 ? 4 * y * y * y : 1 - std::pow(-2 * y + 2, 3) / 2;
    }
    }
    return x;
}

namespace {
// Every frame of an animation gets the same reflection size (from Start, else End), so the
// frames share one canvas even when only one end has a reflection.
ButtonStyle withSharedReflection(ButtonStyle s, const ButtonStyle& a, const ButtonStyle& b)
{
    const ReflectionStyle& geo = a.reflection.enabled ? a.reflection : b.reflection;
    if (!geo.enabled)
        return s;
    if (!s.reflection.enabled) {
        s.reflection = geo;
        s.reflection.opacity = 0;
    }
    s.reflection.gap = geo.gap;
    s.reflection.heightPercent = geo.heightPercent;
    return s;
}
} // namespace

ButtonStyle interpolate(const ButtonStyle& a, const ButtonStyle& b, qreal t)
{
    if (t <= 0) return withSharedReflection(a, a, b);
    if (t >= 1) return withSharedReflection(b, a, b);
    ButtonStyle r = a; // the label and shape type come from Start
    r.icon.svgPath = pick(a.icon.svgPath, b.icon.svgPath, t);
    r.icon.position = pick(a.icon.position, b.icon.position, t);
    r.text.fontFamily = pick(a.text.fontFamily, b.text.fontFamily, t);

    r.text.color = lerp(a.text.color, b.text.color, t);
    r.text.size = lerp(a.text.size, b.text.size, t);
    r.text.bold = pick(a.text.bold, b.text.bold, t);
    r.text.italic = pick(a.text.italic, b.text.italic, t);

    r.icon.sizePercent = lerp(a.icon.sizePercent, b.icon.sizePercent, t);
    r.icon.spacing = lerp(a.icon.spacing, b.icon.spacing, t);

    {   // outline fades by size
        OutlineStyle oa = a.textOutline, ob = b.textOutline;
        if (!oa.enabled && ob.enabled) { oa = ob; oa.size = 0; }
        if (!ob.enabled && oa.enabled) { ob = oa; ob.size = 0; }
        r.textOutline.enabled = oa.enabled || ob.enabled;
        r.textOutline.size = lerp(oa.size, ob.size, t);
        r.textOutline.color = lerp(oa.color, ob.color, t);
    }
    r.textShadow = blendShadow(a.textShadow, b.textShadow, t);

    r.fill.type = pick(a.fill.type, b.fill.type, t);
    r.fill.color1 = lerp(a.fill.color1, b.fill.color1, t);
    // Solid fills have no meaningful color2: blend towards color1 instead.
    const QColor a2 = a.fill.type == FillType::Solid ? a.fill.color1 : a.fill.color2;
    const QColor b2 = b.fill.type == FillType::Solid ? b.fill.color1 : b.fill.color2;
    r.fill.color2 = lerp(a2, b2, t);
    r.fill.angle = lerp(a.fill.angle, b.fill.angle, t);
    r.fill.useMiddle = a.fill.useMiddle || b.fill.useMiddle;
    const auto mid = [](const FillStyle& f) {
        return f.useMiddle ? f.middleColor : QColor::fromRgbF((f.color1.redF() + f.color2.redF()) / 2,
                                                             (f.color1.greenF() + f.color2.greenF()) / 2,
                                                             (f.color1.blueF() + f.color2.blueF()) / 2,
                                                             (f.color1.alphaF() + f.color2.alphaF()) / 2);
    };
    r.fill.middleColor = lerp(mid(a.fill), mid(b.fill), t);
    r.fill.middlePosition = lerp(a.fill.useMiddle ? a.fill.middlePosition : 50,
                                 b.fill.useMiddle ? b.fill.middlePosition : 50, t);
    r.fill.opacity = lerp(a.fill.opacity, b.fill.opacity, t);
    r.fill.imagePath = pick(a.fill.imagePath, b.fill.imagePath, t);
    r.fill.imageFit = pick(a.fill.imageFit, b.fill.imageFit, t);
    r.fill.imageScale = lerp(a.fill.imageScale, b.fill.imageScale, t);
    r.fill.imageOffsetX = lerp(a.fill.imageOffsetX, b.fill.imageOffsetX, t);
    r.fill.imageOffsetY = lerp(a.fill.imageOffsetY, b.fill.imageOffsetY, t);

    r.shape.mode = pick(a.shape.mode, b.shape.mode, t);
    r.shape.width = lerp(a.shape.width, b.shape.width, t);
    r.shape.height = lerp(a.shape.height, b.shape.height, t);
    r.shape.paddingX = lerp(a.shape.paddingX, b.shape.paddingX, t);
    r.shape.paddingY = lerp(a.shape.paddingY, b.shape.paddingY, t);
    r.shape.pill = pick(a.shape.pill, b.shape.pill, t);
    r.shape.radius = lerp(a.shape.radius, b.shape.radius, t);

    {
        GlossStyle ga = a.gloss, gb = b.gloss;
        if (!ga.enabled && gb.enabled) { ga = gb; ga.opacity = 0; }
        if (!gb.enabled && ga.enabled) { gb = ga; gb.opacity = 0; }
        r.gloss.enabled = ga.enabled || gb.enabled;
        r.gloss.type = pick(ga.type, gb.type, t);
        r.gloss.opacity = lerp(ga.opacity, gb.opacity, t);
        r.gloss.sizePercent = lerp(ga.sizePercent, gb.sizePercent, t);
        r.gloss.inset = lerp(ga.inset, gb.inset, t);
        r.gloss.curve = lerp(ga.curve, gb.curve, t);
        r.gloss.color = lerp(ga.color, gb.color, t);
    }
    {
        ShineStyle sa = a.shine, sb = b.shine;
        if (!sa.enabled && sb.enabled) { sa = sb; sa.opacity = 0; }
        if (!sb.enabled && sa.enabled) { sb = sa; sb.opacity = 0; }
        r.shine.enabled = sa.enabled || sb.enabled;
        r.shine.type = pick(sa.type, sb.type, t);
        r.shine.angle = lerp(sa.angle, sb.angle, t);
        r.shine.position = lerp(sa.position, sb.position, t);
        r.shine.width = lerp(sa.width, sb.width, t);
        r.shine.softness = lerp(sa.softness, sb.softness, t);
        r.shine.color = lerp(sa.color, sb.color, t);
        r.shine.opacity = lerp(sa.opacity, sb.opacity, t);
    }
    {
        // Reflection size comes from Start so every frame has the same canvas.
        ReflectionStyle ra = a.reflection, rb = b.reflection;
        if (!ra.enabled && rb.enabled) { ra = rb; ra.opacity = 0; }
        if (!rb.enabled && ra.enabled) { rb = ra; rb.opacity = 0; }
        r.reflection = ra;
        r.reflection.enabled = ra.enabled || rb.enabled;
        r.reflection.opacity = lerp(ra.opacity, rb.opacity, t);
        r.reflection.fade = lerp(ra.fade, rb.fade, t);
        r.reflection.blur = lerp(ra.blur, rb.blur, t);
    }
    {
        BorderStyle ba = a.border, bb = b.border;
        if (!ba.enabled && bb.enabled) { ba = bb; ba.size = 0; }
        if (!bb.enabled && ba.enabled) { bb = ba; bb.size = 0; }
        r.border.enabled = ba.enabled || bb.enabled;
        r.border.size = lerp(ba.size, bb.size, t);
        r.border.color = lerp(ba.color, bb.color, t);
    }
    r.shadow = blendShadow(a.shadow, b.shadow, t);
    r.shadow2 = blendShadow(a.shadow2, b.shadow2, t);
    {
        EmbossStyle ea = a.emboss, eb = b.emboss;
        if (!ea.enabled && eb.enabled) { ea = eb; ea.intensity = 0; }
        if (!eb.enabled && ea.enabled) { eb = ea; eb.intensity = 0; }
        r.emboss.enabled = ea.enabled || eb.enabled;
        r.emboss.radius = lerp(ea.radius, eb.radius, t);
        r.emboss.intensity = lerp(ea.intensity, eb.intensity, t);
    }
    r.pressed.brightness = lerp(a.pressed.brightness, b.pressed.brightness, t);
    r.pressed.offset = lerp(a.pressed.offset, b.pressed.offset, t);
    r.pressed.invertEmboss = pick(a.pressed.invertEmboss, b.pressed.invertEmboss, t);
    r.pressed.insetShadows = pick(a.pressed.insetShadows, b.pressed.insetShadows, t);

    r.transform.rotation = lerp(a.transform.rotation, b.transform.rotation, t);
    r.transform.scale = lerp(a.transform.scale, b.transform.scale, t);
    r.transform.offsetX = lerp(a.transform.offsetX, b.transform.offsetX, t);
    r.transform.offsetY = lerp(a.transform.offsetY, b.transform.offsetY, t);
    r.transform.opacity = lerp(a.transform.opacity, b.transform.opacity, t);
    {   // LED: switched on at one end only borrows the other end's settings
        LedStyle la = a.led, lb = b.led;
        if (!la.enabled && lb.enabled) la = lb;
        if (!lb.enabled && la.enabled) lb = la;
        LedStyle& l = r.led;
        l = la;
        l.enabled = la.enabled || lb.enabled;
        l.shape = pick(la.shape, lb.shape, t);
        l.position = pick(la.position, lb.position, t);
        l.width = lerp(la.width, lb.width, t);
        l.height = lerp(la.height, lb.height, t);
        l.spacing = lerp(la.spacing, lb.spacing, t);
        l.radius = lerp(la.radius, lb.radius, t);
        l.onColor = lerp(la.onColor, lb.onColor, t);
        l.offColor = lerp(la.offColor, lb.offColor, t);
        l.notch = pick(la.notch, lb.notch, t);
        l.notchSize = lerp(la.notchSize, lb.notchSize, t);
        l.notchShape = pick(la.notchShape, lb.notchShape, t);
        l.notchColor = lerp(la.notchColor, lb.notchColor, t);
        l.glow = la.glow || lb.glow;
        l.glowIntensity = lerp(la.glow ? la.glowIntensity : 0, lb.glow ? lb.glowIntensity : 0, t);
        l.glowSize = lerp(la.glowSize, lb.glowSize, t);
        l.litWhenPressed = pick(la.litWhenPressed, lb.litWhenPressed, t);
        l.level = lerp(la.level, lb.level, t);
    }
    return r;
}

namespace {
Frame simpleFrame(const ButtonStyle& s, ButtonState st, qreal t, int group, const QString& name)
{
    Frame f;
    f.style = s;
    f.state = st;
    f.t = t;
    f.group = group;
    f.name = name;
    return f;
}
} // namespace

// ---------------------------------------------------------------- keyframes

namespace {
constexpr qreal kKeyEps = 1e-4;

// Start, the keyframes and End, ready for blending (label shared, reflection shared).
struct Track {
    QVector<qreal> pos;
    QVector<ButtonStyle> style;
    QVector<bool> hold;

    ButtonStyle at(qreal t) const
    {
        const int n = int(pos.size());
        if (t <= pos.first()) return style.first();
        if (t >= pos.last()) return style.last();
        int k = 0;
        while (k + 1 < n - 1 && t >= pos[k + 1])
            ++k;
        if (hold[k] || pos[k + 1] - pos[k] <= kKeyEps)
            return style[k];
        return interpolate(style[k], style[k + 1], (t - pos[k]) / (pos[k + 1] - pos[k]));
    }
};

Track makeTrack(const Design& d, const QString& text)
{
    ButtonStyle a = d.start, b = d.end;
    a.text.text = text;
    b.text.text = text;
    const ButtonStyle a0 = a;
    Track tr;
    tr.pos << 0;
    tr.style << withSharedReflection(a, a0, b);
    tr.hold << d.startHold;
    if (d.usesKeyframes())
        for (const Keyframe& k : d.keyframes) {
            if (k.pos <= kKeyEps || k.pos >= 1 - kKeyEps)
                continue;
            ButtonStyle s = k.style;
            s.text.text = text;
            tr.pos << k.pos;
            tr.style << withSharedReflection(s, a0, b);
            tr.hold << k.hold;
        }
    tr.pos << 1;
    tr.style << withSharedReflection(b, a0, b);
    tr.hold << false;
    return tr;
}
} // namespace

ButtonStyle Design::styleAt(qreal t) const
{
    return makeTrack(*this, start.text.text).at(t);
}

int Design::keyframeAt(qreal t) const
{
    for (int i = 0; i < keyframes.size(); ++i)
        if (std::abs(keyframes[i].pos - t) <= kKeyEps)
            return i;
    return -1;
}

void Design::setKeyframe(qreal t, const ButtonStyle& style, bool hold)
{
    const int i = keyframeAt(t);
    if (i >= 0) {
        keyframes[i].style = style;
        keyframes[i].hold = hold;
        return;
    }
    keyframes.push_back({t, style, hold});
    std::sort(keyframes.begin(), keyframes.end(), [](const Keyframe& a, const Keyframe& b) { return a.pos < b.pos; });
}

void Design::removeKeyframe(qreal t)
{
    const int i = keyframeAt(t);
    if (i >= 0)
        keyframes.remove(i);
}

QVector<qreal> frameTrack(const Design& d)
{
    QVector<qreal> out;
    const int n = std::clamp(d.animation.frames, 2, 256);
    if (isValueControl(d.type)) {
        for (int i = 0; i < n; ++i)
            out << applyCurve(d.curve, d.skew, qreal(i) / (n - 1));
    } else if (isStrip(d.type)) {
        const StripSettings& st = d.controls.strip;
        const int n = std::clamp(st.count, 2, 16) + (st.noneFrame ? 1 : 0);
        for (int i = 0; i < n; ++i)
            out << qreal(i) / (n - 1);
    } else if (d.animation.enabled) {
        const bool loop = d.animation.easing == Easing::PingPong;
        for (int i = 0; i < n; ++i)
            out << applyEasing(d.animation.easing, loop ? qreal(i) / n : qreal(i) / (n - 1));
    } else {
        out << 0 << (d.type == ControlType::Toggle ? 1 : 0);
    }
    return out;
}

qreal snapKeyframes(Design& d, qreal follow)
{
    const QVector<qreal> track = frameTrack(d);
    qreal followed = follow;
    QVector<Keyframe> out;
    for (const Keyframe& k : d.keyframes) {
        qreal best = k.pos, dist = 2;
        for (qreal t : track)
            if (t > kKeyEps && t < 1 - kKeyEps && std::abs(t - k.pos) < dist) {
                dist = std::abs(t - k.pos);
                best = t;
            }
        if (dist > 1.5)
            continue; // no inner frame left to sit on
        if (follow >= 0 && std::abs(k.pos - follow) <= kKeyEps)
            followed = best;
        bool merged = false;
        for (Keyframe& o : out)
            if (std::abs(o.pos - best) <= kKeyEps)
                merged = true; // the first one wins
        if (!merged)
            out.push_back({best, k.style, k.hold});
    }
    std::sort(out.begin(), out.end(), [](const Keyframe& a, const Keyframe& b) { return a.pos < b.pos; });
    d.keyframes = out;
    return followed;
}

QVector<Frame> buildFrames(const Design& d, const QString* label)
{
    ButtonStyle a = d.start, b = d.end;
    if (label)
        a.text.text = *label;
    b.text.text = a.text.text; // the label belongs to the control, not to one end
    const Track track = makeTrack(d, a.text.text);
    const ButtonStyle a0 = a;
    a = withSharedReflection(a, a0, b);
    b = withSharedReflection(b, a0, b);
    QVector<Frame> frames;
    const bool toggle = d.type == ControlType::Toggle;

    if (isValueControl(d.type)) {
        const int n = std::clamp(d.animation.frames, 2, 256);
        for (int i = 0; i < n; ++i) {
            // The (N-1) divisor puts the last frame exactly on the maximum.
            const qreal p = qreal(i) / (n - 1);
            Frame f;
            f.type = d.type;
            f.controls = d.controls;
            f.value = applyCurve(d.curve, d.skew, p);
            f.style = d.animation.enabled ? track.at(f.value) : a;
            f.t = f.value;
            f.name = QStringLiteral("value-%1").arg(i, 3, 10, QLatin1Char('0'));
            frames.push_back(f);
        }
        return frames;
    }

    if (isStrip(d.type)) {
        // One frame per option selected (after an optional "none" frame), and with Include
        // Pressed a second row with that option held down.
        const StripSettings& st = d.controls.strip;
        const int n = std::clamp(st.count, 2, 16);
        const int first = st.noneFrame ? -1 : 0;
        for (int group = 0; group < (d.animation.includePressed ? 2 : 1); ++group) {
            for (int i = first; i < n; ++i) {
                if (group && i < 0)
                    continue; // nothing to hold down
                Frame f;
                f.type = d.type;
                f.controls = d.controls;
                f.style = a; // the reflection settings are shared, as on toggles
                f.selectedStyle = b;
                f.option = i;
                f.state = group ? ButtonState::Pressed : ButtonState::Normal;
                f.group = group;
                f.t = qreal(i - first) / (n - 1 - first); // position along the frames, 0..1
                f.name = i < 0 ? QStringLiteral("none")
                               : QStringLiteral("option-%1%2").arg(i + 1, 2, 10, QLatin1Char('0')).arg(group ? "-pressed" : "");
                frames.push_back(f);
            }
        }
        return frames;
    }

    if (!d.animation.enabled) {
        if (toggle) {
            frames.push_back(simpleFrame(a, ButtonState::Normal, 0, 0, QStringLiteral("off")));
            frames.push_back(simpleFrame(b, ButtonState::Normal, 1, 0, QStringLiteral("on")));
            if (d.animation.includePressed) {
                frames.push_back(simpleFrame(a, ButtonState::Pressed, 0, 1, QStringLiteral("off-pressed")));
                frames.push_back(simpleFrame(b, ButtonState::Pressed, 1, 1, QStringLiteral("on-pressed")));
            }
        } else {
            frames.push_back(simpleFrame(a, ButtonState::Normal, 0, 0, QStringLiteral("normal")));
            frames.push_back(simpleFrame(a, ButtonState::Pressed, 0, 1, QStringLiteral("pressed")));
        }
        for (Frame& f : frames) { f.type = d.type; f.controls = d.controls; }
        return frames;
    }

    const int n = std::clamp(d.animation.frames, 2, 256);
    const bool loop = d.animation.easing == Easing::PingPong;
    for (int group = 0; group < (d.animation.includePressed ? 2 : 1); ++group) {
        for (int i = 0; i < n; ++i) {
            // A loop must not repeat its first frame at the end, so it divides by n.
            const qreal x = loop ? qreal(i) / n : qreal(i) / (n - 1);
            const qreal t = applyEasing(d.animation.easing, x);
            Frame f;
            f.style = track.at(t);
            f.state = group ? ButtonState::Pressed : ButtonState::Normal;
            f.t = t;
            f.group = group;
            f.name = QStringLiteral("%1%2").arg(group ? "pressed-" : "frame-").arg(i, 3, 10, QLatin1Char('0'));
            f.type = d.type;
            f.controls = d.controls;
            frames.push_back(f);
        }
    }
    return frames;
}

// ---------------------------------------------------------------- JSON

QJsonObject Design::toJson() const
{
    QJsonObject o;
    o["version"] = 2;
    static const char* names[] = {"button", "toggle", "knob", "fader", "slider", "meter", "strip"};
    o["control"] = names[int(type)];
    o["controls"] = controls.toJson();
    o["curve"] = QJsonObject{{"type", int(curve)}, {"amount", skew}};
    o["start"] = start.toJson();
    o["end"] = end.toJson();
    o["animation"] = QJsonObject{{"enabled", animation.enabled},
                                 {"frames", animation.frames},
                                 {"easing", easingName(animation.easing)},
                                 {"includePressed", animation.includePressed}};
    if (!keyframes.isEmpty() || startHold) {
        QJsonArray ks;
        for (const Keyframe& k : keyframes)
            ks.append(QJsonObject{{"pos", k.pos}, {"hold", k.hold}, {"style", k.style.toJson()}});
        o["keyframes"] = ks;
        o["startHold"] = startHold;
    }
    return o;
}

Design Design::fromJson(const QJsonObject& o)
{
    Design d;
    if (!o.contains(QLatin1String("start"))) { // v1 preset: just a style
        d.start = d.end = ButtonStyle::fromJson(o);
        return d;
    }
    static const char* names[] = {"button", "toggle", "knob", "fader", "slider", "meter", "strip"};
    const QString ctl = o.value("control").toString();
    for (int i = 0; i < 7; ++i)
        if (ctl == QLatin1String(names[i]))
            d.type = ControlType(i);
    d.controls = ControlSettings::fromJson(o.value("controls").toObject());
    const QJsonObject cv = o.value("curve").toObject();
    d.curve = ValueCurve(std::clamp(cv.value("type").toInt(0), 0, 2));
    d.skew = cv.value("amount").toDouble(2.0);
    d.start = ButtonStyle::fromJson(o.value("start").toObject());
    d.end = o.contains(QLatin1String("end")) ? ButtonStyle::fromJson(o.value("end").toObject()) : d.start;
    const QJsonObject a = o.value("animation").toObject();
    d.animation.enabled = a.value("enabled").toBool(false);
    d.animation.frames = std::clamp(a.value("frames").toInt(32), 2, 256);
    d.animation.includePressed = a.value("includePressed").toBool(false);
    const QString e = a.value("easing").toString();
    for (Easing v : {Easing::Linear, Easing::EaseIn, Easing::EaseOut, Easing::EaseInOut, Easing::PingPong})
        if (e == QLatin1String(easingName(v)))
            d.animation.easing = v;
    d.startHold = o.value("startHold").toBool(false);
    for (const QJsonValue& v : o.value("keyframes").toArray()) {
        const QJsonObject k = v.toObject();
        const qreal pos = k.value("pos").toDouble(-1);
        if (pos > 0 && pos < 1)
            d.setKeyframe(pos, ButtonStyle::fromJson(k.value("style").toObject()), k.value("hold").toBool(false));
    }

    // Strips saved before their LEDs came from the styles alone: carry the strip's own LED
    // settings over into the styles so they look the same.
    const QJsonObject strip = o.value("controls").toObject().value("strip").toObject();
    if (d.type == ControlType::Strip && !strip.value("ledFromStyle").toBool(false)) {
        if (strip.value("selectedLed").toBool(true)) { // lit on the selected option only
            d.start.led.level = 0;
            d.end.led.level = 100;
            d.start.led.litWhenPressed = d.end.led.litWhenPressed = false;
        }
        if (strip.value("ledCentre").toBool(false)) {
            d.start.led.position = d.end.led.position = LedPosition::Centre;
            if (d.controls.strip.labelPlace == StripLabelPlace::OnButton)
                d.controls.strip.labelPlace = StripLabelPlace::None; // it took the label off the buttons
            d.start.icon.svgPath.clear();
            d.end.icon.svgPath.clear();
        }
        // Per-option LED colours have no place in the styles; the first option's are kept.
        const QJsonArray on = strip.value("ledColors").toArray(), off = strip.value("ledOffColors").toArray();
        if (strip.value("optionColorsEnabled").toBool(false)) {
            if (!on.isEmpty() && QColor::fromString(on.first().toString()).isValid())
                d.end.led.onColor = d.start.led.onColor = QColor::fromString(on.first().toString());
            if (!off.isEmpty() && QColor::fromString(off.first().toString()).isValid())
                d.end.led.offColor = d.start.led.offColor = QColor::fromString(off.first().toString());
        }
    }
    return d;
}

bool Design::saveToFile(const QString& path, QString* error) const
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

bool Design::loadFromFile(const QString& path, Design* out, QString* error)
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
