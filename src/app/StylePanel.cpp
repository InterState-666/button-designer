#include "StylePanel.h"

#include "ColorButton.h"
#include "IconPicker.h"
#include "core/ButtonRenderer.h"
#include "core/Controls.h"
#include "core/SvgPath.h"
#include <QFile>
#include <QLineEdit>

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QPainter>
#include <QToolButton>
#include <cmath>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

using namespace bd;

StylePanel::StylePanel(QWidget* parent) : BoundPanel(parent)
{
    connect(this, &BoundPanel::edited, this, &StylePanel::styleChanged);
    buildText();
    buildIcon();
    buildFill();
    buildShape();
    buildEffects();
    buildLed();
    buildPressed();
    buildTransform();
    finishBuild();
    setStyle(m_style);
}

void StylePanel::setStyle(const ButtonStyle& style)
{
    m_style = style;
    syncAll();
    emit styleChanged();
}

// ---------------------------------------------------------------- sections

void StylePanel::buildText()
{
    QFormLayout* f = addSection(tr("Text"));
    auto* edit = new QPlainTextEdit;
    edit->setFixedHeight(54);
    edit->setPlaceholderText(tr("Button label (Return for a new line)"));
    connect(edit, &QPlainTextEdit::textChanged, this, [this, edit] {
        if (syncing())
            return;
        m_style.text.text = edit->toPlainText();
        onEdited();
    });
    m_syncers.push_back([this, edit] {
        if (edit->toPlainText() != m_style.text.text)
            edit->setPlainText(m_style.text.text);
    });
    f->addRow(tr("Label"), edit);
    // A strip's labels are set per option in the Control tab.
    showRowIf(f, edit, [this] { return m_type != ControlType::Strip; });

    addColor(f, tr("Color"), &m_style.text.color);
    addNumber(f, tr("Size"), &m_style.text.size, 4, 300, tr(" px"));

    auto* font = new QFontComboBox;
    font->setEditable(true);
    connect(font, &QFontComboBox::currentFontChanged, this, [this](const QFont& fnt) {
        m_style.text.fontFamily = fnt.family();
        onEdited();
    });
    m_syncers.push_back([this, font] {
        QSignalBlocker b(font);
        font->setCurrentFont(QFont(m_style.text.fontFamily));
        font->setEditText(m_style.text.fontFamily);
    });
    f->addRow(tr("Font"), font);

    addCheck(f, tr("Bold"), &m_style.text.bold);
    addCheck(f, tr("Italic"), &m_style.text.italic);

    QFormLayout* o = addSection(tr("Text Outline"), &m_style.textOutline.enabled);
    addNumber(o, tr("Size"), &m_style.textOutline.size, 0, 20, tr(" px"), 1);
    addColor(o, tr("Color"), &m_style.textOutline.color);

    QFormLayout* s = addSection(tr("Text Shadow"), &m_style.textShadow.enabled);
    addNumber(s, tr("Blur"), &m_style.textShadow.blur, 0, 50, tr(" px"), 1);
    addColor(s, tr("Color"), &m_style.textShadow.color);
    addNumber(s, tr("Opacity"), &m_style.textShadow.opacity, 0, 100, tr(" %"));
    addNumber(s, tr("Offset X"), &m_style.textShadow.offsetX, -50, 50, tr(" px"));
    addNumber(s, tr("Offset Y"), &m_style.textShadow.offsetY, -50, 50, tr(" px"));
}

