#include "BatchExportDialog.h"

#include "ExportWriter.h"
#include "SheetOptionsWidget.h"
#include "core/SpriteSheet.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>

using namespace bd;

BatchExportDialog::BatchExportDialog(const Design& design, QWidget* parent)
    : QDialog(parent), m_design(design)
{
    setWindowTitle(tr("Batch Export"));
    resize(500, 600);
    QSettings settings;

    auto* lay = new QVBoxLayout(this);
    lay->addWidget(new QLabel(tr("One label per line. Each label gets its own sprite sheet in the current "
                                 "style%1.\nType \\n inside a label for a line break.")
                                  .arg(m_design.animation.enabled
                                           ? tr(", with all %1 animation frames").arg(m_design.animation.frames)
                                           : QString())));
    m_labels = new QPlainTextEdit;
    m_labels->setPlainText(settings.value("batch/labels", m_design.start.text.text).toString());
    lay->addWidget(m_labels, 1);

    auto* form = new QFormLayout;
    auto* folderRow = new QHBoxLayout;
    m_folder = new QLineEdit(settings.value("batch/folder",
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).toString());
    auto* browse = new QPushButton(tr("Choose…"));
    folderRow->addWidget(m_folder, 1);
    folderRow->addWidget(browse);
    form->addRow(tr("Folder"), folderRow);
    connect(browse, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Export Folder"), m_folder->text());
        if (!dir.isEmpty())
            m_folder->setText(dir);
    });
    m_prefix = new QLineEdit(settings.value("batch/prefix", "btn-").toString());
    form->addRow(tr("File name prefix"), m_prefix);
    m_uniform = new QCheckBox(tr("Make every sheet's frames the same size"));
    m_uniform->setChecked(settings.value("batch/uniform", true).toBool());
    form->addRow(QString(), m_uniform);
    lay->addLayout(form);

    m_sheet = new SheetOptionsWidget(QStringLiteral("batchSheet"));
    lay->addWidget(m_sheet);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->addButton(tr("Export"), QDialogButtonBox::AcceptRole);
    lay->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &BatchExportDialog::exportAll);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

QStringList BatchExportDialog::labels() const
{
    QStringList out;
    for (QString line : m_labels->toPlainText().split(QLatin1Char('\n'))) {
        line = line.trimmed();
        if (!line.isEmpty())
            out << line.replace(QStringLiteral("\\n"), QStringLiteral("\n"));
    }
    return out;
}

void BatchExportDialog::exportAll()
{
    const QStringList list = labels();
    if (list.isEmpty()) {
        QMessageBox::information(this, windowTitle(), tr("Add at least one label."));
        return;
    }
    QDir dir(m_folder->text());
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        QMessageBox::warning(this, windowTitle(), tr("Cannot create folder %1").arg(m_folder->text()));
        return;
    }

    QApplication::setOverrideCursor(Qt::WaitCursor);
    SheetOptions opts = m_sheet->options();
    if (m_uniform->isChecked())
        opts.frameSize = largestFrame(m_design, list);

    QSet<QString> used;
    QStringList errors;
    QVector<SkinControl> skin;
    int written = 0;
    for (const QString& label : list) {
        QString stem = m_prefix->text() + fileStemForLabel(label);
        for (int n = 2; used.contains(stem); ++n)
            stem = m_prefix->text() + fileStemForLabel(label) + QStringLiteral("-%1").arg(n);
        used.insert(stem);
        SkinControl sc;
        sc.id = stem;
        sc.label = label;
        sc.design = m_design;
        written += writeSheets(m_design, &label, opts, m_sheet->scales(), m_sheet->writeJson(),
                               dir.filePath(stem), &errors, &sc).size();
        skin.push_back(sc);
    }
    if (m_sheet->writeSkin())
        written += writeSkin(dir.absolutePath(), skin, m_sheet->loaders(), &errors).size();
    QApplication::restoreOverrideCursor();

    QSettings settings;
    settings.setValue("batch/labels", m_labels->toPlainText());
    settings.setValue("batch/folder", m_folder->text());
    settings.setValue("batch/prefix", m_prefix->text());
    settings.setValue("batch/uniform", m_uniform->isChecked());
    m_sheet->saveSettings();

    if (!errors.isEmpty()) {
        QMessageBox::warning(this, windowTitle(),
                             tr("Wrote %1 files. Could not write:\n%2").arg(written).arg(errors.join('\n')));
        return;
    }
    QMessageBox::information(this, windowTitle(),
                             tr("Wrote %1 files to %2").arg(written).arg(dir.absolutePath()));
    accept();
}
