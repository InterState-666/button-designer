#include "BoundPanel.h"
#include "NumberBox.h"

#include "ColorButton.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QToolButton>
#include "Section.h"
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

BoundPanel::BoundPanel(QWidget* parent) : QScrollArea(parent)
{
    auto* host = new QWidget;
    m_column = new QVBoxLayout(host);
    m_column->setSpacing(8);

    // Collapse all / Expand all / Show only active.
    auto* bar = new QHBoxLayout;
    bar->setSpacing(4);
    auto small = [](const QString& text, const QString& tip) {
        auto* b = new QToolButton;
        b->setText(text);
        b->setToolTip(tip);
        b->setAutoRaise(true);
        return b;
    };
    auto* collapse = small(tr("Collapse All"), tr("Fold every section down to its title bar"));
    auto* expand = small(tr("Expand All"), tr("Open every section (sections that are off stay folded)"));
    auto* active = small(tr("Show Only Active"), tr("Open the sections that are switched on, fold the rest"));
    bar->addStretch(1);
    bar->addWidget(collapse);
    bar->addWidget(expand);
    bar->addWidget(active);
    m_column->addLayout(bar);
    connect(collapse, &QToolButton::clicked, this, [this] {
        for (Section* s : m_sections) s->setFolded(true);
    });
    connect(expand, &QToolButton::clicked, this, [this] {
        for (Section* s : m_sections) s->setFolded(false);
    });
    connect(active, &QToolButton::clicked, this, [this] {
        for (Section* s : m_sections) s->setFolded(!(s->hasSwitch() && s->isOn()));
    });
    setWidget(host);
    setWidgetResizable(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setMinimumWidth(340);
}

void BoundPanel::finishBuild() { m_column->addStretch(1); }

void BoundPanel::syncAll()
{
    m_syncing = true;
    for (auto& sync : m_syncers)
        sync();
    m_syncing = false;
    refreshVisibility();
}

void BoundPanel::onEdited()
{
    if (m_syncing)
        return;
    refreshVisibility();
    emit edited();
}

void BoundPanel::refreshVisibility()
{
    for (auto& v : m_visibility)
        v();
}

QFormLayout* BoundPanel::addSection(const QString& title, bool* enabled)
{
    // Remembered per panel and title, e.g. "StylePanel/Gloss" (several sections may share a title).
    QString key = QString::fromLatin1(metaObject()->className()) + QLatin1Char('/') + title;
    int same = 0;
    for (Section* s : m_sections)
        same += s->property("bdKey").toString() == key;
    auto* section = new Section(title, enabled != nullptr, same ? key + QString::number(same) : key);
    section->setProperty("bdKey", key);
    auto* form = new QFormLayout(section->body());
    form->setContentsMargins(12, 8, 12, 10);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (enabled) {
        connect(section, &Section::switched, this, [this, enabled](bool on) {
            *enabled = on;
            onEdited();
        });
        m_syncers.push_back([section, enabled] { section->setOn(*enabled); });
    }
    m_sections.push_back(section);
    m_sectionOf.emplace_back(form, section);
    m_column->addWidget(section);
    return form;
}

QWidget* BoundPanel::addNumber(QFormLayout* form, const QString& label, qreal* value, qreal min, qreal max,
                               const QString& suffix, int decimals)
{
    auto* spin = new NumBox;
    spin->setRange(min, max);
    spin->setDecimals(decimals);
    spin->setSuffix(suffix);
    spin->setAccelerated(true);
    connect(spin, &QDoubleSpinBox::valueChanged, this, [this, value](double v) {
        *value = v;
        onEdited();
    });
    m_syncers.push_back([spin, value] {
        QSignalBlocker b(spin);
        spin->setValue(*value);
    });
    form->addRow(label, spin);
    return spin;
}

QWidget* BoundPanel::addInt(QFormLayout* form, const QString& label, int* value, int min, int max,
                            const QString& suffix)
{
    auto* spin = new IntBox;
    spin->setRange(min, max);
    spin->setSuffix(suffix);
    connect(spin, &QSpinBox::valueChanged, this, [this, value](int v) {
        *value = v;
        onEdited();
    });
    m_syncers.push_back([spin, value] {
        QSignalBlocker b(spin);
        spin->setValue(*value);
    });
    form->addRow(label, spin);
    return spin;
}

QWidget* BoundPanel::addColor(QFormLayout* form, const QString& label, QColor* value)
{
    auto* btn = new ColorButton;
    connect(btn, &ColorButton::colorChanged, this, [this, value](const QColor& c) {
        *value = c;
        onEdited();
    });
    m_syncers.push_back([btn, value] { btn->setColor(*value); });
    form->addRow(label, btn);
    return btn;
}

QWidget* BoundPanel::addCheck(QFormLayout* form, const QString& label, bool* value)
{
    auto* cb = new QCheckBox(label);
    connect(cb, &QCheckBox::toggled, this, [this, value](bool on) {
        *value = on;
        onEdited();
    });
    m_syncers.push_back([cb, value] {
        QSignalBlocker b(cb);
        cb->setChecked(*value);
    });
    form->addRow(QString(), cb);
    return cb;
}

QWidget* BoundPanel::addChoiceImpl(QFormLayout* form, const QString& label, int* value,
                                   const std::vector<std::pair<QString, int>>& options)
{
    auto* combo = new QComboBox;
    for (const auto& [text, v] : options)
        combo->addItem(text, v);
    connect(combo, &QComboBox::currentIndexChanged, this, [this, combo, value](int) {
        *value = combo->currentData().toInt();
        onEdited();
    });
    m_syncers.push_back([combo, value] {
        QSignalBlocker b(combo);
        combo->setCurrentIndex(combo->findData(*value));
    });
    form->addRow(label, combo);
    return combo;
}

void BoundPanel::showRowIf(QFormLayout* form, QWidget* field, std::function<bool()> visible)
{
    m_visibility.push_back([form, field, visible] { form->setRowVisible(field, visible()); });
}

void BoundPanel::showSectionIf(QFormLayout* form, std::function<bool()> visible)
{
    QWidget* box = form->parentWidget();
    for (const auto& [f, s] : m_sectionOf)
        if (f == form)
            box = s;
    m_visibility.push_back([box, visible] { box->setVisible(visible()); });
}
