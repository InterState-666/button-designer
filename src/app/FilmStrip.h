#pragma once

#include "core/Design.h"

#include <QWidget>

class QCheckBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QSlider;

// A strip of thumbnails of every frame along the bottom of the window. Clicking a frame
// selects it for editing; keyframes carry a diamond.
class FilmStrip : public QWidget {
    Q_OBJECT
public:
    enum class Action { MakeKey, RemoveKey, CopyStyle, PasteStyle, DuplicateNext };

    explicit FilmStrip(QWidget* parent = nullptr);

    // frames: buildFrames() output; keys: which frames sit on a keyframe (Start/End included).
    void setFrames(const QVector<bd::Frame>& frames, const QVector<bool>& keys, int normalCount);
    // Highlights frame `index` (of the normal row, or of the pressed row when group is 1).
    void setCurrent(int index, int group = 0);
    // What the header says is being edited, and the Hold / Reset state for it.
    void setEditing(const QString& text, bool canHold, bool hold, bool canReset);
    void setPasteEnabled(bool on) { m_pasteEnabled = on; }

signals:
    void frameClicked(int index, int group);
    void actionRequested(FilmStrip::Action action, int index, int group);
    void holdToggled(bool hold);
    void resetRequested();

private:
    QListWidget* makeRow();
    void rebuildIcons();
    void showMenu(QListWidget* row, int group, const QPoint& pos);

    QVector<bd::Frame> m_frames;
    QVector<bool> m_keys;
    int m_normalCount = 0;
    int m_thumb = 64;
    bool m_pasteEnabled = false;
    QListWidget* m_normal = nullptr;
    QListWidget* m_pressed = nullptr;
    QLabel* m_editing = nullptr;
    QCheckBox* m_hold = nullptr;
    QPushButton* m_reset = nullptr;
    QSlider* m_size = nullptr;
};
