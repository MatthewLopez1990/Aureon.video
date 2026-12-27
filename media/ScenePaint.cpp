#include "Codec.hpp"
#include "SceneText.hpp"
#include <QBuffer>
#include <QImageReader>
#include <QLocale>
#include <QPainter>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>

namespace aureon::media {
namespace {
constexpr double turn = 2 * std::numbers::pi;

// ---- Time

double eased(const QString& name, double p) {
    if (p <= 0 || p >= 1)
        return std::clamp(p, 0., 1.);
    const double q = 1 - p;
    if (name == "in")
        return p * p * p;
    if (name == "out")
        return 1 - q * q * q;
    if (name == "inout")
        return p < .5 ? 4 * p * p * p : 1 - 4 * q * q * q;
    if (name == "expo")
        return 1 - std::pow(2, -10 * p) * (1 - p);
    if (name == "back")
        return 1 + 2.7 * std::pow(p - 1, 3) + 1.7 * std::pow(p - 1, 2);
    if (name == "elastic")
        return 1 + std::pow(2, -9 * p) * std::sin((p * 8 - .75) * turn / 3) * (1 - p * p);
    if (name == "bounce") {
        constexpr double n = 7.5625, d = 2.75;
        for (const auto [end, middle, floor] :
             {std::array{1 / d, 0., 0.}, {2 / d, 1.5 / d, .75}, {2.5 / d, 2.25 / d, .9375}, {1.1, 2.625 / d, .984375}})
            if (p < end)
                return n * (p - middle) * (p - middle) + floor;
    }
    return p;
}
double chance(int a, int b = 0, int c = 0) {
    auto h = quint32(a) * 374761393u + quint32(b) * 668265263u + quint32(c) * 2147483647u + 97u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (h & 0xffffff) / double(0x1000000);
}
// Smooth, never repeating, between -1 and 1.
double wander(double t, int seed) {
    const int i = int(std::floor(t));
    const double f = t - i, s = f * f * (3 - 2 * f);
    return std::lerp(chance(i, seed), chance(i + 1, seed), s) * 2 - 1;
}
struct Clock {
    double at, length;
    double before(const Moves& m, int part) const { return progress(at - m.at - part * m.stagger, m); }
    double after(const Moves& m, int part, int parts) const {
        if (m.style == "none" && m.at <= 0)
            return 1;
        return progress(length - m.at - at - (parts - 1 - part) * m.stagger, m);
    }
    static double progress(double passed, const Moves& m) {
        if (m.style == "none" || m.length <= 0)
            return passed >= -1e-6 ? 1 : 0;
        return std::clamp(passed / m.length, 0., 1.);
    }
};
double lasting(const Moves& m, int parts) {
    return m.at + (m.style == "none" ? 0 : m.length + m.stagger * (parts - 1));
}

// ---- One moment of one part

struct Pose {
    double x = 0, y = 0, wide = 1, tall = 1, angle = 0, opacity = 1;
    double wipe = 1, drawn = 1, blur = 0;
    bool behind = false;    // Moves out from behind the edge of its own line.
    bool scrambled = false; // Shows another letter.
    double stand = .5, lean = .5; // The point that stays still while the size changes.
};
// p is how much of the part has arrived. An exit keeps moving the way it was going.
void apply(Pose& pose, const Moves& m, double p, bool leaving, QSizeF part, double unit, double clock,
           int seed, const QString& align) {
    if (p >= 1)
        return;
    const double e = m.style == "none" ? p : eased(m.ease, p), away = 1 - e;
    const double shown = std::min(1., p * 2.2), way = leaving ? -1 : 1;
    const double step = std::max(part.height() * .7, unit * .03);
    const auto& s = m.style;
    if (s == "none")
        pose.opacity *= p;
    else if (s == "fade")
        pose.opacity *= std::clamp(e, 0., 1.);
    else if (s == "rise" || s == "drop") {
        pose.y += way * (s == "rise" ? 1 : -1) * away * step;
        pose.opacity *= shown;
    } else if (s == "left" || s == "right") {
        pose.x += (s == "left" ? -1 : 1) * away * std::max(unit * .12, std::min(part.width() * .5, unit * .5));
        pose.opacity *= shown;
    } else if (s == "pop") {
        pose.wide *= std::max(0., e);
        pose.tall *= std::max(0., e);
        pose.opacity *= std::min(1., p * 5);
    } else if (s == "zoom") {
        pose.wide *= 1 + away * .7;
        pose.tall *= 1 + away * .7;
        pose.opacity *= shown;
    } else if (s == "grow") {
        pose.tall *= std::max(0., e);
        pose.stand = 1;
    } else if (s == "stretch") {
        pose.wide *= std::max(0., e);
        pose.lean = align == "left" ? 0 : align == "right" ? 1 : .5;
    } else if (s == "wipe")
        pose.wipe *= std::clamp(e, 0., 1.);
    else if (s == "reveal") {
        pose.y += way * away * part.height() * 1.05;
        pose.behind = true;
    } else if (s == "type")
        pose.opacity *= p > 0 ? 1 : 0;
    else if (s == "scramble") {
        pose.opacity *= p > 0 ? 1 : 0;
        pose.scrambled = p > 0;
    } else if (s == "blur") {
        pose.blur = std::max(pose.blur, away * unit * .05);
        pose.opacity *= std::clamp(e, 0., 1.);
    } else if (s == "draw")
        pose.drawn *= std::clamp(e, 0., 1.);
    else if (s == "spin") {
        pose.angle -= way * away * 120;
        pose.wide *= std::max(0., e);
        pose.tall *= std::max(0., e);
        pose.opacity *= shown;
    } else if (s == "flip") {
        pose.tall *= std::max(0., e);
        pose.opacity *= shown;
    } else if (s == "flicker")
        pose.opacity *= p <= 0 ? 0 : chance(int(clock * 22), seed) < .25 + .75 * p ? 1 : .12;
}

// ---- Shapes

QPainterPath outlineFrom(const QString& text, double w, double h) {
    static const QRegularExpression token("([MLHVCQZ])|(-?\\d*\\.?\\d+(?:[eE][-+]?\\d+)?)",
                                          QRegularExpression::CaseInsensitiveOption);
    QPainterPath path;
    QChar action = 'M';
    QList<double> values;
    const auto point = [&](int i) { return QPointF((values[i] - .5) * w, (values[i + 1] - .5) * h); };
    for (auto it = token.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        if (match.hasCaptured(1)) {
            action = match.captured(1).at(0).toUpper();
            values.clear();
            if (action == 'Z')
                path.closeSubpath();
            continue;
        }
        values << std::clamp(match.captured(2).toDouble(), -4., 5.);
        const auto now = path.currentPosition();
        if ((action == 'M' || action == 'L') && values.size() == 2) {
            action == 'M' ? path.moveTo(point(0)) : path.lineTo(point(0));
            action = 'L';
        } else if (action == 'H' && values.size() == 1)
            path.lineTo((values[0] - .5) * w, now.y());
        else if (action == 'V' && values.size() == 1)
            path.lineTo(now.x(), (values[0] - .5) * h);
        else if (action == 'Q' && values.size() == 4)
            path.quadTo(point(0), point(2));
        else if (action == 'C' && values.size() == 6)
            path.cubicTo(point(0), point(2), point(4));
        else
            continue;
        values.clear();
    }
    return path;
}
QImage pictureOf(const QByteArray& bytes) {
    thread_local std::map<QByteArray, QImage> known;
    if (const auto it = known.find(bytes); it != known.end())
        return it->second;
    QBuffer buffer;
    buffer.setData(bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    const auto size = reader.size();
    ensure(size.isValid() && size.width() <= 2048 && size.height() <= 2048,
           "This graphic has a picture that cannot be read.");
    if (known.size() >= 12)
        known.clear();
    return known[bytes] = reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
}
bool isOpen(const Element& e) {
    return e.shape == "line" || e.shape == "ring" || (e.shape == "path" && !e.path.contains('Z', Qt::CaseInsensitive));
}
double lineWidth(const Element& e, double unit) {
    return (e.line > 0 ? e.line : isOpen(e) ? .008 : e.stroke.isEmpty() ? 0 : .004) * unit;
}
QSizeF sizeOf(const Element& e, QSizeF canvas) {
    const double unit = std::min(canvas.width(), canvas.height());
    if (e.shape == "ellipse" || e.shape == "ring") {
        const double wide = (e.w > 0 ? e.w : .2) * (e.h > 0 ? canvas.width() : unit);
        return {wide, e.h > 0 ? e.h * canvas.height() : wide};
    }
    if (e.shape == "line")
        return {(e.w > 0 ? e.w : .2) * canvas.width(), 0};
    if (e.shape == "particles")
        return {(e.w > 0 ? e.w : 1) * canvas.width(), (e.h > 0 ? e.h : 1) * canvas.height()};
    if (e.shape == "image") {
        const auto picture = QSizeF(pictureOf(e.picture).size());
        const double wide = (e.w > 0 ? e.w : .25) * canvas.width();
        return {wide, e.h > 0 ? e.h * canvas.height() : wide * picture.height() / std::max(1., picture.width())};
    }
    return {(e.w > 0 ? e.w : .2) * canvas.width(), (e.h > 0 ? e.h : .1) * canvas.height()};
}
// Around the element's own point, like the type.
QRectF frameOf(const Element& e, QSizeF size) {
    const double left = e.align == "left" ? 0 : e.align == "right" ? -size.width() : -size.width() / 2;
    return {left, -size.height() / 2, size.width(), size.height()};
}
QPainterPath shapeOf(const Element& e, QSizeF canvas) {
    const double unit = std::min(canvas.width(), canvas.height());
    const auto box = frameOf(e, sizeOf(e, canvas));
    QPainterPath path;
    if (e.shape == "ellipse")
        path.addEllipse(box);
    else if (e.shape == "ring") {
        path.arcMoveTo(box, 90);
        path.arcTo(box, 90, -360 * std::clamp(e.value, 0., 1.));
    } else if (e.shape == "line") {
        path.moveTo(box.topLeft());
        path.lineTo(box.topRight());
    } else if (e.shape == "path")
        path = outlineFrom(e.path, box.width(), box.height()).translated(box.center());
    else {
        const double round = std::min(e.radius * unit, std::min(box.width(), box.height()) / 2);
        path.addRoundedRect(box, round, round);
    }
    return path;
}
QString writtenOf(const Element& e, double seconds) {
    if (!e.text.contains("{n}"))
        return e.text;
    const double p = e.value * eased("out", (seconds - e.in.at) / std::max(.01, e.counting));
    return QString(e.text).replace("{n}", QLocale(QLocale::English).toString(std::lerp(e.from, e.to, p), 'f', e.decimals));
}

// ---- Paint

void soften(QImage& mask, int radius) {
    const int w = mask.width(), h = mask.height(), window = 2 * radius + 1;
    std::vector<uchar> line(std::max(w, h));
    const auto pass = [&](uchar* first, int count, qsizetype step) {
        int sum = 0;
        for (int i = -radius; i < count; ++i) {
            if (i + radius < count)
                sum += first[(i + radius) * step];
            if (i - radius - 1 >= 0)
                sum -= first[(i - radius - 1) * step];
            if (i >= 0)
                line[i] = uchar(sum / window);
        }
        for (int i = 0; i < count; ++i)
            first[i * step] = line[i];
    };
    for (int round = 0; round < 3; ++round) {
        for (int y = 0; y < h; ++y)
            pass(mask.scanLine(y), w, 1);
        for (int x = 0; x < w; ++x)
            pass(mask.bits() + x, h, mask.bytesPerLine());
    }
}
// A blurred copy of an outline. Blur hides detail, so it is made small and scaled up.
void paintSoft(QPainter& painter, const QPainterPath& path, QColor color, double radius) {
    if (path.isEmpty() || color.alpha() == 0)
        return;
    const auto area = path.boundingRect().adjusted(-3 * radius, -3 * radius, 3 * radius, 3 * radius);
    const double scale = std::min({1., 2.5 / std::max(radius, .1), 900 / area.width(), 900 / area.height()});
    const QSize size(std::max(1, int(std::ceil(area.width() * scale))),
                     std::max(1, int(std::ceil(area.height() * scale))));
    QImage mask(size, QImage::Format_Alpha8);
    mask.fill(0);
    QPainter draw(&mask);
    draw.setRenderHint(QPainter::Antialiasing);
    draw.scale(size.width() / area.width(), size.height() / area.height());
    draw.translate(-area.topLeft());
    draw.fillPath(path, Qt::black);
    draw.end();
    soften(mask, std::max(1, qRound(radius * scale * .6)));
    QImage colored(size, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < size.height(); ++y) {
        const auto* from = mask.constScanLine(y);
        auto* to = reinterpret_cast<QRgb*>(colored.scanLine(y));
        for (int x = 0; x < size.width(); ++x)
            to[x] = qPremultiply(qRgba(color.red(), color.green(), color.blue(), from[x] * color.alpha() / 255));
    }
    painter.drawImage(area, colored);
}
QPainterPath stroked(const QPainterPath& path, double width) {
    QPainterPathStroker pen;
    pen.setWidth(std::max(.5, width));
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    return pen.createStroke(path);
}
// The first part of a line, as if someone were drawing it.
void trace(QPainter& painter, const QPainterPath& path, const QColor& color, double width, double part) {
    if (part <= 0 || width <= 0 || color.alpha() == 0)
        return;
    QPen pen(color, std::max(.5, width), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    if (part < 1) {
        const double length = path.length() / pen.widthF();
        pen.setDashPattern({std::max(.001, length * part), length * 2 + 10});
        pen.setCapStyle(Qt::FlatCap);
    }
    painter.strokePath(path, pen);
}
QBrush fillOf(const Scene& scene, const Element& e, const QRectF& area) {
    const auto first = sceneInk(scene, e.fill);
    if (e.fill2.isEmpty())
        return first;
    const double angle = e.slant * std::numbers::pi / 180;
    const QPointF reach(std::cos(angle) * area.width() / 2, std::sin(angle) * area.height() / 2);
    QLinearGradient gradient(area.center() - reach, area.center() + reach);
    gradient.setColorAt(0, first);
    gradient.setColorAt(1, sceneInk(scene, e.fill2));
    return gradient;
}
void paintGlass(QPainter& painter, const QPainterPath& path, double amount) {
    // Only a finished picture has something behind the glass.
    auto* behind = painter.device()->devType() == QInternal::Image ? static_cast<QImage*>(painter.device()) : nullptr;
    if (!behind || behind->hasAlphaChannel())
        return;
    const auto to = painter.combinedTransform();
    const auto area = to.mapRect(path.boundingRect()).toAlignedRect() & behind->rect();
    if (area.isEmpty())
        return;
    const double radius = amount * std::min(behind->width(), behind->height()) * .035;
    const int shrink = std::max(1, int(radius / 2));
    auto seen = behind->copy(area);
    for (int i = shrink; i > 1; i /= 2)
        seen = seen.scaled(std::max(1, seen.width() / 2), std::max(1, seen.height() / 2), Qt::IgnoreAspectRatio,
                           Qt::SmoothTransformation);
    seen = seen.scaled(std::max(1, seen.width() / 2), std::max(1, seen.height() / 2), Qt::IgnoreAspectRatio,
                       Qt::SmoothTransformation);
    painter.save();
    painter.setClipPath(path, Qt::IntersectClip);
    painter.setTransform({}, false);
    painter.setWorldMatrixEnabled(false);
    painter.drawImage(area, seen);
    painter.setWorldMatrixEnabled(true);
    painter.restore();
}
struct Canvas {
    QPainter& painter;
    const Scene& scene;
    QSizeF size;
    double unit;
    Clock clock;
};
void turnAround(QPainter& painter, QPointF pivot, double angle, double wide, double tall) {
    painter.translate(pivot);
    painter.rotate(angle);
    painter.scale(wide, tall);
    painter.translate(-pivot);
}
// Take the pose of a part. Returns false when there is nothing to see.
bool take(QPainter& painter, const Pose& pose, const QRectF& cell, double spill) {
    if (pose.opacity <= .002 || pose.wide <= .001 || pose.tall <= .001 || pose.wipe <= 0)
        return false;
    if (pose.behind)
        painter.setClipRect(cell.adjusted(-spill, 0, spill, 0), Qt::IntersectClip);
    painter.setOpacity(painter.opacity() * std::min(1., pose.opacity));
    painter.translate(pose.x, pose.y);
    turnAround(painter,
               {cell.left() + cell.width() * pose.lean, cell.top() + cell.height() * pose.stand}, pose.angle,
               pose.wide, pose.tall);
    if (pose.wipe < 1)
        painter.setClipRect(QRectF(cell.left() - spill, cell.top() - spill,
                                   (cell.width() + 2 * spill) * pose.wipe, cell.height() + 2 * spill),
                            Qt::IntersectClip);
    return true;
}
Pose poseOf(const Canvas& c, const Element& e, int part, int parts, QSizeF size) {
    Pose pose;
    const int seed = int(qHash(e.id) & 0xffff) + part * 31;
    apply(pose, e.in, c.clock.before(e.in, part), false, size, c.unit, c.clock.at, seed, e.align);
    apply(pose, e.out, c.clock.after(e.out, part, parts), true, size, c.unit, c.clock.at, seed, e.align);
    return pose;
}
void paintShimmer(const Canvas& c, const Element& e, const QPainterPath& path, const QRectF& area) {
    if (e.loop.style != "shimmer")
        return;
    const double at = std::fmod(c.clock.at / e.loop.period, 1) * 1.8 - .4;
    QLinearGradient band(area.left(), area.top(), area.right(), area.top() + area.height() * .6);
    const QColor bright(255, 255, 255, std::clamp(int(std::abs(e.loop.amount) * 460), 0, 235));
    const auto stop = [&](double x, const QColor& color) { band.setColorAt(std::clamp(x, 0., 1.), color); };
    stop(0, Qt::transparent);
    stop(at - .16, Qt::transparent);
    stop(at, at > 0 && at < 1 ? bright : QColor(255, 255, 255, 0));
    stop(at + .16, Qt::transparent);
    c.painter.fillPath(path, band);
}
void paintText(const Canvas& c, const Element& e) {
    auto& p = c.painter;
    const auto type = typeset(e, writtenOf(e, c.clock.at), c.size);
    if (type.letters.isEmpty())
        return;
    // Letters are the only thing a typewriter knows.
    const auto unitOf = [](const Moves& m) {
        return m.by == "all" && (m.style == "type" || m.style == "scramble") ? QString("letter") : m.by;
    };
    static const QStringList finer{"all", "line", "word", "letter"};
    const int wanted = std::max(finer.indexOf(unitOf(e.in)), finer.indexOf(unitOf(e.out)));
    const auto parts = pieces(type, finer[e.loop.style == "wave" ? 3 : std::max(0, wanted)]);
    const int count = int(parts.size());
    // Entrance and exit can move different parts of the same words.
    const auto indexFor = [&](const QString& by, int part) {
        return by == "all" ? 0 : by == "line" ? parts[part].line : by == "word" ? parts[part].word : part;
    };
    const auto countFor = [&](const QString& by) { return indexFor(by, count - 1) + 1; };
    const auto poseFor = [&](int i) {
        Pose pose;
        const auto inBy = unitOf(e.in), outBy = unitOf(e.out);
        const int seed = i * 31 + 7;
        const auto part = [&](const QString& by) { return by == "all" ? type.bounds.size() : parts[i].cell.size(); };
        apply(pose, e.in, c.clock.before(e.in, indexFor(inBy, i)), false, part(inBy), c.unit, c.clock.at, seed, e.align);
        apply(pose, e.out, c.clock.after(e.out, indexFor(outBy, i), countFor(outBy)), true, part(outBy), c.unit,
              c.clock.at, seed, e.align);
        if (e.loop.style == "wave")
            pose.y += std::sin(turn * (c.clock.at / e.loop.period - i * .09)) * e.loop.amount * type.pixels * .25;
        return pose;
    };
    QList<Pose> poses;
    double shown = 0;
    int arrived = 0;
    for (int i = 0; i < count; ++i) {
        poses << poseFor(i);
        shown += poses[i].opacity * std::min(poses[i].wipe, 1.) * poses[i].drawn / count;
        arrived += poses[i].opacity >= .3;
    }
    if (!e.box.isEmpty()) {
        const double pad = e.pad * type.pixels, round = std::min(e.radius * c.unit, type.bounds.height() / 2 + pad);
        const auto plate = type.bounds.adjusted(-pad * 1.5, -pad * .6, pad * 1.5, pad * .6);
        const double open = std::min(eased("expo", c.clock.before({"wipe", "all", e.in.at, .45}, 0)),
                                     e.out.style == "none" ? 1. : eased("expo", c.clock.after({"wipe", "all", e.out.at, .35}, 0, 1)));
        if (open > 0) {
            auto cut = plate;
            cut.setWidth(plate.width() * open);
            if (e.align == "right")
                cut.moveRight(plate.right());
            if (e.align == "center")
                cut.moveCenter(plate.center());
            QPainterPath path;
            path.addRoundedRect(cut, round, round);
            if (e.glass > 0)
                paintGlass(p, path, e.glass);
            p.fillPath(path, sceneInk(c.scene, e.box));
        }
    }
    QPainterPath whole;
    if (e.shadow > 0 || e.glow > 0) {
        // Only parts that have arrived cast light and shadow, from where they are now.
        for (int i = 0; i < count; ++i) {
            const auto& pose = poses[i];
            if (pose.opacity < .3 || pose.drawn < .5 || pose.wipe < .5 ||
                (pose.behind && std::abs(pose.y) > parts[i].cell.height() * .5))
                continue;
            whole.addPath(parts[i].path.translated(pose.x, pose.y));
        }
        whole.setFillRule(Qt::WindingFill);
        p.save();
        p.setOpacity(p.opacity() * std::clamp(shown * count / std::max<double>(1, arrived), 0., 1.));
        if (e.shadow > 0)
            paintSoft(p, whole.translated(0, c.unit * .004), QColor(0, 0, 0, int(225 * e.shadow)),
                      c.unit * (.004 + .012 * e.shadow));
        auto light = sceneInk(c.scene, e.fill);
        light.setAlphaF(float(std::min(1., e.glow)));
        paintSoft(p, whole, light, c.unit * (.008 + .03 * e.glow));
        p.restore();
    }
    const auto brush = fillOf(c.scene, e, type.bounds);
    const auto edge = sceneInk(c.scene, e.stroke);
    const double width = lineWidth(e, c.unit);
    for (int i = 0; i < count; ++i) {
        const auto& pose = poses[i];
        auto path = parts[i].path;
        if (pose.scrambled) {
            const auto& other = parts[int(chance(int(c.clock.at * 18), i) * count) % count];
            path = other.path.translated(parts[i].cell.center() - other.cell.center());
        }
        p.save();
        const auto cell = parts[i].cell;
        const bool together = finer.indexOf(unitOf(e.in)) < 1 && finer.indexOf(unitOf(e.out)) < 1;
        if (take(p, pose, together ? type.bounds : cell, type.pixels * .12)) {
            if (pose.blur > .6)
                paintSoft(p, path, brush.gradient() ? sceneInk(c.scene, e.fill) : brush.color(), pose.blur);
            else if (pose.drawn < 1) {
                trace(p, path, edge.alpha() ? edge : brush.color(), std::max(width, c.unit * .002), pose.drawn);
                p.setOpacity(p.opacity() * std::pow(pose.drawn, 4));
                p.fillPath(path, brush);
            } else {
                if (width > 0 && edge.alpha())
                    trace(p, path, edge, width, 1);
                p.fillPath(path, brush);
                paintShimmer(c, e, path, type.bounds);
            }
            p.setPen(brush.gradient() ? sceneInk(c.scene, e.fill) : brush.color());
            for (const auto& run : parts[i].drawn)
                p.drawGlyphRun({}, run);
        }
        p.restore();
    }
}
void paintShape(const Canvas& c, const Element& e) {
    auto& p = c.painter;
    const auto path = shapeOf(e, c.size);
    const bool open = isOpen(e);
    const double width = lineWidth(e, c.unit);
    const auto area = open ? path.boundingRect().adjusted(-width, -width, width, width) : path.boundingRect();
    const auto pose = poseOf(c, e, 0, 1, area.size());
    if (!take(p, pose, area, width))
        return;
    const auto body = open ? stroked(path, width) : path;
    if (e.shadow > 0)
        paintSoft(p, body.translated(0, c.unit * .006), QColor(0, 0, 0, int(210 * e.shadow * pose.drawn)),
                  c.unit * (.006 + .02 * e.shadow));
    if (e.glow > 0) {
        auto light = sceneInk(c.scene, e.stroke.isEmpty() || !open ? e.fill : e.stroke);
        light.setAlphaF(float(std::min(1., e.glow * pose.drawn)));
        paintSoft(p, body, light, c.unit * (.012 + .04 * e.glow));
    }
    if (const double blur = pose.blur + e.soft * c.unit * .25; blur > .6 && e.shape != "image")
        return paintSoft(p, body, sceneInk(c.scene, e.fill), blur);
    if (e.shape == "image") {
        p.save();
        p.setClipPath(path, Qt::IntersectClip);
        p.drawImage(area, pictureOf(e.picture));
        p.restore();
    } else if (!open) {
        if (e.glass > 0)
            paintGlass(p, path, e.glass);
        p.save();
        p.setOpacity(p.opacity() * std::pow(pose.drawn, 4));
        p.fillPath(path, fillOf(c.scene, e, area));
        p.restore();
        paintShimmer(c, e, path, area);
    }
    const auto edge = e.stroke.isEmpty() && (open || pose.drawn < 1) ? sceneInk(c.scene, e.fill)
                                                                      : sceneInk(c.scene, e.stroke);
    trace(p, path, edge, open || !e.stroke.isEmpty() || pose.drawn < 1 ? std::max(width, c.unit * .002) : 0,
          pose.drawn);
}
void paintParticles(const Canvas& c, const Element& e) {
    auto& p = c.painter;
    const auto area = frameOf(e, sizeOf(e, c.size));
    const auto pose = poseOf(c, e, 0, 1, area.size());
    if (pose.opacity <= 0)
        return;
    p.setOpacity(p.opacity() * std::clamp(pose.opacity, 0., 1.));
    const double t = c.clock.at, unit = c.unit * (e.size / .08), w = area.width(), h = area.height();
    const auto wrap = [](double v) { return v - std::floor(v); };
    const auto color = sceneInk(c.scene, e.fill);
    const double base = p.opacity();
    p.setPen(Qt::NoPen);
    const auto dot = [&](QPointF at, double r, const QColor& ink, bool soft) {
        if (soft) {
            QRadialGradient light(at, r);
            auto edge = ink;
            edge.setAlpha(0);
            light.setColorAt(0, ink);
            light.setColorAt(1, edge);
            p.setBrush(light);
        } else
            p.setBrush(ink);
        p.drawEllipse(at, r, r);
    };
    for (int i = 0; i < e.amount; ++i) {
        const double a = chance(i, 1), b = chance(i, 2), s = chance(i, 3), v = chance(i, 4);
        const auto place = [&](double x, double y) { return QPointF(area.left() + wrap(x) * w, area.top() + wrap(y) * h); };
        const double sway = std::sin(turn * (t * (.1 + v * .15) + a)) * .02;
        p.setOpacity(base);
        if (e.kind == "snow")
            dot(place(a + sway, b + t * (.06 + s * .1)), unit * (.002 + s * .005), color, s > .6);
        else if (e.kind == "bubbles") {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(color, unit * .002));
            const double r = unit * (.004 + s * .016);
            p.drawEllipse(place(a + sway, b - t * (.05 + v * .12)), r, r);
        } else if (e.kind == "rain") {
            const auto at = place(a + t * .12, b + t * (1.1 + s * .7));
            p.setPen(QPen(color, unit * .0016));
            p.setOpacity(base * (.25 + s * .5));
            p.drawLine(at, at - QPointF(unit * .008, unit * (.03 + s * .04)));
        } else if (e.kind == "stars") {
            p.setOpacity(base * (.15 + .85 * std::pow(.5 + .5 * std::sin(turn * (t * (.2 + v * .5) + s)), 3)));
            dot(place(a, b), unit * (.0012 + s * .004), color, s > .7);
        } else if (e.kind == "bokeh") {
            p.setOpacity(base * (.1 + .3 * v) * (.6 + .4 * std::sin(turn * (t * .12 + s))));
            dot(place(a + t * .012 * (v - .5) + sway, b - t * .02 * s), unit * (.03 + s * .08), color, false);
        } else if (e.kind == "confetti" || e.kind == "sparks") {
            const bool paper = e.kind == "confetti";
            const double born = a * (paper ? .35 : .15), life = (paper ? 3.2 : 1.1) * (.7 + .5 * v), age = t - born;
            if (age < 0 || age > life)
                continue;
            const double angle = paper ? turn * (.75 + (b - .5) * .34) : turn * b, speed = (paper ? 1.25 : .75) * (.45 + s * .9);
            const double drag = 1 - std::exp(-age * (paper ? 2.2 : 3.5));
            const QPointF from(area.center().x(), paper ? area.bottom() : area.center().y());
            const QPointF at = from + QPointF(std::cos(angle) * speed * drag * .62 * unit,
                                              (std::sin(angle) * speed * drag * .8 + (paper ? .1 : .22) * age * age) * unit);
            p.setOpacity(base * std::clamp((life - age) * 2.5, 0., 1.));
            if (!paper) {
                p.setPen(QPen(color, unit * .003 * (1 - age / life) + .5, Qt::SolidLine, Qt::RoundCap));
                p.drawLine(at, at - QPointF(std::cos(angle), std::sin(angle)) * unit * .035 * std::exp(-age * 3));
                p.setPen(Qt::NoPen);
                continue;
            }
            p.save();
            p.translate(at);
            p.rotate(age * 260 * (v - .5) + a * 360);
            p.scale(1, std::abs(std::cos(turn * (age * (.6 + v) + s))));
            p.fillRect(QRectF(-unit * .008, -unit * .005, unit * .016, unit * .01),
                       c.scene.palette.isEmpty() ? color : sceneInk(c.scene, "@" + QString::number(i % c.scene.palette.size())));
            p.restore();
        } else { // Dust in a beam of light.
            p.setOpacity(base * (.15 + .75 * v) * (.5 + .5 * std::sin(turn * (t * .16 + s))));
            dot(place(a + wander(t * .13, i) * .05 + t * .008, b + wander(t * .11 + 40, i) * .05 - t * .01),
                unit * (.0015 + s * .0055), color, true);
        }
        p.setPen(Qt::NoPen);
    }
}

// ---- A whole element

struct Placed {
    Element e;
    double scale = 1;
};
Placed keyed(const Element& source, const Clock& clock) {
    Placed result{source};
    auto& e = result.e;
    const std::pair<const char*, double*> fields[] = {
        {"x", &e.x}, {"y", &e.y}, {"w", &e.w}, {"h", &e.h}, {"angle", &e.angle}, {"opacity", &e.opacity},
        {"value", &e.value}, {"scale", &result.scale}};
    for (const auto& [name, field] : fields) {
        QList<Keyframe> keys;
        for (auto key : source.keys)
            if (key.prop == name) {
                key.at = key.at < 0 ? clock.length + key.at : key.at;
                keys << key;
            }
        if (keys.isEmpty())
            continue;
        std::ranges::stable_sort(keys, {}, &Keyframe::at);
        double value = keys.first().value;
        for (qsizetype i = 1; i < keys.size() && clock.at > keys[i - 1].at; ++i) {
            const double span = keys[i].at - keys[i - 1].at;
            value = std::lerp(keys[i - 1].value, keys[i].value,
                              eased(keys[i].ease, span > 0 ? (clock.at - keys[i - 1].at) / span : 1));
        }
        *field = value;
    }
    e.opacity = std::clamp(e.opacity, 0., 1.);
    return result;
}
QTransform placement(const Placed& placed, QSizeF canvas, const QRectF& body) {
    QTransform at;
    at.translate(placed.e.x * canvas.width(), placed.e.y * canvas.height());
    at.translate(body.center().x(), body.center().y());
    at.rotate(placed.e.angle);
    at.scale(placed.scale, placed.scale);
    at.translate(-body.center().x(), -body.center().y());
    return at;
}
QRectF bodyOf(const Element& e, QSizeF canvas, double seconds) {
    if (e.shape != "text")
        return frameOf(e, sizeOf(e, canvas));
    const auto type = typeset(e, writtenOf(e, seconds), canvas);
    const double pad = e.box.isEmpty() ? 0 : e.pad * type.pixels;
    return type.bounds.adjusted(-pad * 1.5, -pad * .6, pad * 1.5, pad * .6);
}
void loop(Placed& placed, const Canvas& c) {
    auto& e = placed.e;
    const auto& style = e.loop.style;
    const double t = c.clock.at, amount = e.loop.amount, wave = std::sin(turn * t / e.loop.period);
    const double part = c.unit / c.size.height(), across = c.unit / c.size.width();
    if (style == "float")
        e.y += wave * amount * .03 * part;
    else if (style == "pulse")
        placed.scale *= 1 + wave * amount * .1;
    else if (style == "spin")
        e.angle += 360 * t / e.loop.period * (amount < 0 ? -1 : 1);
    else if (style == "sway")
        e.angle += wave * amount * 12;
    else if (style == "wiggle") {
        const int seed = int(qHash(e.id) & 0xffff);
        e.x += wander(t * 2 / e.loop.period, seed) * amount * .03 * across;
        e.y += wander(t * 2 / e.loop.period, seed + 1) * amount * .03 * part;
        e.angle += wander(t * 2 / e.loop.period, seed + 2) * amount * 5;
    } else if (style == "blink")
        e.opacity *= std::fmod(t / e.loop.period, 1) < .5 ? 1 : 1 - std::min(1., std::abs(amount));
    else if (style == "drift")
        placed.scale *= 1 + amount * .16 * t / std::max(.1, c.clock.length);
}
QPainter::CompositionMode blendOf(const QString& name) {
    if (name == "screen")
        return QPainter::CompositionMode_Screen;
    if (name == "add")
        return QPainter::CompositionMode_Plus;
    if (name == "multiply")
        return QPainter::CompositionMode_Multiply;
    if (name == "overlay")
        return QPainter::CompositionMode_Overlay;
    return QPainter::CompositionMode_SourceOver;
}
QPainterPath maskOf(const Canvas& c, const Element& source) {
    auto placed = keyed(source, c.clock);
    loop(placed, c);
    const auto& e = placed.e;
    QPainterPath path;
    if (e.shape == "text")
        for (const auto& letter : typeset(e, writtenOf(e, c.clock.at), c.size).letters)
            path.addPath(letter.path);
    else
        path = shapeOf(e, c.size);
    if (isOpen(e))
        path = stroked(path, lineWidth(e, c.unit));
    path.setFillRule(Qt::WindingFill);
    return placement(placed, c.size, bodyOf(e, c.size, c.clock.at)).map(path);
}
void paintElement(const Canvas& c, const Element& source) {
    auto placed = keyed(source, c.clock);
    loop(placed, c);
    const auto& e = placed.e;
    if (e.opacity <= 0 || (e.shape == "image" && e.picture.isEmpty()))
        return;
    auto& p = c.painter;
    p.save();
    if (!e.mask.isEmpty())
        if (const auto it = std::ranges::find(c.scene.elements, e.mask, &Element::id); it != c.scene.elements.end())
            p.setClipPath(maskOf(c, *it), Qt::IntersectClip);
    p.setTransform(placement(placed, c.size, bodyOf(e, c.size, c.clock.at)), true);
    p.setCompositionMode(blendOf(e.blend));
    p.setOpacity(p.opacity() * e.opacity);
    if (e.shape == "text")
        paintText(c, e);
    else if (e.shape == "particles")
        paintParticles(c, e);
    else
        paintShape(c, e);
    p.restore();
}
} // namespace
double sceneLength(const Scene& scene) {
    double needed = 0;
    for (const auto& e : scene.elements) {
        const auto parts = [&](const Moves& m) { return e.shape == "text" ? pieceCount(e.text, m.by) : 1; };
        needed = std::max(needed, lasting(e.in, parts(e.in)) + lasting(e.out, parts(e.out)));
    }
    return needed;
}
void paintScene(QPainter& painter, QSizeF size, const Scene& scene, double seconds, double length) {
    if (const double needed = sceneLength(scene); length > 0 && length < needed) {
        seconds *= needed / length;
        length = needed;
    }
    painter.save();
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const Canvas canvas{painter, scene, size, std::min(size.width(), size.height()), {seconds, length}};
    for (const auto& element : scene.elements)
        paintElement(canvas, element);
    painter.restore();
}
QRectF elementBounds(const Scene&, const Element& e, QSizeF size) {
    if (e.shape == "image" && e.picture.isEmpty())
        return {};
    // Where it rests once everything has arrived.
    const Clock settled{1e6, 1e6 + 1};
    auto placed = keyed(e, settled);
    if (!e.keys.isEmpty() && std::ranges::any_of(e.keys, [](const Keyframe& k) { return k.at < 0; }))
        placed = keyed(e, {e.in.at + e.in.length, 1e6});
    const auto body = bodyOf(placed.e, size, 1e6);
    const auto at = placement(placed, size, body).mapRect(body);
    return {at.x() / size.width(), at.y() / size.height(), at.width() / size.width(), at.height() / size.height()};
}
QRectF sceneBounds(const Scene& scene, QSizeF size) {
    QRectF all, full;
    for (const auto& e : scene.elements) {
        const auto box = elementBounds(scene, e, size);
        // A light or a cloud of dust fills the frame. It says nothing about where the graphic is.
        auto& group = e.shape == "particles" || (box.width() > .97 && box.height() > .97) ? full : all;
        group |= box;
    }
    return (all.isEmpty() ? full : all) & QRectF(-.5, -.5, 2, 2);
}
} // namespace aureon::media
