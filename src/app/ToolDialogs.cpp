#include "ToolDialogs.h"
#include "NumberBox.h"

#include "SheetOptionsWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QVBoxLayout>

using namespace bd;

namespace {

QPixmap checkered(const QImage& img, QSize box)
{
    QImage fit = img.isNull() ? QImage() : img.scaled(box, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QPixmap pm(box);
    pm.fill(QColor(88, 88, 92));
    QPainter p(&pm);
    for (int y = 0; y < box.height(); y += 8)
        for (int x = ((y / 8) % 2) * 8; x < box.width(); x += 16)
            p.fillRect(x, y, 8, 8, QColor(100, 100, 104));
    if (!fit.isNull())
        p.drawImage((box.width() - fit.width()) / 2, (box.height() - fit.height()) / 2, fit);
    return pm;
}

// Writes frames as a sheet at the chosen scales (frames are scaled up for @2x and above).
bool writeFrames(QWidget* parent, const QVector<QImage>& frames, SheetOptionsWidget* sheet, const QString& title)
{
    if (frames.isEmpty())
        return false;
    QSettings settings;
    QString path = QFileDialog::getSaveFileName(parent, title,
        QDir(settings.value("lastExportDir", QStandardPaths::writableLocation(QStandardPaths::DownloadLocation))
                 .toString()).filePath("strip.png"),
        QObject::tr("PNG images (*.png)"));
    if (path.isEmpty())
        return false;
    if (path.endsWith(QLatin1String(".png"), Qt::CaseInsensitive))
        path.chop(4);
    QStringList errors;
    for (int k : sheet->scales()) {
        QVector<QImage> scaled;
        for (const QImage& f : frames)
            scaled.push_back(k == 1 ? f : f.scaled(f.size() * k, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        SheetOptions o = sheet->options();
        o.gap *= k;
        const SpriteSheet s = assembleSheet(scaled, o);
        const QString base = path + (k > 1 ? QStringLiteral("@%1x").arg(k) : QString());
        if (!s.image.save(base + ".png"))
            errors << base + ".png";
        if (sheet->writeJson()) {
            QJsonObject meta = s.meta;
            meta["image"] = QFileInfo(base + ".png").fileName();
            QSaveFile f(base + ".json");
            if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(meta).toJson()) < 0 || !f.commit())
                errors << base + ".json";
        }
    }
    sheet->saveSettings();
    settings.setValue("lastExportDir", QFileInfo(path).absolutePath());
    if (!errors.isEmpty()) {
        QMessageBox::warning(parent, title, QObject::tr("Could not write:\n%1").arg(errors.join('\n')));
        return false;
    }
    return true;
}

} // namespace

// ================================================================ Filmstrip importer

FilmstripImportDialog::FilmstripImportDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("Filmstrip Importer"));
    resize(720, 560);
    auto* root = new QHBoxLayout(this);

    auto* left = new QVBoxLayout;
    auto* open = new QPushButton(tr("Open Strip…"));
    left->addWidget(open);
    m_info = new QLabel(tr("Open a PNG filmstrip or sprite sheet."));
    m_info->setWordWrap(true);
    left->addWidget(m_info);

    auto* form = new QFormLayout;
    m_layout = new QComboBox;
    m_layout->addItem(tr("Vertical strip"), int(SheetLayout::Vertical));
    m_layout->addItem(tr("Horizontal strip"), int(SheetLayout::Horizontal));
    m_layout->addItem(tr("Grid"), int(SheetLayout::Grid));
    m_count = new IntBox;
    m_count->setRange(1, 4096);
    m_columns = new IntBox;
    m_columns->setRange(1, 256);
    form->addRow(tr("Source layout"), m_layout);
    form->addRow(tr("Frames"), m_count);
    form->addRow(tr("Columns"), m_columns);
    left->addLayout(form);

    auto* re = new QFormLayout;
    m_resample = new IntBox;
    m_resample->setRange(1, 1024);
    m_resample->setToolTip(tr("Output frame count. Set it equal to Frames to only re-stack."));
    m_blend = new QCheckBox(tr("Blend between frames when resampling"));
    re->addRow(tr("Output frames"), m_resample);
    re->addRow(QString(), m_blend);
    left->addLayout(re);

    m_sheet = new SheetOptionsWidget(QStringLiteral("importSheet"));
    left->addWidget(m_sheet);
    auto* extract = new QPushButton(tr("Save Current Frame as PNG…"));
    auto* exportBtn = new QPushButton(tr("Export Strip…"));
    left->addWidget(extract);
    left->addWidget(exportBtn);
    left->addStretch(1);
    root->addLayout(left, 0);

    auto* right = new QVBoxLayout;
    m_view = new QLabel;
    m_view->setMinimumSize(340, 340);
    m_view->setAlignment(Qt::AlignCenter);
    right->addWidget(m_view, 1);
    m_scrub = new QSlider(Qt::Horizontal);
    right->addWidget(m_scrub);
    root->addLayout(right, 1);

    connect(open, &QPushButton::clicked, this, [this] {
        QSettings s;
        const QString path = QFileDialog::getOpenFileName(this, tr("Open Strip"), s.value("lastStripDir").toString(),
                                                          tr("PNG images (*.png)"));
        if (!path.isEmpty()) {
            s.setValue("lastStripDir", QFileInfo(path).absolutePath());
            load(path);
        }
    });
    auto changed = [this] { reslice(); };
    connect(m_layout, &QComboBox::currentIndexChanged, this, changed);
    connect(m_count, &QSpinBox::valueChanged, this, changed);
    connect(m_columns, &QSpinBox::valueChanged, this, changed);
    connect(m_scrub, &QSlider::valueChanged, this, &FilmstripImportDialog::showFrame);
    connect(extract, &QPushButton::clicked, this, &FilmstripImportDialog::extractFrame);
    connect(exportBtn, &QPushButton::clicked, this, &FilmstripImportDialog::exportSheet);
    reslice();
}

