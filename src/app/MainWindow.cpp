#include "MainWindow.h"
#include "NumberBox.h"

#include "ArtPanel.h"
#include "BatchExportDialog.h"
#include "ColorButton.h"
#include "ControlPanel.h"
#include "ExportDialog.h"
#include "ExtractDialog.h"
#include "FilmStrip.h"
#include "PreviewWidget.h"
#include "StylePanel.h"
#include "ToolDialogs.h"
#include "core/SpriteSheet.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QTabWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

using namespace bd;

MainWindow::MainWindow()
{
    m_panel = new StylePanel;
    auto* left = new QWidget;
    auto* lv = new QVBoxLayout(left);
    lv->setContentsMargins(0, 0, 0, 0);
    lv->setSpacing(0);
    m_controls = new ControlPanel;
    m_tabs = new QTabWidget;
    m_tabs->setDocumentMode(true);
    m_tabs->addTab(m_panel, tr("Style"));
    m_tabs->addTab(m_controls, tr("Control"));
    m_art = new ArtPanel;
    m_tabs->addTab(m_art, tr("My Art"));
    lv->addWidget(buildAnimationBar());
    lv->addWidget(m_tabs, 1);

    auto* split = new QSplitter;
    split->addWidget(left);
    split->addWidget(buildPreviewPane());
    split->setStretchFactor(1, 1);
    split->setSizes({400, 660});
    m_strip = new FilmStrip;
    auto* vsplit = new QSplitter(Qt::Vertical);
    vsplit->addWidget(split);
    vsplit->addWidget(m_strip);
    vsplit->setStretchFactor(0, 1);
    vsplit->setStretchFactor(1, 0);
    vsplit->setCollapsible(0, false);
    setCentralWidget(vsplit);
    m_stripTimer = new QTimer(this);
    m_stripTimer->setSingleShot(true);
    m_stripTimer->setInterval(150);
    connect(m_stripTimer, &QTimer::timeout, this, &MainWindow::refreshStrip);
    connect(m_strip, &FilmStrip::frameClicked, this, &MainWindow::selectFrame);
    connect(m_strip, &FilmStrip::holdToggled, this, [this](bool hold) {
        if (m_editKey >= 0) {
            const int k = m_design.keyframeAt(m_editKey);
            if (k < 0)
                m_design.setKeyframe(m_editKey, m_panel->style(), hold);
            else
                m_design.keyframes[k].hold = hold;
        } else if (!m_editingEnd) {
            m_design.startHold = hold;
        }
        markDirty();
    });
    connect(m_strip, &FilmStrip::resetRequested, this, [this] {
        if (m_editKey < 0)
            return;
        m_design.removeKeyframe(m_editKey);
        loadPanel(m_design.styleAt(m_editKey));
        markDirty();
    });
    connect(m_strip, &FilmStrip::actionRequested, this, [this](FilmStrip::Action a, int index, int group) {
        const QVector<qreal> track = frameTrack(m_design);
        const QVector<Frame> frames = buildFrames(m_design);
        const int n = int(track.size());
        if (index < 0 || index >= n || !m_design.usesKeyframes()) {
            // Not animated: frames map to Start (or End for "on").
            const Frame& f = frames.value(group ? n + index : index);
            const bool end = m_design.type == ControlType::Toggle && f.t >= 0.5;
            if (a == FilmStrip::Action::CopyStyle) {
                m_clip = end ? m_design.end : m_design.start;
                m_hasClip = true;
            } else if (a == FilmStrip::Action::PasteStyle && m_hasClip) {
                ButtonStyle s = m_clip;
                s.text.text = m_design.start.text.text;
                (end ? m_design.end : m_design.start) = s;
                if (!m_design.usesEndStyle())
                    m_design.end = m_design.start;
                selectFrame(index, group);
                markDirty();
            }
            m_strip->setPasteEnabled(m_hasClip);
            return;
        }
        const qreal t = track[index];
        const bool inner = t > 1e-4 && t < 1 - 1e-4;
        switch (a) {
        case FilmStrip::Action::MakeKey:
            if (inner)
                m_design.setKeyframe(t, m_design.styleAt(t), false);
            break;
        case FilmStrip::Action::RemoveKey:
            if (inner)
                m_design.removeKeyframe(t);
            break;
        case FilmStrip::Action::CopyStyle:
            m_clip = editableStyleAt(t);
            m_hasClip = true;
            m_strip->setPasteEnabled(true);
            return;
        case FilmStrip::Action::PasteStyle:
            if (!m_hasClip)
                return;
            storeStyleAt(t, m_clip);
            break;
        case FilmStrip::Action::DuplicateNext:
            if (index + 1 < n)
                storeStyleAt(track[index + 1], editableStyleAt(t));
            break;
        }
        // Show the result if the edited frame is affected.
        selectFrame(index, group);
        markDirty();
    });
    resize(1100, 760);

    connect(m_panel, &StylePanel::styleChanged, this, &MainWindow::onStyleEdited);
    connect(m_controls, &ControlPanel::settingsChanged, this, [this] {
        const ArtSettings art = m_design.controls.art;
        m_design.controls = m_controls->settings();
        m_design.controls.art = art;
        updateScrubber(); // a strip's option count sets its frames
        markDirty();
    });
    connect(m_art, &ArtPanel::useAsShape, this,
            [this](const QString& path, QSizeF size, const QString& fill, ControlType type) {
        if (type != m_design.type) {
            m_design.type = type;
            applyControlDefaults(type); // sensible knob / cap defaults, then the traced shape below
        }
        QVector<ButtonStyle*> targets{&m_design.start, &m_design.end};
        for (Keyframe& k : m_design.keyframes)
            targets << &k.style;
        for (ButtonStyle* s : targets) {
            s->shape.type = ShapeType::Custom;
            s->shape.customPath = path;
            s->shape.mode = SizeMode::Fixed;
            s->shape.width = std::max<qreal>(1, std::round(size.width()));
            s->shape.height = std::max<qreal>(1, std::round(size.height()));
            if (!fill.isEmpty()) {
                s->fill.type = FillType::Image;
                s->fill.imagePath = fill;
                s->fill.imageFit = ImageFit::Stretch;
                s->fill.imageScale = 100;
                s->fill.imageOffsetX = s->fill.imageOffsetY = 0;
                s->fill.opacity = 100;
            }
            // Knob bodies, caps and housings carry no label of their own.
            if (type != ControlType::Button && type != ControlType::Toggle) {
                s->text.text.clear();
                s->icon.svgPath.clear();
            }
        }
        m_design.controls.art = m_art->art();
        m_design.controls.art.enabled = false;
        m_editKey = -1;
        m_editKey = -1;
    m_panel->setStyle(m_editingEnd ? m_design.end : m_design.start);
        syncAnimationBar();
        m_tabs->setCurrentWidget(m_panel);
        markDirty();
    });
    connect(m_art, &ArtPanel::fxStyleEdited, this, [this] {
        // Effect settings edited in My Art: copy them into the style being edited.
        ButtonStyle st = m_panel->style();
        const ButtonStyle& fx = m_art->fxStyle();
        st.text = fx.text;
        st.shadow = fx.shadow;
        st.gloss = fx.gloss;
        st.shine = fx.shine;
        st.reflection = fx.reflection;
        m_panel->setStyle(st); // emits styleChanged -> onStyleEdited
    });
    connect(m_art, &ArtPanel::artChanged, this, [this] {
        m_design.controls.art = m_art->art();
        markDirty();
    });
    buildMenus();

    Design d;
    d.end = d.start;
    setDesign(d);
    m_dirty = false; // a fresh window has nothing to save
    updateTitle();
}

