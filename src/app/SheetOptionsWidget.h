#pragma once

#include "core/SpriteSheet.h"

#include <QList>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QSpinBox;

// Format (PNG or SVG), layout, columns, scales and gap, shared by the export dialogs.
// Remembers its values between runs under the given settings group.
class SheetOptionsWidget : public QWidget {
    Q_OBJECT
public:
    explicit SheetOptionsWidget(const QString& settingsGroup, QWidget* parent = nullptr);

    bd::SheetOptions options() const;   // scale is left at 1; see scales()
    QList<int> scales() const;          // the chosen @Nx scales, at least one (PNG only)
    bool svg() const;                   // write a vector .svg instead of PNGs
    void saveSettings() const;

private:
    QString m_group;
    QComboBox* m_format = nullptr;
    QComboBox* m_layout = nullptr;
    QSpinBox* m_columns = nullptr;
    QList<QCheckBox*> m_scales;
    QSpinBox* m_gap = nullptr;
};
