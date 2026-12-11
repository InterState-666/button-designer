#pragma once

#include <QDialog>

class QLineEdit;
class QListWidget;

// Searchable grid of the bundled Lucide icons. Returns a ":/icons/lucide/<name>.svg" path.
class IconPicker : public QDialog {
    Q_OBJECT
public:
    explicit IconPicker(const QString& current, QWidget* parent = nullptr);
    QString selectedPath() const { return m_selected; }

    static QString displayName(const QString& svgPath);

private:
    void populate();
    void filter(const QString& text);

    QLineEdit* m_search = nullptr;
    QListWidget* m_list = nullptr;
    QString m_selected;
};
