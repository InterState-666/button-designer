#include "ArtPanel.h"
#include "NumberBox.h"

#include "ExtractDialog.h"
#include "core/Art.h"
#include "core/Trace.h"

#include <QDateTime>
#include <QDir>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QPainter>
#include <QPainterPath>
#include <QSlider>
#include <QSpinBox>
#include "core/SvgPath.h"
#include <QFontComboBox>
#include <QMessageBox>
#include <iterator>
#include <QStandardPaths>

#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <QVBoxLayout>

using namespace bd;

namespace {
bool sameFx(const ButtonStyle& a, const ButtonStyle& b)
{
    return a.toJson() == b.toJson();
}
} // namespace

ArtPanel::ArtPanel(QWidget* parent) : BoundPanel(parent)
{
    connect(this, &BoundPanel::edited, this, [this] {
        applyFxDefaults();
        emit artChanged();
        if (!sameFx(m_fx, m_fxSeen)) {
            m_fxSeen = m_fx;
            emit fxStyleEdited();
        }
    });

    QFormLayout* f = addSection(tr("Use My Own Art"), &m_art.enabled);
    m_help = new QLabel;
    m_help->setWordWrap(true);
    f->addRow(m_help);
    QLineEdit* e1 = nullptr;
    QLineEdit* e2 = nullptr;
    f->addRow(tr("Image"), fileRow(&m_art.image, &e1));
    QWidget* row2 = fileRow(&m_art.image2, &e2);
    f->addRow(tr("Second image"), row2);
    m_label1 = qobject_cast<QLabel*>(f->labelForField(e1->parentWidget()));
    m_label2 = qobject_cast<QLabel*>(f->labelForField(row2));
    addNumber(f, tr("Scale"), &m_art.scale, 1, 1000, tr(" %"));
    showRowIf(f, row2, [this] { return m_type != ControlType::Fader && m_type != ControlType::Slider; });

    QFormLayout* k = addSection(tr("Rotation Centre"));
    QWidget* autoBox = addCheck(k, tr("Auto-centre on the visible art"), &m_art.autoPivot);
    Q_UNUSED(autoBox);
    QWidget* px = addNumber(k, tr("Centre X"), &m_art.pivotX, 0, 100, tr(" %"), 1);
    QWidget* py = addNumber(k, tr("Centre Y"), &m_art.pivotY, 0, 100, tr(" %"), 1);
    auto* detect = new QPushButton(tr("Detect centre now"));
    k->addRow(QString(), detect);
    addNumber(k, tr("Angle offset"), &m_art.angleOffset, -360, 360, tr("°"), 1);
    showRowIf(k, px, [this] { return !m_art.autoPivot; });
    showRowIf(k, py, [this] { return !m_art.autoPivot; });
    showRowIf(k, detect, [this] { return !m_art.autoPivot; });
    showSectionIf(k, [this] { return m_type == ControlType::Knob; });
    connect(detect, &QPushButton::clicked, this, [this] {
        const ArtPair a = loadArt(m_art, ArtRole::Knob, 1.0);
        if (a.a.isNull())
            return;
        const QPointF c = visibleCentre(a.a.image);
        m_art.pivotX = c.x() * 100;
        m_art.pivotY = c.y() * 100;
        syncAll();
        onEdited();
    });

    QFormLayout* fx = addSection(tr("Apply Style Effects to My Art"));
    auto* fxHelp = new QLabel(tr("Use the Style tab's settings on your image. Shadows follow the image's outline, "
                                 "gloss and shine are clipped to it, and on knobs they stay still while the art "
                                 "turns."));
    fxHelp->setWordWrap(true);
    fxHelp->setText(tr("Tick an effect to use it on your image; its settings appear under it and are the "
                       "same as in the Style tab. Shadows follow the image's outline, gloss and shine are "
                       "clipped to it, and on knobs they stay still while the art turns."));
    fx->addRow(fxHelp);
    // Each effect, with its settings right under it (the same values as in the Style tab).
    auto rows = [&](std::initializer_list<QWidget*> ws, bool* flag) {
        for (QWidget* w : ws)
            showRowIf(fx, w, [flag] { return *flag; });
    };
    addCheck(fx, tr("Shadow"), &m_art.fxShadows);
    rows({addNumber(fx, tr("   Blur"), &m_fx.shadow.blur, 0, 100, tr(" px"), 1),
          addColor(fx, tr("   Color"), &m_fx.shadow.color),
          addNumber(fx, tr("   Opacity"), &m_fx.shadow.opacity, 0, 100, tr(" %")),
          addNumber(fx, tr("   Offset X"), &m_fx.shadow.offsetX, -100, 100, tr(" px")),
          addNumber(fx, tr("   Offset Y"), &m_fx.shadow.offsetY, -100, 100, tr(" px"))},
         &m_art.fxShadows);

    addCheck(fx, tr("Gloss"), &m_art.fxGloss);
    rows({addChoice<GlossType>(fx, tr("   Style"), &m_fx.gloss.type,
                               {{tr("Highlight"), GlossType::Highlight},
                                {tr("Band"), GlossType::Band},
                                {tr("Glass"), GlossType::Glass},
                                {tr("Bevel highlight"), GlossType::Bevel},
                                {tr("Bottom glow"), GlossType::BottomGlow}}),
          addNumber(fx, tr("   Opacity"), &m_fx.gloss.opacity, 0, 100, tr(" %")),
          addNumber(fx, tr("   Size"), &m_fx.gloss.sizePercent, 5, 100, tr(" %")),
          addColor(fx, tr("   Color"), &m_fx.gloss.color)},
         &m_art.fxGloss);

    addCheck(fx, tr("Shine"), &m_art.fxShine);
    rows({addChoice<ShineType>(fx, tr("   Type"), &m_fx.shine.type,
                               {{tr("Diagonal streak"), ShineType::Streak},
                                {tr("Horizontal band"), ShineType::Band},
                                {tr("Spot"), ShineType::Spot}}),
          addNumber(fx, tr("   Angle"), &m_fx.shine.angle, -90, 90, tr("°")),
          addNumber(fx, tr("   Position"), &m_fx.shine.position, -50, 150, tr(" %")),
          addNumber(fx, tr("   Width"), &m_fx.shine.width, 1, 100, tr(" %")),
          addNumber(fx, tr("   Opacity"), &m_fx.shine.opacity, 0, 100, tr(" %"))},
         &m_art.fxShine);

    addCheck(fx, tr("Reflection"), &m_art.fxReflection);
    rows({addNumber(fx, tr("   Gap"), &m_fx.reflection.gap, 0, 100, tr(" px")),
          addNumber(fx, tr("   Height"), &m_fx.reflection.heightPercent, 5, 100, tr(" %")),
          addNumber(fx, tr("   Opacity"), &m_fx.reflection.opacity, 0, 100, tr(" %")),
          addNumber(fx, tr("   Fade out"), &m_fx.reflection.fade, 0, 100, tr(" %"))},
         &m_art.fxReflection);

    addCheck(fx, tr("Label"), &m_art.fxLabel);
    auto* labelEdit = new QLineEdit;
    labelEdit->setPlaceholderText(tr("Label text"));
    connect(labelEdit, &QLineEdit::textEdited, this, [this](const QString& t) {
        m_fx.text.text = t;
        onEdited();
    });
    m_syncers.push_back([this, labelEdit] {
        if (labelEdit->text() != m_fx.text.text)
            labelEdit->setText(m_fx.text.text);
    });
    fx->addRow(tr("   Text"), labelEdit);
    auto* font = new QFontComboBox;
    connect(font, &QFontComboBox::currentFontChanged, this, [this](const QFont& f) {
        if (syncing() || m_fx.text.fontFamily == f.family())
            return;
        m_fx.text.fontFamily = f.family();
        onEdited();
    });
    m_syncers.push_back([this, font] {
        const QSignalBlocker b(font);
        font->setCurrentFont(QFont(m_fx.text.fontFamily));
    });
    fx->addRow(tr("   Font"), font);
    rows({labelEdit, font,
          addNumber(fx, tr("   Size"), &m_fx.text.size, 4, 300, tr(" px")),
          addColor(fx, tr("   Color"), &m_fx.text.color),
          addCheck(fx, tr("   Bold"), &m_fx.text.bold),
          addNumber(fx, tr("   Offset X"), &m_art.labelOffsetX, -500, 500, tr(" px")),
          addNumber(fx, tr("   Offset Y"), &m_art.labelOffsetY, -500, 500, tr(" px"))},
         &m_art.fxLabel);
    QWidget* moves = addCheck(fx, tr("   Moves when pressed"), &m_art.labelMovesWithPress);
    showRowIf(fx, moves, [this] {
        return m_art.fxLabel && (m_type == ControlType::Button || m_type == ControlType::Toggle);
    });
    auto* more = new QLabel(tr("More options (second shadow, text outline and shadow, icon, LED, gloss curve, "
                               "shine softness, reflection blur) are in the Style tab."));
    more->setWordWrap(true);
    fx->addRow(more);
    showSectionIf(fx, [this] { return m_art.enabled; });

    QFormLayout* tr2 = addSection(tr("Turn Into a Drawn Shape"));
    auto* trHelp = new QLabel(tr("Traces the outline of the image above into the Style tab's Custom shape, so "
                                 "every style option (fill, gloss, shine, border, shadows, LED, label) works on "
                                 "it. My Art is then switched off."));
    trHelp->setWordWrap(true);
    tr2->addRow(trHelp);
    addNumber(tr2, tr("Outline threshold"), &m_traceThreshold, 1, 254, tr(" alpha"));
    addNumber(tr2, tr("Simplify"), &m_traceSimplify, 0, 20, tr(" px"), 1);
    addCheck(tr2, tr("Smooth curves"), &m_traceSmooth);
    addCheck(tr2, tr("Keep holes"), &m_traceHoles);
    addCheck(tr2, tr("Use the image as the fill too"), &m_traceFill);
    auto* useShape = new QPushButton(tr("Use as Shape"));
    tr2->addRow(QString(), useShape);
    connect(useShape, &QPushButton::clicked, this, &ArtPanel::convertToShape);

    QFormLayout* gl = addSection(tr("Gloss on My Art"), &m_art.gloss);
    addChoice<int>(gl, tr("Style"), &m_art.glossType, {{tr("Soft fade"), 0}, {tr("Glass (curved edge)"), 1}});
    addNumber(gl, tr("Opacity"), &m_art.glossOpacity, 0, 100, tr(" %"));
    addNumber(gl, tr("Size"), &m_art.glossSize, 1, 100, tr(" % of height"));

    m_visibility.push_back([this] { relabel(); });
    finishBuild();
    syncAll();
}

