#pragma once

#include "core/Filmstrip.h"

#include <QDialog>
#include <QImage>
#include <QVector>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QSlider;
class QSpinBox;
class SheetOptionsWidget;

// Tools > Filmstrip Importer: re-slice, re-stack, resample or extract frames of an existing strip.
class FilmstripImportDialog : public QDialog {
    Q_OBJECT
public:
    explicit FilmstripImportDialog(QWidget* parent = nullptr);

private:
    void load(const QString& path);
    void reslice();
    void showFrame(int i);
    void exportSheet();
    void extractFrame();

    QImage m_source;
    QVector<QImage> m_frames;
    QLabel* m_info = nullptr;
    QLabel* m_view = nullptr;
    QComboBox* m_layout = nullptr;
    QSpinBox* m_count = nullptr;
    QSpinBox* m_columns = nullptr;
    QSlider* m_scrub = nullptr;
    QSpinBox* m_resample = nullptr;
    QCheckBox* m_blend = nullptr;
    SheetOptionsWidget* m_sheet = nullptr;
};

// Tools > Two-Image Tween: frames between a start and an end image.
class TweenDialog : public QDialog {
    Q_OBJECT
public:
    explicit TweenDialog(QWidget* parent = nullptr);

private:
    void loadImage(int which);
    void detect();
    void rebuild();
    void showFrame(int i);
    void exportSheet();

    QImage m_a, m_b;
    QVector<QImage> m_frames;
    QLineEdit* m_pathA = nullptr;
    QLineEdit* m_pathB = nullptr;
    QDoubleSpinBox* m_dx = nullptr;
    QDoubleSpinBox* m_dy = nullptr;
    QDoubleSpinBox* m_rot = nullptr;
    QDoubleSpinBox* m_scale = nullptr;
    QSpinBox* m_count = nullptr;
    QComboBox* m_easing = nullptr;
    QCheckBox* m_crossfade = nullptr;
    QSlider* m_scrub = nullptr;
    QLabel* m_view = nullptr;
    SheetOptionsWidget* m_sheet = nullptr;
};
