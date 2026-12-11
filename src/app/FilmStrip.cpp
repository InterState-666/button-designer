#include "FilmStrip.h"

#include "NumberBox.h"
#include "core/SpriteSheet.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

using namespace bd;

FilmStrip::FilmStrip(QWidget* parent) : QWidget(parent)
{
    m_thumb = QSettings().value(QStringLiteral("filmstrip/size"), 64).toInt();
    auto* v = new QVBoxLayout(this);
    v->setContentsMargins(6, 4, 6, 4);
    v->setSpacing(3);
    auto* head = new QHBoxLayout;
    auto* title = new QLabel(tr("<b>Frames</b>"));
    m_editing = new QLabel;
    m_hold = new QCheckBox(tr("Hold (no blend to the next keyframe)"));
    m_reset = new QPushButton(tr("Reset Frame"));
    m_reset->setToolTip(tr("Remove this keyframe so the frame blends between its neighbours again"));
    m_size = new QSlider(Qt::Horizontal);
    m_size->setRange(32, 160);
    m_size->setValue(m_thumb);
    m_size->setFixedWidth(100);
    m_size->setToolTip(tr("Thumbnail size"));
    head->addWidget(title);
    head->addSpacing(8);
    head->addWidget(m_editing, 1);
    head->addWidget(m_hold);
    head->addWidget(m_reset);
    head->addSpacing(12);
    head->addWidget(new QLabel(tr("Size")));
    head->addWidget(sliderWithBox(m_size, tr(" px")));
    v->addLayout(head);
    m_normal = makeRow();
    m_pressed = makeRow();
    v->addWidget(m_normal);
    v->addWidget(m_pressed);

    connect(m_normal, &QListWidget::itemClicked, this,
            [this](QListWidgetItem* it) { emit frameClicked(m_normal->row(it), 0); });
    connect(m_pressed, &QListWidget::itemClicked, this,
            [this](QListWidgetItem* it) { emit frameClicked(m_pressed->row(it), 1); });
    connect(m_normal, &QWidget::customContextMenuRequested, this,
            [this](const QPoint& p) { showMenu(m_normal, 0, p); });
    connect(m_pressed, &QWidget::customContextMenuRequested, this,
            [this](const QPoint& p) { showMenu(m_pressed, 1, p); });
    connect(m_hold, &QCheckBox::toggled, this, &FilmStrip::holdToggled);
    connect(m_reset, &QPushButton::clicked, this, &FilmStrip::resetRequested);
    connect(m_size, &QSlider::valueChanged, this, [this](int s) {
        m_thumb = s;
        QSettings().setValue(QStringLiteral("filmstrip/size"), s);
        rebuildIcons();
    });
}

QListWidget* FilmStrip::makeRow()
{
    auto* l = new QListWidget;
    l->setViewMode(QListView::IconMode);
    l->setFlow(QListView::LeftToRight);
    l->setWrapping(false);
    l->setMovement(QListView::Static);
    l->setResizeMode(QListView::Adjust);
    l->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    l->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    l->setSelectionMode(QAbstractItemView::SingleSelection);
    l->setContextMenuPolicy(Qt::CustomContextMenu);
    l->setSpacing(2);
    return l;
}

void FilmStrip::setFrames(const QVector<Frame>& frames, const QVector<bool>& keys, int normalCount)
{
    m_frames = frames;
    m_keys = keys;
    m_normalCount = std::clamp(normalCount, 0, int(frames.size()));
    rebuildIcons();
}

