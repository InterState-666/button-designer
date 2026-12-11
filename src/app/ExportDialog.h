#pragma once

#include "core/Design.h"

#include <QDialog>

class SheetOptionsWidget;

// Exports the current design as one sprite sheet (at one or more scales).
class ExportDialog : public QDialog {
    Q_OBJECT
public:
    ExportDialog(const bd::Design& design, QWidget* parent = nullptr);

private:
    void doExport();
    bd::Design m_design;
    SheetOptionsWidget* m_sheet = nullptr;
};