// ---------------------------------------------------------------- UI

QWidget* MainWindow::buildAnimationBar()
{
    auto* bar = new QWidget;
    auto* v = new QVBoxLayout(bar);
    v->setContentsMargins(10, 8, 10, 6);

    auto* row1 = new QHBoxLayout;
    m_type = new QComboBox;
    m_type->addItem(tr("Button"), int(ControlType::Button));
    m_type->addItem(tr("Toggle"), int(ControlType::Toggle));
    m_type->addItem(tr("Knob"), int(ControlType::Knob));
    m_type->addItem(tr("Vertical fader"), int(ControlType::Fader));
    m_type->addItem(tr("Horizontal slider"), int(ControlType::Slider));
    m_type->addItem(tr("Meter"), int(ControlType::Meter));
    m_type->addItem(tr("Option strip"), int(ControlType::Strip));
    m_animate = new QCheckBox(tr("Animate"));
    m_animate->setToolTip(tr("Generate frames that blend from the Start style to the End style"));
    row1->addWidget(new QLabel(tr("Control")));
    row1->addWidget(m_type);
    row1->addSpacing(8);
    row1->addWidget(m_animate);
    row1->addStretch(1);
    v->addLayout(row1);

    m_animOptions = new QWidget;
    auto* row2 = new QHBoxLayout(m_animOptions);
    row2->setContentsMargins(0, 0, 0, 0);
    m_frames = new IntBox;
    m_frames->setRange(2, 256);
    // Type a number and press Return (or Tab away); arrows and the scroll wheel still step it.
    m_frames->setKeyboardTracking(false);
    m_frames->setAccelerated(true);
    m_frames->setMinimumWidth(70);
    m_frames->setToolTip(tr("Number of frames, 2 to 256. Type a number and press Return."));
    m_easing = new QComboBox;
    m_easing->addItem(tr("Linear"), int(Easing::Linear));
    m_easing->addItem(tr("Ease in"), int(Easing::EaseIn));
    m_easing->addItem(tr("Ease out"), int(Easing::EaseOut));
    m_easing->addItem(tr("Ease in-out"), int(Easing::EaseInOut));
    m_easing->addItem(tr("Ping-pong loop"), int(Easing::PingPong));
    row2->addWidget(new QLabel(tr("Frames")));
    row2->addWidget(m_frames);
    row2->addWidget(m_easing);
    row2->addStretch(1);
    v->addWidget(m_animOptions);

    m_curveRow = new QWidget;
    auto* rowC = new QHBoxLayout(m_curveRow);
    rowC->setContentsMargins(0, 0, 0, 0);
    m_curve = new QComboBox;
    m_curve->addItem(tr("Linear values"), int(ValueCurve::Linear));
    m_curve->addItem(tr("Skewed values"), int(ValueCurve::Skew));
    m_curve->addItem(tr("Logarithmic values"), int(ValueCurve::Log));
    m_curve->setToolTip(tr("How frame numbers map to the control's value (match your parameter's law)"));
    m_curveAmount = new NumBox;
    m_curveAmount->setRange(0.1, 10);
    m_curveAmount->setDecimals(2);
    m_curveAmount->setSingleStep(0.1);
    m_curveAmount->setToolTip(tr("Skew factor, or decades for the logarithmic curve"));
    rowC->addWidget(m_curve);
    rowC->addWidget(m_curveAmount);
    rowC->addStretch(1);
    v->addWidget(m_curveRow);
    connect(m_curve, &QComboBox::currentIndexChanged, this, [this](int) {
        if (m_syncing) return;
        m_design.curve = ValueCurve(m_curve->currentData().toInt());
        syncAnimationBar();
        markDirty();
    });
    connect(m_curveAmount, &QDoubleSpinBox::valueChanged, this, [this](double v) {
        if (m_syncing) return;
        m_design.skew = v;
        markDirty();
    });

    m_withPressed = new QCheckBox(tr("Include pressed frames"));
    v->addWidget(m_withPressed);

    auto* row3 = new QHBoxLayout;
    m_editStart = new QToolButton;
    m_editEnd = new QToolButton;
    for (QToolButton* b : {m_editStart, m_editEnd}) {
        b->setCheckable(true);
        b->setToolButtonStyle(Qt::ToolButtonTextOnly);
        b->setMinimumWidth(90);
    }
    auto* group = new QButtonGroup(bar);
    group->setExclusive(true);
    group->addButton(m_editStart);
    group->addButton(m_editEnd);
    auto* copy = new QToolButton;
    copy->setText(tr("Copy →"));
    copy->setToolTip(tr("Copy the style being edited to the other one"));
    auto* swap = new QToolButton;
    swap->setText(tr("Swap"));
    row3->addWidget(new QLabel(tr("Editing")));
    row3->addWidget(m_editStart);
    row3->addWidget(m_editEnd);
    row3->addWidget(copy);
    row3->addWidget(swap);
    row3->addStretch(1);
    auto* editRow = new QWidget;
    editRow->setLayout(row3);
    row3->setContentsMargins(0, 0, 0, 0);
    v->addWidget(editRow);

    connect(m_type, &QComboBox::currentIndexChanged, this, [this](int) {
        if (m_syncing) return;
        const ControlType old = m_design.type;
        m_design.type = ControlType(m_type->currentData().toInt());
        if (m_design.type != old)
            applyControlDefaults(m_design.type);
        if (isStrip(m_design.type))
            m_design.animation.enabled = false; // a strip's frames are its options
        syncAnimationBar();
        markDirty();
    });
    connect(m_animate, &QCheckBox::toggled, this, [this](bool on) {
        if (m_syncing) return;
        m_design.animation.enabled = on;
        syncAnimationBar();
        markDirty();
    });
    connect(m_frames, &QSpinBox::valueChanged, this, [this](int n) {
        if (m_syncing) return;
        m_design.animation.frames = n;
        updateScrubber();
        markDirty();
    });
    connect(m_easing, &QComboBox::currentIndexChanged, this, [this](int) {
        if (m_syncing) return;
        m_design.animation.easing = Easing(m_easing->currentData().toInt());
        markDirty();
    });
    connect(m_withPressed, &QCheckBox::toggled, this, [this](bool on) {
        if (m_syncing) return;
        m_design.animation.includePressed = on;
        markDirty();
    });
    connect(m_editStart, &QToolButton::clicked, this, [this] { editEnd(false); });
    connect(m_editEnd, &QToolButton::clicked, this, [this] { editEnd(true); });
    connect(copy, &QToolButton::clicked, this, [this] {
        if (m_editingEnd) m_design.start = m_design.end;
        else m_design.end = m_design.start;
        markDirty();
    });
    connect(swap, &QToolButton::clicked, this, [this] {
        std::swap(m_design.start, m_design.end);
        m_editKey = -1;
        m_editKey = -1;
    m_panel->setStyle(m_editingEnd ? m_design.end : m_design.start);
        markDirty();
    });
    // editRow visibility is handled in syncAnimationBar
    editRow->setObjectName("editRow");
    return bar;
}

