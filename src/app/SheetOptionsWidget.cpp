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

    m_format = new QComboBox;
    m_format->addItem(tr("PNG sprite sheet"));
    m_format->addItem(tr("SVG (vector)"));
    m_format->setCurrentIndex(std::clamp(s.value("format", 0).toInt(), 0, 1));
    m_format->setToolTip(tr("SVG keeps shapes, gradients, borders, gloss, text and icons as vectors. "
                            "Shadows, emboss, glows and reflections are left out; knobs, faders, "
                            "meters and My Art are embedded as images."));
    form->addRow(tr("Format"), m_format);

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

    auto updateRows = [this, form] {
        form->setRowVisible(m_columns, SheetLayout(m_layout->currentData().toInt()) == SheetLayout::Grid);
        form->setRowVisible(m_scales.first()->parentWidget(), !svg());
    };
    connect(m_layout, &QComboBox::currentIndexChanged, this, updateRows);
    connect(m_format, &QComboBox::currentIndexChanged, this, updateRows);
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

bool SheetOptionsWidget::svg() const { return m_format->currentIndex() == 1; }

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

void SheetOptionsWidget::saveSettings() const
{
    QSettings s;
    s.beginGroup(m_group);
    s.setValue("format", m_format->currentIndex());
    s.setValue("layout", m_layout->currentIndex());
    s.setValue("columns", m_columns->value());
    QStringList chosen;
    for (int k : scales())
        chosen << QString::number(k);
    s.setValue("scales", chosen);
    s.setValue("gap", m_gap->value());
}
