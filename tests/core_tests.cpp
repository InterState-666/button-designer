// Checks the non-AI core: SVG path parsing and style/design JSON round trips.
#include "core/ButtonRenderer.h"
#include "core/Controls.h"
#include "core/Design.h"
#include "core/Selection.h"
#include "core/SvgExport.h"
#include "core/OptionStrip.h"
#include "core/Trace.h"

#include <QPainter>
#include <QPainterPath>
#include <QTemporaryDir>
#include "core/SvgPath.h"

#include <QFile>
#include <QGuiApplication>
#include <QJsonObject>
#include <cstdio>

using namespace bd;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    QString err;

    // Paths.
    CHECK(!parseSvgPath("M0 0 L10 0 L10 10 Z").isEmpty());
    CHECK(!parseSvgPath("m0,0 h10 v10 h-10 z").isEmpty());
    CHECK(!parseSvgPath("M0 0 A5 5 0 1 1 10 0 Z").isEmpty());
    CHECK(!parseSvgPath("M0 0C1-1 2 1.5e1 3 4 S5 6 7 8 Q 9 9 10 0 T 20 0 z").isEmpty());
    CHECK(parseSvgPath("L5 5", &err).isEmpty() && !err.isEmpty());
    CHECK(parseSvgPath("M0 0 X5", &err).isEmpty());
    CHECK(extractPathData(R"(<svg><path d="M0 0 L1 1"/><path d="M2 2 L3 3"/></svg>)") == "M0 0 L1 1 M2 2 L3 3");

    // Design JSON round trip, including the LED, knob grip and art gloss options.
    Design d;
    d.type = ControlType::Toggle;
    d.start.led.enabled = true;
    d.start.led.position = LedPosition::Below;
    d.start.led.shape = LedShape::Bar;
    d.start.led.onColor = QColor("#ff3b30");
    d.start.led.glowIntensity = 33;
    d.controls.knob.gripCount = 12;
    d.controls.knob.rotateBody = false;
    d.controls.art.gloss = true;
    d.controls.art.glossType = 1;
    d.animation.frames = 128;
    const Design r = Design::fromJson(d.toJson());
    CHECK(r.type == ControlType::Toggle);
    CHECK(r.start.led.enabled && r.start.led.position == LedPosition::Below && r.start.led.shape == LedShape::Bar);
    CHECK(r.start.led.onColor == QColor("#ff3b30") && r.start.led.glowIntensity == 33);
    CHECK(r.controls.knob.gripCount == 12 && !r.controls.knob.rotateBody);
    CHECK(r.controls.art.gloss && r.controls.art.glossType == 1);
    CHECK(r.animation.frames == 128);

    {   // Slider ticks, cap indicator, cap colours, cap light and labels survive a round trip.
        ControlSettings c;
        FaderSettings& f = c.fader;
        f.tickSides = TickSides::First;
        f.tickWidth = 2.5;
        f.tickColorsEnabled = true;
        f.tickColors = {QColor("#ff0000"), QColor("#00ff00")};
        f.tickLightUp = f.tickGlow = true;
        f.capPointer = PointerType::Triangle;
        f.capPointerLength = 55;
        f.capStepColors = f.capStepBlend = true;
        f.capColors = {QColor("#123456")};
        f.capLed.enabled = true;
        f.capLed.shape = LedShape::Hexagon;
        f.capLed.notchColor = QColor("#334455");
        f.capLedMode = CapLedMode::TickColor;
        f.labels = FaderLabels::Ends;
        f.startLabel = "Min";
        f.labelTo = 100;
        f.labelSide = TickSides::First;
        f.tickLabels = {"a", "", "c"};
        const ControlSettings r = ControlSettings::fromJson(c.toJson());
        const FaderSettings& g = r.fader;
        CHECK(g.tickSides == TickSides::First && g.tickWidth == 2.5 && g.tickColorsEnabled);
        CHECK(g.tickColors.size() == 2 && g.tickColors[1] == QColor("#00ff00") && g.tickLightUp && g.tickGlow);
        CHECK(g.capPointer == PointerType::Triangle && g.capPointerLength == 55);
        CHECK(g.capStepColors && g.capStepBlend && g.capColors.value(0) == QColor("#123456"));
        CHECK(g.capLed.enabled && g.capLed.shape == LedShape::Hexagon && g.capLed.notchColor == QColor("#334455"));
        CHECK(g.capLedMode == CapLedMode::TickColor && g.labels == FaderLabels::Ends && g.labelSide == TickSides::First);
        CHECK(g.labelAt(0, 2) == "Min" && g.labelAt(1, 2) == "100" && g.tickLabels.size() == 3);
        // Older files: no indicator choice, only whether the cap line is drawn.
        QJsonObject o = c.toJson();
        QJsonObject fo = o.value("fader").toObject();
        fo.remove("capPointer");
        fo["capLine"] = false;
        o["fader"] = fo;
        CHECK(ControlSettings::fromJson(o).fader.capPointer == PointerType::None);
        FaderSettings lit;
        lit.tickLightUp = true;
        CHECK(lit.tickLit(0, 11, 0.0) && !lit.tickLit(6, 11, 0.5) && lit.tickLit(5, 11, 0.5));
    }

    {   // LED notch shapes survive a round trip; an LED too big for its button is drawn smaller.
        Design n;
        n.start.led.enabled = true;
        n.start.led.shape = LedShape::Star;
        n.start.led.notchShape = LedNotchShape::Circle;
        const Design rn = Design::fromJson(n.toJson());
        CHECK(rn.start.led.shape == LedShape::Star && rn.start.led.notchShape == LedNotchShape::Circle);

        ButtonStyle st;
        st.shape.mode = SizeMode::Fixed;
        st.shape.width = 120;
        st.shape.height = 40;
        st.led.enabled = true;
        st.led.width = st.led.height = 80;
        const LedStyle f = ButtonRenderer::fittedLed(st);
        CHECK(f.height + 2 * f.notchSize <= 40 && f.width == f.height);
        st.led.width = st.led.height = 10;
        CHECK(ButtonRenderer::fittedLed(st).width == 10);
        st.led.position = LedPosition::Above;
        st.led.width = 500;
        CHECK(ButtonRenderer::fittedLed(st).width <= 120);
    }

    // A toggle's LED is off at Off and lit at On; frames render without crashing.
    const QVector<Frame> frames = buildFrames(r);
    CHECK(frames.size() == 2);
    for (const Frame& f : frames)
        CHECK(!renderFrame(f, 1.0).isNull());

    // ---- shine, reflection and gloss styles
    {
        ButtonStyle st;
        st.gloss.enabled = true;
        st.gloss.type = GlossType::BottomGlow;
        st.gloss.curve = 70;
        st.gloss.color = QColor("#ffeeaa");
        st.shine.enabled = true;
        st.shine.type = ShineType::Spot;
        st.shine.position = 80;
        st.reflection.enabled = true;
        st.reflection.heightPercent = 50;
        st.reflection.gap = 4;
        const ButtonStyle back = ButtonStyle::fromJson(st.toJson());
        CHECK(back.gloss.type == GlossType::BottomGlow && back.gloss.curve == 70 && back.gloss.color == QColor("#ffeeaa"));
        CHECK(back.shine.enabled && back.shine.type == ShineType::Spot && back.shine.position == 80);
        CHECK(back.reflection.enabled && back.reflection.heightPercent == 50 && back.reflection.gap == 4);
        // Old presets without the new keys get the defaults.
        const ButtonStyle old = ButtonStyle::fromJson(QJsonObject{{"gloss", QJsonObject{{"enabled", true}}}});
        CHECK(old.gloss.enabled && old.gloss.type == GlossType::Highlight && old.gloss.color == QColor(Qt::white));
        CHECK(!old.shine.enabled && !old.reflection.enabled);

        // Reflection grows the canvas, and every frame of an animation keeps one size.
        Design plain;
        plain.start.text.text = "Go";
        plain.end = plain.start;
        Design refl = plain;
        refl.start.reflection = st.reflection;
        refl.end.reflection = st.reflection;
        const QSizeF a = frameCanvas(buildFrames(plain).first());
        const QSizeF b = frameCanvas(buildFrames(refl).first());
        CHECK(b.width() == a.width() && b.height() >= a.height() * 1.5 + 4 - 1);
        const QImage img = renderFrame(buildFrames(refl).first(), 2.0);
        CHECK(img.deviceIndependentSize() == b);
        CHECK(qAlpha(img.pixel(img.width() / 2, int(img.height() * 0.8))) > 0); // some reflection drawn

        Design anim = plain;
        anim.animation.enabled = true;
        anim.animation.frames = 5;
        anim.end.reflection = st.reflection;   // reflection on End only
        anim.end.shine = st.shine;
        const auto fr = buildFrames(anim);
        for (const Frame& f : fr)
            CHECK(frameCanvas(f) == frameCanvas(fr.first()));
        // Knob with every lighting effect still renders.
        Design knob;
        knob.type = ControlType::Knob;
        knob.start.shine = st.shine;
        knob.start.gloss = st.gloss;
        knob.start.reflection = st.reflection;
        knob.end = knob.start;
        knob.animation.frames = 3;
        for (const Frame& f : buildFrames(knob))
            CHECK(renderFrame(f, 1.0).deviceIndependentSize() == frameCanvas(f));
    }

    // ---- frames are centred on the control body
    {
        auto opaqueCentre = [](const QImage& im, auto match) {
            int x0 = im.width(), y0 = im.height(), x1 = -1, y1 = -1;
            const QImage a = im.convertToFormat(QImage::Format_ARGB32);
            for (int y = 0; y < a.height(); ++y)
                for (int x = 0; x < a.width(); ++x)
                    if (match(a.pixel(x, y))) {
                        x0 = std::min(x0, x); x1 = std::max(x1, x);
                        y0 = std::min(y0, y); y1 = std::max(y1, y);
                    }
            return QPointF((x0 + x1 + 1) / 2.0, (y0 + y1 + 1) / 2.0);
        };
        auto isRed = [](QRgb c) { return qAlpha(c) > 250 && qRed(c) > 200 && qGreen(c) < 60 && qBlue(c) < 60; };
        Design b;
        ButtonStyle& st = b.start;
        st.text.text.clear();
        st.fill.type = FillType::Solid;
        st.fill.color1 = QColor(255, 0, 0);
        st.border.enabled = false;
        st.gloss.enabled = false;
        st.emboss.enabled = false;
        st.shadow.enabled = true;
        st.shadow.offsetY = 8;
        st.shadow.offsetX = 5;
        st.led.enabled = true;
        st.led.position = LedPosition::Above;
        st.led.onColor = st.led.offColor = QColor(0, 0, 255);
        st.reflection.enabled = true;
        st.reflection.heightPercent = 50;
        b.end = st;
        const Frame f = buildFrames(b).first();
        const QImage im = renderFrame(f, 1.0);
        const QPointF body = opaqueCentre(im, isRed);
        CHECK(std::abs(body.x() - im.width() / 2.0) <= 1 && std::abs(body.y() - im.height() / 2.0) <= 1);
        CHECK(im.size() == frameCanvas(f).toSize());

        Design k;
        k.type = ControlType::Knob;
        k.start = st;
        k.start.led.enabled = false;
        k.start.reflection.enabled = false;
        k.start.shape.type = ShapeType::Ellipse;
        k.start.shape.mode = SizeMode::Fixed;
        k.start.shape.width = k.start.shape.height = 60;
        k.controls.knob.arc = false;
        k.controls.knob.grip = false;
        k.controls.knob.pointer = PointerType::None;
        k.end = k.start;
        const Frame kf = buildFrames(k).first();
        const QImage ki = renderFrame(kf, 1.0, QSizeF(200, 150));
        const QPointF kc = opaqueCentre(ki, isRed);
        CHECK(std::abs(kc.x() - ki.width() / 2.0) <= 1 && std::abs(kc.y() - ki.height() / 2.0) <= 1);
    }

    // ---- per-tick knob colours
    {
        Design k;
        k.type = ControlType::Knob;
        k.controls.knob.tickCount = 3;
        k.controls.knob.tickColorsEnabled = true;
        k.controls.knob.tickColors = {QColor(255, 0, 0), QColor(0, 255, 0), QColor(0, 0, 255)};
        const Design back = Design::fromJson(k.toJson());
        CHECK(back.controls.knob.tickColorsEnabled && back.controls.knob.tickColors.size() == 3);
        CHECK(back.controls.knob.tickColors[2] == QColor(0, 0, 255));
        CHECK(back.controls.knob.tickColorAt(5) == back.controls.knob.tickColor); // missing -> single colour
        CHECK(!Design::fromJson(Design().toJson()).controls.knob.tickColorsEnabled);
        Design plain = k;
        plain.controls.knob.tickColorsEnabled = false;
        CHECK(renderFrame(buildFrames(k).first(), 1.0) != renderFrame(buildFrames(plain).first(), 1.0));
    }

    // ---- ticks that light up with the value
    {
        KnobSettings k;
        CHECK(k.tickLit(10, 11, 1.0, 0.0)); // off by default: every tick lit
        k.tickLightUp = true;
        k.arcBipolar = false;
        CHECK(k.tickLit(3, 11, 0.3, 0.5) && !k.tickLit(6, 11, 0.6, 0.5));
        CHECK(k.tickLit(5, 11, 0.5, 0.5)); // at the value
        k.tickNearestOnly = true;
        CHECK(k.tickLit(5, 11, 0.5, 0.52) && !k.tickLit(3, 11, 0.3, 0.52));
        k.tickNearestOnly = false;
        k.arcBipolar = true;
        CHECK(k.tickLit(7, 11, 0.7, 0.8) && !k.tickLit(3, 11, 0.3, 0.8) && k.tickLit(5, 11, 0.5, 0.8));
        k.tickOffOpacity = 50;
        CHECK(std::abs(k.tickOffColorAt(0).alphaF() - 0.5) < 0.01);

        Design d;
        d.type = ControlType::Knob;
        d.controls.knob.tickLightUp = true;
        d.controls.knob.tickGlow = true;
        d.controls.knob.tickOffColor = QColor(10, 20, 30);
        d.controls.knob.tickColorsEnabled = true;
        d.controls.knob.tickOffColors = {QColor(1, 2, 3)};
        const Design back = Design::fromJson(d.toJson());
        CHECK(back.controls.knob.tickLightUp && back.controls.knob.tickGlow);
        CHECK(back.controls.knob.tickOffColor == QColor(10, 20, 30) && back.controls.knob.tickOffColors.size() == 1);
        CHECK(!Design::fromJson(Design().toJson()).controls.knob.tickLightUp);
        // The last tick changes colour once the value reaches it.
        d.animation.frames = 3;
        const QVector<Frame> fr = buildFrames(d);
        Design plain = d;
        plain.controls.knob.tickLightUp = false;
        const QVector<Frame> fp = buildFrames(plain);
        CHECK(renderFrame(fr.first(), 1.0) != renderFrame(fp.first(), 1.0)); // ticks off at the minimum
    }

    // ---- knob arc colouring
    {
        KnobSettings k;
        CHECK(k.arcColorAt(0.3) == k.arcFill);
        k.arcColoring = ArcColoring::Gradient;
        CHECK(k.arcColorAt(0) == k.arcGradStart && k.arcColorAt(1) == k.arcGradEnd);
        k.arcColoring = ArcColoring::Zones;
        CHECK(k.arcColorAt(0.1) == k.arcZoneLow && k.arcColorAt(0.7) == k.arcZoneMid && k.arcColorAt(0.95) == k.arcZoneHigh);
        k.arcColoring = ArcColoring::MatchTicks;
        k.tickCount = 3;
        k.tickColorsEnabled = true;
        k.tickColors = {QColor(255, 0, 0), QColor(0, 255, 0), QColor(0, 0, 255)};
        CHECK(k.arcColorAt(0) == QColor(255, 0, 0) && k.arcColorAt(1) == QColor(0, 0, 255));
        CHECK(k.arcColorAt(0.5) == QColor(0, 255, 0));
        k.tickColorsEnabled = false;
        CHECK(k.arcColorAt(0.5) == k.tickColor);

        Design d;
        d.type = ControlType::Knob;
        d.controls.knob.arcColoring = ArcColoring::Zones;
        d.controls.knob.arcZoneMidFrom = 40;
        d.controls.knob.arcZoneBlend = true;
        d.controls.knob.arcColorTrack = true;
        const Design back = Design::fromJson(d.toJson());
        CHECK(back.controls.knob.arcColoring == ArcColoring::Zones && back.controls.knob.arcZoneMidFrom == 40);
        CHECK(back.controls.knob.arcZoneBlend && back.controls.knob.arcColorTrack);
        CHECK(Design::fromJson(Design().toJson()).controls.knob.arcColoring == ArcColoring::Solid);
        Design solid = d;
        solid.controls.knob.arcColoring = ArcColoring::Solid;
        const QVector<Frame> fz = buildFrames(d), fs = buildFrames(solid);
        CHECK(renderFrame(fz.last(), 1.0) != renderFrame(fs.last(), 1.0));
    }

    // ---- keyframes
    {
        Design d;
        d.animation.enabled = true;
        d.animation.frames = 5; // t = 0, .25, .5, .75, 1
        d.start.fill.opacity = 0;
        d.end.fill.opacity = 0;
        ButtonStyle mid = d.start;
        mid.fill.opacity = 100;
        d.setKeyframe(0.5, mid, false);
        QVector<Frame> f = buildFrames(d);
        CHECK(std::abs(f[1].style.fill.opacity - 50) < 1e-6);   // Start -> key
        CHECK(std::abs(f[2].style.fill.opacity - 100) < 1e-6);  // on the key
        CHECK(std::abs(f[3].style.fill.opacity - 50) < 1e-6);   // key -> End
        CHECK(d.keyframeAt(0.5) == 0 && d.keyframeAt(0.25) == -1);
        // Hold: the key's style lasts until End.
        d.keyframes[0].hold = true;
        f = buildFrames(d);
        CHECK(f[3].style.fill.opacity == 100 && f[4].style.fill.opacity == 0);
        // JSON round trip; old presets have none.
        const Design back = Design::fromJson(d.toJson());
        CHECK(back.keyframes.size() == 1 && back.keyframes[0].hold && back.keyframes[0].pos == 0.5);
        CHECK(back.keyframes[0].style.fill.opacity == 100);
        CHECK(Design::fromJson(Design().toJson()).keyframes.isEmpty());
        // Frame count change: the key moves onto the nearest frame at the same proportion.
        d.animation.frames = 9; // t steps of .125
        CHECK(snapKeyframes(d, 0.5) == 0.5);
        d.animation.frames = 4; // t = 0, 1/3, 2/3, 1
        const qreal moved = snapKeyframes(d, 0.5);
        CHECK(d.keyframes.size() == 1 && (std::abs(moved - 1.0 / 3) < 1e-6 || std::abs(moved - 2.0 / 3) < 1e-6));
        CHECK(d.keyframeAt(moved) == 0);
        // Not animated: keyframes are ignored.
        d.animation.enabled = false;
        CHECK(buildFrames(d)[0].style.fill.opacity == 0);
    }

    // ---- tracing art into a shape, and image fills
    {
        QImage disc(64, 64, QImage::Format_ARGB32);
        disc.fill(Qt::transparent);
        {
            QPainter p(&disc);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::red);
            p.drawEllipse(QPointF(32, 32), 20, 20);
        }
        const TraceResult tr = traceOutline(disc);
        CHECK(tr.loops == 1 && !tr.pathData.isEmpty() && tr.pathData.trimmed().endsWith("Z"));
        CHECK(std::abs(tr.bounds.width() - 40) <= 2 && std::abs(tr.bounds.height() - 40) <= 2);
        QString perr;
        const QPainterPath traced = parseSvgPath(tr.pathData, &perr);
        CHECK(!traced.isEmpty() && perr.isEmpty());
        QImage fillTest(64, 64, QImage::Format_ARGB32);
        fillTest.fill(Qt::transparent);
        {
            QPainter p(&fillTest);
            p.fillPath(traced, Qt::black);
        }
        int area = 0;
        for (int y = 0; y < 64; ++y) for (int x = 0; x < 64; ++x) area += qAlpha(fillTest.pixel(x, y)) > 127;
        CHECK(std::abs(area - 1257) < 1257 * 0.08); // pi * 20^2

        // Sub-pixel tracing: no stair-step points on a whole-pixel grid, and specks are dropped.
        {
            QImage speck = disc.copy();
            speck.setPixel(2, 2, qRgba(255, 0, 0, 255));
            const TraceResult sp = traceOutline(speck);
            CHECK(sp.loops == 1);
            CHECK(sp.pathData.contains('C')); // fitted curves
            CHECK(!cleanEdges(speck).pixel(2, 2) || qAlpha(cleanEdges(speck).pixel(2, 2)) == 0);
        }

        // A ring: holes kept as even-odd subpaths make the area smaller.
        QImage ring = disc.copy();
        {
            QPainter p(&ring);
            p.setCompositionMode(QPainter::CompositionMode_Clear);
            p.setPen(Qt::NoPen);
            p.setBrush(Qt::black);
            p.drawEllipse(QPointF(32, 32), 8, 8);
        }
        TraceOptions holes;
        holes.keepHoles = true;
        CHECK(traceOutline(ring).loops == 1);
        CHECK(traceOutline(ring, holes).loops == 2);

        // Image fill round trip and rendering clipped to the traced shape.
        QTemporaryDir tmp;
        const QString png = tmp.filePath("fill.png");
        disc.save(png);
        ButtonStyle st;
        st.text.text.clear();
        st.shape.type = ShapeType::Custom;
        st.shape.customPath = tr.pathData;
        st.shape.mode = SizeMode::Fixed;
        st.shape.width = st.shape.height = 40;
        st.fill.type = FillType::Image;
        st.fill.imagePath = png;
        st.fill.imageFit = ImageFit::Cover;
        st.fill.imageScale = 150;
        st.fill.imageOffsetX = 3;
        const ButtonStyle back = ButtonStyle::fromJson(st.toJson());
        CHECK(back.fill.type == FillType::Image && back.fill.imagePath == png && back.fill.imageFit == ImageFit::Cover);
        CHECK(back.fill.imageScale == 150 && back.fill.imageOffsetX == 3);
        // Style effects on My Art: off by default, and the shadow margin / reflection only when on.
        {
            Design art;
            art.controls.art.enabled = true;
            art.controls.art.image = png;
            art.start.shadow.enabled = true;
            art.start.shadow.blur = 6;
            art.start.shadow.offsetY = 4;
            art.start.reflection.enabled = true;
            art.start.gloss.enabled = true;
            art.start.text.text = "OK";
            art.end = art.start;
            const Design loaded = Design::fromJson(Design().toJson());
            CHECK(!loaded.controls.art.fxShadows && !loaded.controls.art.fxGloss && !loaded.controls.art.fxShine &&
                  !loaded.controls.art.fxReflection && !loaded.controls.art.fxLabel);
            const QSizeF plainSize = frameCanvas(buildFrames(art).first());
            CHECK(plainSize.height() < 64 + 20); // no shadow margin, no reflection
            Design on = art;
            on.controls.art.fxShadows = on.controls.art.fxReflection = on.controls.art.fxGloss = true;
            on.controls.art.fxLabel = true;
            const Design rt = Design::fromJson(on.toJson());
            CHECK(rt.controls.art.fxShadows && rt.controls.art.fxReflection && rt.controls.art.fxLabel);
            const QSizeF fxSize = frameCanvas(buildFrames(on).first());
            CHECK(fxSize.width() > plainSize.width() && fxSize.height() > plainSize.height() * 1.3);
            for (const Frame& f : buildFrames(on))
                CHECK(renderFrame(f, 2.0).deviceIndependentSize() == fxSize);
            // Each effect, ticked on its own, changes the rendered art.
            Design base = art;
            base.start.shine.enabled = true;
            base.end = base.start;
            const QImage plainImg = renderFrame(buildFrames(base).first(), 1.0);
            for (int k = 0; k < 5; ++k) {
                Design one = base;
                ArtSettings& f = one.controls.art;
                (k == 0 ? f.fxShadows : k == 1 ? f.fxGloss : k == 2 ? f.fxShine : k == 3 ? f.fxReflection : f.fxLabel) = true;
                const QImage img = renderFrame(buildFrames(one).first(), 1.0);
                CHECK(img.size() != plainImg.size() || img != plainImg);
            }
            for (ControlType t : {ControlType::Knob, ControlType::Fader, ControlType::Meter}) {
                Design c = on;
                c.type = t;
                c.animation.frames = 3;
                for (const Frame& f : buildFrames(c))
                    CHECK(renderFrame(f, 1.0).deviceIndependentSize() == frameCanvas(f));
            }
        }

        const QImage drawn = ButtonRenderer::render(st, ButtonState::Normal, 1.0);
        const QRectF body = ButtonRenderer::layout(st).buttonRect;
        CHECK(qRed(drawn.pixel(int(body.center().x()), int(body.center().y()))) > 150);
        CHECK(qAlpha(drawn.pixel(int(body.left()) + 1, int(body.top()) + 1)) < 60); // corner outside the disc
    }

    // ---- selections on a synthetic 40x30 frame: transparent, a red 10x10 square at (5,5),
    // a blue 8x8 square at (25,10) and a lighter-red pixel inside the red square.
    QImage img(40, 30, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    for (int y = 5; y < 15; ++y) for (int x = 5; x < 15; ++x) img.setPixel(x, y, qRgba(220, 30, 30, 255));
    for (int y = 10; y < 18; ++y) for (int x = 25; x < 33; ++x) img.setPixel(x, y, qRgba(30, 60, 220, 255));
    img.setPixel(9, 9, qRgba(240, 40, 40, 255));
    auto count = [](const QImage& m) { int n = 0; for (int y = 0; y < m.height(); ++y) for (int x = 0; x < m.width(); ++x) n += m.constScanLine(y)[x] >= 128 ? 1 : 0; return n; };

    // Flood fill: tolerance decides whether the lighter pixel joins.
    CHECK(count(sel::smartSelect(img, {6, 6}, 0)) == 99);
    CHECK(count(sel::smartSelect(img, {6, 6}, 32)) == 100);
    CHECK(count(sel::smartSelect(img, {0, 0}, 0)) == 40 * 30 - 100 - 64); // the background
    // Not contiguous: same colour anywhere (here equal to contiguous, nothing else is red).
    CHECK(count(sel::smartSelect(img, {6, 6}, 32, false)) == 100);

    // Opaque object under the click, and near-miss clicks snap to the nearest object.
    CHECK(sel::bounds(sel::objectAt(img, {28, 12})) == QRect(25, 10, 8, 8));
    CHECK(sel::bounds(sel::objectAt(img, {3, 3})) == QRect(5, 5, 10, 10));
    CHECK(sel::isEmpty(sel::objectAt(img, {20, 28})));

    // Combine, invert, grow and shrink.
    QImage both = sel::combine(sel::objectAt(img, {6, 6}), sel::objectAt(img, {28, 12}), sel::Combine::Add);
    CHECK(count(both) == 164);
    CHECK(count(sel::combine(both, sel::objectAt(img, {6, 6}), sel::Combine::Subtract)) == 64);
    CHECK(count(sel::invert(both)) == 40 * 30 - 164);
    CHECK(sel::bounds(sel::grow(sel::objectAt(img, {6, 6}), 2)) == QRect(3, 3, 14, 14));
    CHECK(sel::bounds(sel::grow(sel::objectAt(img, {6, 6}), -2)) == QRect(7, 7, 6, 6));

    // Region and extraction.
    CHECK(count(sel::rectMask(img.size(), QRect(2, 2, 6, 4))) == 24);
    const QImage cut = sel::extract(img, sel::objectAt(img, {28, 12}), true, 3);
    CHECK(cut.size() == QSize(14, 14));
    CHECK(qAlpha(cut.pixel(0, 0)) == 0 && qBlue(cut.pixel(5, 5)) == 220 && qAlpha(cut.pixel(5, 5)) == 255);
    CHECK(sel::extract(img, sel::emptyMask(img.size())).isNull());

    // Magnetic edges: snapping finds the square's outline and the path follows it.
    const sel::EdgeMap edges(img);
    const QPoint snapped = edges.snap({10, 2}, 4); // above the red square's top edge (y = 5)
    CHECK(snapped.y() >= 3 && snapped.y() <= 6);
    CHECK(edges.edgeStrength(snapped) > 0.5f);
    const QVector<QPoint> path = edges.path({5, 4}, {14, 4});
    CHECK(!path.isEmpty() && path.first() == QPoint(5, 4) && path.last() == QPoint(14, 4));
    bool hugs = true;
    for (const QPoint& pt : path) hugs = hugs && edges.edgeStrength(pt) > 0.3f;
    CHECK(hugs);
    // A closed lasso round the square selects it.
    QPolygonF loop;
    for (const auto& [a, b] : {std::pair{QPoint(5, 5), QPoint(14, 5)}, {QPoint(14, 5), QPoint(14, 14)},
                               {QPoint(14, 14), QPoint(5, 14)}, {QPoint(5, 14), QPoint(5, 5)}})
        for (const QPoint& pt : edges.path(a, b)) loop << QPointF(pt);
    const QRect lb = sel::bounds(sel::polygonMask(img.size(), loop));
    CHECK(std::abs(lb.left() - 5) <= 1 && std::abs(lb.right() - 14) <= 1 && std::abs(lb.top() - 5) <= 1 && std::abs(lb.bottom() - 14) <= 1);

    // Knob tick labels survive saving and loading, and labels without tick lines widen the canvas.
    {
        ControlSettings cs;
        cs.knob.labels = FaderLabels::EachTick;
        cs.knob.ticks = false;
        cs.knob.tickLabels = {QStringLiteral("lo"), QString(), QStringLiteral("hi")};
        cs.knob.labelTickColors = true;
        const ControlSettings back = ControlSettings::fromJson(cs.toJson());
        CHECK(back.knob.labels == FaderLabels::EachTick && !back.knob.ticks);
        CHECK(back.knob.tickLabels == cs.knob.tickLabels && back.knob.labelTickColors);
        CHECK(back.knob.labelAt(0, 11) == QLatin1String("lo") && back.knob.labelAt(1, 11) == QLatin1String("1"));
        ButtonStyle st;
        ControlSettings plain = cs;
        plain.knob.labels = FaderLabels::None;
        CHECK(controlCanvas(ControlKind::Knob, st, cs).width() > controlCanvas(ControlKind::Knob, st, plain).width());
    }

    // Option strips: one frame per option (plus pressed and "none" frames), all one size,
    // saved and loaded with the design.
    {
        Design d;
        d.type = ControlType::Strip;
        d.start.shape.mode = SizeMode::Fixed;
        d.start.shape.width = 40;
        d.start.shape.height = 30;
        d.start.led.enabled = true;
        d.end = d.start;
        d.controls.strip.count = 3;
        d.controls.strip.labels = {QStringLiteral("A"), QString(), QStringLiteral("C")};
        QVector<Frame> frames = buildFrames(d);
        CHECK(frames.size() == 3 && frames[1].option == 1 && frames[1].name == QLatin1String("option-02"));
        d.animation.includePressed = true;
        d.controls.strip.noneFrame = true;
        frames = buildFrames(d);
        CHECK(frames.size() == 4 + 3);
        CHECK(frames.first().option == -1 && frames.last().state == ButtonState::Pressed);
        const QSizeF size = frameCanvas(frames.first());
        bool same = true;
        for (const Frame& f : frames)
            same = same && frameCanvas(f) == size;
        CHECK(same);
        CHECK(renderFrame(frames[2], 2.0).size() == QSize(int(std::ceil(size.width() * 2)), int(std::ceil(size.height() * 2))));
        // LEDs come from the styles: the selected button's from End, the others' from Start.
        const StripSettings& st = d.controls.strip;
        {
            ButtonStyle lit = d.end, unlit = d.start;
            lit.led.level = 100;
            unlit.led.level = 0;
            CHECK(stripButtonStyle(unlit, lit, st, 1, true).led.level == 100);
            CHECK(stripButtonStyle(unlit, lit, st, 0, false).led.level == 0);
        }
        CHECK(stripButtonStyle(d.start, d.end, st, 1, false).text.text == QLatin1String("2"));
        // No labels.
        StripSettings bare = st;
        bare.labelPlace = StripLabelPlace::None;
        CHECK(stripButtonStyle(d.start, d.end, bare, 0, false).text.text.isEmpty());
        // An older strip file (with its own LED settings) keeps its look in the styles.
        {
            QJsonObject old = d.toJson();
            QJsonObject ctl = old.value("controls").toObject();
            QJsonObject so = ctl.value("strip").toObject();
            so.remove("ledFromStyle");
            so.insert("ledCentre", true);
            ctl.insert("strip", so);
            old.insert("controls", ctl);
            const Design conv = Design::fromJson(old);
            CHECK(conv.start.led.level == 0 && conv.end.led.level == 100);
            CHECK(conv.end.led.position == LedPosition::Centre && conv.controls.strip.labelPlace == StripLabelPlace::None);
            const Design again = Design::fromJson(conv.toJson()); // new files are left alone
            CHECK(again.end.led.level == conv.end.led.level && again.start.led.level == conv.start.led.level);
        }
        // Each option's own off and on colours, for the button fill and the LED.
        StripSettings oc = st;
        oc.optionColorsEnabled = true;
        oc.unselectedColors = {QColor("#ff0000"), QColor("#00ff00")};
        oc.selectedColors = {QColor("#0000ff"), QColor("#ffff00")};
        CHECK(stripButtonStyle(d.start, d.end, oc, 1, false).fill.color1 == QColor("#00ff00"));
        CHECK(stripButtonStyle(d.start, d.end, oc, 1, true).fill.color1 == QColor("#ffff00"));
        CHECK(stripButtonStyle(d.start, d.end, oc, 2, false).fill.color1 == d.start.fill.color1); // no entry
        ControlSettings ocs;
        ocs.strip = oc;
        const ControlSettings ocBack = ControlSettings::fromJson(ocs.toJson());
        CHECK(ocBack.strip.unselectedColors == oc.unselectedColors && ocBack.strip.selectedColors == oc.selectedColors);
        // A vertical strip is taller than wide; a horizontal one wider than tall.
        Design v = d;
        v.controls.strip.orientation = FaderOrientation::Vertical;
        const QSizeF vs = frameCanvas(buildFrames(v).first());
        CHECK(vs.height() > vs.width() && size.width() > size.height());
        const Design back = Design::fromJson(d.toJson());
        CHECK(back.type == ControlType::Strip && back.controls.strip.count == 3);
        CHECK(back.controls.strip.labels == st.labels && back.controls.strip.noneFrame);
        CHECK(buildFrames(back).size() == frames.size());
        // Strips export as pure vector SVG.
        QTemporaryDir tmp;
        const QString file = tmp.filePath("strip.svg");
        CHECK(writeSvgSheet(frames, SheetOptions{}, file));
        QFile svg(file);
        CHECK(svg.open(QIODevice::ReadOnly) && !svg.readAll().contains("<image"));
    }

    // An LED stacked above the label fits inside a small fixed button.
    {
        ButtonStyle s;
        s.shape.mode = SizeMode::Fixed;
        s.shape.width = 60;
        s.shape.height = 30;
        s.text.text = QStringLiteral("Go");
        s.led.enabled = true;
        s.led.position = LedPosition::InsideTop;
        s.led.width = s.led.height = 40;
        const LedStyle led = ButtonRenderer::fittedLed(s);
        CHECK(led.height < 30);
        ButtonStyle r = ButtonStyle::fromJson(s.toJson());
        CHECK(r.led.position == LedPosition::InsideTop);
        s.led.position = LedPosition::Centre;
        CHECK(ButtonStyle::fromJson(s.toJson()).led.position == LedPosition::Centre);
    }

    // Vector SVG sheet: a plain button is all shapes (clips flattened, no embedded images),
    // two frames side by side.
    {
        QTemporaryDir tmp;
        Design d;
        d.start.text.text = QStringLiteral("Go");
        d.start.border.enabled = true;
        d.start.gloss.enabled = true;
        d.end = d.start;
        const QVector<Frame> frames = buildFrames(d);
        const QString file = tmp.filePath("sheet.svg");
        CHECK(writeSvgSheet(frames, SheetOptions{}, file));
        QFile f(file);
        CHECK(f.open(QIODevice::ReadOnly));
        const QString svg = QString::fromUtf8(f.readAll());
        CHECK(svg.contains(QLatin1String("<path")));
        CHECK(!svg.contains(QLatin1String("<image")));
        CHECK(!svg.contains(QLatin1String("clipPath")));
        const SheetGrid grid = sheetGrid(frames, SheetOptions{});
        CHECK(grid.columns == frames.size() && grid.rows == 1);
    }

    std::printf(failures ? "%d failure(s)\n" : "All core tests passed\n", failures);
    return failures ? 1 : 0;
}
