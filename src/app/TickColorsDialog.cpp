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

TickColorsDialog::TickColorsDialog(const KnobSettings& knob, QWidget* parent) : QDialog(parent), m_knob(knob)
{
    setWindowTitle(tr("Individual Tick Colours"));
    m_colors = knob.tickColors;
    m_colors.resize(std::max(1, knob.tickCount));
    for (QColor& c : m_colors)
        if (!c.isValid())
            c = knob.tickColor;
    m_off = knob.tickOffColors;
    m_off.resize(m_colors.size());
    for (QColor& c : m_off)
        if (!c.isValid())
            c = knob.tickOffColor;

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
    auto* toLit = new QRadioButton(tr("Lit (on) colours"));
    auto* toOff = new QRadioButton(tr("Off colours"));
    toLit->setChecked(true);
    tv->addWidget(toLit);
    tv->addWidget(toOff);
    side->addWidget(target);
    connect(toOff, &QRadioButton::toggled, this, [this](bool on) { m_fillOff = on; });
    auto* one = new QGroupBox(tr("All One Colour"));
    auto* of = new QFormLayout(one);
    auto* oneColor = new ColorButton;
    oneColor->setColor(knob.tickColor);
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
        setAll([c = m_fillOff ? m_knob.tickOffColor : m_knob.tickColor](int, qreal) { return c; });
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
    m_grid->addWidget(new QLabel(tr("<b>Tick</b>")), 0, 0);
    m_grid->addWidget(new QLabel(tr("<b>Value</b>")), 0, 1);
    m_grid->addWidget(new QLabel(tr("<b>Angle</b>")), 0, 2);
    m_grid->addWidget(new QLabel(tr("<b>Lit</b>")), 0, 3);
    m_grid->addWidget(new QLabel(tr("<b>Off</b>")), 0, 4);
    const int n = int(m_colors.size());
    const bool full = m_knob.sweep >= 359.9;
    for (int i = 0; i < n; ++i) {
        const qreal t = n == 1 ? 0.5 : qreal(i) / (full ? n : n - 1);
        const qreal angle = -m_knob.sweep / 2.0 + t * m_knob.sweep; // 0° = 12 o'clock
        m_grid->addWidget(new QLabel(QString::number(i + 1)), i + 1, 0);
        m_grid->addWidget(new QLabel(QStringLiteral("%1 %").arg(qRound(t * 100))), i + 1, 1);
        m_grid->addWidget(new QLabel(QStringLiteral("%1°").arg(qRound(angle))), i + 1, 2);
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
        ob->setToolTip(tr("Colour when the tick is not lit (Light up ticks with the value)"));
        connect(ob, &ColorButton::colorChanged, this, [this, i](const QColor& c) {
            m_off[i] = c;
            emit colorsChanged(m_colors, m_off);
        });
        m_grid->addWidget(ob, i + 1, 4);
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
