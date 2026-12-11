#include "SheetOptionsWidget.h"
#include "NumberBox.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QSettings>
#include <QSpinBox>

using namespace bd;

SheetOptionsWidget::SheetOptionsWidget(const QString& group, QWidget* parent)
    : QWidget(parent), m_group(group)
{
    QSettings s;
    s.beginGroup(group);
    auto* form = new QFormLayout(this);
    form->setContentsMargins(0, 0, 0, 0);

    m_layout = new QComboBox;
    m_layout->addItem(tr("Horizontal strip"), int(SheetLayout::Horizontal));
    m_layout->addItem(tr("Vertical strip"), int(SheetLayout::Vertical));
    m_layout->addItem(tr("Grid"), int(SheetLayout::Grid));
    m_layout->setCurrentIndex(std::clamp(s.value("layout", 0).toInt(), 0, 2));
    form->addRow(tr("Layout"), m_layout);

    m_columns = new IntBox;
    m_columns->setRange(0, 256);
    m_columns->setSpecialValueText(tr("Automatic"));
    m_columns->setValue(s.value("columns", 0).toInt());
    form->addRow(tr("Columns"), m_columns);

    auto* scaleRow = new QWidget;
    auto* h = new QHBoxLayout(scaleRow);
    h->setContentsMargins(0, 0, 0, 0);
    const QStringList chosen = s.value("scales", QStringList{"1"}).toStringList();
    for (int k = 1; k <= 4; ++k) {
        auto* cb = new QCheckBox(QStringLiteral("@%1x").arg(k));
        cb->setChecked(chosen.contains(QString::number(k)));
        h->addWidget(cb);
        m_scales << cb;
    }
    h->addStretch(1);
    form->addRow(tr("Scales"), scaleRow);

    m_gap = new IntBox;
    m_gap->setRange(0, 100);
    m_gap->setSuffix(tr(" px"));
    m_gap->setValue(s.value("gap", 0).toInt());
    form->addRow(tr("Gap between frames"), m_gap);

    m_json = new QCheckBox(tr("Also write frame data (.json)"));
    m_json->setChecked(s.value("json", false).toBool());
    form->addRow(QString(), m_json);

    m_skin = new QCheckBox(tr("Write skin.json (adds to one already in the folder)"));
    m_skin->setToolTip(tr("One manifest for every control exported into the folder, with frame sizes, "
                          "states and positions, for plug-in, web and game code"));
    m_skin->setChecked(s.value("skin", false).toBool());
    form->addRow(QString(), m_skin);
    auto* codeRow = new QWidget;
    auto* ch = new QHBoxLayout(codeRow);
    ch->setContentsMargins(0, 0, 0, 0);
    const QStringList chosenCode = s.value("loaders").toStringList();
    for (LoaderKind k : {LoaderKind::Juce, LoaderKind::IPlug2, LoaderKind::Hise, LoaderKind::Css, LoaderKind::React}) {
        auto* cb = new QCheckBox(loaderName(k));
        cb->setProperty("kind", int(k));
        cb->setChecked(chosenCode.contains(QString::number(int(k))));
        ch->addWidget(cb);
        m_loaders << cb;
    }
    ch->addStretch(1);
    form->addRow(tr("Loader code"), codeRow);
    auto updateCode = [this, codeRow] { codeRow->setEnabled(m_skin->isChecked()); };
    connect(m_skin, &QCheckBox::toggled, this, updateCode);
    updateCode();

    auto updateRows = [this, form] {
        form->setRowVisible(m_columns, SheetLayout(m_layout->currentData().toInt()) == SheetLayout::Grid);
    };
    connect(m_layout, &QComboBox::currentIndexChanged, this, updateRows);
    updateRows();
}

SheetOptions SheetOptionsWidget::options() const
{
    SheetOptions o;
    o.layout = SheetLayout(m_layout->currentData().toInt());
    o.columns = m_columns->value();
    o.gap = m_gap->value();
    return o;
}

QList<int> SheetOptionsWidget::scales() const
{
    QList<int> out;
    for (int i = 0; i < m_scales.size(); ++i)
        if (m_scales[i]->isChecked())
            out << i + 1;
    if (out.isEmpty())
        out << 1;
    return out;
}

bool SheetOptionsWidget::writeJson() const { return m_json->isChecked(); }
bool SheetOptionsWidget::writeSkin() const { return m_skin->isChecked(); }

QList<LoaderKind> SheetOptionsWidget::loaders() const
{
    QList<LoaderKind> out;
    if (m_skin->isChecked())
        for (QCheckBox* cb : m_loaders)
            if (cb->isChecked())
                out << LoaderKind(cb->property("kind").toInt());
    return out;
}

void SheetOptionsWidget::saveSettings() const
{
    QSettings s;
    s.beginGroup(m_group);
    s.setValue("layout", m_layout->currentIndex());
    s.setValue("columns", m_columns->value());
    QStringList chosen;
    for (int k : scales())
        chosen << QString::number(k);
    s.setValue("scales", chosen);
    s.setValue("gap", m_gap->value());
    s.setValue("json", m_json->isChecked());
    s.setValue("skin", m_skin->isChecked());
    QStringList code;
    for (QCheckBox* cb : m_loaders)
        if (cb->isChecked())
            code << QString::number(cb->property("kind").toInt());
    s.setValue("loaders", code);
}