void FilmstripImportDialog::load(const QString& path)
{
    m_source = QImage(path);
    if (m_source.isNull()) {
        QMessageBox::warning(this, windowTitle(), tr("Could not read %1").arg(path));
        return;
    }
    const StripInfo info = detectStrip(m_source);
    QSignalBlocker b1(m_layout), b2(m_count), b3(m_columns);
    m_layout->setCurrentIndex(m_layout->findData(int(info.layout)));
    m_count->setValue(info.frames);
    m_columns->setValue(std::max(1, info.columns));
    m_resample->setValue(info.frames);
    reslice();
}

void FilmstripImportDialog::reslice()
{
    const bool grid = SheetLayout(m_layout->currentData().toInt()) == SheetLayout::Grid;
    m_columns->setEnabled(grid);
    if (m_source.isNull()) {
        m_view->setPixmap(checkered(QImage(), QSize(340, 340)));
        return;
    }
    StripInfo info;
    info.layout = SheetLayout(m_layout->currentData().toInt());
    info.frames = m_count->value();
    info.columns = m_columns->value();
    m_frames = sliceStrip(m_source, info);
    m_scrub->setRange(0, std::max(0, int(m_frames.size()) - 1));
    m_info->setText(tr("%1 × %2 px source. Detected layout is a guess: scrub to check the first frame is the "
                       "minimum and the last the maximum.").arg(m_source.width()).arg(m_source.height()));
    showFrame(m_scrub->value());
}

void FilmstripImportDialog::showFrame(int i)
{
    if (i >= 0 && i < m_frames.size())
        m_view->setPixmap(checkered(m_frames[i], QSize(340, 340)));
}

void FilmstripImportDialog::extractFrame()
{
    const int i = m_scrub->value();
    if (i < 0 || i >= m_frames.size())
        return;
    const QString path = QFileDialog::getSaveFileName(this, tr("Save Frame"), QStringLiteral("frame-%1.png").arg(i),
                                                      tr("PNG images (*.png)"));
    if (!path.isEmpty() && !m_frames[i].save(path))
        QMessageBox::warning(this, windowTitle(), tr("Could not write %1").arg(path));
}

void FilmstripImportDialog::exportSheet()
{
    if (m_frames.isEmpty())
        return;
    const QVector<QImage> frames = m_resample->value() == m_frames.size()
                                       ? m_frames
                                       : resampleFrames(m_frames, m_resample->value(), m_blend->isChecked());
    writeFrames(this, frames, m_sheet, tr("Export Strip"));
}

// ================================================================ Two-image tween