QWidget* ArtPanel::fileRow(QString* path, QLineEdit** editOut)
{
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    auto* edit = new QLineEdit;
    edit->setPlaceholderText(tr("PNG or SVG file"));
    auto* browse = new QPushButton(tr("Choose…"));
    auto* clear = new QPushButton(tr("Clear"));
    auto* extract = new QPushButton(tr("Extract…"));
    extract->setToolTip(tr("Cut a shape out of one frame of a sprite sheet"));
    h->addWidget(edit, 1);
    h->addWidget(browse);
    h->addWidget(extract);
    h->addWidget(clear);
    connect(extract, &QPushButton::clicked, this, &ArtPanel::openExtractor);
    *editOut = edit;
    connect(edit, &QLineEdit::editingFinished, this, [this, edit, path] {
        if (*path != edit->text()) {
            *path = edit->text();
            onEdited();
        }
    });
    connect(browse, &QPushButton::clicked, this, [this, edit, path] {
        QSettings s;
        const QString file = QFileDialog::getOpenFileName(this, tr("Choose Art"), s.value("lastArtDir").toString(),
                                                          tr("Images (*.png *.svg *.jpg *.webp)"));
        if (file.isEmpty())
            return;
        s.setValue("lastArtDir", QFileInfo(file).absolutePath());
        *path = file;
        edit->setText(file);
        onEdited();
    });
    connect(clear, &QPushButton::clicked, this, [this, edit, path] {
        path->clear();
        edit->clear();
        onEdited();
    });
    m_syncers.push_back([edit, path] {
        QSignalBlocker b(edit);
        edit->setText(*path);
    });
    return row;
}

