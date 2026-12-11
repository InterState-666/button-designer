#pragma once

#include "core/Skin.h"
#include "core/SpriteSheet.h"

#include <QList>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QSpinBox;

// Layout, columns, scales, gap and frame-data JSON choices, shared by the export dialogs.
// Remembers its values between runs under the given settings group.
class SheetOptionsWidget : public QWidget {
    Q_OBJECT
public:
    explicit SheetOptionsWidget(const QString& settingsGroup, QWidget* parent = nullptr);

    bd::SheetOptions options() const;   // scale is left at 1; see scales()
    QList<int> scales() const;          // the chosen @Nx scales, at least one
    bool writeJson() const;
    bool writeSkin() const;                 // skin.json beside the sheets
    QList<bd::LoaderKind> loaders() const;  // loader code to write with it
    void saveSettings() const;

private:
    QString m_group;
    QComboBox* m_layout = nullptr;
    QSpinBox* m_columns = nullptr;
    QList<QCheckBox*> m_scales;
    QSpinBox* m_gap = nullptr;
    QCheckBox* m_json = nullptr;
    QCheckBox* m_skin = nullptr;
    QList<QCheckBox*> m_loaders;
};