QWidget* MainWindow::buildPreviewPane()
{
    auto* pane = new QWidget;
    auto* v = new QVBoxLayout(pane);
    v->setContentsMargins(0, 0, 0, 0);

    auto* bar = new QHBoxLayout;
    bar->setContentsMargins(8, 6, 8, 0);
    auto* bg = new QComboBox;
    bg->addItem(tr("Checkerboard"), int(PreviewWidget::Background::Checkerboard));
    bg->addItem(tr("White"), int(PreviewWidget::Background::White));
    bg->addItem(tr("Gray"), int(PreviewWidget::Background::Gray));
    bg->addItem(tr("Black"), int(PreviewWidget::Background::Black));
    bg->addItem(tr("Colorful"), int(PreviewWidget::Background::Colorful));
    bg->addItem(tr("Button color"), int(PreviewWidget::Background::ButtonColor));
    bg->addItem(tr("Custom color"), int(PreviewWidget::Background::Custom));
    auto* custom = new ColorButton;
    custom->setColor(QColor(40, 44, 52));
    custom->setVisible(false);
    auto* zoom = new QComboBox;
    for (int z : {100, 200, 300, 400})
        zoom->addItem(QStringLiteral("%1%").arg(z), z / 100.0);
    bar->addWidget(new QLabel(tr("Background")));
    bar->addWidget(bg);
    bar->addWidget(custom);
    bar->addSpacing(16);
    bar->addWidget(new QLabel(tr("Zoom")));
    bar->addWidget(zoom);
    bar->addStretch(1);
    auto* hint = new QLabel(tr("Hold the mouse on the preview to see the press"));
    hint->setEnabled(false);
    bar->addWidget(hint);
    v->addLayout(bar);

    m_preview = new PreviewWidget;
    v->addWidget(m_preview, 1);

    m_scrubBar = new QWidget;
    auto* sb = new QHBoxLayout(m_scrubBar);
    sb->setContentsMargins(10, 0, 10, 8);
    m_play = new QPushButton(tr("Play"));
    m_play->setCheckable(true);
    m_scrub = new QSlider(Qt::Horizontal);
    m_frameLabel = new QLabel;
    m_frameLabel->setMinimumWidth(110);
    sb->addWidget(m_play);
    sb->addWidget(m_scrub, 1);
    sb->addWidget(m_frameLabel);
    v->addWidget(m_scrubBar);

    m_timer = new QTimer(this);
    m_timer->setInterval(1000 / 30);
    connect(m_timer, &QTimer::timeout, this, [this] {
        m_scrub->setValue(m_scrub->value() >= m_scrub->maximum() ? 0 : m_scrub->value() + 1);
    });
    connect(m_play, &QPushButton::toggled, this, [this](bool on) {
        m_play->setText(on ? tr("Pause") : tr("Play"));
        if (on) m_timer->start(); else m_timer->stop();
    });
    connect(m_scrub, &QSlider::valueChanged, this, &MainWindow::refreshPreview);
    connect(m_scrub, &QSlider::valueChanged, this, [this](int i) {
        if (m_strip && (m_design.animation.enabled || isValueControl(m_design.type) || isStrip(m_design.type)))
            m_strip->setCurrent(i, 0);
    });

    connect(bg, &QComboBox::currentIndexChanged, this, [this, bg, custom](int) {
        const auto b = PreviewWidget::Background(bg->currentData().toInt());
        custom->setVisible(b == PreviewWidget::Background::Custom);
        m_preview->setBackground(b);
    });
    connect(custom, &ColorButton::colorChanged, m_preview, &PreviewWidget::setCustomBackground);
    connect(zoom, &QComboBox::currentIndexChanged, this,
            [this, zoom](int) { m_preview->setZoom(zoom->currentData().toReal()); });
    return pane;
}