void StylePanel::buildIcon()
{
    QFormLayout* f = addSection(tr("Icon"));

    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    auto* choose = new QPushButton;
    auto* file = new QPushButton(tr("SVG…"));
    auto* clear = new QPushButton(tr("Clear"));
    file->setToolTip(tr("Use your own SVG file"));
    h->addWidget(choose, 1);
    h->addWidget(file);
    h->addWidget(clear);
    f->addRow(tr("Icon"), row);

    auto refreshName = [this, choose] {
        choose->setText(IconPicker::displayName(m_style.icon.svgPath));
        choose->setToolTip(m_style.icon.svgPath);
    };
    m_syncers.push_back(refreshName);
    connect(choose, &QPushButton::clicked, this, [this, refreshName] {
        IconPicker picker(m_style.icon.svgPath, this);
        if (picker.exec() == QDialog::Accepted && !picker.selectedPath().isEmpty()) {
            m_style.icon.svgPath = picker.selectedPath();
            refreshName();
            onEdited();
        }
    });
    connect(file, &QPushButton::clicked, this, [this, refreshName] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Choose SVG Icon"), {},
                                                          tr("SVG images (*.svg)"));
        if (!path.isEmpty()) {
            m_style.icon.svgPath = path;
            refreshName();
            onEdited();
        }
    });
    connect(clear, &QPushButton::clicked, this, [this, refreshName] {
        m_style.icon.svgPath.clear();
        refreshName();
        onEdited();
    });

    QWidget* pos = addChoice<IconPosition>(f, tr("Position"), &m_style.icon.position,
                                           {{tr("Before text"), IconPosition::Before},
                                            {tr("After text"), IconPosition::After}});
    QWidget* size = addNumber(f, tr("Size"), &m_style.icon.sizePercent, 10, 400, tr(" % of text"));
    QWidget* gap = addNumber(f, tr("Spacing"), &m_style.icon.spacing, 0, 100, tr(" px"));
    for (QWidget* w : {pos, size, gap})
        showRowIf(f, w, [this] { return !m_style.icon.svgPath.isEmpty(); });
}

