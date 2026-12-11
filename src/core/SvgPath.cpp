#include "core/SvgPath.h"

#include <QRegularExpression>
#include <QXmlStreamReader>
#include <QtMath>
#include <cmath>

namespace bd {

namespace {

struct Lexer {
    const QString& s;
    int i = 0;
    explicit Lexer(const QString& str) : s(str) {}

    void skip()
    {
        while (i < s.size() && (s[i].isSpace() || s[i] == QLatin1Char(',')))
            ++i;
    }
    bool atEnd() { skip(); return i >= s.size(); }
    bool atCommand()
    {
        skip();
        return i < s.size() && s[i].isLetter() && s[i] != QLatin1Char('e') && s[i] != QLatin1Char('E');
    }
    bool number(qreal* out)
    {
        skip();
        const int start = i;
        if (i < s.size() && (s[i] == QLatin1Char('+') || s[i] == QLatin1Char('-')))
            ++i;
        bool digits = false, dot = false;
        while (i < s.size()) {
            const QChar c = s[i];
            if (c.isDigit()) { digits = true; ++i; }
            else if (c == QLatin1Char('.') && !dot) { dot = true; ++i; }
            else break;
        }
        if (digits && i < s.size() && (s[i] == QLatin1Char('e') || s[i] == QLatin1Char('E'))) {
            int j = i + 1;
            if (j < s.size() && (s[j] == QLatin1Char('+') || s[j] == QLatin1Char('-')))
                ++j;
            if (j < s.size() && s[j].isDigit()) {
                i = j;
                while (i < s.size() && s[i].isDigit())
                    ++i;
            }
        }
        if (!digits) { i = start; return false; }
        bool ok = false;
        *out = s.mid(start, i - start).toDouble(&ok);
        return ok;
    }
    bool flag(bool* out)
    {
        skip();
        if (i < s.size() && (s[i] == QLatin1Char('0') || s[i] == QLatin1Char('1'))) {
            *out = s[i] == QLatin1Char('1');
            ++i;
            return true;
        }
        return false;
    }
};

// SVG elliptical arc (endpoint form) appended as short line segments.
void arcTo(QPainterPath& path, QPointF p0, qreal rx, qreal ry, qreal rotDeg, bool large, bool sweep, QPointF p1)
{
    if (p0 == p1)
        return;
    rx = std::abs(rx);
    ry = std::abs(ry);
    if (rx < 1e-9 || ry < 1e-9) {
        path.lineTo(p1);
        return;
    }
    const qreal phi = qDegreesToRadians(rotDeg);
    const qreal cs = std::cos(phi), sn = std::sin(phi);
    const qreal dx = (p0.x() - p1.x()) / 2, dy = (p0.y() - p1.y()) / 2;
    const qreal x1 = cs * dx + sn * dy, y1 = -sn * dx + cs * dy;
    const qreal lambda = (x1 * x1) / (rx * rx) + (y1 * y1) / (ry * ry);
    if (lambda > 1) {
        rx *= std::sqrt(lambda);
        ry *= std::sqrt(lambda);
    }
    const qreal num = rx * rx * ry * ry - rx * rx * y1 * y1 - ry * ry * x1 * x1;
    const qreal den = rx * rx * y1 * y1 + ry * ry * x1 * x1;
    qreal coef = den > 0 ? std::sqrt(std::max<qreal>(0, num / den)) : 0;
    if (large == sweep)
        coef = -coef;
    const qreal cx1 = coef * rx * y1 / ry, cy1 = -coef * ry * x1 / rx;
    const qreal cx = cs * cx1 - sn * cy1 + (p0.x() + p1.x()) / 2;
    const qreal cy = sn * cx1 + cs * cy1 + (p0.y() + p1.y()) / 2;
    auto angle = [](qreal ux, qreal uy, qreal vx, qreal vy) {
        return std::atan2(ux * vy - uy * vx, ux * vx + uy * vy);
    };
    const qreal t1 = angle(1, 0, (x1 - cx1) / rx, (y1 - cy1) / ry);
    qreal dt = angle((x1 - cx1) / rx, (y1 - cy1) / ry, (-x1 - cx1) / rx, (-y1 - cy1) / ry);
    if (!sweep && dt > 0) dt -= 2 * M_PI;
    else if (sweep && dt < 0) dt += 2 * M_PI;
    const int steps = std::max(4, int(std::ceil(std::abs(dt) / (M_PI / 32))));
    for (int k = 1; k <= steps; ++k) {
        const qreal t = t1 + dt * k / steps;
        const qreal ex = rx * std::cos(t), ey = ry * std::sin(t);
        path.lineTo(k == steps ? p1 : QPointF(cs * ex - sn * ey + cx, sn * ex + cs * ey + cy));
    }
}

} // namespace

QPainterPath parseSvgPath(const QString& d, QString* error)
{
    QPainterPath path;
    path.setFillRule(Qt::WindingFill);
    Lexer lx(d);
    QPointF cur, start, lastCtrl;
    QChar prevCmd;
    QChar cmd;
    auto fail = [&](const QString& why) {
        if (error) *error = why;
        return QPainterPath();
    };
    while (!lx.atEnd()) {
        if (lx.atCommand())
            cmd = lx.s[lx.i++];
        else if (cmd.isNull())
            return fail(QStringLiteral("Path data must start with a command such as M"));
        const bool rel = cmd.isLower();
        const QChar C = cmd.toUpper();
        if (prevCmd.isNull() && C != QLatin1Char('M'))
            return fail(QStringLiteral("Path data must start with M"));
        const QPointF base = rel ? cur : QPointF();
        qreal a[7];
        auto nums = [&](int n) {
            for (int k = 0; k < n; ++k)
                if (!lx.number(&a[k]))
                    return false;
            return true;
        };
        if (C == QLatin1Char('Z')) {
            path.closeSubpath();
            cur = start;
            prevCmd = C;
            cmd = QChar(); // Z takes no numbers; a following number is an error
            continue;
        }
        switch (C.unicode()) {
        case 'M':
            if (!nums(2)) return fail(QStringLiteral("Bad numbers after M"));
            cur = base + QPointF(a[0], a[1]);
            path.moveTo(cur);
            start = cur;
            cmd = rel ? QLatin1Char('l') : QLatin1Char('L'); // extra pairs are line-tos
            break;
        case 'L':
            if (!nums(2)) return fail(QStringLiteral("Bad numbers after L"));
            cur = base + QPointF(a[0], a[1]);
            path.lineTo(cur);
            break;
        case 'H':
            if (!nums(1)) return fail(QStringLiteral("Bad number after H"));
            cur.setX(rel ? cur.x() + a[0] : a[0]);
            path.lineTo(cur);
            break;
        case 'V':
            if (!nums(1)) return fail(QStringLiteral("Bad number after V"));
            cur.setY(rel ? cur.y() + a[0] : a[0]);
            path.lineTo(cur);
            break;
        case 'C': {
            if (!nums(6)) return fail(QStringLiteral("Bad numbers after C"));
            const QPointF c1 = base + QPointF(a[0], a[1]), c2 = base + QPointF(a[2], a[3]);
            cur = base + QPointF(a[4], a[5]);
            path.cubicTo(c1, c2, cur);
            lastCtrl = c2;
            break;
        }
        case 'S': {
            if (!nums(4)) return fail(QStringLiteral("Bad numbers after S"));
            const QPointF c1 = (prevCmd == QLatin1Char('C') || prevCmd == QLatin1Char('S')) ? 2 * cur - lastCtrl : cur;
            const QPointF c2 = base + QPointF(a[0], a[1]);
            cur = base + QPointF(a[2], a[3]);
            path.cubicTo(c1, c2, cur);
            lastCtrl = c2;
            break;
        }
        case 'Q': {
            if (!nums(4)) return fail(QStringLiteral("Bad numbers after Q"));
            const QPointF c = base + QPointF(a[0], a[1]);
            cur = base + QPointF(a[2], a[3]);
            path.quadTo(c, cur);
            lastCtrl = c;
            break;
        }
        case 'T': {
            if (!nums(2)) return fail(QStringLiteral("Bad numbers after T"));
            const QPointF c = (prevCmd == QLatin1Char('Q') || prevCmd == QLatin1Char('T')) ? 2 * cur - lastCtrl : cur;
            cur = base + QPointF(a[0], a[1]);
            path.quadTo(c, cur);
            lastCtrl = c;
            break;
        }
        case 'A': {
            bool large = false, sweep = false;
            if (!lx.number(&a[0]) || !lx.number(&a[1]) || !lx.number(&a[2]) || !lx.flag(&large) ||
                !lx.flag(&sweep) || !lx.number(&a[3]) || !lx.number(&a[4]))
                return fail(QStringLiteral("Bad numbers after A"));
            const QPointF to = base + QPointF(a[3], a[4]);
            arcTo(path, cur, a[0], a[1], a[2], large, sweep, to);
            cur = to;
            break;
        }
        default:
            return fail(QStringLiteral("Unknown path command '%1'").arg(cmd));
        }
        prevCmd = C;
    }
    if (path.isEmpty() || path.boundingRect().isEmpty())
        return fail(QStringLiteral("The path has no area"));
    if (error) error->clear();
    return path;
}

QString extractPathData(const QString& text)
{
    const QString t = text.trimmed();
    if (!t.contains(QLatin1Char('<')))
        return t;
    QStringList parts;
    QXmlStreamReader xml(t);
    while (!xml.atEnd()) {
        if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == QLatin1String("path")) {
            const QString d = xml.attributes().value(QLatin1String("d")).toString().trimmed();
            if (!d.isEmpty())
                parts << d;
        }
    }
    return parts.join(QLatin1Char(' '));
}

} // namespace bd
