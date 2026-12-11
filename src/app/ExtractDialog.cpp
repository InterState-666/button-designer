#include "ExtractDialog.h"
#include "NumberBox.h"

#include "core/Filmstrip.h"
#include "core/Trace.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

using namespace bd;

namespace {

void paintChecker(QPainter& p, const QRect& r, int cell)
{
    p.fillRect(r, QColor(88, 88, 92));
    for (int y = r.top(); y < r.bottom(); y += cell)
        for (int x = r.left() + ((y - r.top()) / cell % 2) * cell; x < r.right(); x += 2 * cell)
            p.fillRect(QRect(x, y, cell, cell).intersected(r), QColor(100, 100, 104));
}

QPixmap checkeredThumb(const QImage& img, int box)
{
    QPixmap pm(box, box);
    QPainter p(&pm);
    paintChecker(p, QRect(0, 0, box, box), 6);
    if (!img.isNull()) {
        const QImage fit = img.scaled(box, box, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        p.drawImage((box - fit.width()) / 2, (box - fit.height()) / 2, fit);
    }
    return pm;
}

} // namespace

// ================================================================ canvas

SelectionCanvas::SelectionCanvas(QWidget* parent) : QWidget(parent)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::CrossCursor);
}

QSize SelectionCanvas::sizeHint() const
{
    return m_image.isNull() ? QSize(320, 320)
                            : QSize(int(std::ceil(m_image.width() * m_zoom)), int(std::ceil(m_image.height() * m_zoom)));
}

void SelectionCanvas::setImage(const QImage& img)
{
    m_image = img.convertToFormat(QImage::Format_ARGB32);
    m_edges = sel::EdgeMap(m_image);
    cancelLasso();
    m_mask = sel::emptyMask(m_image.size());
    rebuildOverlay();
    setFixedSize(sizeHint());
    update();
    emit maskChanged();
}

void SelectionCanvas::setMask(const QImage& m)
{
    if (m.size() != m_image.size())
        return;
    m_mask = m;
    rebuildOverlay();
    update();
    emit maskChanged();
}

void SelectionCanvas::setTool(Tool t)
{
    cancelLasso();
    m_tool = t;
    switch (t) {
    case Tool::Rectangle:
    case Tool::Ellipse:
        emit hint(tr("Drag to select. Shift adds, Option subtracts, Shift+Option keeps only the overlap."));
        break;
    case Tool::Smart:
        emit hint(tr("Click a shape to select pixels of a similar colour. Raise the tolerance to take in more. "
                     "Shift-click adds, Option-click subtracts."));
        break;
    case Tool::Object:
        emit hint(tr("Click an object to select everything opaque that is joined to it. Shift-click adds more "
                     "objects, Option-click removes one."));
        break;
    case Tool::Magnetic:
        emit hint(tr("Click on an edge to start, then move along it: the line clings to the outline. Click to drop "
                     "points, double-click or click the first point to close. Backspace removes the last point, "
                     "Esc cancels. Shift / Option on the first click add / subtract."));
        break;
    }
    update();
}

void SelectionCanvas::setZoom(qreal z)
{
    m_zoom = std::clamp<qreal>(z, 0.25, 64);
    setFixedSize(sizeHint());
    update();
}

QPoint SelectionCanvas::toImage(QPointF w) const
{
    return QPoint(int(std::floor(w.x() / m_zoom)), int(std::floor(w.y() / m_zoom)));
}

QPointF SelectionCanvas::toWidget(QPointF i) const
{
    return QPointF((i.x() + 0.5) * m_zoom, (i.y() + 0.5) * m_zoom);
}

sel::Combine SelectionCanvas::combineFor(Qt::KeyboardModifiers m) const
{
    const bool add = m & Qt::ShiftModifier, sub = m & Qt::AltModifier;
    if (add && sub) return sel::Combine::Intersect;
    if (add) return sel::Combine::Add;
    if (sub) return sel::Combine::Subtract;
    return sel::Combine::Replace;
}