TweenDialog::TweenDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("Two-Image Tween"));
    resize(760, 560);
    auto* root = new QHBoxLayout(this);
    auto* left = new QVBoxLayout;

    auto* files = new QFormLayout;
    auto fileRow = [this](QLineEdit** edit, int which) {
        auto* w = new QWidget;
        auto* h = new QHBoxLayout(w);
        h->setContentsMargins(0, 0, 0, 0);
        *edit = new QLineEdit;
        (*edit)->setReadOnly(true);
        auto* b = new QPushButton(tr("Choose…"));
        h->addWidget(*edit, 1);
        h->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, which] { loadImage(which); });
        return w;
    };
    files->addRow(tr("Start image"), fileRow(&m_pathA, 0));
    files->addRow(tr("End image"), fileRow(&m_pathB, 1));
    left->addLayout(files);

    auto* motion = new QFormLayout;
    auto num = [](qreal min, qreal max, int dec, const QString& suffix) {
        auto* s = new NumBox;
        s->setRange(min, max);
        s->setDecimals(dec);
        s->setSuffix(suffix);
        return s;
    };
    m_dx = num(-5000, 5000, 1, tr(" px"));
    m_dy = num(-5000, 5000, 1, tr(" px"));
    m_rot = num(-3600, 3600, 1, tr("°"));
    m_scale = num(0.01, 100, 3, tr(" ×"));
    m_scale->setValue(1);
    auto* detectBtn = new QPushButton(tr("Detect Motion"));
    motion->addRow(detectBtn);
    motion->addRow(tr("Move X"), m_dx);
    motion->addRow(tr("Move Y"), m_dy);
    motion->addRow(tr("Rotate"), m_rot);
    motion->addRow(tr("Scale"), m_scale);
    m_count = new IntBox;
    m_count->setRange(2, 256);
    m_count->setValue(32);
    m_easing = new QComboBox;
    m_easing->addItem(tr("Linear"), int(Easing::Linear));
    m_easing->addItem(tr("Ease in"), int(Easing::EaseIn));
    m_easing->addItem(tr("Ease out"), int(Easing::EaseOut));
    m_easing->addItem(tr("Ease in-out"), int(Easing::EaseInOut));
    m_easing->addItem(tr("Ping-pong loop"), int(Easing::PingPong));
    m_easing->setCurrentIndex(3);
    m_crossfade = new QCheckBox(tr("Crossfade into the end image"));
    m_crossfade->setChecked(true);
    m_crossfade->setToolTip(tr("Off: only the start image moves. Use it when both images are the same art."));
    motion->addRow(tr("Frames"), m_count);
    motion->addRow(tr("Easing"), m_easing);
    motion->addRow(QString(), m_crossfade);
    left->addLayout(motion);

    m_sheet = new SheetOptionsWidget(QStringLiteral("tweenSheet"));
    left->addWidget(m_sheet);
    auto* exportBtn = new QPushButton(tr("Export Strip…"));
    left->addWidget(exportBtn);
    left->addStretch(1);
    root->addLayout(left, 0);

    auto* right = new QVBoxLayout;
    m_view = new QLabel;
    m_view->setMinimumSize(360, 360);
    m_view->setAlignment(Qt::AlignCenter);
    right->addWidget(m_view, 1);
    m_scrub = new QSlider(Qt::Horizontal);
    right->addWidget(m_scrub);
    root->addLayout(right, 1);

    connect(detectBtn, &QPushButton::clicked, this, &TweenDialog::detect);
    for (QDoubleSpinBox* s : {m_dx, m_dy, m_rot, m_scale})
        connect(s, &QDoubleSpinBox::valueChanged, this, &TweenDialog::rebuild);
    connect(m_count, &QSpinBox::valueChanged, this, &TweenDialog::rebuild);
    connect(m_easing, &QComboBox::currentIndexChanged, this, &TweenDialog::rebuild);
    connect(m_crossfade, &QCheckBox::toggled, this, &TweenDialog::rebuild);
    connect(m_scrub, &QSlider::valueChanged, this, &TweenDialog::showFrame);
    connect(exportBtn, &QPushButton::clicked, this, &TweenDialog::exportSheet);
    rebuild();
}

void TweenDialog::loadImage(int which)
{
    QSettings s;
    const QString path = QFileDialog::getOpenFileName(this, tr("Choose Image"), s.value("lastArtDir").toString(),
                                                      tr("Images (*.png *.jpg *.webp)"));
    if (path.isEmpty())
        return;
    s.setValue("lastArtDir", QFileInfo(path).absolutePath());
    QImage img(path);
    if (img.isNull()) {
        QMessageBox::warning(this, windowTitle(), tr("Could not read %1").arg(path));
        return;
    }
    (which == 0 ? m_a : m_b) = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    (which == 0 ? m_pathA : m_pathB)->setText(path);
    if (!m_a.isNull() && !m_b.isNull())
        detect();
    else
        rebuild();
}

void TweenDialog::detect()
{
    if (m_a.isNull() || m_b.isNull())
        return;
    const Motion m = detectMotion(m_a, m_b);
    QSignalBlocker b1(m_dx), b2(m_dy), b3(m_rot), b4(m_scale);
    m_dx->setValue(m.dx);
    m_dy->setValue(m.dy);
    m_rot->setValue(m.rotation);
    m_scale->setValue(m.scale);
    rebuild();
}

void TweenDialog::rebuild()
{
    if (m_a.isNull() || m_b.isNull()) {
        m_frames.clear();
        m_view->setPixmap(checkered(m_a.isNull() ? m_b : m_a, QSize(360, 360)));
        return;
    }
    Motion m;
    m.dx = m_dx->value();
    m.dy = m_dy->value();
    m.rotation = m_rot->value();
    m.scale = m_scale->value();
    TweenOptions o;
    o.frames = m_count->value();
    o.easing = Easing(m_easing->currentData().toInt());
    o.crossfade = m_crossfade->isChecked();
    m_frames = tweenImages(m_a, m_b, m, o);
    m_scrub->setRange(0, int(m_frames.size()) - 1);
    showFrame(m_scrub->value());
}

void TweenDialog::showFrame(int i)
{
    if (i >= 0 && i < m_frames.size())
        m_view->setPixmap(checkered(m_frames[i], QSize(360, 360)));
}

void TweenDialog::exportSheet()
{
    writeFrames(this, m_frames, m_sheet, tr("Export Tween Strip"));
}
