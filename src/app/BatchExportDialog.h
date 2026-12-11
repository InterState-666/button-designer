#pragma once

#include "core/Design.h"

#include <QDialog>

class QCheckBox;
class QLineEdit;
class QPlainTextEdit;
class SheetOptionsWidget;

// Exports one sprite sheet per label, every one in the current design (and animation).
class BatchExportDialog : public QDialog {
    Q_OBJECT
public:
    BatchExportDialog(const bd::Design& design, QWidget* parent = nullptr);

private:
    void exportAll();
    QStringList labels() const;

    bd::Design m_design;
    QPlainTextEdit* m_labels = nullptr;
    QLineEdit* m_folder = nullptr;
    QLineEdit* m_prefix = nullptr;
    QCheckBox* m_uniform = nullptr;
    SheetOptionsWidget* m_sheet = nullptr;
};
