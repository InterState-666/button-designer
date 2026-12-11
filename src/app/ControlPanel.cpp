#include "ControlPanel.h"

#include "TickColorsDialog.h"

#include <QLabel>
#include <QPushButton>

#include <QFormLayout>

using namespace bd;

ControlPanel::ControlPanel(QWidget* parent) : BoundPanel(parent)
{
    connect(this, &BoundPanel::edited, this, &ControlPanel::settingsChanged);
    buildKnob();
    buildFader();
    buildMeter();
    finishBuild();
    setSettings(m_settings, m_type);
}

void ControlPanel::setSettings(const ControlSettings& s, ControlType type)
{
    m_settings = s;
    m_type = type;
    syncAll();
}

void ControlPanel::buildKnob()
{
    auto knob = [this] { return m_type == ControlType::Knob; };
    KnobSettings& k = m_settings.knob;

    QFormLayout* f = addSection(tr("Knob"));
    addNumber(f, tr("Sweep"), &k.sweep, 10, 360, tr("°"));
    addChoice<PointerType>(f, tr("Pointer"), &k.pointer,
                           {{tr("Line"), PointerType::Line}, {tr("Dot"), PointerType::Dot},
                            {tr("Notch"), PointerType::Notch}, {tr("Triangle"), PointerType::Triangle},
                            {tr("None"), PointerType::None}});
    QWidget* pc = addColor(f, tr("Pointer color"), &k.pointerColor);
    QWidget* pl = addNumber(f, tr("Pointer length"), &k.pointerLength, 1, 100, tr(" % of radius"));
    QWidget* pw = addNumber(f, tr("Pointer width"), &k.pointerWidth, 0.5, 40, tr(" px"), 1);
    QWidget* pi = addNumber(f, tr("Pointer inset"), &k.pointerInset, 0, 90, tr(" % of radius"));
    for (QWidget* w : {pc, pl, pw, pi})
        showRowIf(f, w, [&k] { return k.pointer != PointerType::None; });
    showRowIf(f, pl, [&k] { return k.pointer == PointerType::Line || k.pointer == PointerType::Notch; });
    QWidget* rb = addCheck(f, tr("Turn the whole knob (label stays still)"), &k.rotateBody);
    rb->setToolTip(tr("The body's fill, border, grip and your art turn with the value. Shadows, gloss, "
                      "emboss and the label stay fixed."));
    showSectionIf(f, knob);

    QFormLayout* gr = addSection(tr("Grip Ridges"), &k.grip);
    addInt(gr, tr("Count"), &k.gripCount, 1, 360);
    addNumber(gr, tr("Depth"), &k.gripDepth, 0.5, 100, tr(" px"), 1);
    addNumber(gr, tr("Width"), &k.gripWidth, 0.25, 20, tr(" px"), 2);
    addColor(gr, tr("Color"), &k.gripColor);
    showSectionIf(gr, [this] { return m_type == ControlType::Knob && !m_settings.art.enabled; });

    QFormLayout* a = addSection(tr("Value Arc"), &k.arc);
    addNumber(a, tr("Width"), &k.arcWidth, 1, 40, tr(" px"), 1);
    addNumber(a, tr("Gap from body"), &k.arcGap, 0, 60, tr(" px"), 1);
    addColor(a, tr("Track color"), &k.arcTrack);
    addColor(a, tr("Fill color"), &k.arcFill);
    addCheck(a, tr("Bipolar (fill from the centre)"), &k.arcBipolar);
    addCheck(a, tr("Glow"), &k.arcGlow);
    addChoice<ArcColoring>(a, tr("Fill colouring"), &k.arcColoring,
                           {{tr("Solid (fill color)"), ArcColoring::Solid},
                            {tr("Gradient along the arc"), ArcColoring::Gradient},
                            {tr("Zones (low / mid / high)"), ArcColoring::Zones},
                            {tr("Match tick colours"), ArcColoring::MatchTicks}});
    auto is = [&k](ArcColoring c) { return [&k, c] { return k.arc && k.arcColoring == c; }; };
    showRowIf(a, addColor(a, tr("Start color"), &k.arcGradStart), is(ArcColoring::Gradient));
    QWidget* useMid = addCheck(a, tr("Middle color"), &k.arcGradUseMid);
    showRowIf(a, useMid, is(ArcColoring::Gradient));
    showRowIf(a, addColor(a, tr("Middle"), &k.arcGradMid),
              [&k] { return k.arcColoring == ArcColoring::Gradient && k.arcGradUseMid; });
    showRowIf(a, addColor(a, tr("End color"), &k.arcGradEnd), is(ArcColoring::Gradient));
    showRowIf(a, addColor(a, tr("Low"), &k.arcZoneLow), is(ArcColoring::Zones));
    showRowIf(a, addNumber(a, tr("Mid from"), &k.arcZoneMidFrom, 0, 100, tr(" %")), is(ArcColoring::Zones));
    showRowIf(a, addColor(a, tr("Mid"), &k.arcZoneMid), is(ArcColoring::Zones));
    showRowIf(a, addNumber(a, tr("High from"), &k.arcZoneHighFrom, 0, 100, tr(" %")), is(ArcColoring::Zones));
    showRowIf(a, addColor(a, tr("High"), &k.arcZoneHigh), is(ArcColoring::Zones));
    showRowIf(a, addCheck(a, tr("Blend zone edges"), &k.arcZoneBlend), is(ArcColoring::Zones));
    auto* matchHelp = new QLabel(tr("Uses the colours from Knob Ticks > Individual Tick Colours (or the single tick "
                                    "colour when those are off), blended between ticks."));
    matchHelp->setWordWrap(true);
    a->addRow(matchHelp);
    showRowIf(a, matchHelp, is(ArcColoring::MatchTicks));
    auto notSolid = [&k] { return k.arcColoring != ArcColoring::Solid; };
    showRowIf(a, addCheck(a, tr("Colour the track too"), &k.arcColorTrack), notSolid);
    showRowIf(a, addNumber(a, tr("Track opacity"), &k.arcTrackOpacity, 0, 100, tr(" %")),
              [&k] { return k.arcColoring != ArcColoring::Solid && k.arcColorTrack; });
    showSectionIf(a, knob);

    QFormLayout* t = addSection(tr("Knob Ticks"), &k.ticks);
    addInt(t, tr("Count"), &k.tickCount, 1, 101);
    addNumber(t, tr("Length"), &k.tickLength, 1, 60, tr(" px"), 1);
    addNumber(t, tr("Width"), &k.tickWidth, 0.5, 10, tr(" px"), 1);
    addNumber(t, tr("Gap"), &k.tickGap, 0, 60, tr(" px"), 1);
    addColor(t, tr("Color"), &k.tickColor);
    addCheck(t, tr("Light up ticks with the value"), &k.tickLightUp);
    auto lit = [&k] { return k.ticks && k.tickLightUp; };
    showRowIf(t, addCheck(t, tr("Only the tick at the value"), &k.tickNearestOnly), lit);
    showRowIf(t, addColor(t, tr("Off color"), &k.tickOffColor), lit);
    showRowIf(t, addNumber(t, tr("Off opacity"), &k.tickOffOpacity, 0, 100, tr(" %")), lit);
    showRowIf(t, addCheck(t, tr("Glow on lit ticks"), &k.tickGlow), lit);
    addCheck(t, tr("Use individual tick colours"), &k.tickColorsEnabled);
    auto* perTick = new QPushButton(tr("Individual Tick Colours…"));
    perTick->setToolTip(tr("Open a window to give every tick its own colour"));
    t->addRow(QString(), perTick);
    connect(perTick, &QPushButton::clicked, this, [this] {
        KnobSettings& kk = m_settings.knob;
        auto* dlg = new TickColorsDialog(kk, this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        connect(dlg, &TickColorsDialog::colorsChanged, this,
                [this](const QVector<QColor>& colors, const QVector<QColor>& offColors) {
            m_settings.knob.tickColors = colors;
            m_settings.knob.tickOffColors = offColors;
            m_settings.knob.tickColorsEnabled = true; // using the window turns the option on
            syncAll();
            onEdited();
        });
        dlg->show(); // a pop-out window: the preview updates while it is open
    });
    showSectionIf(t, knob);
}

void ControlPanel::buildFader()
{
    auto fader = [this] { return m_type == ControlType::Fader || m_type == ControlType::Slider; };
    FaderSettings& fs = m_settings.fader;

    QFormLayout* f = addSection(tr("Track"));
    addNumber(f, tr("Length"), &fs.length, 20, 4000, tr(" px"));
    addNumber(f, tr("Thickness"), &fs.trackThickness, 1, 100, tr(" px"), 1);
    addColor(f, tr("Color"), &fs.trackColor);
    addColor(f, tr("Edge"), &fs.trackEdge);
    addNumber(f, tr("End margin"), &fs.endMargin, 0, 500, tr(" px"));
    QWidget* fill = addCheck(f, tr("Fill up to the cap"), &fs.fill);
    QWidget* fc = addColor(f, tr("Fill color"), &fs.fillColor);
    Q_UNUSED(fill);
    showRowIf(f, fc, [&fs] { return fs.fill; });
    QWidget* cl = addCheck(f, tr("Line across the cap"), &fs.capLine);
    Q_UNUSED(cl);
    QWidget* clc = addColor(f, tr("Cap line color"), &fs.capLineColor);
    showRowIf(f, clc, [&fs] { return fs.capLine; });
    showSectionIf(f, fader);

    QFormLayout* t = addSection(tr("Track Ticks"), &fs.ticks);
    addInt(t, tr("Count"), &fs.tickCount, 1, 101);
    addNumber(t, tr("Length"), &fs.tickLength, 1, 60, tr(" px"), 1);
    addNumber(t, tr("Gap"), &fs.tickGap, 0, 60, tr(" px"), 1);
    addColor(t, tr("Color"), &fs.tickColor);
    showSectionIf(t, fader);
}

void ControlPanel::buildMeter()
{
    auto meter = [this] { return m_type == ControlType::Meter; };
    MeterSettings& m = m_settings.meter;

    QFormLayout* f = addSection(tr("Meter"));
    addChoice<MeterDirection>(f, tr("Fills"), &m.direction,
                              {{tr("Upwards"), MeterDirection::Up}, {tr("Downwards"), MeterDirection::Down},
                               {tr("Rightwards"), MeterDirection::Right}, {tr("Leftwards"), MeterDirection::Left}});
    addNumber(f, tr("Length"), &m.length, 10, 4000, tr(" px"));
    addNumber(f, tr("Thickness"), &m.thickness, 1, 400, tr(" px"));
    addInt(f, tr("Segments"), &m.segments, 1, 200);
    addNumber(f, tr("Gap"), &m.gap, 0, 50, tr(" px"), 1);
    addNumber(f, tr("Segment rounding"), &m.segmentRadius, 0, 50, tr(" px"), 1);
    addCheck(f, tr("Whole segments only (stepped)"), &m.stepped);
    addCheck(f, tr("Glow"), &m.glow);
    showSectionIf(f, meter);

    QFormLayout* z = addSection(tr("Meter Colors"));
    addColor(z, tr("Low"), &m.lowColor);
    addColor(z, tr("Mid"), &m.midColor);
    addColor(z, tr("High"), &m.highColor);
    addNumber(z, tr("Mid starts at"), &m.midFrom, 0, 100, tr(" %"));
    addNumber(z, tr("High starts at"), &m.highFrom, 0, 100, tr(" %"));
    addNumber(z, tr("Unlit opacity"), &m.offOpacity, 0, 100, tr(" %"));
    showSectionIf(z, meter);

    QFormLayout* h = addSection(tr("Housing (styled in the Style tab)"), &m.housing);
    addNumber(h, tr("Padding"), &m.housingPadding, 0, 100, tr(" px"));
    showSectionIf(h, meter);
}