void MainWindow::buildMenus()
{
    QMenu* file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&New"), QKeySequence::New, this, &MainWindow::newDesign);
    file->addAction(tr("&Open Preset…"), QKeySequence::Open, this, &MainWindow::openPresetDialog);

    QMenu* samples = file->addMenu(tr("Sample Presets"));
    const QDir dir(QStringLiteral(":/presets"));
    for (const QString& name : dir.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
        samples->addAction(QFileInfo(name).completeBaseName(), this, [this, path = dir.filePath(name)] {
            if (!maybeSave())
                return;
            Design d;
            if (Design::loadFromFile(path, &d)) {
                setDesign(d);
                setCurrentFile(QString()); // samples are read-only; Save asks for a new file
                m_dirty = false;
                updateTitle();
            }
        });
    }

    file->addSeparator();
    file->addAction(tr("&Save Preset"), QKeySequence::Save, this, &MainWindow::save);
    file->addAction(tr("Save Preset &As…"), QKeySequence::SaveAs, this, &MainWindow::saveAs);
    file->addSeparator();
    file->addAction(tr("&Export Sprite Sheet…"), QKeySequence(tr("Ctrl+E")), this, &MainWindow::exportSheet);
    file->addAction(tr("&Batch Export…"), QKeySequence(tr("Ctrl+Shift+E")), this, &MainWindow::batchExport);
    file->addSeparator();
    file->addAction(tr("&Quit"), QKeySequence::Quit, this, &QWidget::close);

    QMenu* edit = menuBar()->addMenu(tr("&Edit"));
    edit->addAction(tr("&Copy Sprite Sheet"), QKeySequence::Copy, this, &MainWindow::copyToClipboard);

    QMenu* tools = menuBar()->addMenu(tr("&Tools"));
    tools->addAction(tr("&Filmstrip Importer…"), this, [this] {
        FilmstripImportDialog dlg(this);
        dlg.exec();
    });
    tools->addAction(tr("&Two-Image Tween…"), this, [this] {
        TweenDialog dlg(this);
        dlg.exec();
    });
    tools->addAction(tr("&Extract from Sprite Sheet…"), this, [this] {
        m_tabs->setCurrentWidget(m_art);
        m_art->openExtractor();
    });
}

