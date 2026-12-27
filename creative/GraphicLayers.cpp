#include "GraphicLayers.hpp"
#include "media/Codec.hpp"
#include <QBuffer>
#include <QImageReader>
#include <QRegularExpression>
#include <algorithm>

namespace aureon::creative {
using media::Element;
using media::Moves;
using media::Scene;
namespace {
QSizeF pictureSize(const std::string& png) {
    QBuffer buffer;
    buffer.setData(QByteArray::fromStdString(png));
    buffer.open(QIODevice::ReadOnly);
    const auto size = QImageReader(&buffer).size();
    media::ensure(size.isValid() && !size.isEmpty(), "This clip has an unreadable logo.");
    return size;
}
void animate(Element& e, const QString& style, double seconds) {
    if (seconds <= 0)
        return;
    e.in = {style, "all", 0, seconds, 0, "out"};
    e.out = {style, "all", 0, seconds, 0, "out"};
}
Element corner(const std::string& png, double ratio) {
    const auto size = pictureSize(png).scaled(ratio / 6, 1. / 8, Qt::KeepAspectRatio);
    Element e;
    e.id = "logo";
    e.name = "Logo";
    e.shape = "image";
    e.align = "right";
    e.picture = QByteArray::fromStdString(png);
    e.w = size.width() / ratio;
    e.h = size.height();
    e.x = .95;
    e.y = .05 + e.h / 2;
    return e;
}
Scene sceneFrom(const Graphic& graphic, double fps, double ratio) {
    static const QStringList accents{"#efc470", "#83e2cc", "#ff916e", "#14161a"};
    static const QStringList moves{"none", "fade", "rise", "left", "zoom"};
    const bool paper = graphic.palette == 3;
    const double seconds = graphic.animation ? graphic.edge / fps : 0;
    const auto style = moves.value(graphic.animation, "fade");
    Scene scene;
    scene.palette = QStringList{paper ? "#f9f7f1" : "#080c12", paper ? "#14161a" : "#ffffff",
                                accents.value(graphic.palette, accents.first())};
    if (!graphic.title.empty()) {
        Element words;
        words.id = "t1";
        words.name = "Title";
        words.text = QString::fromStdString(graphic.title);
        words.size = (graphic.centered ? .08 : .052) * graphic.size / 100.;
        words.weight = 600;
        words.w = .83;
        words.h = .5;
        words.pad = .4;
        words.box = "@0";
        if (graphic.centered)
            words.y = .5;
        else {
            words.align = "left";
            words.x = 1. / 16 + words.size * words.pad * 1.5 * std::min(1., 1 / ratio);
            words.y = .9 - words.size * std::min(1., ratio) * .9;
        }
        animate(words, style, seconds);
        scene.name = words.text.simplified().left(60);
        scene.elements << words;
        if (!graphic.centered || graphic.palette) {
            Element line;
            line.id = "accent";
            line.name = "Accent";
            line.shape = "rect";
            line.fill = "@2";
            line.w = graphic.centered ? .12 : 1. / 220;
            line.h = graphic.centered ? .006 : words.size * std::min(1., ratio) * 1.6;
            line.x = graphic.centered ? .5 : 1. / 16;
            line.y = graphic.centered ? .5 + words.size : words.y;
            animate(line, style, seconds);
            scene.elements << line;
        }
    }
    if (!graphic.logoPng.empty()) {
        auto logo = corner(graphic.logoPng, ratio);
        animate(logo, style, seconds);
        scene.elements << logo;
    }
    if (scene.name.isEmpty())
        scene.name = "Logo";
    return scene;
}
bool shown(const Graphic& g) {
    return !g.title.empty() || !g.logoPng.empty();
}
} // namespace
Scene logoScene(const std::string& png, double ratio) {
    Scene scene{"Logo", {"#000000", "#ffffff"}, {corner(png, ratio)}};
    animate(scene.elements.first(), "fade", .4);
    return scene;
}
GraphicLayer placedScene(const Scene& scene, Span span, const std::vector<GraphicLayer>& others, int track) {
    GraphicLayer layer;
    layer.span = span;
    layer.kind = GraphicLayer::Scene;
    layer.content = media::writeScene(scene).toStdString();
    media::ensure(layer.content.size() <= 262144, "This graphic is too large. Use a smaller picture.");
    layer.x = layer.y = .5;
    layer.width = layer.height = 1;
    layer.edge = 0;
    layer.track = freeGraphicTrack(others, span, track);
    return layer;
}
Scene sceneFrom(const GraphicLayer& layer, double fps, double ratio) {
    if (layer.kind == GraphicLayer::Scene)
        return *media::sceneOf(layer.content);
    Element e;
    e.x = layer.x;
    e.y = layer.y;
    e.w = layer.width;
    e.h = layer.height;
    const auto color = QColor::fromRgb(layer.rgb).name();
    if (layer.kind == GraphicLayer::Box) {
        e.id = "box";
        e.name = "Rectangle";
        e.shape = "rect";
        e.fill = "@1";
    } else if (layer.kind == GraphicLayer::Logo) {
        e.id = "logo";
        e.name = "Logo";
        e.shape = "image";
        e.picture = QByteArray::fromStdString(layer.content);
        const auto fit = pictureSize(layer.content).scaled(e.w * ratio, e.h, Qt::KeepAspectRatio);
        e.w = fit.width() / ratio;
        e.h = fit.height();
    } else {
        e.id = "t1";
        e.name = "Text";
        e.text = QString::fromStdString(layer.content);
        e.weight = 600;
        e.size = std::clamp(layer.height * .8 / std::min(1., ratio), .01, 1.);
    }
    animate(e, layer.travel < 0 ? "drop" : layer.travel > 0 ? "rise" : "fade", layer.edge / fps);
    return {e.shape == "text" ? e.text.simplified().left(60) : e.name, {"#101418", color, "#efc470"}, {e}};
}
GraphicLayer asScene(GraphicLayer layer, double fps, double ratio) {
    if (layer.kind == GraphicLayer::Scene)
        return layer;
    auto changed = placedScene(sceneFrom(layer, fps, ratio), layer.span, {});
    changed.id = layer.id;
    changed.track = layer.track;
    changed.skip = layer.skip;
    changed.rest = layer.rest;
    return changed;
}
QString graphicTitle(const GraphicLayer& layer) {
    if (layer.kind == GraphicLayer::Text)
        return QString::fromStdString(layer.content).simplified().left(60);
    if (layer.kind != GraphicLayer::Scene)
        return layer.kind == GraphicLayer::Box ? "Rectangle" : "Logo";
    // The biggest words are what someone sees on the picture. A counter has none.
    const auto scene = media::sceneOf(layer.content);
    const Element* largest = nullptr;
    for (const auto& e : scene->elements)
        if (e.shape == "text" && !e.text.trimmed().isEmpty() && !e.text.contains("{n}") &&
            (!largest || e.size > largest->size))
            largest = &e;
    const auto title = largest ? largest->text.simplified().left(60) : scene->name;
    return title.isEmpty() ? "Graphic" : title;
}
QRectF graphicBox(const GraphicLayer& layer, double fps, double ratio, const QString& element) {
    const QSizeF canvas(720 * std::max(1., ratio), 720 * std::max(1., ratio) / ratio);
    const auto scene = sceneFrom(layer, fps, ratio);
    const auto part = std::ranges::find(scene.elements, element, &Element::id);
    const auto box = part == scene.elements.end() ? media::sceneBounds(scene, canvas)
                                                  : media::elementBounds(scene, *part, canvas);
    if (layer.kind != GraphicLayer::Scene)
        return box;
    return {layer.x + (box.x() - .5) * layer.width, layer.y + (box.y() - .5) * layer.width,
            box.width() * layer.width, box.height() * layer.width};
}

// ---- Tools

namespace {
constexpr double safeMargin = .05; // The title-safe guides of the viewer.
// The whole graphic, or the named part of it. A part that is gone is an error, not a no-op.
template <class Change> void eachPart(Scene& scene, const QString& part, Change change) {
    bool found = false;
    for (auto& e : scene.elements)
        if (part.isEmpty() || e.id == part)
            change(e), found = true;
    media::ensure(found, "Select a part of the graphic.");
}
template <class Change> void rework(GraphicLayer& layer, double fps, double ratio, Change change) {
    layer = asScene(layer, fps, ratio);
    auto scene = *media::sceneOf(layer.content);
    change(scene);
    layer.content = media::writeScene(scene).toStdString();
}
// A setting and all its keyframes.
template <class Change>
void eachValue(Element& e, double Element::* field, const char* name, Change change) {
    e.*field = change(e.*field);
    for (auto& key : e.keys)
        if (key.prop == name)
            key.value = change(key.value);
}
QString turnedOutline(const QString& path) {
    static const QRegularExpression token("([A-Za-z])|(-?\\d*\\.?\\d+(?:[eE][-+]?\\d+)?)");
    QStringList result;
    QChar action = 'M';
    bool across = true;
    for (auto it = token.globalMatch(path); it.hasNext();) {
        const auto match = it.next();
        if (match.hasCaptured(1)) {
            action = match.captured(1).at(0).toUpper();
            across = action != 'V';
            result << match.captured(1);
            continue;
        }
        const double value = match.captured(2).toDouble();
        result << QString::number(across ? std::round((1 - value) * 1e5) / 1e5 : value);
        if (action != 'H' && action != 'V') // These have one number for each point.
            across = !across;
    }
    return result.join(' ');
}
void turnAround(Moves& moves) {
    if (moves.style == "left" || moves.style == "right")
        moves.style = moves.style == "left" ? "right" : "left";
}
void mirror(Element& e, double axis) {
    eachValue(e, &Element::x, "x", [&](double x) { return axis - x; });
    eachValue(e, &Element::angle, "angle", [](double angle) { return -angle; });
    if (e.align != "center")
        e.align = e.align == "left" ? "right" : "left";
    e.slant = std::remainder(180 - e.slant, 360);
    e.path = turnedOutline(e.path);
    turnAround(e.in);
    turnAround(e.out);
}
} // namespace
void shiftGraphic(GraphicLayer& layer, double fps, double ratio, const QString& part, QPointF by) {
    rework(layer, fps, ratio, [&](Scene& scene) {
        if (part.isEmpty())
            return;
        eachPart(scene, part, [&](Element& e) {
            eachValue(e, &Element::x, "x", [&](double x) { return x + by.x() / layer.width; });
            eachValue(e, &Element::y, "y", [&](double y) { return y + by.y() / layer.width; });
        });
    });
    if (part.isEmpty()) {
        layer.x = std::clamp(layer.x + by.x(), -2., 3.);
        layer.y = std::clamp(layer.y + by.y(), -2., 3.);
    }
}
void alignGraphic(GraphicLayer& layer, double fps, double ratio, const QString& part,
                  const QString& edge, const QString& beside) {
    const auto box = graphicBox(layer, fps, ratio, part);
    const auto goal = beside.isEmpty()
                          ? QRectF(safeMargin, safeMargin, 1 - 2 * safeMargin, 1 - 2 * safeMargin)
                          : graphicBox(layer, fps, ratio, beside);
    QPointF by;
    if (edge == "left")
        by.setX(goal.left() - box.left());
    else if (edge == "center")
        by.setX(goal.center().x() - box.center().x());
    else if (edge == "right")
        by.setX(goal.right() - box.right());
    else if (edge == "top")
        by.setY(goal.top() - box.top());
    else if (edge == "middle")
        by.setY(goal.center().y() - box.center().y());
    else if (edge == "bottom")
        by.setY(goal.bottom() - box.bottom());
    else
        return;
    shiftGraphic(layer, fps, ratio, part, by);
}
void mirrorGraphic(GraphicLayer& layer, double fps, double ratio, const QString& part) {
    rework(layer, fps, ratio, [&](Scene& scene) {
        // One part turns around the middle of the frame, wherever its graphic is.
        const double axis = part.isEmpty() ? 1 : 1 + (1 - 2 * layer.x) / layer.width;
        eachPart(scene, part, [&](Element& e) { mirror(e, axis); });
    });
    if (part.isEmpty())
        layer.x = 1 - layer.x;
}
const QList<GraphicMotion>& graphicMotions() {
    static const QList<GraphicMotion> motions{
        {"soft",
         "Soft fade",
         "Appears and disappears quietly.",
         {"fade", "all", 0, .6, 0, "out"},
         {"fade", "all", 0, .6, 0, "out"},
         .4,
         {}},
        {"cinematic",
         "Cinematic",
         "Letters come into focus and drift slowly.",
         {"blur", "letter", 0, 1.1, .05, "expo"},
         {"fade", "all", 0, 1, 0, "out"},
         .6,
         {"drift", .35, 2}},
        {"reveal",
         "Clean reveal",
         "Words rise from behind an edge.",
         {"reveal", "word", 0, .7, .08, "expo"},
         {"wipe", "all", 0, .6, 0, "expo"},
         .35,
         {}},
        {"slide",
         "Slide in",
         "Comes in from the left.",
         {"left", "all", 0, .6, 0, "expo"},
         {"left", "all", 0, .6, 0, "expo"},
         .35,
         {}},
        {"pop",
         "Punchy pop",
         "Jumps to full size, word by word.",
         {"pop", "word", 0, .5, .1, "back"},
         {"pop", "all", 0, .45, 0, "back"},
         .25,
         {}},
        {"bounce",
         "Bouncy drop",
         "Falls into place and bounces.",
         {"drop", "letter", 0, .8, .05, "bounce"},
         {"drop", "all", 0, .8, 0, "bounce"},
         .3,
         {}},
        {"type",
         "Typewriter",
         "One letter after another.",
         {"type", "letter", 0, .05, .04, "linear"},
         {"fade", "all", 0, .3, 0, "out"},
         .25,
         {}},
        {"draw",
         "Draw on",
         "Outlines are drawn, then filled.",
         {"draw", "letter", 0, 1.1, .04, "inout"},
         {"draw", "all", 0, .9, 0, "inout"},
         .4,
         {}},
        {"glitch",
         "Flicker",
         "Flickers on like a broken sign.",
         {"flicker", "letter", 0, .5, .04, "linear"},
         {"flicker", "all", 0, .5, 0, "linear"},
         .3,
         {}},
        {"float",
         "Gentle float",
         "Rises in and never stands still.",
         {"rise", "all", 0, .8, 0, "out"},
         {"rise", "all", 0, .8, 0, "out"},
         .4,
         {"float", .5, 3}},
        {"none", "No movement", "There at once and gone at once.", {}, {}, .35, {}},
    };
    return motions;
}
void applyMotion(Scene& scene, const QString& part, const QString& name) {
    const auto& all = graphicMotions();
    const auto motion = std::ranges::find(all, name, &GraphicMotion::id);
    media::ensure(motion != all.end(), "Choose a movement from the list.");
    eachPart(scene, part, [&](Element& e) {
        const double in = e.in.at, out = e.out.at;
        e.in = e.shape == "text" ? motion->words : motion->shapes;
        if (e.shape == "particles" && e.in.style != "none") // A cloud of dust can only fade.
            e.in.style = "fade";
        e.out = {e.in.style == "type" ? "fade" : e.in.style, "all", out, motion->leaving, 0, "out"};
        e.in.at = in;
        e.loop = motion->loop;
    });
}
void cascadeParts(Scene& scene, double ratio, double gap) {
    const QSizeF canvas(720 * ratio, 720);
    double at = 0;
    for (auto& e : scene.elements) {
        const auto box = media::elementBounds(scene, e, canvas);
        const bool behind = e.shape == "particles" || (box.width() > .97 && box.height() > .97);
        e.in.at = behind ? 0 : at;
        at += behind ? 0 : std::max(0., gap);
    }
}
void retimeParts(Scene& scene, const QString& part, double factor) {
    media::ensure(factor > 0, "Choose a speed above zero.");
    eachPart(scene, part, [&](Element& e) {
        for (auto* moves : {&e.in, &e.out})
            for (auto field : {&Moves::at, &Moves::length, &Moves::stagger})
                moves->*field *= factor;
        for (auto& key : e.keys)
            key.at *= factor;
        if (e.loop.style != "none")
            e.loop.period *= factor;
        e.counting *= factor;
    });
}
void copyLook(const Element& from, Element& to) {
    for (auto field : {&Element::fill, &Element::fill2, &Element::stroke, &Element::blend})
        to.*field = from.*field;
    for (auto field : {&Element::slant, &Element::line, &Element::radius, &Element::shadow,
                       &Element::glow, &Element::glass, &Element::soft, &Element::opacity})
        to.*field = from.*field;
    if (from.shape != "text" || to.shape != "text")
        return;
    to.box = from.box;
    to.font = from.font;
    to.weight = from.weight;
    to.caps = from.caps;
    to.italic = from.italic;
    for (auto field : {&Element::pad, &Element::size, &Element::tracking, &Element::leading})
        to.*field = from.*field;
}
bool hasClipGraphics(const Sequence& seq) {
    return std::ranges::any_of(seq.clips, [](const Clip& c) { return shown(c.look.graphic); });
}
Edits liftGraphics(const Sequence& seq, double ratio) {
    Edits edits;
    auto layers = seq.layers;
    std::vector<const Clip*> order;
    for (const auto& clip : seq.clips)
        if (clip.picture && shown(clip.look.graphic))
            order.push_back(&clip);
    std::ranges::stable_sort(order, {}, [](const Clip* c) { return std::pair(c->picture->lane, c->picture->at); });
    const Clip* last = nullptr;
    for (const auto* clip : order) {
        auto look = clip->look;
        const auto graphic = std::exchange(look.graphic, {});
        edits.emplace_back(AdjustLook{clip->id, look});
        const Span span{clip->picture->at, clip->picture->end()};
        // Pieces of one shot carried copies of one title.
        if (last && last->look.graphic == graphic && last->picture->end() == span.first &&
            last->picture->lane == clip->picture->lane)
            layers.back().span.end = span.end;
        else if (layers.size() < size_t(maxLayers))
            layers.push_back(placedScene(sceneFrom(graphic, seq.rate.fps(), ratio), span, layers));
        last = clip;
    }
    if (!edits.empty())
        edits.emplace_back(SetLayers{layers});
    return edits;
}
} // namespace aureon::creative
