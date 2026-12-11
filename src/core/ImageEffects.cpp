#include "core/ImageEffects.h"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>
#include <vector>

namespace bd::fx {

namespace {

// Box sizes whose three successive passes approximate a Gaussian of the given sigma.
std::vector<int> boxRadiiForGauss(qreal sigma, int n = 3)
{
    const qreal wIdeal = std::sqrt((12.0 * sigma * sigma / n) + 1.0);
    int wl = int(std::floor(wIdeal));
    if (wl % 2 == 0)
        --wl;
    const int wu = wl + 2;
    const qreal mIdeal = (12.0 * sigma * sigma - n * wl * wl - 4.0 * n * wl - 3.0 * n) / (-4.0 * wl - 4.0);
    const int m = int(std::lround(mIdeal));
    std::vector<int> radii;
    for (int i = 0; i < n; ++i)
        radii.push_back(((i < m ? wl : wu) - 1) / 2);
    return radii;
}

// Blurs one line of n pixels. step is the byte distance between pixels.
// Pixels outside the line count as transparent.
void boxBlurLine(const uchar* src, uchar* dst, int n, int step, int r)
{
    const int div = 2 * r + 1;
    for (int c = 0; c < 4; ++c) {
        int sum = 0;
        for (int i = 0; i <= std::min(r, n - 1); ++i)
            sum += src[i * step + c];
        for (int x = 0; x < n; ++x) {
            dst[x * step + c] = uchar((sum + div / 2) / div);
            const int add = x + r + 1;
            const int rem = x - r;
            if (add < n) sum += src[add * step + c];
            if (rem >= 0) sum -= src[rem * step + c];
        }
    }
}

} // namespace

void gaussianBlur(QImage& img, qreal sigma)
{
    if (sigma < 0.3 || img.isNull())
        return;
    Q_ASSERT(img.format() == QImage::Format_ARGB32_Premultiplied);

    const int w = img.width();
    const int h = img.height();
    QImage tmp(img.size(), img.format());
    tmp.setDevicePixelRatio(img.devicePixelRatio());

    for (int r : boxRadiiForGauss(sigma)) {
        if (r <= 0)
            continue;
        // Horizontal: img -> tmp
        for (int y = 0; y < h; ++y)
            boxBlurLine(img.constScanLine(y), tmp.scanLine(y), w, 4, r);
        // Vertical: tmp -> img
        const qsizetype bpl = img.bytesPerLine();
        const uchar* srcBits = tmp.constBits();
        uchar* dstBits = img.bits();
        for (int x = 0; x < w; ++x)
            boxBlurLine(srcBits + x * 4, dstBits + x * 4, h, int(bpl), r);
    }
}

void adjustBrightness(QImage& img, qreal percent)
{
    if (qFuzzyIsNull(percent) || img.isNull())
        return;
    Q_ASSERT(img.format() == QImage::Format_ARGB32_Premultiplied);
    const qreal f = std::max<qreal>(0.0, 1.0 + percent / 100.0);
    for (int y = 0; y < img.height(); ++y) {
        auto* px = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const int a = qAlpha(px[x]);
            if (a == 0)
                continue;
            auto ch = [&](int v) { return std::min(a, int(std::lround(v * f))); };
            px[x] = qRgba(ch(qRed(px[x])), ch(qGreen(px[x])), ch(qBlue(px[x])), a);
        }
    }
}

QImage tinted(const QImage& src, const QColor& c)
{
    QImage out = src.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&out);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.fillRect(QRectF(QPointF(0, 0), out.deviceIndependentSize()), c);
    return out;
}

void applyGloss(QImage& img, int type, qreal opacity, qreal sizePercent)
{
    if (img.isNull() || opacity <= 0 || sizePercent <= 0)
        return;
    if (img.format() != QImage::Format_ARGB32_Premultiplied)
        img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    // Visible bounding box, in device pixels.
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
        return;
    const qreal dpr = img.devicePixelRatio();
    const QRectF box = QRectF(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    const qreal h = box.height() * std::clamp<qreal>(sizePercent, 1, 100) / 100.0;
    const qreal a = std::clamp<qreal>(opacity, 0, 100) / 100.0;

    QPainter p(&img);
    p.resetTransform();
    p.scale(1.0 / dpr, 1.0 / dpr); // work in device pixels
    p.setRenderHint(QPainter::Antialiasing);
    p.setCompositionMode(QPainter::CompositionMode_SourceAtop);
    p.setPen(Qt::NoPen);
    if (type == 1) {
        // Glass: an ellipse wider than the art whose lower edge curves across it.
        const qreal inset = box.width() * 0.06;
        QPainterPath path;
        path.addEllipse(QRectF(box.left() - box.width() * 0.15 + inset, box.top() - h + inset * 0.5,
                               box.width() * 1.3 - 2 * inset, 2 * h - inset));
        QLinearGradient g(box.topLeft(), QPointF(box.left(), box.top() + h));
        g.setColorAt(0, QColor::fromRgbF(1, 1, 1, float(a)));
        g.setColorAt(1, QColor::fromRgbF(1, 1, 1, float(a * 0.2)));
        p.setBrush(g);
        p.drawPath(path);
    } else {
        QLinearGradient g(box.topLeft(), QPointF(box.left(), box.top() + h));
        g.setColorAt(0, QColor::fromRgbF(1, 1, 1, float(a)));
        g.setColorAt(1, QColor::fromRgbF(1, 1, 1, 0));
        p.setBrush(g);
        p.drawRect(QRectF(box.left(), box.top(), box.width(), h));
    }
}

} // namespace bd::fx