void SelectionCanvas::applySelection(const QImage& m, sel::Combine how)
{
    setMask(sel::combine(m_mask, m, how));
}

void SelectionCanvas::rebuildOverlay()
{
    m_overlay = QImage(m_image.size(), QImage::Format_ARGB32);
    const int w = m_image.width(), h = m_image.height();
    auto sel = [&](int x, int y) {
        return x >= 0 && y >= 0 && x < w && y < h && m_mask.constScanLine(y)[x] >= 128;
    };
    for (int y = 0; y < h; ++y) {
        auto* d = reinterpret_cast<QRgb*>(m_overlay.scanLine(y));
        const uchar* k = m_mask.constScanLine(y);
        for (int x = 0; x < w; ++x) {
            if (k[x] >= 128 && (!sel(x - 1, y) || !sel(x + 1, y) || !sel(x, y - 1) || !sel(x, y + 1)))
                d[x] = qRgba(0, 220, 255, 230);                 // outline
            else
                d[x] = qRgba(0, 0, 0, (255 - k[x]) * 140 / 255); // dim what is not selected
        }
    }
    if (sel::isEmpty(m_mask))
        m_overlay.fill(Qt::transparent); // nothing selected yet: show the frame plainly
}

void SelectionCanvas::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    paintChecker(p, rect(), 8);
    if (m_image.isNull()) {
        p.setPen(QColor(230, 230, 230));
        p.drawText(rect(), Qt::AlignCenter, tr("Open a sprite sheet"));
        return;
    }
    const QRectF target(0, 0, m_image.width() * m_zoom, m_image.height() * m_zoom);
    p.setRenderHint(QPainter::SmoothPixmapTransform, m_zoom < 1);
    p.drawImage(target, m_image);
    p.drawImage(target, m_overlay);

    p.setRenderHint(QPainter::Antialiasing);
    if (m_dragging && (m_tool == Tool::Rectangle || m_tool == Tool::Ellipse)) {
        const QRect r = QRect(m_dragStart, m_dragNow).normalized();
        const QRectF wr(r.left() * m_zoom, r.top() * m_zoom, (r.width()) * m_zoom, (r.height()) * m_zoom);
        for (int pass = 0; pass < 2; ++pass) {
            QPen pen(pass ? QColor(0, 0, 0) : QColor(255, 255, 255), 1, pass ? Qt::DashLine : Qt::SolidLine);
            p.setPen(pen);
            p.setBrush(Qt::NoBrush);
            if (m_tool == Tool::Ellipse) p.drawEllipse(wr); else p.drawRect(wr);
        }
    }
    if (m_tool == Tool::Magnetic && !m_anchors.isEmpty()) {
        QPainterPath path;
        bool first = true;
        auto addPts = [&](const QVector<QPoint>& pts) {
            for (const QPoint& pt : pts) {
                if (first) { path.moveTo(toWidget(pt)); first = false; }
                else path.lineTo(toWidget(pt));
            }
        };
        for (const auto& seg : m_segments)
            addPts(seg);
        if (m_segments.isEmpty())
            addPts({m_anchors.first()});
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(0, 0, 0, 160), 3));
        p.drawPath(path);
        p.setPen(QPen(QColor(255, 214, 0), 1.5));
        p.drawPath(path);
        if (!m_live.isEmpty()) {
            QPainterPath live;
            live.moveTo(toWidget(m_live.first()));
            for (const QPoint& pt : m_live)
                live.lineTo(toWidget(pt));
            p.setPen(QPen(QColor(255, 255, 255, 220), 1.2, Qt::DashLine));
            p.drawPath(live);
        }
        p.setPen(QPen(Qt::black, 1));
        for (int i = 0; i < m_anchors.size(); ++i) {
            p.setBrush(i == 0 ? QColor(0, 220, 255) : QColor(255, 214, 0));
            const QPointF c = toWidget(m_anchors[i]);
            p.drawRect(QRectF(c.x() - 3, c.y() - 3, 6, 6));
        }
    }
}

