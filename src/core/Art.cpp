#include "core/Art.h"

#include "core/ButtonRenderer.h"
#include "core/ImageEffects.h"

#include <QCache>
#include <QFileInfo>
#include <QMutex>
#include <QPainter>
#include <QSvgRenderer>
#include <QTransform>
#include <algorithm>
#include <cmath>

namespace bd {

QString layerIdA(ArtRole role)
{
    switch (role) {
    case ArtRole::Knob: return QStringLiteral("body");
    case ArtRole::Cap: return QStringLiteral("cap");
    case ArtRole::Button: return QStringLiteral("normal");
    case ArtRole::Toggle:
    case ArtRole::Meter: return QStringLiteral("off");
    }
    return {};
}

QString layerIdB(ArtRole role)
{
    switch (role) {
    case ArtRole::Knob: return QStringLiteral("pointer");
    case ArtRole::Button: return QStringLiteral("pressed");
    case ArtRole::Toggle:
    case ArtRole::Meter: return QStringLiteral("on");
    case ArtRole::Cap: return {};
    }
    return {};
}

namespace {

bool isSvg(const QString& path) { return path.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive) ||
                                         path.endsWith(QLatin1String(".svgz"), Qt::CaseInsensitive); }

QMutex g_cacheMutex;
QCache<QString, QImage>& cache()
{
    static QCache<QString, QImage> c(256 * 1024); // cost in KB: about 256 MB
    return c;
}

// Natural (logical @100%) size of an art file.
QSizeF naturalSize(const QString& path)
{
    if (isSvg(path)) {
        QSvgRenderer r(path);
        const QRectF vb = r.viewBoxF();
        return vb.isEmpty() ? QSizeF(r.defaultSize()) : vb.size();
    }
    QImage img(path);
    return QSizeF(img.size());
}

// Renders a whole file, or one layer of an SVG, at pixel size px.
QImage renderFile(const QString& path, const QString& layer, QSize px)
{
    const QString key = QStringLiteral("%1|%2|%3x%4|%5").arg(path, layer).arg(px.width()).arg(px.height())
                            .arg(QFileInfo(path).lastModified().toMSecsSinceEpoch());
    {
        QMutexLocker lock(&g_cacheMutex);
        if (QImage* hit = cache().object(key))
            return *hit;
    }
    QImage out(px, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    if (isSvg(path)) {
        QSvgRenderer r(path);
        QPainter p(&out);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        if (layer.isEmpty()) {
            r.render(&p, QRectF(QPointF(0, 0), QSizeF(px)));
        } else if (r.elementExists(layer)) {
            QRectF vb = r.viewBoxF();
            if (vb.isEmpty())
                vb = QRectF(QPointF(0, 0), QSizeF(r.defaultSize()));
            const QRectF b = r.transformForElement(layer).mapRect(r.boundsOnElement(layer));
            const qreal sx = px.width() / vb.width(), sy = px.height() / vb.height();
            r.render(&p, layer, QRectF((b.x() - vb.x()) * sx, (b.y() - vb.y()) * sy, b.width() * sx, b.height() * sy));
        }
    } else {
        QImage src(path);
        if (!src.isNull()) {
            out = src.convertToFormat(QImage::Format_ARGB32_Premultiplied)
                      .scaled(px, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
    }
    QMutexLocker lock(&g_cacheMutex);
    cache().insert(key, new QImage(out), std::max<qsizetype>(1, out.sizeInBytes() / 1024));
    return out;
}

bool svgHasLayer(const QString& path, const QString& id)
{
    if (!isSvg(path) || id.isEmpty())
        return false;
    QSvgRenderer r(path);
    return r.elementExists(id);
}

ArtLayer layerFor(const QString& path, const QString& id, qreal artScale, qreal scale)
{
    ArtLayer l;
    if (path.isEmpty() || !QFileInfo::exists(path))
        return l;
    const QSizeF nat = naturalSize(path);
    if (nat.isEmpty())
        return l;
    l.logical = nat * (std::max<qreal>(1, artScale) / 100.0);
    const QSize px(std::max(1, int(std::lround(l.logical.width() * scale))),
                   std::max(1, int(std::lround(l.logical.height() * scale))));
    l.image = renderFile(path, id, px);
    l.image.setDevicePixelRatio(scale);
    return l;
}

} // namespace

QPointF visibleCentre(const QImage& img)
{
    int x0 = img.width(), y0 = img.height(), x1 = -1, y1 = -1;
    const QImage a = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < a.height(); ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        for (int x = 0; x < a.width(); ++x)
            if (qAlpha(row[x]) > 24) {
                x0 = std::min(x0, x); x1 = std::max(x1, x);
                y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
    }
    if (x1 < 0)
        return {0.5, 0.5};
    return {(x0 + x1 + 1) / 2.0 / a.width(), (y0 + y1 + 1) / 2.0 / a.height()};
}

ArtPair loadArt(const ArtSettings& art, ArtRole role, qreal scale)
{
    ArtPair pair;
    const QString idA = layerIdA(role), idB = layerIdB(role);
    if (svgHasLayer(art.image, idA)) {
        pair.a = layerFor(art.image, idA, art.scale, scale);
        if (!idB.isEmpty() && svgHasLayer(art.image, idB))
            pair.b = layerFor(art.image, idB, art.scale, scale);
    } else {
        pair.a = layerFor(art.image, QString(), art.scale, scale);
    }
    if (pair.b.isNull() && !art.image2.isEmpty() && role != ArtRole::Cap)
        pair.b = layerFor(art.image2, svgHasLayer(art.image2, idB) ? idB : QString(), art.scale, scale);

    if (!pair.a.isNull()) {
        // For a body + pointer pair, the pointer's own centre is not the pivot; use the body's.
        const QPointF f = art.autoPivot ? visibleCentre(pair.a.image)
                                        : QPointF(art.pivotX / 100.0, art.pivotY / 100.0);
        pair.pivot = QPointF(f.x() * pair.a.logical.width(), f.y() * pair.a.logical.height());
    }
    return pair;
}

// ---------------------------------------------------------------- style effects on art

qreal artEffectMargin(const ArtSettings& art, const ButtonStyle& s)
{
    if (!art.fxShadows)
        return 0;
    return std::ceil(std::max({s.shadow.enabled ? ButtonRenderer::shadowReach(s.shadow) : 0.0,
                               s.shadow2.enabled ? ButtonRenderer::shadowReach(s.shadow2) : 0.0}));
}

namespace {
QRectF visibleRect(const QImage& img)
{
    int x0 = img.width(), y0 = img.height(), x1 = -1, y1 = -1;
    for (int y = 0; y < img.height(); ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(img.constScanLine(y));
        for (int x = 0; x < img.width(); ++x)
            if (qAlpha(row[x]) > 24) {
                x0 = std::min(x0, x); x1 = std::max(x1, x);
                y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
    }
    if (x1 < 0)
        return {};
    const qreal d = img.devicePixelRatio();
    return QRectF(x0 / d, y0 / d, (x1 - x0 + 1) / d, (y1 - y0 + 1) / d);
}
} // namespace

void applyArtLighting(QImage& img, const ArtSettings& art, const ButtonStyle& s)
{
    ButtonStyle l = s;
    l.gloss.enabled = art.fxGloss && s.gloss.enabled;
    l.shine.enabled = art.fxShine && s.shine.enabled;
    if (!l.gloss.enabled && !l.shine.enabled)
        return;
    if (img.format() != QImage::Format_ARGB32_Premultiplied) {
        const qreal d = img.devicePixelRatio();
        img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        img.setDevicePixelRatio(d);
    }
    const QRectF r = visibleRect(img);
    if (r.isEmpty())
        return;
    QPainterPath clip;
    clip.addRect(r);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setCompositionMode(QPainter::CompositionMode_SourceAtop); // only where the art is
    ButtonRenderer::paintLighting(p, l, r, clip);
}

void drawArtShadows(QPainter& p, const QImage& img, QPointF at, const ArtSettings& art, const ButtonStyle& s)
{
    if (!art.fxShadows)
        return;
    const qreal scale = img.devicePixelRatio();
    for (const ShadowStyle* sh : {&s.shadow2, &s.shadow}) {
        if (!sh->enabled || sh->opacity <= 0)
            continue;
        QColor c = sh->color;
        c.setAlphaF(float(c.alphaF() * std::clamp<qreal>(sh->opacity, 0, 100) / 100.0));
        // Pad so the blur can spread, then blur the tinted silhouette.
        const int pad = int(std::ceil(sh->blur * 1.5 * scale)) + 2;
        QImage layer(img.size() + QSize(2 * pad, 2 * pad), QImage::Format_ARGB32_Premultiplied);
        layer.fill(Qt::transparent);
        {
            QPainter lp(&layer);
            lp.drawImage(QPoint(pad, pad), fx::tinted(img.convertToFormat(QImage::Format_ARGB32_Premultiplied), c));
        }
        fx::gaussianBlur(layer, sh->blur / 2.0 * scale);
        layer.setDevicePixelRatio(scale);
        p.drawImage(at + QPointF(sh->offsetX, sh->offsetY) - QPointF(pad / scale, pad / scale), layer);
    }
}

void drawArtLabel(QPainter& p, QPointF centre, QSizeF artSize, const ArtSettings& art, const ButtonStyle& s,
                  bool pressed, qreal scale)
{
    centre += QPointF(art.labelOffsetX, art.labelOffsetY);
    ButtonStyle t = s;
    t.shape.mode = SizeMode::Fixed;
    t.shape.width = std::max<qreal>(1, artSize.width());
    t.shape.height = std::max<qreal>(1, artSize.height());
    t.shadow.enabled = t.shadow2.enabled = false;
    t.transform = TransformStyle();
    const ButtonRenderer::Layout l = ButtonRenderer::layout(t);
    const QImage content = ButtonRenderer::render(t, pressed ? ButtonState::Pressed : ButtonState::Normal, scale, {},
                                                  ButtonRenderer::Content);
    p.drawImage(centre - l.buttonRect.center(), content);
}

QImage decorateArt(const QImage& src, QSizeF logical, const ArtSettings& art, const ButtonStyle& s, qreal scale,
                   bool shadows, bool label, bool pressed)
{
    const qreal m = artEffectMargin(art, s);
    QImage img = src.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    img.setDevicePixelRatio(scale);
    applyArtLighting(img, art, s);
    const QSizeF size = logical + QSizeF(2 * m, 2 * m);
    QImage out(QSize(int(std::ceil(size.width() * scale)), int(std::ceil(size.height() * scale))),
               QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(scale);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    if (shadows)
        drawArtShadows(p, img, QPointF(m, m), art, s);
    p.drawImage(QPointF(m, m), img);
    if (label && art.fxLabel)
        drawArtLabel(p, QPointF(m, m) + QPointF(logical.width() / 2.0, logical.height() / 2.0), logical, art, s, pressed, scale);
    return out;
}

// ---------------------------------------------------------------- art buttons

namespace {
QTransform artTransform(const TransformStyle& t, QPointF c)
{
    QTransform m;
    m.translate(c.x() + t.offsetX, c.y() + t.offsetY);
    m.rotate(t.rotation);
    const qreal k = std::max<qreal>(0.01, t.scale / 100.0);
    m.scale(k, k);
    m.translate(-c.x(), -c.y());
    return m;
}
} // namespace

QSizeF artButtonCanvas(const ArtSettings& art, bool toggle, const ButtonStyle& s)
{
    const ArtPair p = loadArt(art, toggle ? ArtRole::Toggle : ArtRole::Button, 1.0);
    QSizeF size = p.a.logical.expandedTo(p.b.logical);
    if (size.isEmpty())
        size = QSizeF(64, 64);
    const qreal m = std::ceil(std::abs(s.pressed.offset)) + 2 + artEffectMargin(art, s);
    QRectF base(0, 0, size.width() + 2 * m, size.height() + 2 * m);
    if (!s.transform.isIdentity())
        base = base.united(artTransform(s.transform, base.center()).mapRect(base));
    const qreal hw = std::max(base.right() - (size.width() / 2 + m), (size.width() / 2 + m) - base.left());
    const qreal hh = std::max(base.bottom() - (size.height() / 2 + m), (size.height() / 2 + m) - base.top());
    return QSizeF(std::ceil(2 * hw), std::ceil(2 * hh));
}

QImage renderArtButton(const ArtSettings& art, bool toggle, bool second, const ButtonStyle& s, bool pressed,
                       qreal scale, QSizeF minCanvas)
{
    const QSizeF canvas = artButtonCanvas(art, toggle, s).expandedTo(minCanvas);
    QImage out(QSize(int(std::ceil(canvas.width() * scale)), int(std::ceil(canvas.height() * scale))),
               QImage::Format_ARGB32_Premultiplied);
    out.setDevicePixelRatio(scale);
    out.fill(Qt::transparent);

    const ArtPair pair = loadArt(art, toggle ? ArtRole::Toggle : ArtRole::Button, scale);
    // Buttons: the second image is the pressed state. Toggles: it is "on".
    const bool useB = !pair.b.isNull() && (toggle ? second : pressed);
    ArtLayer layer = useB ? pair.b : pair.a;
    if (layer.isNull())
        return out;
    QImage img = layer.image;
    QPointF shift;
    if (pressed && (toggle || pair.b.isNull())) {
        // No pressed artwork: darken/brighten and nudge like a drawn button.
        img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        fx::adjustBrightness(img, s.pressed.brightness);
        shift = QPointF(0, s.pressed.offset);
    }
    if (art.gloss) {
        img = img.copy();
        fx::applyGloss(img, art.glossType, art.glossOpacity, art.glossSize);
    }
    const QPointF c(canvas.width() / 2.0, canvas.height() / 2.0);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.setOpacity(std::clamp<qreal>(s.transform.opacity, 0, 100) / 100.0);
    if (!s.transform.isIdentity())
        p.setTransform(artTransform(s.transform, c));
    const qreal m = artEffectMargin(art, s);
    if (m > 0 || art.fxGloss || art.fxShine || art.fxLabel) {
        // Shadows stay where the button rests (like a drawn button); the art and label move.
        const QImage body = decorateArt(img, layer.logical, art, s, scale, false, false, pressed);
        const QPointF at = c - QPointF(layer.logical.width() / 2.0 + m, layer.logical.height() / 2.0 + m);
        QImage plain = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        plain.setDevicePixelRatio(scale);
        drawArtShadows(p, plain, at + QPointF(m, m), art, s);
        p.drawImage(at + shift, body);
        if (art.fxLabel) {
            // Rendered in the Pressed state (so an LED lights), which moves the label by the
            // press offset; cancel that if the label should stay still.
            const QPointF hold = pressed && !art.labelMovesWithPress ? QPointF(0, -s.pressed.offset) : QPointF();
            drawArtLabel(p, c + hold, layer.logical, art, s, pressed, scale);
        }
        return out;
    }
    p.drawImage(c - QPointF(layer.logical.width() / 2.0, layer.logical.height() / 2.0) + shift, img);
    return out;
}

} // namespace bd
