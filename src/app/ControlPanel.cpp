#include "ControlPanel.h"

#include "TickColorsDialog.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include <QFormLayout>

using namespace bd;

ControlPanel::ControlPanel(QWidget* parent) : BoundPanel(parent)
{
    connect(this, &BoundPanel::edited, this, &ControlPanel::settingsChanged);
    buildKnob();
    buildFader();
    buildMeter();
    buildStrip();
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

    QFormLayout* t = addSection(tr("Knob Ticks"));
    addInt(t, tr("Count"), &k.tickCount, 1, 101);
    addCheck(t, tr("Show tick lines"), &k.ticks);
    auto lines = [&k] { return k.ticks; };
    showRowIf(t, addNumber(t, tr("Length"), &k.tickLength, 1, 60, tr(" px"), 1), lines);
    showRowIf(t, addNumber(t, tr("Width"), &k.tickWidth, 0.5, 10, tr(" px"), 1), lines);
    showRowIf(t, addNumber(t, tr("Gap"), &k.tickGap, 0, 60, tr(" px"), 1), lines);
    addColor(t, tr("Color"), &k.tickColor);
    addCheck(t, tr("Light up ticks with the value"), &k.tickLightUp);
    auto lit = [&k] { return k.tickLightUp; };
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
        auto* dlg = new TickColorsDialog(TickColorsDialog::knobSpec(kk), this);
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

    QFormLayout* lb = addSection(tr("Tick Labels"));
    addChoice<FaderLabels>(lb, tr("Labels"), &k.labels,
                           {{tr("None"), FaderLabels::None}, {tr("At every tick"), FaderLabels::EachTick},
                            {tr("At each end"), FaderLabels::Ends}});
    auto labelled = [&k] { return k.labels != FaderLabels::None; };
    showRowIf(lb, addNumber(lb, tr("Numbers from"), &k.labelFrom, -1e6, 1e6, QString(), 2), labelled);
    showRowIf(lb, addNumber(lb, tr("Numbers to"), &k.labelTo, -1e6, 1e6, QString(), 2), labelled);
    showRowIf(lb, addInt(lb, tr("Decimal places"), &k.labelDecimals, 0, 6), labelled);
    showRowIf(lb, addNumber(lb, tr("Text size"), &k.labelSize, 4, 200, tr(" px"), 1), labelled);
    showRowIf(lb, addColor(lb, tr("Colour"), &k.labelColor), labelled);
    showRowIf(lb, addCheck(lb, tr("Bold"), &k.labelBold), labelled);
    showRowIf(lb, addNumber(lb, tr("Gap"), &k.labelGap, 0, 100, tr(" px"), 1), labelled);
    showRowIf(lb, addCheck(lb, tr("In the tick colours"), &k.labelTickColors), labelled);
    auto* editLabels = new QPushButton(tr("Edit Labels…"));
    editLabels->setToolTip(tr("Type each label; leave one empty for its number"));
    lb->addRow(QString(), editLabels);
    showRowIf(lb, editLabels, labelled);
    connect(editLabels, &QPushButton::clicked, this, [this] { editTickLabels(true); });
    auto* lbNote = new QLabel(tr("Labels sit at the tick positions, so they work with the tick lines turned off "
                                 "(Knob Ticks > Show tick lines). The tick count sets how many there are."));
    lbNote->setWordWrap(true);
    lbNote->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    lb->addRow(lbNote);
    showRowIf(lb, lbNote, labelled);
    showSectionIf(lb, knob);
}