void SelectionCanvas::mousePressEvent(QMouseEvent* e)
{
    if (m_image.isNull() || e->button() != Qt::LeftButton)
        return;
    setFocus();
    const QPoint ip = toImage(e->position());
    const sel::Combine how = combineFor(e->modifiers());
    switch (m_tool) {
    case Tool::Rectangle:
    case Tool::Ellipse:
        m_dragging = true;
        m_dragStart = m_dragNow = ip;
        m_dragCombine = how;
        break;
    case Tool::Smart:
        applySelection(sel::smartSelect(m_image, ip, m_tolerance, m_contiguous), how);
        break;
    case Tool::Object:
        applySelection(sel::objectAt(m_image, ip), how);
        break;
    case Tool::Magnetic: {
        const QPoint snapped = m_edges.snap(ip, m_snap);
        if (m_anchors.isEmpty()) {
            m_anchors = {snapped};
            m_lassoCombine = how;
        } else {
            const QPoint start = m_anchors.first();
            const qreal closeDist = std::max<qreal>(2, 8 / m_zoom);
            if (m_anchors.size() >= 3 && std::hypot(ip.x() - start.x(), ip.y() - start.y()) <= closeDist) {
                closeLasso();
                return;
            }
            m_segments.push_back(m_edges.path(m_anchors.last(), snapped));
            m_anchors.push_back(snapped);
            m_live.clear();
        }
        update();
        break;
    }
    }
}

void SelectionCanvas::mouseMoveEvent(QMouseEvent* e)
{
    if (m_image.isNull())
        return;
    const QPoint ip = toImage(e->position());
    if (m_dragging) {
        m_dragNow = QPoint(std::clamp(ip.x(), 0, m_image.width()), std::clamp(ip.y(), 0, m_image.height()));
        update();
    } else if (m_tool == Tool::Magnetic && !m_anchors.isEmpty()) {
        m_live = m_edges.path(m_anchors.last(), m_edges.snap(ip, m_snap));
        update();
    }
}

void SelectionCanvas::mouseReleaseEvent(QMouseEvent* e)
{
    if (!m_dragging || e->button() != Qt::LeftButton)
        return;
    m_dragging = false;
    const QRect r = QRect(m_dragStart, m_dragNow).normalized();
    // QRect(p1, p2) is inclusive; the drag covers [start, now), so drop the last row and column.
    const QRect px(r.topLeft(), QSize(r.width() - 1, r.height() - 1));
    if (px.width() <= 0 || px.height() <= 0) {
        if (m_dragCombine == sel::Combine::Replace)
            setMask(sel::emptyMask(m_image.size())); // a click without a drag clears
        update();
        return;
    }
    applySelection(sel::rectMask(m_image.size(), px, m_tool == Tool::Ellipse), m_dragCombine);
}

void SelectionCanvas::mouseDoubleClickEvent(QMouseEvent* e)
{
    if (m_tool == Tool::Magnetic && m_anchors.size() >= 3 && e->button() == Qt::LeftButton)
        closeLasso();
}

void SelectionCanvas::keyPressEvent(QKeyEvent* e)
{
    if (m_tool == Tool::Magnetic && !m_anchors.isEmpty()) {
        if (e->key() == Qt::Key_Backspace || e->key() == Qt::Key_Delete) {
            m_anchors.removeLast();
            if (!m_segments.isEmpty())
                m_segments.removeLast();
            m_live.clear();
            update();
            return;
        }
        if (e->key() == Qt::Key_Escape) {
            cancelLasso();
            return;
        }
        if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && m_anchors.size() >= 3) {
            closeLasso();
            return;
        }
    }
    QWidget::keyPressEvent(e);
}

void SelectionCanvas::closeLasso()
{
    QPolygonF poly;
    for (const auto& seg : m_segments)
        for (const QPoint& pt : seg)
            poly << QPointF(pt);
    for (const QPoint& pt : m_edges.path(m_anchors.last(), m_anchors.first()))
        poly << QPointF(pt);
    const sel::Combine how = m_lassoCombine;
    cancelLasso();
    if (poly.size() >= 3)
        applySelection(sel::polygonMask(m_image.size(), poly), how);
}