// ---------------------------------------------------------------- state

void MainWindow::setDesign(const Design& d)
{
    m_design = d;
    m_editingEnd = false;
    m_editKey = -1;
    syncAnimationBar();
    m_panel->setStyle(m_design.start); // emits styleChanged -> onStyleEdited
    m_scrub->setValue(0);
    m_tabs->setCurrentIndex(isValueControl(m_design.type) || isStrip(m_design.type) ? 1 : 0);
    refreshPreview();
    refreshStrip();
    if (m_strip)
        m_strip->setCurrent(0, 0);
}

void MainWindow::syncAnimationBar()
{
    if (!m_design.usesKeyframes())
        m_editKey = -1;
    m_syncing = true;
    const bool toggle = m_design.type == ControlType::Toggle;
    const bool value = isValueControl(m_design.type);
    const bool strip = isStrip(m_design.type);
    m_type->setCurrentIndex(m_type->findData(int(m_design.type)));
    m_animate->setChecked(m_design.animation.enabled);
    m_animate->setText(value ? tr("Blend Start → End with value") : toggle ? tr("Animate Off → On") : tr("Animate"));
    m_frames->setValue(m_design.animation.frames);
    m_easing->setCurrentIndex(m_easing->findData(int(m_design.animation.easing)));
    m_easing->setVisible(!value);
    m_withPressed->setChecked(m_design.animation.includePressed);
    m_animOptions->setVisible(m_design.animation.enabled || value);
    m_withPressed->setVisible(!value && (m_design.animation.enabled || toggle || strip));
    m_animate->setVisible(!strip);
    m_curveRow->setVisible(value);
    m_curve->setCurrentIndex(m_curve->findData(int(m_design.curve)));
    m_curveAmount->setValue(m_design.skew);
    m_curveAmount->setVisible(m_design.curve != ValueCurve::Linear);
    m_tabs->setTabEnabled(1, value || strip);
    m_tabs->setTabEnabled(2, !strip); // your own art is for single controls
    m_panel->setControlType(m_design.type);
    m_controls->setCapBaseColor(m_design.start.fill.color1);
    m_controls->setOptionBaseColors(m_design.start.fill.color1, m_design.end.fill.color1);
    if (value || strip)
        m_controls->setSettings(m_design.controls, m_design.type);
    m_art->setArt(m_design.controls.art, m_design.type);
    m_editStart->setText(strip ? tr("Unselected") : toggle ? tr("Off") : tr("Start"));
    m_editEnd->setText(strip ? tr("Selected") : toggle ? tr("On") : tr("End"));
    m_editStart->setChecked(!m_editingEnd);
    m_editEnd->setChecked(m_editingEnd);
    if (auto* row = findChild<QWidget*>("editRow"))
        row->setVisible(m_design.usesEndStyle());
    m_syncing = false;

    if (!m_design.usesEndStyle() && m_editingEnd)
        editEnd(false);
    updateScrubber();
    refreshPreview();
}

void MainWindow::applyControlDefaults(ControlType type)
{
    // Give each control a sensible body (knob), cap (fader, slider) or housing (meter).
    if (isStrip(type)) {
        // Small fixed-size buttons with an LED over their label; unselected ones in grey.
        for (ButtonStyle* s : {&m_design.start, &m_design.end}) {
            s->text.text.clear();
            s->icon.svgPath.clear();
            s->transform = TransformStyle();
            s->shape.mode = SizeMode::Fixed;
            s->shape.type = ShapeType::Rectangle;
            s->shape.pill = false;
            s->shape.width = 56;
            s->shape.height = 44;
            s->shape.radius = 6;
            s->led.enabled = true;
            s->led.position = LedPosition::InsideTop;
            s->led.width = s->led.height = 8;
            s->led.spacing = 4;
            s->led.litWhenPressed = false;
        }
        // Unlit on the unselected buttons, lit on the selected one.
        m_design.start.led.level = 0;
        m_design.end.led.level = 100;
        m_design.start.fill.color1 = QColor("#4b5563");
        m_design.start.fill.color2 = QColor("#1f2937");
        m_design.animation.enabled = false;
        m_editKey = -1;
        m_panel->setStyle(m_editingEnd ? m_design.end : m_design.start);
        m_tabs->setCurrentIndex(1);
        return;
    }
    auto adjust = [type](ButtonStyle& s) {
        if (!isValueControl(type))
            return;
        s.text.text.clear();
        s.icon.svgPath.clear();
        s.shape.mode = SizeMode::Fixed;
        s.transform = TransformStyle();
        switch (type) {
        case ControlType::Knob:
            s.shape.type = ShapeType::Ellipse;
            s.shape.width = s.shape.height = 64;
            s.fill.type = FillType::Radial;
            s.emboss.enabled = true;
            s.emboss.radius = 3;
            s.shadow.enabled = true;
            break;
        case ControlType::Fader:
            s.shape.type = ShapeType::Rectangle;
            s.shape.pill = false;
            s.shape.width = 32;
            s.shape.height = 48;
            s.shape.radius = 4;
            s.fill.type = FillType::Vertical;
            s.shadow.enabled = true;
            break;
        case ControlType::Slider:
            s.shape.type = ShapeType::Rectangle;
            s.shape.pill = false;
            s.shape.width = 48;
            s.shape.height = 32;
            s.shape.radius = 4;
            s.fill.type = FillType::Vertical;
            s.shadow.enabled = true;
            break;
        case ControlType::Meter:
            s.shape.type = ShapeType::Rectangle;
            s.shape.pill = false;
            s.shape.radius = 6;
            s.fill.type = FillType::Vertical;
            s.fill.color1 = QColor("#1f2937");
            s.fill.color2 = QColor("#0b0f17");
            s.gloss.enabled = false;
            break;
        default: break;
        }
    };
    adjust(m_design.start);
    adjust(m_design.end);
    for (Keyframe& k : m_design.keyframes)
        adjust(k.style);
    if (type == ControlType::Meter)
        m_design.controls.meter.direction = MeterDirection::Up;
    if (isValueControl(type) && m_design.animation.frames < 32)
        m_design.animation.frames = 64;
    m_editKey = -1;
    m_panel->setStyle(m_editingEnd ? m_design.end : m_design.start);
    if (isValueControl(type))
        m_tabs->setCurrentIndex(1);
}