void StylePanel::buildFill()
{
    QFormLayout* f = addSection(tr("Button Fill"));
    addChoice<FillType>(f, tr("Style"), &m_style.fill.type,
                        {{tr("Solid color"), FillType::Solid},
                         {tr("Horizontal gradient"), FillType::Horizontal},
                         {tr("Vertical gradient"), FillType::Vertical},
                         {tr("Radial gradient"), FillType::Radial},
                         {tr("Linear gradient (angle)"), FillType::Linear},
                         {tr("Image"), FillType::Image}});
    QWidget* c1 = addColor(f, tr("Color 1"), &m_style.fill.color1);
    QWidget* c2 = addColor(f, tr("Color 2"), &m_style.fill.color2);
    QWidget* angle = addNumber(f, tr("Angle"), &m_style.fill.angle, -360, 360, tr("°"));
    QWidget* mid = addCheck(f, tr("Three colors"), &m_style.fill.useMiddle);
    QWidget* midColor = addColor(f, tr("Middle color"), &m_style.fill.middleColor);
    QWidget* midPos = addNumber(f, tr("Middle position"), &m_style.fill.middlePosition, 0, 100, tr(" %"));
    addNumber(f, tr("Fill opacity"), &m_style.fill.opacity, 0, 100, tr(" %"));

    // Image fill: file, fit, scale and offset.
    auto* imgRow = new QWidget;
    auto* ih = new QHBoxLayout(imgRow);
    ih->setContentsMargins(0, 0, 0, 0);
    auto* imgEdit = new QLineEdit;
    imgEdit->setPlaceholderText(tr("PNG, JPG or SVG file"));
    auto* imgBrowse = new QPushButton(tr("Choose…"));
    ih->addWidget(imgEdit, 1);
    ih->addWidget(imgBrowse);
    f->addRow(tr("Image"), imgRow);
    connect(imgEdit, &QLineEdit::editingFinished, this, [this, imgEdit] {
        if (m_style.fill.imagePath != imgEdit->text()) {
            m_style.fill.imagePath = imgEdit->text();
            onEdited();
        }
    });
    connect(imgBrowse, &QPushButton::clicked, this, [this, imgEdit] {
        const QString file = QFileDialog::getOpenFileName(this, tr("Choose Fill Image"),
                                                          QFileInfo(m_style.fill.imagePath).absolutePath(),
                                                          tr("Images (*.png *.jpg *.jpeg *.webp *.svg)"));
        if (file.isEmpty())
            return;
        m_style.fill.imagePath = file;
        imgEdit->setText(file);
        onEdited();
    });
    m_syncers.push_back([this, imgEdit] {
        const QSignalBlocker b(imgEdit);
        imgEdit->setText(m_style.fill.imagePath);
    });
    QWidget* fit = addChoice<ImageFit>(f, tr("Fit"), &m_style.fill.imageFit,
                                       {{tr("Stretch to the shape"), ImageFit::Stretch},
                                        {tr("Cover (crop to fill)"), ImageFit::Cover},
                                        {tr("Contain (whole image)"), ImageFit::Contain}});
    QWidget* isc = addNumber(f, tr("Image scale"), &m_style.fill.imageScale, 1, 1000, tr(" %"));
    QWidget* iox = addNumber(f, tr("Image offset X"), &m_style.fill.imageOffsetX, -2000, 2000, tr(" px"));
    QWidget* ioy = addNumber(f, tr("Image offset Y"), &m_style.fill.imageOffsetY, -2000, 2000, tr(" px"));
    for (QWidget* w : {imgRow, fit, isc, iox, ioy})
        showRowIf(f, w, [this] { return m_style.fill.type == FillType::Image; });

    auto gradient = [this] { return m_style.fill.type != FillType::Solid && m_style.fill.type != FillType::Image; };
    showRowIf(f, c2, gradient);
    showRowIf(f, mid, gradient);
    showRowIf(f, midColor, [this, gradient] { return gradient() && m_style.fill.useMiddle; });
    showRowIf(f, midPos, [this, gradient] { return gradient() && m_style.fill.useMiddle; });
    showRowIf(f, angle, [this] { return m_style.fill.type == FillType::Linear; });

    // Name the two colors after where they sit, like the web generator does.
    auto* l1 = qobject_cast<QLabel*>(f->labelForField(c1));
    auto* l2 = qobject_cast<QLabel*>(f->labelForField(c2));
    m_visibility.push_back([this, l1, l2] {
        switch (m_style.fill.type) {
        case FillType::Solid: l1->setText(tr("Button color")); break;
        case FillType::Horizontal: l1->setText(tr("Left")); l2->setText(tr("Right")); break;
        case FillType::Vertical: l1->setText(tr("Top")); l2->setText(tr("Bottom")); break;
        case FillType::Radial: l1->setText(tr("Center")); l2->setText(tr("Edge")); break;
        case FillType::Linear: l1->setText(tr("Start")); l2->setText(tr("End")); break;
        case FillType::Image: l1->setText(tr("If image missing")); break;
        }
    });
}