void SelectionCanvas::cancelLasso()
{
    m_anchors.clear();
    m_segments.clear();
    m_live.clear();
    update();
}

// ================================================================ dialog

ExtractDialog::ExtractDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("Extract from Sprite Sheet"));
    resize(1080, 760);

    // --- sheet and grid
    auto* open = new QPushButton(tr("Open Sheet…"));
    m_sheetLabel = new QLabel(tr("No sheet open"));
    m_sheetLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_sliceBy = new QComboBox;
    m_sliceBy->addItem(tr("Columns × rows"));
    m_sliceBy->addItem(tr("Frame size"));
    m_cols = new IntBox;
    m_rows = new IntBox;
    for (QSpinBox* s : {m_cols, m_rows}) {
        s->setRange(1, 512);
        s->setKeyboardTracking(false);
    }
    m_frameW = new IntBox;
    m_frameH = new IntBox;
    for (QSpinBox* s : {m_frameW, m_frameH}) {
        s->setRange(1, 16384);
        s->setSuffix(tr(" px"));
        s->setKeyboardTracking(false);
    }
    m_gap = new IntBox;
    m_gap->setRange(0, 512);
    m_gap->setSuffix(tr(" px"));
    m_gap->setKeyboardTracking(false);
    auto* detect = new QPushButton(tr("Detect"));
    detect->setToolTip(tr("Guess the frame layout from the sheet's size"));
    m_gridInfo = new QLabel;

    auto* sheetRow = new QHBoxLayout;
    sheetRow->addWidget(open);
    sheetRow->addWidget(m_sheetLabel, 1);
    auto* gridRow = new QHBoxLayout;
    gridRow->addWidget(new QLabel(tr("Slice by")));
    gridRow->addWidget(m_sliceBy);
    gridRow->addWidget(new QLabel(tr("Columns")));
    gridRow->addWidget(m_cols);
    gridRow->addWidget(new QLabel(tr("Rows")));
    gridRow->addWidget(m_rows);
    gridRow->addWidget(new QLabel(tr("Frame")));
    gridRow->addWidget(m_frameW);
    gridRow->addWidget(new QLabel(QStringLiteral("×")));
    gridRow->addWidget(m_frameH);
    gridRow->addWidget(new QLabel(tr("Gap")));
    gridRow->addWidget(m_gap);
    gridRow->addWidget(detect);
    gridRow->addWidget(m_gridInfo, 1);

    m_thumbs = new QListWidget;
    m_thumbs->setViewMode(QListView::IconMode);
    m_thumbs->setFlow(QListView::LeftToRight);
    m_thumbs->setWrapping(false);
    m_thumbs->setIconSize(QSize(56, 56));
    m_thumbs->setFixedHeight(96);
    m_thumbs->setMovement(QListView::Static);
    m_thumbs->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);

    // --- tools
    auto* toolBox = new QGroupBox(tr("Selection tool"));
    auto* tv = new QVBoxLayout(toolBox);
    auto* tools = new QButtonGroup(this);
    const std::pair<QString, SelectionCanvas::Tool> toolList[] = {
        {tr("Region: rectangle"), SelectionCanvas::Tool::Rectangle},
        {tr("Region: ellipse"), SelectionCanvas::Tool::Ellipse},
        {tr("Smart selection (colour)"), SelectionCanvas::Tool::Smart},
        {tr("Smart selection (whole object)"), SelectionCanvas::Tool::Object},
        {tr("Magnetic edge"), SelectionCanvas::Tool::Magnetic},
    };
    for (const auto& [name, tool] : toolList) {
        auto* rb = new QRadioButton(name);
        tools->addButton(rb, int(tool));
        tv->addWidget(rb);
    }

    auto* opts = new QFormLayout;
    m_tolerance = new QSlider(Qt::Horizontal);
    m_tolerance->setRange(0, 255);
    m_tolerance->setValue(32);
    m_toleranceLabel = new QLabel(QStringLiteral("32"));
    m_toleranceLabel->hide(); // the number box beside the slider shows the value
    opts->addRow(tr("Tolerance"), sliderWithBox(m_tolerance));
    m_contiguous = new QCheckBox(tr("Joined pixels only"));
    m_contiguous->setChecked(true);
    opts->addRow(QString(), m_contiguous);
    m_snap = new IntBox;
    m_snap->setRange(0, 20);
    m_snap->setValue(4);
    m_snap->setSuffix(tr(" px"));
    m_snap->setToolTip(tr("Magnetic edge: how far a click looks for the nearest strong edge"));
    opts->addRow(tr("Edge snap"), m_snap);
    tv->addLayout(opts);

    auto* selBox = new QGroupBox(tr("Selection"));
    auto* sv = new QGridLayout(selBox);
    auto* all = new QPushButton(tr("Select All"));
    auto* clear = new QPushButton(tr("Clear"));
    auto* inv = new QPushButton(tr("Invert"));
    auto* growBtn = new QPushButton(tr("Grow"));
    auto* shrinkBtn = new QPushButton(tr("Shrink"));
    m_growBy = new IntBox;
    m_growBy->setRange(1, 50);
    m_growBy->setValue(1);
    m_growBy->setSuffix(tr(" px"));
    sv->addWidget(all, 0, 0);
    sv->addWidget(clear, 0, 1);
    sv->addWidget(inv, 0, 2);
    sv->addWidget(growBtn, 1, 0);
    sv->addWidget(shrinkBtn, 1, 1);
    sv->addWidget(m_growBy, 1, 2);

    auto* outBox = new QGroupBox(tr("Extracted image"));
    auto* ov = new QFormLayout(outBox);
    m_feather = new IntBox;
    m_feather->setRange(0, 50);
    m_feather->setSuffix(tr(" px"));
    m_trim = new QCheckBox(tr("Trim to the selection"));
    m_trim->setChecked(true);
    m_padding = new IntBox;
    m_padding->setRange(0, 200);
    m_padding->setSuffix(tr(" px"));
    ov->addRow(tr("Feather edges"), m_feather);
    ov->addRow(QString(), m_trim);
    m_cleanup = new QCheckBox(tr("Edge cleanup (defringe, remove specks)"));
    m_cleanup->setChecked(true);
    m_cleanup->setToolTip(tr("Removes stray specks and the light or dark halo left from the old background"));
    ov->addRow(QString(), m_cleanup);
    ov->addRow(tr("Padding"), m_padding);
    m_preview = new QLabel;
    m_preview->setFixedSize(180, 180);
    m_preview->setAlignment(Qt::AlignCenter);
    m_previewInfo = new QLabel;
    ov->addRow(m_preview);
    ov->addRow(m_previewInfo);

    auto* zoom = new QComboBox;
    for (qreal z : {1.0, 2.0, 3.0, 4.0, 6.0, 8.0, 12.0, 16.0, 24.0})
        zoom->addItem(QStringLiteral("%1×").arg(z), z);

    auto* side = new QWidget;
    auto* sideV = new QVBoxLayout(side);
    sideV->setContentsMargins(0, 0, 0, 0);
    sideV->addWidget(toolBox);
    sideV->addWidget(selBox);
    sideV->addWidget(outBox);
    sideV->addStretch(1);
    auto* sideScroll = new QScrollArea;
    sideScroll->setWidget(side);
    sideScroll->setWidgetResizable(true);
    sideScroll->setMinimumWidth(300);
    sideScroll->setFrameShape(QFrame::NoFrame);

    m_canvas = new SelectionCanvas;
    auto* canvasScroll = new QScrollArea;
    canvasScroll->setWidget(m_canvas);
    canvasScroll->setAlignment(Qt::AlignCenter);
    auto* canvasPane = new QWidget;
    auto* cv = new QVBoxLayout(canvasPane);
    cv->setContentsMargins(0, 0, 0, 0);
    auto* zoomRow = new QHBoxLayout;
    zoomRow->addWidget(new QLabel(tr("Zoom")));
    zoomRow->addWidget(zoom);
    zoomRow->addStretch(1);
    cv->addLayout(zoomRow);
    cv->addWidget(canvasScroll, 1);
    m_hint = new QLabel;
    m_hint->setWordWrap(true);
    cv->addWidget(m_hint);

    auto* split = new QSplitter;
    split->addWidget(sideScroll);
    split->addWidget(canvasPane);
    split->setStretchFactor(1, 1);

    auto* save = new QPushButton(tr("Save PNG…"));
    auto* use1 = new QPushButton(tr("Use as My Art Image"));
    auto* use2 = new QPushButton(tr("Use as Second Image"));
    auto* use3 = new QPushButton(tr("Use as Shape"));
    use3->setToolTip(tr("Trace the cut-out into a drawn Custom shape filled with it (settings in My Art)"));
    use1->setDefault(true);
    auto* close = new QPushButton(tr("Close"));
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(save);
    buttons->addStretch(1);
    buttons->addWidget(use1);
    buttons->addWidget(use2);
    buttons->addWidget(use3);
    buttons->addWidget(close);

    auto* v = new QVBoxLayout(this);
    v->addLayout(sheetRow);
    v->addLayout(gridRow);
    v->addWidget(m_thumbs);
    v->addWidget(split, 1);
    v->addLayout(buttons);

    // --- behaviour
    connect(open, &QPushButton::clicked, this, &ExtractDialog::openSheet);
    connect(detect, &QPushButton::clicked, this, &ExtractDialog::detectGrid);
    connect(m_sliceBy, &QComboBox::currentIndexChanged, this, [this](int mode) {
        m_cols->setEnabled(mode == 0);
        m_rows->setEnabled(mode == 0);
        m_frameW->setEnabled(mode == 1);
        m_frameH->setEnabled(mode == 1);
    });
    m_sliceBy->setCurrentIndex(1);
    m_sliceBy->setCurrentIndex(0);
    for (QSpinBox* s : {m_cols, m_rows, m_frameW, m_frameH, m_gap})
        connect(s, &QSpinBox::valueChanged, this, &ExtractDialog::reslice);
    connect(m_thumbs, &QListWidget::currentRowChanged, this, &ExtractDialog::selectFrame);
    connect(tools, &QButtonGroup::idClicked, this, [this](int id) {
        m_canvas->setTool(SelectionCanvas::Tool(id));
        m_canvas->setFocus();
    });
    connect(m_canvas, &SelectionCanvas::hint, m_hint, &QLabel::setText);
    connect(m_canvas, &SelectionCanvas::maskChanged, this, &ExtractDialog::updatePreview);
    connect(m_tolerance, &QSlider::valueChanged, this, [this](int t) {
        m_toleranceLabel->setText(QString::number(t));
        m_canvas->setTolerance(t);
    });
    connect(m_contiguous, &QCheckBox::toggled, m_canvas, &SelectionCanvas::setContiguous);
    connect(m_snap, &QSpinBox::valueChanged, m_canvas, &SelectionCanvas::setSnapRadius);
    connect(all, &QPushButton::clicked, this, [this] { m_canvas->setMask(sel::fullMask(m_canvas->image().size())); });
    connect(clear, &QPushButton::clicked, this, [this] { m_canvas->setMask(sel::emptyMask(m_canvas->image().size())); });
    connect(inv, &QPushButton::clicked, this, [this] { m_canvas->setMask(sel::invert(m_canvas->mask())); });
    connect(growBtn, &QPushButton::clicked, this, [this] { m_canvas->setMask(sel::grow(m_canvas->mask(), m_growBy->value())); });
    connect(shrinkBtn, &QPushButton::clicked, this, [this] { m_canvas->setMask(sel::grow(m_canvas->mask(), -m_growBy->value())); });
    for (QSpinBox* s : {m_feather, m_padding})
        connect(s, &QSpinBox::valueChanged, this, &ExtractDialog::updatePreview);
    connect(m_trim, &QCheckBox::toggled, this, &ExtractDialog::updatePreview);
    connect(m_cleanup, &QCheckBox::toggled, this, &ExtractDialog::updatePreview);
    connect(zoom, &QComboBox::currentIndexChanged, this, [this, zoom](int) {
        m_canvas->setZoom(zoom->currentData().toReal());
    });
    connect(save, &QPushButton::clicked, this, [this] {
        if (extracted().isNull()) {
            QMessageBox::information(this, windowTitle(), tr("Select part of the frame first."));
            return;
        }
        QSettings s;
        const QString dir = s.value("extract/saveDir",
                                    QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).toString();
        const QString name = QFileInfo(m_sheetPath).completeBaseName() +
                             QStringLiteral("-frame%1.png").arg(m_thumbs->currentRow() + 1);
        const QString file = QFileDialog::getSaveFileName(this, tr("Save Extracted PNG"), QDir(dir).filePath(name),
                                                          tr("PNG image (*.png)"));
        if (file.isEmpty())
            return;
        s.setValue("extract/saveDir", QFileInfo(file).absolutePath());
        if (!saveTo(file).isEmpty())
            m_previewInfo->setText(tr("Saved %1").arg(QFileInfo(file).fileName()));
    });
    connect(use1, &QPushButton::clicked, this, [this] { useAs(1); });
    connect(use2, &QPushButton::clicked, this, [this] { useAs(2); });
    connect(use3, &QPushButton::clicked, this, [this] { useAs(3); });
    connect(close, &QPushButton::clicked, this, &QDialog::reject);

    tools->button(int(SelectionCanvas::Tool::Object))->setChecked(true);
    m_canvas->setTool(SelectionCanvas::Tool::Object);
    zoom->setCurrentIndex(3);
    m_canvas->setZoom(4);
    updatePreview();

    const QString last = QSettings().value("extract/lastSheet").toString();
    if (!last.isEmpty() && QFileInfo::exists(last))
        loadSheet(last);
}