void ControlPanel::buildFader()
{
    auto fader = [this] { return m_type == ControlType::Fader || m_type == ControlType::Slider; };
    auto vertical = [this] { return m_type == ControlType::Fader; };
    FaderSettings& fs = m_settings.fader;

    QFormLayout* f = addSection(tr("Track"));
    addNumber(f, tr("Length"), &fs.length, 20, 4000, tr(" px"));
    addNumber(f, tr("Thickness"), &fs.trackThickness, 1, 100, tr(" px"), 1);
    addColor(f, tr("Color"), &fs.trackColor);
    addColor(f, tr("Edge"), &fs.trackEdge);
    addNumber(f, tr("End margin"), &fs.endMargin, 0, 500, tr(" px"));
    addCheck(f, tr("Fill up to the cap"), &fs.fill);
    QWidget* fc = addColor(f, tr("Fill color"), &fs.fillColor);
    showRowIf(f, fc, [&fs] { return fs.fill; });
    showSectionIf(f, fader);

    // Indicator on the cap, always at its middle.
    QFormLayout* ind = addSection(tr("Cap Indicator"));
    addChoice<PointerType>(ind, tr("Indicator"), &fs.capPointer,
                           {{tr("Line across the cap"), PointerType::Line}, {tr("Dot"), PointerType::Dot},
                            {tr("Notch"), PointerType::Notch}, {tr("Triangles (to the ticks)"), PointerType::Triangle},
                            {tr("None"), PointerType::None}});
    auto hasPointer = [&fs] { return fs.capPointer != PointerType::None; };
    showRowIf(ind, addColor(ind, tr("Color"), &fs.capLineColor), hasPointer);
    showRowIf(ind, addNumber(ind, tr("Length"), &fs.capPointerLength, 1, 100, tr(" % of the cap")),
              [&fs] { return fs.capPointer != PointerType::None && fs.capPointer != PointerType::Dot; });
    showRowIf(ind, addNumber(ind, tr("Width"), &fs.capPointerWidth, 0.5, 40, tr(" px"), 1), hasPointer);
    auto* indNote = new QLabel(tr("Drawn at the middle of the cap. Not drawn on your own cap art."));
    indNote->setWordWrap(true);
    ind->addRow(indNote);
    showSectionIf(ind, fader);

    // The cap's colour at each tick step.
    QFormLayout* cc = addSection(tr("Cap Colour at Each Tick"), &fs.capStepColors);
    addCheck(cc, tr("Blend between steps"), &fs.capStepBlend);
    auto* capColours = new QPushButton(tr("Cap Colours…"));
    capColours->setToolTip(tr("Choose the cap's colour at every tick"));
    cc->addRow(QString(), capColours);
    auto* ccNote = new QLabel(tr("Sets the fill's first colour in the Style tab; gradients keep their shading."));
    ccNote->setWordWrap(true);
    cc->addRow(ccNote);
    connect(capColours, &QPushButton::clicked, this, [this] {
        const FaderSettings& ff = m_settings.fader;
        TickColorsDialog::Spec spec;
        spec.title = tr("Cap Colour at Each Tick");
        spec.count = std::max(1, ff.tickCount);
        spec.color = m_capBaseColor;
        spec.colors = ff.capColors;
        spec.withOff = false;
        spec.litHeader = tr("Cap colour");
        spec.whereHeader = tr("Label");
        spec.where = [ff](int i) { return ff.labelAt(i, std::max(1, ff.tickCount)); };
        auto* dlg = new TickColorsDialog(spec, this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        connect(dlg, &TickColorsDialog::colorsChanged, this, [this](const QVector<QColor>& colors, const QVector<QColor>&) {
            m_settings.fader.capColors = colors;
            m_settings.fader.capStepColors = true;
            syncAll();
            onEdited();
        });
        dlg->show();
    });
    showSectionIf(cc, [this, fader] { return fader() && !m_settings.art.enabled; });

    // A light set into the cap.
    LedStyle& led = fs.capLed;
    QFormLayout* cl = addSection(tr("Cap Light"), &led.enabled);
    addChoice<CapLedMode>(cl, tr("Lights"), &fs.capLedMode,
                          {{tr("With the value (off at 0, full at the top)"), CapLedMode::WithValue},
                           {tr("Steady"), CapLedMode::Steady},
                           {tr("In the colour of the tick at the value"), CapLedMode::TickColor}});
    showRowIf(cl, addNumber(cl, tr("Brightness"), &led.level, 0, 100, tr(" %")),
              [&fs] { return fs.capLedMode == CapLedMode::Steady; });
    addChoice<LedShape>(cl, tr("Shape"), &led.shape,
                        {{tr("Circle"), LedShape::Circle},     {tr("Square"), LedShape::Square},
                         {tr("Bar"), LedShape::Bar},           {tr("Diamond"), LedShape::Diamond},
                         {tr("Triangle"), LedShape::Triangle}, {tr("Pentagon"), LedShape::Pentagon},
                         {tr("Hexagon"), LedShape::Hexagon},   {tr("Octagon"), LedShape::Octagon},
                         {tr("Star"), LedShape::Star}});
    addNumber(cl, tr("Width"), &led.width, 2, 200, tr(" px"), 1);
    addNumber(cl, tr("Height"), &led.height, 2, 200, tr(" px"), 1);
    showRowIf(cl, addNumber(cl, tr("Corner rounding"), &led.radius, 0, 100, tr(" px"), 1),
              [&led] { return led.shape != LedShape::Circle && led.shape != LedShape::Diamond; });
    showRowIf(cl, addColor(cl, tr("On colour"), &led.onColor),
              [&fs] { return fs.capLedMode != CapLedMode::TickColor; });
    addColor(cl, tr("Off colour"), &led.offColor);
    addCheck(cl, tr("Notch (recessed hole)"), &led.notch);
    auto notch = [&led] { return led.notch; };
    showRowIf(cl, addNumber(cl, tr("Notch size"), &led.notchSize, 0, 20, tr(" px"), 1), notch);
    showRowIf(cl, addChoice<LedNotchShape>(
                      cl, tr("Notch shape"), &led.notchShape,
                      {{tr("Same as the light"), LedNotchShape::SameAsLed}, {tr("Circle"), LedNotchShape::Circle},
                       {tr("Square"), LedNotchShape::Square},               {tr("Bar"), LedNotchShape::Bar},
                       {tr("Diamond"), LedNotchShape::Diamond},             {tr("Triangle"), LedNotchShape::Triangle},
                       {tr("Pentagon"), LedNotchShape::Pentagon},           {tr("Hexagon"), LedNotchShape::Hexagon},
                       {tr("Octagon"), LedNotchShape::Octagon},             {tr("Star"), LedNotchShape::Star}}),
              notch);
    showRowIf(cl, addColor(cl, tr("Notch colour"), &led.notchColor), notch);
    addCheck(cl, tr("Glow when lit"), &led.glow);
    showRowIf(cl, addNumber(cl, tr("Glow intensity"), &led.glowIntensity, 0, 100, tr(" %")), [&led] { return led.glow; });
    showRowIf(cl, addNumber(cl, tr("Glow size"), &led.glowSize, 0, 60, tr(" px"), 1), [&led] { return led.glow; });
    showSectionIf(cl, [this, fader] { return fader() && !m_settings.art.enabled; });

    QFormLayout* t = addSection(tr("Track Ticks"));
    addInt(t, tr("Count"), &fs.tickCount, 1, 101);
    addCheck(t, tr("Show tick lines"), &fs.ticks);
    auto lines = [&fs] { return fs.ticks; };
    showRowIf(t, addNumber(t, tr("Length"), &fs.tickLength, 1, 60, tr(" px"), 1), lines);
    showRowIf(t, addNumber(t, tr("Width"), &fs.tickWidth, 0.5, 10, tr(" px"), 1), lines);
    showRowIf(t, addNumber(t, tr("Gap"), &fs.tickGap, 0, 60, tr(" px"), 1), lines);
    QWidget* sides = addChoice<TickSides>(t, tr("Sides"), &fs.tickSides,
                                          {{tr("Both sides"), TickSides::Both}, {tr("First side"), TickSides::First},
                                           {tr("Second side"), TickSides::Second}});
    showRowIf(t, sides, lines);
    addColor(t, tr("Color"), &fs.tickColor);
    addCheck(t, tr("Light up ticks with the value"), &fs.tickLightUp);
    auto lit = [&fs] { return fs.tickLightUp; };
    showRowIf(t, addCheck(t, tr("Only the tick at the value"), &fs.tickNearestOnly), lit);
    showRowIf(t, addColor(t, tr("Off color"), &fs.tickOffColor), lit);
    showRowIf(t, addNumber(t, tr("Off opacity"), &fs.tickOffOpacity, 0, 100, tr(" %")), lit);
    showRowIf(t, addCheck(t, tr("Glow on lit ticks"), &fs.tickGlow), lit);
    addCheck(t, tr("Use individual tick colours"), &fs.tickColorsEnabled);
    auto* perTick = new QPushButton(tr("Individual Tick Colours…"));
    perTick->setToolTip(tr("Open a window to give every tick its own colour"));
    t->addRow(QString(), perTick);
    connect(perTick, &QPushButton::clicked, this, [this] {
        const FaderSettings& ff = m_settings.fader;
        TickColorsDialog::Spec spec;
        spec.title = tr("Individual Tick Colours");
        spec.count = ff.tickCount;
        spec.color = ff.tickColor;
        spec.colors = ff.tickColors;
        spec.offColor = ff.tickOffColor;
        spec.offColors = ff.tickOffColors;
        spec.whereHeader = tr("Label");
        spec.where = [ff](int i) { return ff.labelAt(i, std::max(1, ff.tickCount)); };
        auto* dlg = new TickColorsDialog(spec, this);
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        connect(dlg, &TickColorsDialog::colorsChanged, this,
                [this](const QVector<QColor>& colors, const QVector<QColor>& offColors) {
            m_settings.fader.tickColors = colors;
            m_settings.fader.tickOffColors = offColors;
            m_settings.fader.tickColorsEnabled = true; // using the window turns the option on
            syncAll();
            onEdited();
        });
        dlg->show();
    });
    showSectionIf(t, fader);

    QFormLayout* lb = addSection(tr("Tick Labels"));
    addChoice<FaderLabels>(lb, tr("Labels"), &fs.labels,
                           {{tr("None"), FaderLabels::None}, {tr("At every tick"), FaderLabels::EachTick},
                            {tr("At each end"), FaderLabels::Ends}});
    auto labelled = [&fs] { return fs.labels != FaderLabels::None; };
    QWidget* lside = addChoice<TickSides>(lb, tr("Side"), &fs.labelSide,
                                          {{tr("First side"), TickSides::First}, {tr("Second side"), TickSides::Second}});
    showRowIf(lb, lside, labelled);
    showRowIf(lb, addNumber(lb, tr("Numbers from"), &fs.labelFrom, -1e6, 1e6, QString(), 2), labelled);
    showRowIf(lb, addNumber(lb, tr("Numbers to"), &fs.labelTo, -1e6, 1e6, QString(), 2), labelled);
    showRowIf(lb, addInt(lb, tr("Decimal places"), &fs.labelDecimals, 0, 6), labelled);
    showRowIf(lb, addNumber(lb, tr("Text size"), &fs.labelSize, 4, 200, tr(" px"), 1), labelled);
    showRowIf(lb, addColor(lb, tr("Colour"), &fs.labelColor), labelled);
    showRowIf(lb, addCheck(lb, tr("Bold"), &fs.labelBold), labelled);
    showRowIf(lb, addNumber(lb, tr("Gap"), &fs.labelGap, 0, 100, tr(" px"), 1), labelled);
    showRowIf(lb, addCheck(lb, tr("In the tick colours"), &fs.labelTickColors), labelled);
    auto* editLabels = new QPushButton(tr("Edit Labels…"));
    editLabels->setToolTip(tr("Type each label; leave one empty for its number"));
    lb->addRow(QString(), editLabels);
    showRowIf(lb, editLabels, labelled);
    connect(editLabels, &QPushButton::clicked, this, [this] { editTickLabels(false); });
    auto* lbNote = new QLabel(tr("Labels sit at the tick positions, so they work with the tick lines turned off "
                                 "(Track Ticks > Show tick lines). The tick count sets how many there are."));
    lbNote->setWordWrap(true);
    lbNote->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    lb->addRow(lbNote);
    showRowIf(lb, lbNote, labelled);
    showSectionIf(lb, fader);

    // Side names follow the orientation.
    m_visibility.push_back([vertical, sides, lside] {
        const bool v = vertical();
        if (auto* c = qobject_cast<QComboBox*>(sides)) {
            c->setItemText(0, v ? tr("Both sides") : tr("Above and below"));
            c->setItemText(1, v ? tr("Left only") : tr("Above only"));
            c->setItemText(2, v ? tr("Right only") : tr("Below only"));
        }
        if (auto* c = qobject_cast<QComboBox*>(lside)) {
            c->setItemText(0, v ? tr("Left") : tr("Above"));
            c->setItemText(1, v ? tr("Right") : tr("Below"));
        }
    });
}

void ControlPanel::editTickLabels(bool knob)
{
    // One line per label, applied as you type. An empty line shows its number.
    auto* dlg = new QDialog(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(tr("Tick Labels"));
    auto* root = new QVBoxLayout(dlg);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto* rows = new QWidget;
    auto* form = new QFormLayout(rows);
    scroll->setWidget(rows);
    root->addWidget(scroll, 1);

    // The knob's or the fader's labels (the same fields on both).
    auto edit = [this, knob](auto fn) {
        if (knob)
            fn(m_settings.knob);
        else
            fn(m_settings.fader);
    };
    edit([&](auto& ff) {
        const bool ends = ff.labels == FaderLabels::Ends;
        const int n = ends ? 2 : std::max(1, ff.tickCount);
        auto blank = ff; // for the numbers shown when a line is empty
        blank.tickLabels.clear();
        blank.startLabel.clear();
        blank.endLabel.clear();
        for (int i = 0; i < n; ++i) {
            auto* line = new QLineEdit;
            line->setPlaceholderText(blank.labelAt(i, n));
            if (ends)
                line->setText(i == 0 ? ff.startLabel : ff.endLabel);
            else if (i < ff.tickLabels.size())
                line->setText(ff.tickLabels[i]);
            const QString name = ends ? (i == 0 ? tr("Start") : tr("End")) : tr("Tick %1").arg(i + 1);
            form->addRow(name, line);
            connect(line, &QLineEdit::textEdited, this, [this, edit, i, ends](const QString& text) {
                edit([&](auto& f) {
                    if (ends) {
                        (i == 0 ? f.startLabel : f.endLabel) = text;
                    } else {
                        if (f.tickLabels.size() <= i)
                            f.tickLabels.resize(i + 1);
                        f.tickLabels[i] = text;
                    }
                });
                onEdited();
            });
        }
        dlg->resize(340, std::min(520, 120 + 32 * n));
    });
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::accept);
    root->addWidget(buttons);
    dlg->show();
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

void ControlPanel::buildStrip()
{
    auto strip = [this] { return m_type == ControlType::Strip; };
    StripSettings& t = m_settings.strip;

    QFormLayout* f = addSection(tr("Option Strip"));
    addChoice<FaderOrientation>(f, tr("Direction"), &t.orientation,
                                {{tr("Horizontal (a row)"), FaderOrientation::Horizontal},
                                 {tr("Vertical (a column)"), FaderOrientation::Vertical}});
    addInt(f, tr("Options"), &t.count, 2, 16);
    addNumber(f, tr("Gap"), &t.gap, -200, 200, tr(" px"), 1);
    addChoice<StripShape>(f, tr("Shape"), &t.shape,
                          {{tr("Square / rectangle"), StripShape::Rectangle}, {tr("Round"), StripShape::Round},
                           {tr("Triangle"), StripShape::Triangle}});
    QWidget* tri = addChoice<StripTriangle>(f, tr("Pointing"), &t.triangle,
                                            {{tr("Up"), StripTriangle::Up}, {tr("Down"), StripTriangle::Down},
                                             {tr("Left"), StripTriangle::Left}, {tr("Right"), StripTriangle::Right},
                                             {tr("Alternating"), StripTriangle::Alternate}});
    showRowIf(f, tri, [&t] { return t.shape == StripShape::Triangle; });
    addCheck(f, tr("Size from the Style tab"), &t.useStyleSize);
    auto own = [&t] { return !t.useStyleSize; };
    showRowIf(f, addNumber(f, tr("Width"), &t.width, 4, 2000, tr(" px")), own);
    showRowIf(f, addNumber(f, tr("Height"), &t.height, 4, 2000, tr(" px")), own);
    auto* note = new QLabel(tr("Unselected buttons use the Start style and the selected one the End style "
                               "(Unselected / Selected above the preview). Round buttons use the width as "
                               "their diameter; triangles are equilateral."));
    note->setWordWrap(true);
    note->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    f->addRow(note);
    showSectionIf(f, strip);

    QFormLayout* lb = addSection(tr("Option Labels"));
    addChoice<StripLabelPlace>(lb, tr("Labels"), &t.labelPlace,
                               {{tr("On the buttons"), StripLabelPlace::OnButton},
                                {tr("Above / left of the buttons"), StripLabelPlace::Before},
                                {tr("Below / right of the buttons"), StripLabelPlace::After},
                                {tr("No labels"), StripLabelPlace::None}});
    auto beside = [&t] { return t.labelsBeside(); };
    showRowIf(lb, addNumber(lb, tr("Text size"), &t.labelSize, 4, 200, tr(" px"), 1), beside);
    showRowIf(lb, addColor(lb, tr("Colour"), &t.labelColor), beside);
    showRowIf(lb, addColor(lb, tr("Selected colour"), &t.labelSelectedColor), beside);
    showRowIf(lb, addCheck(lb, tr("Bold"), &t.labelBold), beside);
    showRowIf(lb, addNumber(lb, tr("Gap"), &t.labelGap, 0, 100, tr(" px"), 1), beside);
    auto* editLabels = new QPushButton(tr("Edit Labels…"));
    editLabels->setToolTip(tr("Type each option's label; leave one empty for its number"));
    lb->addRow(QString(), editLabels);
    showRowIf(lb, editLabels, [&t] { return t.labelPlace != StripLabelPlace::None; });
    connect(editLabels, &QPushButton::clicked, this, &ControlPanel::editStripLabels);
    QWidget* centre = addCheck(lb, tr("LED in the centre of each button"), &t.ledCentre);
    centre->setToolTip(tr("Puts the LED in the middle of the button, with no label or icon on it "
                          "(labels beside the strip still show). Turn the LED on in the Style tab."));
    auto* lbNote = new QLabel(tr("Labels on the buttons use the Style tab's text settings; set the LED's "
                                 "position there (e.g. Inside, above the label), or put it in the centre above."));
    lbNote->setWordWrap(true);
    lbNote->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    lb->addRow(lbNote);
    showSectionIf(lb, strip);

    QFormLayout* sel = addSection(tr("Selected Option"));
    addCheck(sel, tr("Use the Selected (End) style"), &t.selectedUsesEnd);
    addCheck(sel, tr("Pressed in"), &t.selectedPressed);
    addCheck(sel, tr("LED lit (the others off)"), &t.selectedLed);
    addCheck(sel, tr("Add a frame with nothing selected"), &t.noneFrame);
    addCheck(sel, tr("Colour for each option"), &t.optionColorsEnabled);
    auto* colours = new QPushButton(tr("Button Colours…"));
    colours->setToolTip(tr("Give each option's button its own unselected (off) and selected (on) colour"));
    sel->addRow(QString(), colours);
    connect(colours, &QPushButton::clicked, this, [this] { editOptionColors(false); });
    auto* ledColours = new QPushButton(tr("LED Colours…"));
    ledColours->setToolTip(tr("Give each option's LED its own off and on colour"));
    sel->addRow(QString(), ledColours);
    connect(ledColours, &QPushButton::clicked, this, [this] { editOptionColors(true); });
    auto* selNote = new QLabel(tr("Include Pressed (above the preview) adds a second row of frames with each "
                                  "option held down."));
    selNote->setWordWrap(true);
    selNote->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    sel->addRow(selNote);
    showSectionIf(sel, strip);

    QFormLayout* h = addSection(tr("Strip Housing"), &t.housing);
    addColor(h, tr("Colour"), &t.housingColor);
    addColor(h, tr("Edge"), &t.housingBorder);
    addNumber(h, tr("Padding"), &t.housingPadding, 0, 200, tr(" px"), 1);
    addNumber(h, tr("Corner rounding"), &t.housingRadius, 0, 200, tr(" px"), 1);
    showSectionIf(h, strip);
}

void ControlPanel::editStripLabels()
{
    auto* dlg = new QDialog(this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle(tr("Option Labels"));
    auto* root = new QVBoxLayout(dlg);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto* rows = new QWidget;
    auto* form = new QFormLayout(rows);
    scroll->setWidget(rows);
    root->addWidget(scroll, 1);
    const StripSettings& t = m_settings.strip;
    const int n = std::clamp(t.count, 2, 16);
    for (int i = 0; i < n; ++i) {
        auto* line = new QLineEdit;
        line->setPlaceholderText(QString::number(i + 1));
        if (i < t.labels.size())
            line->setText(t.labels[i]);
        form->addRow(tr("Option %1").arg(i + 1), line);
        connect(line, &QLineEdit::textEdited, this, [this, i](const QString& text) {
            QStringList& labels = m_settings.strip.labels;
            while (labels.size() <= i)
                labels.append(QString());
            labels[i] = text;
            onEdited();
        });
    }
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::accept);
    root->addWidget(buttons);
    dlg->resize(340, std::min(520, 120 + 32 * n));
    dlg->show();
}

void ControlPanel::editOptionColors(bool led)
{
    // Each option's on (selected / lit) and off (unselected / unlit) colour.
    const StripSettings& t = m_settings.strip;
    TickColorsDialog::Spec spec;
    spec.title = led ? tr("LED Colours") : tr("Button Colours");
    spec.count = std::clamp(t.count, 2, 16);
    spec.color = led ? m_ledBaseColor : m_selectedBaseColor;
    spec.colors = led ? t.ledColors : t.selectedColors;
    spec.offColor = led ? m_ledOffBaseColor : m_unselectedBaseColor;
    spec.offColors = led ? t.ledOffColors : t.unselectedColors;
    spec.rowHeader = tr("Option");
    spec.valueHeader.clear();
    spec.litHeader = led ? tr("On") : tr("Selected (on)");
    spec.offHeader = led ? tr("Off") : tr("Unselected (off)");
    spec.litFill = led ? tr("On colours") : tr("Selected colours");
    spec.offFill = led ? tr("Off colours") : tr("Unselected colours");
    spec.whereHeader = tr("Label");
    spec.where = [t](int i) { return t.labelAt(i); };
    auto* dlg = new TickColorsDialog(spec, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    connect(dlg, &TickColorsDialog::colorsChanged, this,
            [this, led](const QVector<QColor>& on, const QVector<QColor>& off) {
        StripSettings& st = m_settings.strip;
        (led ? st.ledColors : st.selectedColors) = on;
        (led ? st.ledOffColors : st.unselectedColors) = off;
        st.optionColorsEnabled = true; // using the window turns the option on
        syncAll();
        onEdited();
    });
    dlg->show();
}
