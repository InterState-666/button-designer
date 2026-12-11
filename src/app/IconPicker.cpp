#include "IconPicker.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QSvgRenderer>
#include <QVBoxLayout>

namespace {

constexpr auto kIconDir = ":/icons/lucide";
constexpr int kTagsRole = Qt::UserRole + 1;
constexpr int kPathRole = Qt::UserRole;

const QHash<QString, QString>& tagIndex()
{
    static const QHash<QString, QString> index = [] {
        QHash<QString, QString> h;
        QFile f(QStringLiteral(":/icons/lucide-tags.json"));
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
            for (auto it = o.begin(); it != o.end(); ++it) {
                QStringList tags;
                for (const QJsonValue& v : it.value().toArray())
                    tags << v.toString();
                h.insert(it.key(), tags.join(QLatin1Char(' ')));
            }
        }
        return h;
    }();
    return index;
}

QIcon renderIcon(const QString& path, int size, qreal dpr)
{
    QSvgRenderer svg(path);
    QPixmap pm(QSize(size, size) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    svg.render(&p, QRectF(0, 0, size, size));
    return QIcon(pm);
}

} // namespace

IconPicker::IconPicker(const QString& current, QWidget* parent) : QDialog(parent), m_selected(current)
{
    setWindowTitle(tr("Choose Icon"));
    resize(560, 520);
    auto* lay = new QVBoxLayout(this);
    m_search = new QLineEdit;
    m_search->setPlaceholderText(tr("Search icons (name or keyword)"));
    m_search->setClearButtonEnabled(true);
    lay->addWidget(m_search);

    m_list = new QListWidget;
    m_list->setViewMode(QListView::IconMode);
    m_list->setIconSize(QSize(28, 28));
    m_list->setGridSize(QSize(84, 64));
    m_list->setResizeMode(QListView::Adjust);
    m_list->setMovement(QListView::Static);
    m_list->setUniformItemSizes(true);
    lay->addWidget(m_list);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    lay->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_search, &QLineEdit::textChanged, this, &IconPicker::filter);
    connect(m_list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* item) {
        if (item)
            m_selected = item->data(kPathRole).toString();
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, &QDialog::accept);

    populate();
    m_search->setFocus();
}

void IconPicker::populate()
{
    const qreal dpr = devicePixelRatioF();
    const QDir dir(QString::fromLatin1(kIconDir));
    const QStringList files = dir.entryList({QStringLiteral("*.svg")}, QDir::Files, QDir::Name);
    m_list->setUpdatesEnabled(false);
    for (const QString& file : files) {
        const QString name = QFileInfo(file).completeBaseName();
        const QString path = dir.filePath(file);
        auto* item = new QListWidgetItem(renderIcon(path, 28, dpr), name);
        item->setData(kPathRole, path);
        item->setData(kTagsRole, name + QLatin1Char(' ') + tagIndex().value(name));
        item->setToolTip(name);
        m_list->addItem(item);
        if (path == m_selected)
            m_list->setCurrentItem(item);
    }
    m_list->setUpdatesEnabled(true);
    if (m_list->currentItem())
        m_list->scrollToItem(m_list->currentItem(), QAbstractItemView::PositionAtCenter);
}

void IconPicker::filter(const QString& text)
{
    const QStringList words = text.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (int i = 0; i < m_list->count(); ++i) {
        QListWidgetItem* item = m_list->item(i);
        const QString hay = item->data(kTagsRole).toString();
        bool match = true;
        for (const QString& w : words)
            if (!hay.contains(w, Qt::CaseInsensitive)) {
                match = false;
                break;
            }
        item->setHidden(!match);
    }
}

QString IconPicker::displayName(const QString& svgPath)
{
    return svgPath.isEmpty() ? tr("None") : QFileInfo(svgPath).completeBaseName();
}
