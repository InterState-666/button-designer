#include "TickColorsDialog.h"
#include "NumberBox.h"

#include "ColorButton.h"

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include <functional>

using namespace bd;

TickColorsDialog::Spec TickColorsDialog::knobSpec(const KnobSettings& knob)
{
    Spec s;
    s.title = tr("Individual Tick Colours");
    s.count = knob.tickCount;
    s.color = knob.tickColor;
    s.colors = knob.tickColors;
    s.offColor = knob.tickOffColor;
    s.offColors = knob.tickOffColors;
    s.whereHeader = tr("Angle");
    s.wraps = knob.sweep >= 359.9;
    const int n = std::max(1, knob.tickCount);
    const qreal sweep = knob.sweep;
    s.where = [n, sweep](int i) {
        const bool full = sweep >= 359.9;
        const qreal t = n == 1 ? 0.5 : qreal(i) / (full ? n : n - 1);
        return QStringLiteral("%1°").arg(qRound(-sweep / 2.0 + t * sweep)); // 0° = 12 o'clock
    };
    return s;
}

TickColorsDialog::TickColorsDialog(const Spec& spec, QWidget* parent) : QDialog(parent), m_spec(spec)
{
    setWindowTitle(spec.title);
    m_colors = spec.colors;
    m_colors.resize(std::max(1, spec.count));
    for (QColor& c : m_colors)
        if (!c.isValid())
            c = spec.color;
    m_off = spec.offColors;
    m_off.resize(m_colors.size());
    for (QColor& c : m_off)
        if (!c.isValid())
            c = spec.offColor;

    auto* root = new QHBoxLayout(this);

    // Left: every tick with its position and colour.
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setMinimumWidth(300);
    m_rows = new QWidget;
    m_grid = new QGridLayout(m_rows);
    m_grid->setVerticalSpacing(4);
    scroll->setWidget(m_rows);
    root->addWidget(scroll, 1);

    // Right: quick fills.
    auto* side = new QVBoxLayout;
    auto* target = new QGroupBox(tr("Quick fills colour"));
    auto* tv = new QVBoxLayout(target);
    auto* toLit = new QRadioButton(spec.litFill);
    auto* toOff = new QRadioButton(spec.offFill);
    toLit->setChecked(true);
    tv->addWidget(toLit);
    tv->addWidget(toOff);
    side->addWidget(target);
    target->setVisible(spec.withOff);
    connect(toOff, &QRadioButton::toggled, this, [this](bool on) { m_fillOff = on; });
    auto* one = new QGroupBox(tr("All One Colour"));
    auto* of = new QFormLayout(one);
    auto* oneColor = new ColorButton;
    oneColor->setColor(spec.color);
    auto* oneApply = new QPushButton(tr("Apply"));
    of->addRow(tr("Colour"), oneColor);
    of->addRow(QString(), oneApply);
    side->addWidget(one);

    auto* grad = new QGroupBox(tr("Gradient"));
    auto* gf = new QFormLayout(grad);
    auto* gA = new ColorButton;
    gA->setColor(QColor("#22c55e"));
    auto* gB = new ColorButton;
    gB->setColor(QColor("#ef4444"));
    auto* gApply = new QPushButton(tr("Apply"));
    gf->addRow(tr("First tick"), gA);
    gf->addRow(tr("Last tick"), gB);
    gf->addRow(QString(), gApply);
    side->addWidget(grad);

    auto* zones = new QGroupBox(tr("Zones"));
    auto* zf = new QFormLayout(zones);
    auto* zLow = new ColorButton;
    zLow->setColor(QColor("#22c55e"));
    auto* zMid = new ColorButton;
    zMid->setColor(QColor("#eab308"));
    auto* zHigh = new ColorButton;
    zHigh->setColor(QColor("#ef4444"));
    auto* zT1 = new NumBox;
    zT1->setRange(0, 100);
    zT1->setSuffix(tr(" %"));
    zT1->setValue(60);
    auto* zT2 = new NumBox;
    zT2->setRange(0, 100);
    zT2->setSuffix(tr(" %"));
    zT2->setValue(85);
    auto* zApply = new QPushButton(tr("Apply"));
    zf->addRow(tr("Low"), zLow);
    zf->addRow(tr("Mid from"), zT1);
    zf->addRow(tr("Mid"), zMid);
    zf->addRow(tr("High from"), zT2);
    zf->addRow(tr("High"), zHigh);
    zf->addRow(QString(), zApply);
    side->addWidget(zones);

    auto* reset = new QPushButton(tr("Reset to the Main Colour"));
    side->addWidget(reset);
    side->addStretch(1);
    auto* close = new QDialogButtonBox(QDialogButtonBox::Close);
    side->addWidget(close);
    root->addLayout(side);

    connect(close, &QDialogButtonBox::rejected, this, &QDialog::accept);
    connect(oneApply, &QPushButton::clicked, this, [this, oneColor] {
        setAll([c = oneColor->color()](int, qreal) { return c; });
    });
    connect(gApply, &QPushButton::clicked, this, [this, gA, gB] {
        const QColor a = gA->color(), b = gB->color();
        setAll([a, b](int, qreal t) {
            return QColor::fromRgbF(float(a.redF() + (b.redF() - a.redF()) * t),
                                    float(a.greenF() + (b.greenF() - a.greenF()) * t),
                                    float(a.blueF() + (b.blueF() - a.blueF()) * t),
                                    float(a.alphaF() + (b.alphaF() - a.alphaF()) * t));
        });
    });
    connect(zApply, &QPushButton::clicked, this, [this, zLow, zMid, zHigh, zT1, zT2] {
        const qreal t1 = zT1->value() / 100.0, t2 = zT2->value() / 100.0;
        const QColor lo = zLow->color(), mid = zMid->color(), hi = zHigh->color();
        setAll([=](int, qreal t) { return t >= t2 - 1e-9 ? hi : t >= t1 - 1e-9 ? mid : lo; });
    });
    connect(reset, &QPushButton::clicked, this, [this] {
        setAll([c = m_fillOff ? m_spec.offColor : m_spec.color](int, qreal) { return c; });
    });

    rebuildRows();
    resize(700, 480);
}