void ArtPanel::openExtractor()
{
    ExtractDialog dlg(this);
    if (dlg.exec() != QDialog::Accepted || dlg.resultFile().isEmpty())
        return;
    if (dlg.useAs() == 2)
        m_art.image2 = dlg.resultFile();
    else
        m_art.image = dlg.resultFile();
    m_art.enabled = true;
    syncAll();
    onEdited();
    if (dlg.useAs() == 3)
        convertToShape();
}

void ArtPanel::setFxStyle(const ButtonStyle& style)
{
    m_fx = style;
    m_fxSeen = style;
    syncAll();
}

void ArtPanel::applyFxDefaults()
{
    // Turning an effect on here also turns it on in the style, with visible settings.
    bool changed = false;
    if (m_art.fxShadows && !m_seenShadows && !m_fx.shadow.enabled) {
        m_fx.shadow.enabled = true;
        m_fx.shadow.blur = std::max<qreal>(m_fx.shadow.blur, 6);
        m_fx.shadow.offsetY = m_fx.shadow.offsetY == 0 ? 4 : m_fx.shadow.offsetY;
        m_fx.shadow.opacity = m_fx.shadow.opacity <= 0 ? 50 : m_fx.shadow.opacity;
        changed = true;
    }
    if (m_art.fxGloss && !m_seenGloss && !m_fx.gloss.enabled) {
        m_fx.gloss.enabled = true;
        m_fx.gloss.opacity = m_fx.gloss.opacity <= 0 ? 45 : m_fx.gloss.opacity;
        changed = true;
    }
    if (m_art.fxShine && !m_seenShine && !m_fx.shine.enabled) {
        m_fx.shine.enabled = true;
        m_fx.shine.opacity = m_fx.shine.opacity <= 0 ? 55 : m_fx.shine.opacity;
        changed = true;
    }
    if (m_art.fxReflection && !m_seenReflection && !m_fx.reflection.enabled) {
        m_fx.reflection.enabled = true;
        m_fx.reflection.opacity = m_fx.reflection.opacity <= 0 ? 35 : m_fx.reflection.opacity;
        changed = true;
    }
    if (m_art.fxLabel && !m_seenLabel && m_fx.text.text.trimmed().isEmpty()) {
        m_fx.text.text = tr("Button");
        changed = true;
    }
    // While an effect is ticked here it stays on in the style.
    if (m_art.fxShadows && !m_fx.shadow.enabled) { m_fx.shadow.enabled = true; changed = true; }
    if (m_art.fxGloss && !m_fx.gloss.enabled) { m_fx.gloss.enabled = true; changed = true; }
    if (m_art.fxShine && !m_fx.shine.enabled) { m_fx.shine.enabled = true; changed = true; }
    if (m_art.fxReflection && !m_fx.reflection.enabled) { m_fx.reflection.enabled = true; changed = true; }
    m_seenShadows = m_art.fxShadows;
    m_seenGloss = m_art.fxGloss;
    m_seenShine = m_art.fxShine;
    m_seenReflection = m_art.fxReflection;
    m_seenLabel = m_art.fxLabel;
    if (changed)
        syncAll();
}

