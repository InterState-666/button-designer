#pragma once

#include <QColor>
#include <QHash>
#include <QScrollArea>
#include <functional>
#include <utility>
#include <vector>

class QFormLayout;
class QVBoxLayout;
class Section;

// A scrolling column of form sections whose controls are bound directly to fields
// of a settings struct. Subclasses build sections with the add* helpers.
class BoundPanel : public QScrollArea {
    Q_OBJECT
public:
    explicit BoundPanel(QWidget* parent = nullptr);

signals:
    void edited();

protected:
    QFormLayout* addSection(const QString& title, bool* enabled = nullptr);
    QWidget* addNumber(QFormLayout* form, const QString& label, qreal* value, qreal min, qreal max,
                       const QString& suffix = {}, int decimals = 0);
    QWidget* addInt(QFormLayout* form, const QString& label, int* value, int min, int max,
                    const QString& suffix = {});
    QWidget* addColor(QFormLayout* form, const QString& label, QColor* value);
    QWidget* addCheck(QFormLayout* form, const QString& label, bool* value);
    template <typename E>
    QWidget* addChoice(QFormLayout* form, const QString& label, E* value,
                       const std::vector<std::pair<QString, E>>& options);
    void showRowIf(QFormLayout* form, QWidget* field, std::function<bool()> visible);
    void showSectionIf(QFormLayout* form, std::function<bool()> visible);

    void finishBuild();      // call after the last section
    void syncAll();          // push the bound fields into the widgets
    void onEdited();         // call after changing a bound field from code
    void refreshVisibility();
    bool syncing() const { return m_syncing; }

    QVBoxLayout* m_column = nullptr;
    std::vector<Section*> m_sections;
    std::vector<std::function<void()>> m_syncers;
    std::vector<std::function<void()>> m_visibility;

private:
    QWidget* addChoiceImpl(QFormLayout* form, const QString& label, int* value,
                           const std::vector<std::pair<QString, int>>& options);
    bool m_syncing = false;
    std::vector<std::pair<QFormLayout*, Section*>> m_sectionOf;
};

template <typename E>
QWidget* BoundPanel::addChoice(QFormLayout* form, const QString& label, E* value,
                               const std::vector<std::pair<QString, E>>& options)
{
    static_assert(sizeof(E) == sizeof(int), "enum must be int-sized");
    std::vector<std::pair<QString, int>> opts;
    for (const auto& [text, e] : options)
        opts.emplace_back(text, int(e));
    return addChoiceImpl(form, label, reinterpret_cast<int*>(value), opts);
}