void ExtractDialog::openSheet()
{
    QSettings s;
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Open Sprite Sheet"), QFileInfo(s.value("extract/lastSheet").toString()).absolutePath(),
        tr("Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"));
    if (!file.isEmpty())
        loadSheet(file);
}

void ExtractDialog::loadSheet(const QString& path)
{
    QImage img(path);
    if (img.isNull()) {
        QMessageBox::warning(this, windowTitle(), tr("Could not open %1.").arg(QFileInfo(path).fileName()));
        return;
    }
    m_sheetPath = path;
    m_sheet = img.convertToFormat(QImage::Format_ARGB32);
    QSettings().setValue("extract/lastSheet", path);
    m_sheetLabel->setText(tr("%1  (%2 × %3)").arg(QFileInfo(path).fileName()).arg(img.width()).arg(img.height()));
    detectGrid();
}

void ExtractDialog::detectGrid()
{
    if (m_sheet.isNull())
        return;
    const StripInfo info = detectStrip(m_sheet);
    int cols = 1, rows = 1;
    switch (info.layout) {
    case SheetLayout::Vertical: rows = info.frames; break;
    case SheetLayout::Horizontal: cols = info.frames; break;
    case SheetLayout::Grid:
        cols = std::max(1, info.columns);
        rows = (info.frames + cols - 1) / cols;
        break;
    }
    const QSignalBlocker b1(m_cols), b2(m_rows), b3(m_gap), b4(m_frameW), b5(m_frameH), b6(m_sliceBy);
    m_sliceBy->setCurrentIndex(0);
    m_cols->setEnabled(true); m_rows->setEnabled(true);
    m_frameW->setEnabled(false); m_frameH->setEnabled(false);
    m_cols->setValue(cols);
    m_rows->setValue(rows);
    m_gap->setValue(0);
    reslice();
}