void ArtPanel::convertToShape()
{
    ArtRole role = ArtRole::Button;
    switch (m_type) {
    case ControlType::Button: role = ArtRole::Button; break;
    case ControlType::Toggle: role = ArtRole::Toggle; break;
    case ControlType::Knob: role = ArtRole::Knob; break;
    case ControlType::Fader:
    case ControlType::Slider: role = ArtRole::Cap; break;
    case ControlType::Meter: role = ArtRole::Meter; break;
    case ControlType::Strip: return; // strips have no art of their own
    }
    const ArtPair a = loadArt(m_art, role, 1.0);
    if (a.a.isNull()) {
        QMessageBox::information(this, tr("Use as Shape"), tr("Choose an image first."));
        return;
    }
    QImage img = a.a.image;
    img.setDevicePixelRatio(1.0);

    // Ask what the traced shape becomes in the designer, with the outline options and a preview.
    // (Not a knob: knob bodies are only circles, squares or triangles.)
    const std::pair<QString, ControlType> kinds[] = {
        {tr("Button"), ControlType::Button},
        {tr("Toggle (Off / On)"), ControlType::Toggle},
        {tr("Fader cap (vertical)"), ControlType::Fader},
        {tr("Slider cap (horizontal)"), ControlType::Slider},
        {tr("Meter housing"), ControlType::Meter},
    };
    QSettings settings;
    const int lastKind = settings.value(QStringLiteral("useAsShape/kind"), -1).toInt();
    QDialog dlg(this);
    dlg.setWindowTitle(tr("Use as Shape"));
    auto* form = new QFormLayout;
    auto* kind = new QComboBox;
    int current = 0;
    for (int i = 0; i < int(std::size(kinds)); ++i) {
        kind->addItem(kinds[i].first);
        if (kinds[i].second == m_type)
            current = i;
    }
    kind->setCurrentIndex(lastKind >= 0 && lastKind < kind->count() ? lastKind : current);
    form->addRow(tr("Use this shape as"), kind);
    auto* thr = new IntBox;
    thr->setRange(1, 254);
    thr->setValue(int(m_traceThreshold));
    form->addRow(tr("Outline threshold"), thr);
    auto* simp = new NumBox;
    simp->setRange(0, 20);
    simp->setDecimals(1);
    simp->setSingleStep(0.5);
    simp->setSuffix(tr(" px"));
    simp->setValue(m_traceSimplify);
    form->addRow(tr("Simplify"), simp);
    auto* smooth = new QCheckBox(tr("Smooth curves"));
    smooth->setChecked(m_traceSmooth);
    auto* holes = new QCheckBox(tr("Keep holes"));
    holes->setChecked(m_traceHoles);
    auto* smoothing = new QSlider(Qt::Horizontal);
    smoothing->setRange(0, 100);
    smoothing->setValue(int(m_traceSmoothing));
    smoothing->setToolTip(tr("Smooths the traced edge so it has no jagged steps or bumps"));
    form->addRow(tr("Edge smoothing"), sliderWithBox(smoothing, tr(" %")));
    auto* specks = new IntBox;
    specks->setRange(0, 5000);
    specks->setSuffix(tr(" px²"));
    specks->setValue(int(m_traceSpecks));
    specks->setToolTip(tr("Stray bits smaller than this are left out"));
    form->addRow(tr("Remove specks below"), specks);
    auto* pinholes = new QCheckBox(tr("Fill pinholes"));
    pinholes->setChecked(m_tracePinholes);
    auto* useFill = new QCheckBox(tr("Use the image as the fill too"));
    useFill->setChecked(m_traceFill);
    form->addRow(QString(), smooth);
    form->addRow(QString(), holes);
    form->addRow(QString(), pinholes);
    form->addRow(QString(), useFill);
    auto* preview = new QLabel;
    preview->setMinimumSize(220, 220);
    preview->setAlignment(Qt::AlignCenter);
    preview->setStyleSheet(QStringLiteral("background:#3a3a3e; border-radius:6px;"));
    auto* info = new QLabel;
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Use as Shape"));
    auto* side = new QVBoxLayout;
    side->addLayout(form);
    side->addStretch(1);
    auto* row = new QHBoxLayout;
    row->addWidget(preview);
    row->addLayout(side);
    auto* root = new QVBoxLayout(&dlg);
    root->addLayout(row);
    root->addWidget(info);
    root->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    TraceResult t;
    auto options = [&] {
        TraceOptions o;
        o.alphaThreshold = thr->value();
        o.simplify = simp->value();
        o.smooth = smooth->isChecked();
        o.keepHoles = holes->isChecked();
        o.edgeSmoothing = smoothing->value();
        o.minArea = specks->value();
        o.fillPinholes = pinholes->isChecked();
        o.minHoleArea = std::max(30, specks->value());
        return o;
    };
    auto retrace = [&] {
        t = traceOutline(img, options());
        const QSize box(220, 220);
        QImage pic(box, QImage::Format_ARGB32_Premultiplied);
        pic.fill(Qt::transparent);
        QPainter p(&pic);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal k = std::min(200.0 / std::max(1, img.width()), 200.0 / std::max(1, img.height()));
        p.translate((box.width() - img.width() * k) / 2.0, (box.height() - img.height() * k) / 2.0);
        p.scale(k, k);
        p.setOpacity(useFill->isChecked() ? 0.55 : 0.2);
        p.drawImage(QPointF(0, 0), img);
        p.setOpacity(1.0);
        QString err;
        QPainterPath path = parseSvgPath(t.pathData, &err);
        path.setFillRule(Qt::OddEvenFill);
        p.fillPath(path, QColor(56, 189, 248, 70));
        p.setPen(QPen(QColor(56, 189, 248), 1.5 / k));
        p.drawPath(path);
        p.end();
        preview->setPixmap(QPixmap::fromImage(pic));
        info->setText(t.pathData.isEmpty() ? tr("No outline found: try a lower outline threshold.")
                                           : tr("%1 outline(s), %2 × %3 px")
                                                 .arg(t.loops)
                                                 .arg(qRound(t.bounds.width()))
                                                 .arg(qRound(t.bounds.height())));
        buttons->button(QDialogButtonBox::Ok)->setEnabled(!t.pathData.isEmpty());
    };
    connect(thr, &QSpinBox::valueChanged, &dlg, retrace);
    connect(simp, &QDoubleSpinBox::valueChanged, &dlg, retrace);
    connect(smooth, &QCheckBox::toggled, &dlg, retrace);
    connect(holes, &QCheckBox::toggled, &dlg, retrace);
    connect(useFill, &QCheckBox::toggled, &dlg, retrace);
    connect(smoothing, &QSlider::valueChanged, &dlg, retrace);
    connect(specks, &QSpinBox::valueChanged, &dlg, retrace);
    connect(pinholes, &QCheckBox::toggled, &dlg, retrace);
    retrace();
    if (dlg.exec() != QDialog::Accepted || t.pathData.isEmpty() || t.bounds.isEmpty())
        return;

    m_traceThreshold = thr->value();
    m_traceSimplify = simp->value();
    m_traceSmooth = smooth->isChecked();
    m_traceHoles = holes->isChecked();
    m_traceFill = useFill->isChecked();
    m_traceSmoothing = smoothing->value();
    m_traceSpecks = specks->value();
    m_tracePinholes = pinholes->isChecked();
    settings.setValue(QStringLiteral("useAsShape/kind"), kind->currentIndex());
    const ControlType target = kinds[kind->currentIndex()].second;

    QString fill;
    if (m_traceFill) {
        // The fill is cropped to the outline so "Stretch" lines it up with the shape exactly.
        QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
        dir.mkpath(QStringLiteral("Converted"));
        dir.cd(QStringLiteral("Converted"));
        fill = dir.filePath(QStringLiteral("%1-fill-%2.png")
                                .arg(QFileInfo(m_art.image).completeBaseName())
                                .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-hhmmss"))));
        // Defringed and with colour bled past the edge, so the antialiased shape edge shows no halo.
        if (!cleanEdges(img, 12, 4).copy(t.bounds.toAlignedRect()).save(fill, "PNG"))
            fill.clear();
    }
    m_art.enabled = false;
    syncAll();
    emit useAsShape(t.pathData, t.bounds.size(), fill, target);
}

void ArtPanel::setArt(const ArtSettings& art, ControlType type)
{
    m_art = art;
    m_type = type;
    m_seenShadows = art.fxShadows;
    m_seenGloss = art.fxGloss;
    m_seenShine = art.fxShine;
    m_seenReflection = art.fxReflection;
    m_seenLabel = art.fxLabel;
    syncAll();
}

void ArtPanel::relabel()
{
    QString one, two, help;
    switch (m_type) {
    case ControlType::Button:
        one = tr("Normal"); two = tr("Pressed");
        help = tr("Pressed is optional: without it the Normal image is darkened and nudged. A layered SVG "
                  "with groups id=\"normal\" and id=\"pressed\" fills both.");
        break;
    case ControlType::Toggle:
        one = tr("Off"); two = tr("On");
        help = tr("A layered SVG with groups id=\"off\" and id=\"on\" fills both.");
        break;
    case ControlType::Knob:
        one = tr("Knob or body"); two = tr("Pointer");
        help = tr("Draw the knob pointing at 12 o'clock. With a pointer image (same canvas size) only the "
                  "pointer turns. A layered SVG with id=\"body\" and id=\"pointer\" fills both. The value "
                  "arc and ticks from the Control tab still apply.");
        break;
    case ControlType::Fader:
    case ControlType::Slider:
        one = tr("Cap"); two = QString();
        help = tr("The cap image slides along the drawn track.");
        break;
    case ControlType::Meter:
        one = tr("Off (unlit)"); two = tr("On (lit)");
        help = tr("The lit image is revealed up to the value. A layered SVG with id=\"off\" and id=\"on\" "
                  "fills both. With one image, it is shown dimmed and lit.");
        break;
    case ControlType::Strip:
        break;
    }
    if (m_label1) m_label1->setText(one);
    if (m_label2) m_label2->setText(two);
    m_help->setText(help);
}