void StylePanel::buildShape()
{
    QFormLayout* f = addSection(tr("Size and Shape"));

    // Quick shape buttons. Square and Circle also switch to a fixed, equal size.
    struct Quick { QString name; ShapeType type; bool pill; bool equalSides; };
    const std::vector<Quick> quick = {
        {tr("Square"), ShapeType::Rectangle, false, true},
        {tr("Rectangle"), ShapeType::Rectangle, false, false},
        {tr("Pill"), ShapeType::Rectangle, true, false},
        {tr("Circle"), ShapeType::Ellipse, false, true},
        {tr("Ellipse"), ShapeType::Ellipse, false, false},
        {tr("Triangle"), ShapeType::Triangle, false, false},
        {tr("Diamond"), ShapeType::Diamond, false, false},
        {tr("Pentagon"), ShapeType::Pentagon, false, false},
        {tr("Hexagon"), ShapeType::Hexagon, false, false},
        {tr("Octagon"), ShapeType::Octagon, false, false},
        {tr("Star"), ShapeType::Star, false, false},
    };
    auto* grid = new QWidget;
    auto* g = new QGridLayout(grid);
    g->setContentsMargins(0, 0, 0, 0);
    g->setSpacing(4);
    const qreal dpr = devicePixelRatioF();
    std::vector<QToolButton*> quickButtons;
    for (size_t i = 0; i < quick.size(); ++i) {
        const Quick q = quick[i];
        auto* b = new QToolButton;
        quickButtons.push_back(b);
        b->setToolTip(q.name);
        b->setIconSize(QSize(26, 26));
        b->setFixedSize(34, 34);

        // Draw the shape as the button's icon.
        ShapeStyle preview;
        preview.type = q.type;
        preview.pill = q.pill;
        preview.radius = 2;
        const QRectF r = q.equalSides ? QRectF(4, 4, 18, 18)
                         : (q.type == ShapeType::Rectangle || q.type == ShapeType::Ellipse)
                               ? QRectF(1, 6, 24, 14) : QRectF(2, 2, 22, 22);
        QPixmap pm(QSize(26, 26) * dpr);
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillPath(ButtonRenderer::buttonShape(r, preview), palette().color(QPalette::ButtonText));
        p.end();
        b->setIcon(QIcon(pm));

        connect(b, &QToolButton::clicked, this, [this, q] {
            m_style.shape.type = q.type;
            m_style.shape.pill = q.pill;
            if (q.equalSides) {
                const QSizeF body = ButtonRenderer::layout(m_style).buttonRect.size();
                const qreal side = std::max(body.width(), body.height());
                m_style.shape.mode = SizeMode::Fixed;
                m_style.shape.width = m_style.shape.height = std::ceil(side);
            }
            setStyle(m_style); // sync every control, then notify
        });
        g->addWidget(b, int(i) / 6, int(i) % 6);
    }
    f->addRow(tr("Quick shapes"), grid);
    // Knobs: only Square, Circle and Triangle.
    auto knob = [this] { return m_type == ControlType::Knob; };
    m_visibility.push_back([knob, quick, quickButtons, g] {
        int shown = 0;
        for (size_t i = 0; i < quick.size(); ++i) {
            const bool ok = !knob() || (isKnobShape(quick[i].type) && !quick[i].pill &&
                                        (quick[i].equalSides || quick[i].type == ShapeType::Triangle));
            quickButtons[i]->setVisible(ok);
            if (ok) { // repack so the shown buttons sit together
                g->removeWidget(quickButtons[i]);
                g->addWidget(quickButtons[i], shown / 6, shown % 6);
                ++shown;
            }
        }
    });

    QWidget* shapeChoice = addChoice<ShapeType>(f, tr("Shape"), &m_style.shape.type,
                         {{tr("Rectangle"), ShapeType::Rectangle}, {tr("Ellipse / circle"), ShapeType::Ellipse},
                          {tr("Triangle"), ShapeType::Triangle},   {tr("Diamond"), ShapeType::Diamond},
                          {tr("Pentagon"), ShapeType::Pentagon},   {tr("Hexagon"), ShapeType::Hexagon},
                          {tr("Octagon"), ShapeType::Octagon},     {tr("Star"), ShapeType::Star},
                          {tr("Custom (SVG path)"), ShapeType::Custom}});
    // Knobs list only their three shapes (the list is rebuilt: hidden rows still show in macOS popups).
    if (auto* combo = qobject_cast<QComboBox*>(shapeChoice)) {
        std::vector<std::pair<QString, int>> all;
        for (int i = 0; i < combo->count(); ++i)
            all.emplace_back(combo->itemText(i), combo->itemData(i).toInt());
        m_visibility.push_back([this, knob, combo, all] {
            const bool k = knob();
            if (combo->property("bdKnobList").toBool() == k && combo->count() > 0)
                return;
            QSignalBlocker block(combo);
            combo->clear();
            for (const auto& [text, v] : all)
                if (!k || isKnobShape(ShapeType(v)))
                    combo->addItem(text, v);
            combo->setProperty("bdKnobList", k);
            combo->setCurrentIndex(combo->findData(int(m_style.shape.type)));
        });
    }

    // Custom shape: SVG path data, typed, or loaded from an .svg file.
    auto* pathRow = new QWidget;
    auto* ph = new QHBoxLayout(pathRow);
    ph->setContentsMargins(0, 0, 0, 0);
    auto* pathEdit = new QLineEdit;
    pathEdit->setPlaceholderText(tr("SVG path, e.g. M0 0 H100 V60 L50 80 L0 60 Z"));
    auto* pathStatus = new QLabel;
    pathStatus->setStyleSheet(QStringLiteral("color: #c2410c"));
    auto* loadSvg = new QToolButton;
    loadSvg->setText(tr("From SVG…"));
    ph->addWidget(pathEdit, 1);
    ph->addWidget(loadSvg);
    auto checkPath = [pathStatus](const QString& d) {
        QString err;
        if (!d.trimmed().isEmpty())
            parseSvgPath(d, &err);
        pathStatus->setText(err);
    };
    connect(pathEdit, &QLineEdit::editingFinished, this, [this, pathEdit, checkPath] {
        if (pathEdit->text() == m_style.shape.customPath)
            return;
        m_style.shape.customPath = pathEdit->text().trimmed();
        checkPath(m_style.shape.customPath);
        onEdited();
    });
    connect(loadSvg, &QToolButton::clicked, this, [this, pathEdit, checkPath] {
        const QString file = QFileDialog::getOpenFileName(this, tr("Use the outline of an SVG"), QString(),
                                                          tr("SVG files (*.svg)"));
        if (file.isEmpty())
            return;
        QFile f(file);
        if (!f.open(QIODevice::ReadOnly))
            return;
        m_style.shape.customPath = extractPathData(QString::fromUtf8(f.readAll()));
        pathEdit->setText(m_style.shape.customPath);
        checkPath(m_style.shape.customPath);
        onEdited();
    });
    m_syncers.push_back([this, pathEdit, checkPath] {
        QSignalBlocker b(pathEdit);
        pathEdit->setText(m_style.shape.customPath);
        pathEdit->setCursorPosition(0);
        checkPath(m_style.shape.customPath);
    });
    f->addRow(tr("Path"), pathRow);
    f->addRow(QString(), pathStatus);
    showRowIf(f, pathRow, [this] { return m_style.shape.type == ShapeType::Custom; });
    showRowIf(f, pathStatus, [this] { return m_style.shape.type == ShapeType::Custom; });
    QWidget* modeRow = addChoice<SizeMode>(f, tr("Size"), &m_style.shape.mode,
                        {{tr("Fit to text"), SizeMode::FitText}, {tr("Fixed size"), SizeMode::Fixed}});
    QWidget* w = addNumber(f, tr("Width"), &m_style.shape.width, 1, 4000, tr(" px"));
    QWidget* h = addNumber(f, tr("Height"), &m_style.shape.height, 1, 4000, tr(" px"));
    QWidget* px = addNumber(f, tr("Padding X"), &m_style.shape.paddingX, 0, 500, tr(" px"));
    QWidget* py = addNumber(f, tr("Padding Y"), &m_style.shape.paddingY, 0, 500, tr(" px"));
    QWidget* pill = addCheck(f, tr("Pill shape"), &m_style.shape.pill);
    QWidget* r = addNumber(f, tr("Corner rounding"), &m_style.shape.radius, 0, 1000, tr(" px"));

    // A knob has one size: the diameter of the circle its body fits in.
    auto fixed = [this, knob] { return knob() || m_style.shape.mode == SizeMode::Fixed; };
    auto rect = [this] { return m_style.shape.type == ShapeType::Rectangle; };
    showRowIf(f, modeRow, [knob] { return !knob(); });
    showRowIf(f, w, fixed);
    showRowIf(f, h, [fixed, knob] { return fixed() && !knob(); });
    showRowIf(f, px, [fixed] { return !fixed(); });
    showRowIf(f, py, [fixed] { return !fixed(); });
    showRowIf(f, pill, [rect, knob] { return rect() && !knob(); });
    m_visibility.push_back([f, w, knob] {
        if (auto* label = qobject_cast<QLabel*>(f->labelForField(w)))
            label->setText(knob() ? tr("Diameter") : tr("Width"));
    });
    showRowIf(f, r, [this, rect] {
        return m_style.shape.type != ShapeType::Ellipse && m_style.shape.type != ShapeType::Custom &&
               !(rect() && m_style.shape.pill);
    });

    QFormLayout* b = addSection(tr("Border"), &m_style.border.enabled);
    addNumber(b, tr("Size"), &m_style.border.size, 0, 50, tr(" px"), 1);
    addColor(b, tr("Color"), &m_style.border.color);
}

