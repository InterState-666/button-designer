#pragma once

#include "core/Selection.h"

#include <QDialog>
#include <QImage>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QSlider;
class QSpinBox;

// The zoomable frame view with the selection tools.
class SelectionCanvas : public QWidget {
    Q_OBJECT
public:
    enum class Tool { Rectangle, Ellipse, Smart, Object, Magnetic };

    explicit SelectionCanvas(QWidget* parent = nullptr);
    void setImage(const QImage& img);       // resets the selection
    const QImage& image() const { return m_image; }
    const QImage& mask() const { return m_mask; }
    void setMask(const QImage& m);
    void setTool(Tool t);
    void setZoom(qreal z);
    void setTolerance(int t) { m_tolerance = t; }
    void setContiguous(bool on) { m_contiguous = on; }
    void setSnapRadius(int r) { m_snap = r; }
    QSize sizeHint() const override;

signals:
    void maskChanged();
    void hint(const QString& text);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    QPoint toImage(QPointF widgetPos) const;
    QPointF toWidget(QPointF imagePos) const;
    bd::sel::Combine combineFor(Qt::KeyboardModifiers m) const;
    void applySelection(const QImage& m, bd::sel::Combine how);
    void closeLasso();
    void cancelLasso();
    void rebuildOverlay();

    QImage m_image;
    QImage m_mask;
    QImage m_overlay;           // darkened outside + outline, image resolution
    bd::sel::EdgeMap m_edges;
    Tool m_tool = Tool::Smart;
    qreal m_zoom = 4;
    int m_tolerance = 32;
    bool m_contiguous = true;
    int m_snap = 4;

    bool m_dragging = false;
    QPoint m_dragStart, m_dragNow;
    bd::sel::Combine m_dragCombine = bd::sel::Combine::Replace;

    // Magnetic lasso: anchors and the edge-following segments between them.
    QVector<QPoint> m_anchors;
    QVector<QVector<QPoint>> m_segments;
    QVector<QPoint> m_live;
    bd::sel::Combine m_lassoCombine = bd::sel::Combine::Replace;
};

// My Art > Extract…: pick one frame of a sprite sheet and cut a shape out of it.
class ExtractDialog : public QDialog {
    Q_OBJECT
public:
    explicit ExtractDialog(QWidget* parent = nullptr);

    // After exec(): the saved PNG and which My Art slot to use it in (0 none, 1 image, 2 second image, 3 trace into a shape).
    QString resultFile() const { return m_result; }
    int useAs() const { return m_useAs; }
    void openSheetFile(const QString& path) { loadSheet(path); }

private:
    void openSheet();
    void loadSheet(const QString& path);
    void detectGrid();
    void reslice();
    void selectFrame(int i);
    void updatePreview();
    QImage extracted() const;
    QString saveTo(const QString& path);
    void useAs(int slot);

    QString m_sheetPath;
    QImage m_sheet;
    QVector<QImage> m_frames;
    QString m_result;
    int m_useAs = 0;

    QLabel* m_sheetLabel = nullptr;
    QComboBox* m_sliceBy = nullptr;
    QSpinBox* m_cols = nullptr;
    QSpinBox* m_rows = nullptr;
    QSpinBox* m_frameW = nullptr;
    QSpinBox* m_frameH = nullptr;
    QSpinBox* m_gap = nullptr;
    QLabel* m_gridInfo = nullptr;
    QListWidget* m_thumbs = nullptr;
    SelectionCanvas* m_canvas = nullptr;
    QSlider* m_tolerance = nullptr;
    QLabel* m_toleranceLabel = nullptr;
    QCheckBox* m_contiguous = nullptr;
    QSpinBox* m_snap = nullptr;
    QSpinBox* m_growBy = nullptr;
    QSpinBox* m_feather = nullptr;
    QSpinBox* m_padding = nullptr;
    QCheckBox* m_trim = nullptr;
    QCheckBox* m_cleanup = nullptr;
    QLabel* m_preview = nullptr;
    QLabel* m_previewInfo = nullptr;
    QLabel* m_hint = nullptr;
};