void MainWindow::editEnd(bool end)
{
    m_editingEnd = end;
    m_editKey = -1;
    m_editStart->setChecked(!end);
    m_editEnd->setChecked(end);
    const bool wasDirty = m_dirty;
    m_panel->setStyle(end ? m_design.end : m_design.start);
    m_dirty = wasDirty; // switching views is not an edit
    updateTitle();
    if (m_design.animation.enabled || isValueControl(m_design.type))
        m_scrub->setValue(end ? m_scrub->maximum() : 0);
    refreshPreview();
    if (m_strip) {
        const bool anim = m_design.animation.enabled || isValueControl(m_design.type) || isStrip(m_design.type);
        m_strip->setCurrent(anim ? m_scrub->value() : (end ? 1 : 0), 0);
        updateStripHeader();
    }
}

ButtonStyle MainWindow::editableStyleAt(qreal t) const
{
    if (!m_design.usesKeyframes() || t <= 1e-4)
        return m_design.start;
    if (t >= 1 - 1e-4)
        return m_design.end;
    const int k = m_design.keyframeAt(t);
    if (k >= 0)
        return m_design.keyframes[k].style;
    ButtonStyle s = m_design.styleAt(t);
    s.text.text = m_design.start.text.text;
    return s;
}

void MainWindow::storeStyleAt(qreal t, const ButtonStyle& style)
{
    ButtonStyle s = style;
    s.text.text = m_design.start.text.text; // the label belongs to the control
    if (!m_design.usesKeyframes() || t <= 1e-4) {
        m_design.start = s;
        if (!m_design.usesEndStyle())
            m_design.end = s;
    } else if (t >= 1 - 1e-4) {
        m_design.end = s;
    } else {
        const int k = m_design.keyframeAt(t);
        m_design.setKeyframe(t, s, k >= 0 && m_design.keyframes[k].hold);
    }
}

void MainWindow::loadPanel(const ButtonStyle& style)
{
    const bool wasDirty = m_dirty;
    m_switching = true;
    m_panel->setStyle(style);
    m_switching = false;
    if (m_art)
        m_art->setFxStyle(style);
    m_dirty = wasDirty;
    updateTitle();
}

void MainWindow::selectFrame(int index, int group)
{
    const QVector<qreal> track = frameTrack(m_design);
    const bool anim = m_design.animation.enabled || isValueControl(m_design.type) || isStrip(m_design.type);
    if (anim && index >= 0 && index < track.size())
        m_scrub->setValue(index);
    const qreal t = track.value(index, 0);
    if (isStrip(m_design.type)) {
        // Every frame shows both styles: keep editing the one chosen above the preview.
    } else if (!m_design.usesKeyframes()) {
        editEnd(m_design.type == ControlType::Toggle && t >= 0.5);
    } else if (t <= 1e-4 || t >= 1 - 1e-4) {
        editEnd(t >= 1 - 1e-4);
    } else {
        m_editKey = t;
        QButtonGroup* g = m_editStart->group();
        if (g) g->setExclusive(false);
        m_editStart->setChecked(false);
        m_editEnd->setChecked(false);
        if (g) g->setExclusive(true);
        loadPanel(editableStyleAt(t));
        refreshPreview();
    }
    m_strip->setCurrent(index, group);
    updateStripHeader();
}

