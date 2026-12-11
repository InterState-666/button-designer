#pragma once

#include "BoundPanel.h"
#include "core/Design.h"

class QLabel;
class QLineEdit;

// "Your art": use image or layered SVG files instead of the drawn body, cap or housing.
class ArtPanel : public BoundPanel {
    Q_OBJECT
public:
    explicit ArtPanel(QWidget* parent = nullptr);
    const bd::ArtSettings& art() const { return m_art; }
    void setArt(const bd::ArtSettings& art, bd::ControlType type);
    // Opens Extract from Sprite Sheet; the result fills the image or second image.
    void openExtractor();

    // The Style tab's settings the effects use; edited here too (see fxStyleEdited).
    void setFxStyle(const bd::ButtonStyle& style);
    const bd::ButtonStyle& fxStyle() const { return m_fx; }

    // Traces the art's outline into a Custom shape (and optionally an image fill).
    void convertToShape();

signals:
    void artChanged();
    // An effect setting shown in My Art was changed (text, shadow, gloss, shine, reflection).
    void fxStyleEdited();
    // pathData: SVG path for Shape > Custom; size: body size; fillImage: empty or a PNG for Fill > Image.
    // type: the control the traced shape becomes (button, toggle, knob body, fader or slider cap).
    void useAsShape(const QString& pathData, QSizeF size, const QString& fillImage, bd::ControlType type);

private:
    QWidget* fileRow(QString* path, QLineEdit** editOut);
    void relabel();

    void applyFxDefaults();

    bd::ArtSettings m_art;
    bd::ButtonStyle m_fx;
    bd::ButtonStyle m_fxSeen;     // last style pushed in, to spot edits made here
    bool m_seenShadows = false, m_seenGloss = false, m_seenShine = false, m_seenReflection = false,
         m_seenLabel = false;
    bd::ControlType m_type = bd::ControlType::Button;
    QLabel* m_help = nullptr;
    QLabel* m_label1 = nullptr;
    QLabel* m_label2 = nullptr;
    qreal m_traceThreshold = 128;
    qreal m_traceSimplify = 1.0;
    bool m_traceHoles = false;
    bool m_traceSmooth = true;
    bool m_traceFill = true;
    qreal m_traceSmoothing = 40;
    qreal m_traceSpecks = 12;
    bool m_tracePinholes = true;
};