void TickColorsDialog::rebuildRows()
{
    m_buttons.clear();
    m_offButtons.clear();
    while (QLayoutItem* it = m_grid->takeAt(0)) {
        delete it->widget();
        delete it;
    }
    auto bold = [](const QString& t) { return new QLabel(QStringLiteral("<b>%1</b>").arg(t.toHtmlEscaped())); };
    m_grid->addWidget(bold(m_spec.rowHeader), 0, 0);
    if (!m_spec.valueHeader.isEmpty()) // an empty header hides the value column
        m_grid->addWidget(bold(m_spec.valueHeader), 0, 1);
    if (m_spec.where)
        m_grid->addWidget(bold(m_spec.whereHeader), 0, 2);
    m_grid->addWidget(bold(m_spec.litHeader), 0, 3);
    if (m_spec.withOff)
        m_grid->addWidget(bold(m_spec.offHeader), 0, 4);
    const int n = int(m_colors.size());
    for (int i = 0; i < n; ++i) {
        const qreal t = n == 1 ? 0.5 : qreal(i) / (m_spec.wraps ? n : n - 1);
        m_grid->addWidget(new QLabel(QString::number(i + 1)), i + 1, 0);
        if (!m_spec.valueHeader.isEmpty())
            m_grid->addWidget(new QLabel(QStringLiteral("%1 %").arg(qRound(t * 100))), i + 1, 1);
        if (m_spec.where)
            m_grid->addWidget(new QLabel(m_spec.where(i)), i + 1, 2);
        auto* b = new ColorButton;
        b->setColor(m_colors[i]);
        connect(b, &ColorButton::colorChanged, this, [this, i](const QColor& c) {
            m_colors[i] = c;
            emit colorsChanged(m_colors, m_off);
        });
        m_grid->addWidget(b, i + 1, 3);
        m_buttons.push_back(b);
        auto* ob = new ColorButton;
        ob->setColor(m_off[i]);
        if (m_spec.offHeader == tr("Off"))
            ob->setToolTip(tr("Colour when the tick is not lit (Light up ticks with the value)"));
        connect(ob, &ColorButton::colorChanged, this, [this, i](const QColor& c) {
            m_off[i] = c;
            emit colorsChanged(m_colors, m_off);
        });
        m_grid->addWidget(ob, i + 1, 4);
        ob->setVisible(m_spec.withOff);
        m_offButtons.push_back(ob);
    }
    m_grid->setRowStretch(n + 1, 1);
}

void TickColorsDialog::setAll(const std::function<QColor(int, qreal)>& colorFor)
{
    const int n = int(m_colors.size());
    QVector<QColor>& list = m_fillOff ? m_off : m_colors;
    QVector<ColorButton*>& buttons = m_fillOff ? m_offButtons : m_buttons;
    for (int i = 0; i < n; ++i) {
        list[i] = colorFor(i, n == 1 ? 0.0 : qreal(i) / (n - 1));
        if (i < buttons.size()) {
            const QSignalBlocker b(buttons[i]);
            buttons[i]->setColor(list[i]);
        }
    }
    emit colorsChanged(m_colors, m_off);
}