void MainWindow::updateStripHeader()
{
    if (!m_strip)
        return;
    const bool toggle = m_design.type == ControlType::Toggle;
    if (m_editKey >= 0) {
        const int k = m_design.keyframeAt(m_editKey);
        const int frame = int(std::lround(m_scrub->value())) + 1;
        m_strip->setEditing(k >= 0 ? tr("Editing keyframe at frame %1").arg(frame)
                                   : tr("Editing frame %1 (a change makes it a keyframe)").arg(frame),
                            true, k >= 0 && m_design.keyframes[k].hold, k >= 0);
    } else if (isStrip(m_design.type)) {
        m_strip->setEditing(m_editingEnd ? tr("Editing the selected button") : tr("Editing the unselected buttons"),
                            false, false, false);
    } else if (m_editingEnd) {
        m_strip->setEditing(toggle && !m_design.animation.enabled ? tr("Editing On") : tr("Editing the last frame (End)"),
                            false, false, false);
    } else {
        m_strip->setEditing(m_design.usesKeyframes() ? tr("Editing the first frame (Start)")
                                                     : toggle ? tr("Editing Off")
                                                     : isValueControl(m_design.type) ? tr("Editing all frames")
                                                                                     : tr("Editing the button"),
                            m_design.usesKeyframes(), m_design.startHold, false);
    }
    m_strip->setPasteEnabled(m_hasClip);
}

void MainWindow::scheduleStrip()
{
    if (m_stripTimer)
        m_stripTimer->start();
}

void MainWindow::refreshStrip()
{
    if (!m_strip)
        return;
    const QVector<Frame> frames = buildFrames(m_design);
    const QVector<qreal> track = frameTrack(m_design);
    const int normal = std::min<int>(int(track.size()), int(frames.size()));
    QVector<bool> keys(frames.size(), false);
    if (m_design.usesKeyframes())
        for (int i = 0; i < frames.size(); ++i) {
            const qreal t = frames[i].t;
            keys[i] = t <= 1e-4 || t >= 1 - 1e-4 || m_design.keyframeAt(t) >= 0;
        }
    m_strip->setFrames(frames, keys, normal);
    updateStripHeader();
}

void MainWindow::onStyleEdited()
{
    if (m_switching)
        return;
    m_controls->setCapBaseColor(m_panel->style().fill.color1);
    if (m_editKey >= 0) {
        // Editing a frame between Start and End: it becomes (or updates) a keyframe.
        const ButtonStyle st = m_panel->style();
        const int k = m_design.keyframeAt(m_editKey);
        m_design.setKeyframe(m_editKey, st, k >= 0 && m_design.keyframes[k].hold);
        m_design.start.text.text = m_design.end.text.text = st.text.text;
        for (Keyframe& kf : m_design.keyframes)
            kf.style.text.text = st.text.text;
        if (m_art)
            m_art->setFxStyle(st);
        markDirty();
        return;
    }
    for (Keyframe& kf : m_design.keyframes)
        kf.style.text.text = m_panel->style().text.text;
    if (m_editingEnd) {
        m_design.end = m_panel->style();
        // The label, font and icon belong to the control, not to one end.
        m_design.start.text.text = m_design.end.text.text;
    } else {
        m_design.start = m_panel->style();
        m_design.end.text.text = m_design.start.text.text;
        if (!m_design.usesEndStyle())
            m_design.end = m_design.start; // keep End following Start until it is used
    }
    if (m_art)
        m_art->setFxStyle(m_panel->style());
    markDirty();
}

void MainWindow::markDirty()
{
    m_dirty = true;
    // Keep keyframes on frames when the frame count, easing or curve changes.
    if (!m_design.keyframes.isEmpty()) {
        const bool editingKey = m_editKey >= 0 && m_design.keyframeAt(m_editKey) >= 0;
        const qreal moved = snapKeyframes(m_design, m_editKey);
        if (editingKey)
            m_editKey = moved;
    }
    updateTitle();
    refreshPreview();
    scheduleStrip();
}

void MainWindow::updateScrubber()
{
    const bool strip = isStrip(m_design.type);
    const bool anim = m_design.animation.enabled || isValueControl(m_design.type) || strip;
    m_scrubBar->setVisible(anim);
    if (!anim) {
        m_play->setChecked(false);
        return;
    }
    m_scrub->setRange(0, strip ? int(frameTrack(m_design).size()) - 1 : m_design.animation.frames - 1);
}

