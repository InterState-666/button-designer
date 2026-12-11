#pragma once

#include "core/Design.h"

#include <QMainWindow>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSlider;
class QSpinBox;
class QTimer;
class QToolButton;
class ArtPanel;
class ControlPanel;
class QDoubleSpinBox;
class QTabWidget;
class PreviewWidget;
class StylePanel;
class FilmStrip;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    bool openPreset(const QString& path);
    // Developer aid for documentation screenshots: a dialog ("export", "batch", "extract")
    // built but not run, or nullptr.
    QDialog* devDialog(const QString& name, const QString& arg = {});

protected:
    void closeEvent(QCloseEvent* e) override;

private:
    QWidget* buildAnimationBar();
    QWidget* buildPreviewPane();
    void buildMenus();

    void setDesign(const bd::Design& d);
    void syncAnimationBar();
    void applyControlDefaults(bd::ControlType type);
    void editEnd(bool end);
    void onStyleEdited();
    void markDirty();
    void refreshPreview();
    void updateScrubber();
    void scheduleStrip();
    void refreshStrip();
    void updateStripHeader();
    void selectFrame(int index, int group);
    void loadPanel(const bd::ButtonStyle& style); // shows a style without counting it as an edit
    // The style a frame is edited through: Start, End or a keyframe at its track position.
    bd::ButtonStyle editableStyleAt(qreal t) const;
    void storeStyleAt(qreal t, const bd::ButtonStyle& style);

    void newDesign();
    void openPresetDialog();
    bool save();
    bool saveAs();
    void exportSheet();
    void batchExport();
    void copyToClipboard();
    bool maybeSave();
    void setCurrentFile(const QString& path);
    void updateTitle();

    bd::Design m_design;
    bool m_editingEnd = false;
    qreal m_editKey = -1;          // >= 0: editing the frame (keyframe) at this track position
    bool m_switching = false;
    bool m_hasClip = false;
    bd::ButtonStyle m_clip;
    FilmStrip* m_strip = nullptr;
    QTimer* m_stripTimer = nullptr;
    bool m_syncing = false;

    StylePanel* m_panel = nullptr;
    ControlPanel* m_controls = nullptr;
    ArtPanel* m_art = nullptr;
    QTabWidget* m_tabs = nullptr;
    QComboBox* m_curve = nullptr;
    QDoubleSpinBox* m_curveAmount = nullptr;
    QWidget* m_curveRow = nullptr;
    PreviewWidget* m_preview = nullptr;

    // Animation bar
    QComboBox* m_type = nullptr;
    QCheckBox* m_animate = nullptr;
    QSpinBox* m_frames = nullptr;
    QComboBox* m_easing = nullptr;
    QCheckBox* m_withPressed = nullptr;
    QToolButton* m_editStart = nullptr;
    QToolButton* m_editEnd = nullptr;
    QWidget* m_animOptions = nullptr;

    // Scrubber
    QWidget* m_scrubBar = nullptr;
    QSlider* m_scrub = nullptr;
    QPushButton* m_play = nullptr;
    QLabel* m_frameLabel = nullptr;
    QTimer* m_timer = nullptr;

    QString m_file;
    bool m_dirty = false;
};