void StylePanel::buildEffects()
{
    GlossStyle& gl = m_style.gloss;
    QFormLayout* g = addSection(tr("Gloss"), &gl.enabled);
    addChoice<GlossType>(g, tr("Style"), &gl.type,
                         {{tr("Highlight"), GlossType::Highlight}, {tr("Band"), GlossType::Band},
                          {tr("Glass (curved edge)"), GlossType::Glass},
                          {tr("Bevel highlight (rim light)"), GlossType::Bevel},
                          {tr("Bottom glow"), GlossType::BottomGlow}});
    addColor(g, tr("Color"), &gl.color);
    addNumber(g, tr("Opacity"), &gl.opacity, 0, 100, tr(" %"));
    addNumber(g, tr("Size"), &gl.sizePercent, 0, 100, tr(" % of height"));
    QWidget* curve = addNumber(g, tr("Curve"), &gl.curve, 0, 100, tr(" %"));
    showRowIf(g, curve, [&gl] { return gl.type == GlossType::Glass || gl.type == GlossType::BottomGlow; });
    QWidget* inset = addNumber(g, tr("Inset"), &gl.inset, 0, 50, tr(" px"), 1);
    showRowIf(g, inset, [&gl] { return gl.type != GlossType::Band; });

    ShineStyle& sh = m_style.shine;
    QFormLayout* sn = addSection(tr("Shine"), &sh.enabled);
    addChoice<ShineType>(sn, tr("Type"), &sh.type,
                         {{tr("Diagonal streak"), ShineType::Streak}, {tr("Horizontal band"), ShineType::Band},
                          {tr("Spot"), ShineType::Spot}});
    QWidget* ang = addNumber(sn, tr("Angle"), &sh.angle, -89, 89, tr("°"));
    showRowIf(sn, ang, [&sh] { return sh.type == ShineType::Streak; });
    QWidget* pos = addNumber(sn, tr("Position"), &sh.position, -50, 150, tr(" %"));
    pos->setToolTip(tr("Set a different position on the End style to sweep the shine across in an animation."));
    addNumber(sn, tr("Width"), &sh.width, 1, 100, tr(" %"));
    addNumber(sn, tr("Softness"), &sh.softness, 0, 100, tr(" %"));
    addColor(sn, tr("Color"), &sh.color);
    addNumber(sn, tr("Opacity"), &sh.opacity, 0, 100, tr(" %"));

    ReflectionStyle& rf = m_style.reflection;
    QFormLayout* r = addSection(tr("Reflection"), &rf.enabled);
    addNumber(r, tr("Gap"), &rf.gap, 0, 100, tr(" px"));
    addNumber(r, tr("Height"), &rf.heightPercent, 1, 100, tr(" % of the control"));
    addNumber(r, tr("Opacity"), &rf.opacity, 0, 100, tr(" %"));
    addNumber(r, tr("Fade out"), &rf.fade, 0, 100, tr(" %"));
    addNumber(r, tr("Blur"), &rf.blur, 0, 40, tr(" px"), 1);

    auto shadowSection = [this](const QString& title, ShadowStyle* s) {
        QFormLayout* f = addSection(title, &s->enabled);
        addNumber(f, tr("Blur"), &s->blur, 0, 100, tr(" px"), 1);
        addColor(f, tr("Color"), &s->color);
        addNumber(f, tr("Opacity"), &s->opacity, 0, 100, tr(" %"));
        addNumber(f, tr("Offset X"), &s->offsetX, -100, 100, tr(" px"));
        addNumber(f, tr("Offset Y"), &s->offsetY, -100, 100, tr(" px"));
    };
    shadowSection(tr("Shadow"), &m_style.shadow);
    shadowSection(tr("Second Shadow"), &m_style.shadow2);

    QFormLayout* e = addSection(tr("Emboss"), &m_style.emboss.enabled);
    addNumber(e, tr("Radius"), &m_style.emboss.radius, 0, 50, tr(" px"), 1);
    addNumber(e, tr("Intensity"), &m_style.emboss.intensity, 0, 100, tr(" %"));
}