void MainWindow::refreshPreview()
{
    using Item = PreviewWidget::Item;
    QVector<Item> items;
    const bool toggle = m_design.type == ControlType::Toggle;
    QSizeF frame;

    const QVector<Frame> frames = buildFrames(m_design);
    const int n = m_design.animation.frames;
    if (isStrip(m_design.type)) {
        // The scrubbed option selected, and the same option held down.
        const int count = int(frameTrack(m_design).size());
        const int i = std::clamp(m_scrub->value(), 0, count - 1);
        Frame f = frames.at(i);
        items.push_back({f, f.option < 0 ? tr("Nothing selected") : tr("Option %1 selected").arg(f.option + 1)});
        if (f.option >= 0) {
            f.state = ButtonState::Pressed;
            items.push_back({f, tr("Held down")});
        }
        frame = largestFrame(frames);
        m_frameLabel->setText(tr("%1 / %2").arg(i + 1).arg(count));
    } else if (isValueControl(m_design.type)) {
        const int i = std::clamp(m_scrub->value(), 0, int(frames.size()) - 1);
        const Frame& f = frames.at(i);
        items.push_back({f, tr("Frame %1 of %2").arg(i + 1).arg(frames.size())});
        frame = largestFrame(frames);
        m_frameLabel->setText(tr("%1 / %2   value = %3").arg(i + 1).arg(frames.size()).arg(f.value, 0, 'f', 3));
    } else if (m_design.animation.enabled) {
        // Show the scrubbed frame, using the same maths as the export.
        const int i = std::clamp(m_scrub->value(), 0, n - 1);
        Frame f = frames.at(i);
        items.push_back({f, tr("Frame %1 of %2").arg(i + 1).arg(n)});
        f.state = ButtonState::Pressed;
        items.push_back({f, tr("Pressed")});
        frame = largestFrame(frames);
        m_frameLabel->setText(tr("%1 / %2   t = %3").arg(i + 1).arg(n).arg(frames.at(i).t, 0, 'f', 2));
    } else {
        // Normal + Pressed, or Off + On
        items.push_back({frames.at(0), toggle ? tr("Off") : tr("Normal")});
        items.push_back({frames.at(1), toggle ? tr("On") : tr("Pressed")});
    }
    m_preview->setItems(items, frame);
}

// ---------------------------------------------------------------- files

void MainWindow::newDesign()
{
    if (!maybeSave())
        return;
    setDesign(Design());
    setCurrentFile(QString());
    m_dirty = false;
    updateTitle();
}

void MainWindow::openPresetDialog()
{
    if (!maybeSave())
        return;
    QSettings settings;
    const QString path = QFileDialog::getOpenFileName(this, tr("Open Preset"),
        settings.value("lastPresetDir").toString(), tr("Button presets (*.json)"));
    if (!path.isEmpty())
        openPreset(path);
}

bool MainWindow::openPreset(const QString& path)
{
    Design d;
    QString err;
    if (!Design::loadFromFile(path, &d, &err)) {
        QMessageBox::warning(this, tr("Could not open preset"), err);
        return false;
    }
    // Icon paths in presets may be relative to the preset file.
    for (ButtonStyle* s : {&d.start, &d.end}) {
        QString& icon = s->icon.svgPath;
        if (!icon.isEmpty() && !icon.startsWith(QLatin1Char(':')) && QFileInfo(icon).isRelative())
            icon = QFileInfo(path).dir().filePath(icon);
    }
    setDesign(d);
    setCurrentFile(path);
    QSettings().setValue("lastPresetDir", QFileInfo(path).absolutePath());
    m_dirty = false;
    updateTitle();
    return true;
}

bool MainWindow::save()
{
    if (m_file.isEmpty())
        return saveAs();
    QString err;
    if (!m_design.saveToFile(m_file, &err)) {
        QMessageBox::warning(this, tr("Could not save preset"), err);
        return false;
    }
    m_dirty = false;
    updateTitle();
    return true;
}

bool MainWindow::saveAs()
{
    QSettings settings;
    QString path = QFileDialog::getSaveFileName(this, tr("Save Preset"),
        settings.value("lastPresetDir").toString(), tr("Button presets (*.json)"));
    if (path.isEmpty())
        return false;
    if (!path.endsWith(QLatin1String(".json"), Qt::CaseInsensitive))
        path += QLatin1String(".json");
    setCurrentFile(path);
    settings.setValue("lastPresetDir", QFileInfo(path).absolutePath());
    return save();
}

QDialog* MainWindow::devDialog(const QString& name, const QString& arg)
{
    if (name == QLatin1String("export"))
        return new ExportDialog(m_design, this);
    if (name == QLatin1String("batch"))
        return new BatchExportDialog(m_design, this);
    if (name == QLatin1String("extract")) {
        auto* d = new ExtractDialog(this);
        if (!arg.isEmpty())
            d->openSheetFile(arg);
        return d;
    }
    return nullptr;
}

void MainWindow::exportSheet()
{
    ExportDialog dlg(m_design, this);
    dlg.exec();
}

void MainWindow::batchExport()
{
    BatchExportDialog dlg(m_design, this);
    dlg.exec();
}

void MainWindow::copyToClipboard()
{
    QApplication::clipboard()->setImage(renderSheet(m_design, SheetOptions()).image);
}

bool MainWindow::maybeSave()
{
    if (!m_dirty)
        return true;
    const auto r = QMessageBox::question(this, tr("Unsaved changes"), tr("Save changes to this preset first?"),
                                         QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (r == QMessageBox::Save)
        return save();
    return r == QMessageBox::Discard;
}

void MainWindow::closeEvent(QCloseEvent* e)
{
    if (maybeSave())
        e->accept();
    else
        e->ignore();
}

void MainWindow::setCurrentFile(const QString& path)
{
    m_file = path;
    setWindowFilePath(path);
}

void MainWindow::updateTitle()
{
    const QString name = m_file.isEmpty() ? tr("Untitled") : QFileInfo(m_file).completeBaseName();
    setWindowTitle(name + QStringLiteral("[*] — Button Designer"));
    setWindowModified(m_dirty);
}