void FilmStrip::rebuildIcons()
{
    const int curN = m_normal->currentRow(), curP = m_pressed->currentRow();
    const QSizeF canvas = largestFrame(m_frames);
    const int box = m_thumb;
    const qreal scale = canvas.isEmpty() ? 1.0 : box / std::max(canvas.width(), canvas.height());

    auto fill = [&](QListWidget* row, int from, int to, const QString& prefix) {
        const QSignalBlocker b(row);
        row->clear();
        row->setIconSize(QSize(box, box));
        for (int i = from; i < to; ++i) {
            QPixmap pm(box, box);
            pm.fill(Qt::transparent);
            {
                QPainter p(&pm);
                p.setRenderHint(QPainter::Antialiasing);
                const int cell = 6;
                for (int y = 0; y < box; y += cell)
                    for (int x = 0; x < box; x += cell)
                        p.fillRect(x, y, cell, cell, ((x + y) / cell) % 2 ? QColor(88, 88, 92) : QColor(100, 100, 104));
                // Every frame has the same canvas with the body at its centre; draw it centred in
                // the cell at its pixel size (scale <= 1 here, so ignore the image's pixel ratio).
                QImage img = renderFrame(m_frames[i], scale, canvas);
                img.setDevicePixelRatio(1.0);
                const QSizeF sz = img.size();
                const qreal fit = std::min(1.0, box / std::max(sz.width(), sz.height()));
                const QSizeF dst = sz * fit;
                p.setRenderHint(QPainter::SmoothPixmapTransform);
                p.drawImage(QRectF(QPointF((box - dst.width()) / 2.0, (box - dst.height()) / 2.0), dst), img);
                if (i < m_keys.size() && m_keys[i]) {
                    QPainterPath d;
                    const QPointF c(box - 8, 8);
                    d.moveTo(c + QPointF(0, -6));
                    d.lineTo(c + QPointF(6, 0));
                    d.lineTo(c + QPointF(0, 6));
                    d.lineTo(c + QPointF(-6, 0));
                    d.closeSubpath();
                    p.fillPath(d, QColor(251, 191, 36));
                    p.setPen(QPen(Qt::black, 1));
                    p.drawPath(d);
                }
            }
            auto* it = new QListWidgetItem(QIcon(pm), prefix + QString::number(i - from + 1));
            it->setTextAlignment(Qt::AlignHCenter);
            if (i < m_keys.size() && m_keys[i])
                it->setToolTip(tr("Keyframe"));
            row->addItem(it);
        }
        const int h = box + row->fontMetrics().height() + 22 + row->horizontalScrollBar()->sizeHint().height();
        row->setFixedHeight(h);
    };
    fill(m_normal, 0, m_normalCount, QString());
    fill(m_pressed, m_normalCount, int(m_frames.size()), tr("P"));
    m_pressed->setVisible(m_frames.size() > m_normalCount);
    {
        const QSignalBlocker b1(m_normal), b2(m_pressed);
        if (curN >= 0 && curN < m_normal->count()) m_normal->setCurrentRow(curN);
        if (curP >= 0 && curP < m_pressed->count()) m_pressed->setCurrentRow(curP);
    }
}

void FilmStrip::setCurrent(int index, int group)
{
    const QSignalBlocker b1(m_normal), b2(m_pressed);
    QListWidget* row = group ? m_pressed : m_normal;
    QListWidget* other = group ? m_normal : m_pressed;
    other->clearSelection();
    other->setCurrentRow(-1);
    if (index >= 0 && index < row->count()) {
        row->setCurrentRow(index);
        row->scrollToItem(row->item(index));
    }
}

void FilmStrip::setEditing(const QString& text, bool canHold, bool hold, bool canReset)
{
    m_editing->setText(text);
    const QSignalBlocker b(m_hold);
    m_hold->setEnabled(canHold);
    m_hold->setChecked(hold);
    m_reset->setEnabled(canReset);
}

void FilmStrip::showMenu(QListWidget* row, int group, const QPoint& pos)
{
    QListWidgetItem* it = row->itemAt(pos);
    if (!it)
        return;
    const int index = row->row(it);
    const int frame = group ? m_normalCount + index : index;
    const bool key = frame < m_keys.size() && m_keys[frame];
    const qreal t = frame < m_frames.size() ? m_frames[frame].t : 0;
    const bool inner = t > 1e-4 && t < 1 - 1e-4;
    QMenu menu(this);
    QAction* make = menu.addAction(tr("Make Keyframe"));
    make->setEnabled(inner && !key);
    QAction* remove = menu.addAction(tr("Remove Keyframe (Reset to Blended)"));
    remove->setEnabled(inner && key);
    menu.addSeparator();
    QAction* copy = menu.addAction(tr("Copy Style"));
    QAction* paste = menu.addAction(tr("Paste Style"));
    paste->setEnabled(m_pasteEnabled);
    QAction* dup = menu.addAction(tr("Duplicate Style to Next Frame"));
    dup->setEnabled(index + 1 < row->count());
    QAction* chosen = menu.exec(row->viewport()->mapToGlobal(pos));
    if (!chosen)
        return;
    const Action a = chosen == make ? Action::MakeKey
                   : chosen == remove ? Action::RemoveKey
                   : chosen == copy ? Action::CopyStyle
                   : chosen == paste ? Action::PasteStyle
                                     : Action::DuplicateNext;
    emit actionRequested(a, index, group);
}