void StylePanel::setControlType(ControlType type)
{
    m_type = type;
    refreshVisibility();
}

void StylePanel::buildLed()
{
    LedStyle& l = m_style.led;
    QFormLayout* f = addSection(tr("LED Light"), &l.enabled);
    addChoice<LedPosition>(f, tr("Position"), &l.position,
                           {{tr("Inside, left of the label"), LedPosition::InsideLeft},
                            {tr("Inside, right of the label"), LedPosition::InsideRight},
                            {tr("Inside, above the label"), LedPosition::InsideTop},
                            {tr("Inside, below the label"), LedPosition::InsideBottom},
                            {tr("Inside, centre (behind the label)"), LedPosition::Centre},
                            {tr("Above the button"), LedPosition::Above},
                            {tr("Below the button"), LedPosition::Below}});
    addChoice<LedShape>(f, tr("Shape"), &l.shape,
                        {{tr("Circle"), LedShape::Circle},     {tr("Square"), LedShape::Square},
                         {tr("Bar"), LedShape::Bar},           {tr("Diamond"), LedShape::Diamond},
                         {tr("Triangle"), LedShape::Triangle}, {tr("Pentagon"), LedShape::Pentagon},
                         {tr("Hexagon"), LedShape::Hexagon},   {tr("Octagon"), LedShape::Octagon},
                         {tr("Star"), LedShape::Star}});
    addNumber(f, tr("Width"), &l.width, 2, 200, tr(" px"), 1);
    addNumber(f, tr("Height"), &l.height, 2, 200, tr(" px"), 1);
    // Too big for the button: say so, as it is drawn smaller.
    auto* fitNote = new QLabel;
    fitNote->setWordWrap(true);
    fitNote->setStyleSheet(QStringLiteral("color: #c2410c"));
    f->addRow(QString(), fitNote);
    showRowIf(f, fitNote, [this] {
        const LedStyle fitted = ButtonRenderer::fittedLed(m_style);
        return m_style.led.enabled && fitted.width < m_style.led.width - 0.01;
    });
    m_visibility.push_back([this, fitNote] {
        const LedStyle fitted = ButtonRenderer::fittedLed(m_style);
        fitNote->setText(tr("Too big for the button: drawn at %1 × %2 px.")
                             .arg(fitted.width, 0, 'f', 1).arg(fitted.height, 0, 'f', 1));
    });
    QWidget* rad = addNumber(f, tr("Corner rounding"), &l.radius, 0, 100, tr(" px"), 1);
    showRowIf(f, rad, [&l] {
        const bool notchRounded = l.notch && l.notchShape != LedNotchShape::SameAsLed &&
                                  l.notchShape != LedNotchShape::Circle && l.notchShape != LedNotchShape::Diamond;
        return (l.shape != LedShape::Circle && l.shape != LedShape::Diamond) || notchRounded;
    });
    addNumber(f, tr("Spacing"), &l.spacing, 0, 100, tr(" px"), 1);
    addColor(f, tr("On colour"), &l.onColor);
    addColor(f, tr("Off colour"), &l.offColor);
    addCheck(f, tr("Notch (recessed hole)"), &l.notch);
    QWidget* ns = addNumber(f, tr("Notch size"), &l.notchSize, 0, 20, tr(" px"), 1);
    showRowIf(f, ns, [&l] { return l.notch; });
    QWidget* nsh = addChoice<LedNotchShape>(
        f, tr("Notch shape"), &l.notchShape,
        {{tr("Same as the LED"), LedNotchShape::SameAsLed}, {tr("Circle"), LedNotchShape::Circle},
         {tr("Square"), LedNotchShape::Square},             {tr("Bar"), LedNotchShape::Bar},
         {tr("Diamond"), LedNotchShape::Diamond},           {tr("Triangle"), LedNotchShape::Triangle},
         {tr("Pentagon"), LedNotchShape::Pentagon},         {tr("Hexagon"), LedNotchShape::Hexagon},
         {tr("Octagon"), LedNotchShape::Octagon},           {tr("Star"), LedNotchShape::Star}});
    nsh->setToolTip(tr("A notch shaped unlike the LED is made big enough to hold all of it."));
    showRowIf(f, nsh, [&l] { return l.notch; });
    showRowIf(f, addColor(f, tr("Notch colour"), &l.notchColor), [&l] { return l.notch; });
    addCheck(f, tr("Glow when lit"), &l.glow);
    QWidget* gi = addNumber(f, tr("Glow intensity"), &l.glowIntensity, 0, 100, tr(" %"));
    QWidget* gs = addNumber(f, tr("Glow size"), &l.glowSize, 0, 60, tr(" px"), 1);
    showRowIf(f, gi, [&l] { return l.glow; });
    showRowIf(f, gs, [&l] { return l.glow; });
    QWidget* lp = addCheck(f, tr("Light up when pressed"), &l.litWhenPressed);
    // Option strips light their buttons from these too: set them on the Unselected and Selected styles.
    showRowIf(f, lp, [this] { return m_type == ControlType::Button || m_type == ControlType::Strip; });
    QWidget* lv = addNumber(f, tr("Lit when not pressed"), &l.level, 0, 100, tr(" %"));
    lv->setToolTip(tr("0 % = off. Set a different value on the End style to fade the LED in an animation."));
    showRowIf(f, lv, [this] { return m_type == ControlType::Button || m_type == ControlType::Strip; });
    showSectionIf(f, [this] {
        return m_type == ControlType::Button || m_type == ControlType::Toggle || m_type == ControlType::Strip;
    });
}

