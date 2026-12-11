#pragma once

#include <QDoubleSpinBox>
#include <QFocusEvent>
#include <QLineEdit>
#include <QLocale>
#include <QSpinBox>
#include <QTimer>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

// Number fields built for quick typing as well as the arrows:
// - clicking or tabbing in selects the number, so typing replaces it;
// - the unit (" px", " %"…) can be typed or left out;
// - values outside the range are clamped instead of refused, extra decimals are rounded;
// - the value is applied on Return, Tab or leaving the field (arrows and arrow keys apply at once);
// - the mouse wheel only changes a field that has focus, so scrolling a panel is safe.
namespace numbox {

inline QString stripAffixes(QString t, const QString& prefix, const QString& suffix)
{
    t = t.trimmed();
    const QString p = prefix.trimmed(), s = suffix.trimmed();
    if (!p.isEmpty() && t.startsWith(p))
        t.remove(0, p.size());
    if (!s.isEmpty() && t.endsWith(s))
        t.chop(s.size());
    // Also accept a partly typed unit ("12 p", "12p").
    while (!t.isEmpty() && !t.back().isDigit() && t.back() != QLatin1Char('.') && t.back() != QLatin1Char(','))
        t.chop(1);
    return t.trimmed();
}

inline bool parse(const QLocale& loc, const QString& t, double* out)
{
    bool ok = false;
    double v = loc.toDouble(t, &ok);
    if (!ok)
        v = t.toDouble(&ok); // "3.5" also works where the locale uses a comma
    if (ok && out)
        *out = v;
    return ok;
}

inline QValidator::State validate(const QLocale& loc, const QString& text, const QString& prefix,
                                  const QString& suffix)
{
    const QString t = stripAffixes(text, prefix, suffix);
    if (t.isEmpty() || t == QLatin1String("-") || t == QLatin1String("+") || t == QLatin1String(".") ||
        t == QLatin1String(","))
        return QValidator::Intermediate;
    double v = 0;
    if (!parse(loc, t, &v))
        return QValidator::Invalid;
    return QValidator::Acceptable; // out-of-range values are clamped when applied
}

template <typename Box>
void setUp(Box* b)
{
    b->setKeyboardTracking(false);              // apply on Return / Tab / focus out
    b->setCorrectionMode(QAbstractSpinBox::CorrectToNearestValue);
    b->setAccelerated(true);
    b->setFocusPolicy(Qt::StrongFocus);         // the wheel does not steal focus
}

} // namespace numbox

class IntBox : public QSpinBox {
public:
    explicit IntBox(QWidget* parent = nullptr) : QSpinBox(parent) { numbox::setUp(this); }

protected:
    QValidator::State validate(QString& text, int&) const override
    {
        return numbox::validate(locale(), text, prefix(), suffix());
    }
    int valueFromText(const QString& text) const override
    {
        double v = value();
        numbox::parse(locale(), numbox::stripAffixes(text, prefix(), suffix()), &v);
        return std::clamp(int(std::lround(v)), minimum(), maximum());
    }
    void fixup(QString& text) const override { text = prefix() + textFromValue(valueFromText(text)) + suffix(); }
    void focusInEvent(QFocusEvent* e) override
    {
        QSpinBox::focusInEvent(e);
        QTimer::singleShot(0, this, [this] { selectAll(); });
    }
    void wheelEvent(QWheelEvent* e) override
    {
        if (hasFocus())
            QSpinBox::wheelEvent(e);
        else
            e->ignore();
    }
};

class NumBox : public QDoubleSpinBox {
public:
    explicit NumBox(QWidget* parent = nullptr) : QDoubleSpinBox(parent) { numbox::setUp(this); }

protected:
    QValidator::State validate(QString& text, int&) const override
    {
        return numbox::validate(locale(), text, prefix(), suffix());
    }
    double valueFromText(const QString& text) const override
    {
        double v = value();
        numbox::parse(locale(), numbox::stripAffixes(text, prefix(), suffix()), &v);
        const double k = std::pow(10.0, decimals());
        return std::clamp(std::round(v * k) / k, minimum(), maximum());
    }
    void fixup(QString& text) const override { text = prefix() + textFromValue(valueFromText(text)) + suffix(); }
    void focusInEvent(QFocusEvent* e) override
    {
        QDoubleSpinBox::focusInEvent(e);
        QTimer::singleShot(0, this, [this] { selectAll(); });
    }
    void wheelEvent(QWheelEvent* e) override
    {
        if (hasFocus())
            QDoubleSpinBox::wheelEvent(e);
        else
            e->ignore();
    }
};

#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QSlider>

// A number box beside a slider, kept in step both ways. Returns the row widget.
inline QWidget* sliderWithBox(QSlider* slider, const QString& suffix = {})
{
    auto* row = new QWidget;
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(0, 0, 0, 0);
    auto* box = new IntBox;
    box->setRange(slider->minimum(), slider->maximum());
    box->setValue(slider->value());
    box->setSuffix(suffix);
    h->addWidget(slider, 1);
    h->addWidget(box);
    QObject::connect(slider, &QSlider::valueChanged, box, [box](int v) {
        const QSignalBlocker b(box);
        box->setValue(v);
    });
    QObject::connect(box, &QSpinBox::valueChanged, slider, &QSlider::setValue);
    return row;
}
