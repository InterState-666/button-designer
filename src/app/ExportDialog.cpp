#include "ExportDialog.h"

#include "ExportWriter.h"
#include "SheetOptionsWidget.h"
#include "core/SpriteSheet.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>

using namespace bd;

ExportDialog::ExportDialog(const Design& design, QWidget* parent) : QDialog(parent), m_design(design)
{
    setWindowTitle(tr("Export Sprite Sheet"));
    setMinimumWidth(640);
    auto* lay = new QVBoxLayout(this);
    const int frames = buildFrames(m_design).size();
    lay->addWidget(new QLabel(tr("%n frame(s) in this sprite sheet.", nullptr, frames)));
    m_sheet = new SheetOptionsWidget(QStringLiteral("exportSheet"));
    lay->addWidget(m_sheet);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    buttons->addButton(tr("Export…"), QDialogButtonBox::AcceptRole);
    lay->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &ExportDialog::doExport);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

void ExportDialog::doExport()
{
    QSettings settings;
    const QString dir = settings.value("lastExportDir",
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).toString();
    QString path = QFileDialog::getSaveFileName(this, windowTitle(),
        QDir(dir).filePath(fileStemForLabel(m_design.start.text.text) + ".png"), tr("PNG images (*.png)"));
    if (path.isEmpty())
        return;
    if (path.endsWith(QLatin1String(".png"), Qt::CaseInsensitive))
        path.chop(4);

    QApplication::setOverrideCursor(Qt::WaitCursor);
    QStringList errors;
    SkinControl skin;
    skin.id = QFileInfo(path).fileName();
    skin.design = m_design;
    writeSheets(m_design, nullptr, m_sheet->options(), m_sheet->scales(), m_sheet->writeJson(), path, &errors, &skin);
    if (m_sheet->writeSkin())
        writeSkin(QFileInfo(path).absolutePath(), {skin}, m_sheet->loaders(), &errors);
    QApplication::restoreOverrideCursor();
    m_sheet->saveSettings();
    settings.setValue("lastExportDir", QFileInfo(path).absolutePath());
    if (!errors.isEmpty()) {
        QMessageBox::warning(this, windowTitle(), tr("Could not write:\n%1").arg(errors.join('\n')));
        return;
    }
    accept();
}