void StylePanel::buildPressed()
{
    QFormLayout* f = addSection(tr("Pressed State"));
    addNumber(f, tr("Brightness"), &m_style.pressed.brightness, -100, 100, tr(" %"));
    addNumber(f, tr("Offset"), &m_style.pressed.offset, -20, 20, tr(" px"));
    QWidget* inv = addCheck(f, tr("Invert emboss when pressed"), &m_style.pressed.invertEmboss);
    addCheck(f, tr("Shadows inside when pressed"), &m_style.pressed.insetShadows);
    showRowIf(f, inv, [this] { return m_style.emboss.enabled; });
}

void StylePanel::buildTransform()
{
    QFormLayout* f = addSection(tr("Move, Rotate and Scale"));
    addNumber(f, tr("Rotation"), &m_style.transform.rotation, -3600, 3600, tr("°"), 1);
    addNumber(f, tr("Scale"), &m_style.transform.scale, 1, 1000, tr(" %"));
    addNumber(f, tr("Move X"), &m_style.transform.offsetX, -2000, 2000, tr(" px"));
    addNumber(f, tr("Move Y"), &m_style.transform.offsetY, -2000, 2000, tr(" px"));
    addNumber(f, tr("Opacity"), &m_style.transform.opacity, 0, 100, tr(" %"));
}