void ExtractDialog::reslice()
{
    if (m_sheet.isNull())
        return;
    const int W = m_sheet.width(), H = m_sheet.height(), gap = m_gap->value();
    int cols, rows, fw, fh;
    if (m_sliceBy->currentIndex() == 0) {
        cols = m_cols->value();
        rows = m_rows->value();
        fw = std::max(1, (W - gap * (cols - 1)) / cols);
        fh = std::max(1, (H - gap * (rows - 1)) / rows);
        const QSignalBlocker b1(m_frameW), b2(m_frameH);
        m_frameW->setValue(fw);
        m_frameH->setValue(fh);
    } else {
        fw = std::min(m_frameW->value(), W);
        fh = std::min(m_frameH->value(), H);
        cols = std::max(1, (W + gap) / (fw + gap));
        rows = std::max(1, (H + gap) / (fh + gap));
        const QSignalBlocker b1(m_cols), b2(m_rows);
        m_cols->setValue(cols);
        m_rows->setValue(rows);
    }
    const int count = std::min(cols * rows, 2048);
    m_gridInfo->setText(tr("%1 frames of %2 × %3").arg(count).arg(fw).arg(fh));

    const int keep = std::max(0, m_thumbs->currentRow());
    m_frames.clear();
    const QSignalBlocker block(m_thumbs);
    m_thumbs->clear();
    for (int i = 0; i < count; ++i) {
        const QImage f = m_sheet.copy((i % cols) * (fw + gap), (i / cols) * (fh + gap), fw, fh);
        m_frames.push_back(f);
        auto* item = new QListWidgetItem(QIcon(checkeredThumb(f, 56)), QString::number(i + 1));
        m_thumbs->addItem(item);
    }
    const int sel = std::min(keep, int(m_frames.size()) - 1);
    m_thumbs->setCurrentRow(sel);
    selectFrame(sel);
}

void ExtractDialog::selectFrame(int i)
{
    if (i < 0 || i >= m_frames.size())
        return;
    m_canvas->setImage(m_frames[i]);
}

QImage ExtractDialog::extracted() const
{
    const QImage& m = m_canvas->mask();
    if (m_canvas->image().isNull() || sel::isEmpty(m))
        return QImage();
    const QImage soft = sel::feather(m, m_feather->value());
    const QImage out = sel::extract(m_canvas->image(), soft, m_trim->isChecked(), m_padding->value());
    return m_cleanup->isChecked() ? cleanEdges(out, 12, 0) : out;
}

void ExtractDialog::updatePreview()
{
    const QImage img = extracted();
    m_preview->setPixmap(checkeredThumb(img, 180));
    m_previewInfo->setText(img.isNull() ? tr("Nothing selected") : tr("%1 × %2 px").arg(img.width()).arg(img.height()));
}

QString ExtractDialog::saveTo(const QString& path)
{
    const QImage img = extracted();
    if (img.isNull() || !img.save(path, "PNG")) {
        QMessageBox::warning(this, windowTitle(), tr("Could not save %1.").arg(path));
        return {};
    }
    return path;
}

void ExtractDialog::useAs(int slot)
{
    if (extracted().isNull()) {
        QMessageBox::information(this, windowTitle(), tr("Select part of the frame first."));
        return;
    }
    QDir dir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    dir.mkpath(QStringLiteral("Extracted"));
    dir.cd(QStringLiteral("Extracted"));
    const QString stem = QFileInfo(m_sheetPath).completeBaseName();
    const QString file = dir.filePath(QStringLiteral("%1-frame%2-%3.png")
                                          .arg(stem.isEmpty() ? QStringLiteral("extract") : stem)
                                          .arg(m_thumbs->currentRow() + 1)
                                          .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-hhmmss"))));
    if (saveTo(file).isEmpty())
        return;
    m_result = file;
    m_useAs = slot;
    accept();
}
