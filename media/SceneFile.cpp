#include "Codec.hpp"
#include "Scene.hpp"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <map>

namespace aureon::media {
namespace {
using Object = QJsonObject;
constexpr int maxElements = 60, maxKeys = 40, maxText = 600;
template <class Owner> struct Number {
    const char* name;
    double Owner::* field;
    double low, high;
};
template <class Owner> struct Word {
    const char* name;
    QString Owner::* field;
    QStringList (*allowed)();
};
QStringList aligns() {
    return {"left", "center", "right"};
}
QStringList parts() {
    return {"all", "line", "word", "letter"};
}
const Number<Element> numbers[] = {
    {"x", &Element::x, -2, 3},
    {"y", &Element::y, -2, 3},
    {"w", &Element::w, 0, 4},
    {"h", &Element::h, 0, 4},
    {"angle", &Element::angle, -3600, 3600},
    {"opacity", &Element::opacity, 0, 1},
    {"size", &Element::size, .01, 1},
    {"tracking", &Element::tracking, -.2, 1.5},
    {"leading", &Element::leading, .6, 3},
    {"from", &Element::from, -1e12, 1e12},
    {"to", &Element::to, -1e12, 1e12},
    {"counting", &Element::counting, .1, 60},
    {"slant", &Element::slant, -360, 360},
    {"line", &Element::line, 0, .5},
    {"radius", &Element::radius, 0, 1},
    {"pad", &Element::pad, 0, 3},
    {"shadow", &Element::shadow, 0, 1},
    {"glow", &Element::glow, 0, 1},
    {"glass", &Element::glass, 0, 1},
    {"soft", &Element::soft, 0, 1},
    {"value", &Element::value, 0, 1},
};
const Word<Element> words[] = {
    {"shape", &Element::shape, sceneShapes}, {"align", &Element::align, aligns},
    {"blend", &Element::blend, sceneBlends}, {"kind", &Element::kind, sceneParticles},
};
const Number<Moves> moveNumbers[] = {
    {"at", &Moves::at, 0, 600}, {"length", &Moves::length, 0, 60}, {"stagger", &Moves::stagger, 0, 5}};
const Word<Moves> moveWords[] = {
    {"style", &Moves::style, sceneMoves}, {"by", &Moves::by, parts}, {"ease", &Moves::ease, sceneEases}};
const Number<Loop> loopNumbers[] = {{"amount", &Loop::amount, -4, 4}, {"period", &Loop::period, .05, 600}};
const Word<Loop> loopWords[] = {{"style", &Loop::style, sceneLoops}};
const Number<Keyframe> keyNumbers[] = {{"at", &Keyframe::at, -3600, 3600},
                                       {"value", &Keyframe::value, -3600, 3600}};
const Word<Keyframe> keyWords[] = {{"prop", &Keyframe::prop, sceneKeys}, {"ease", &Keyframe::ease, sceneEases}};

template <class Owner, size_t N> void read(const Object& from, Owner& to, const Number<Owner> (&table)[N]) {
    for (const auto& f : table)
        if (const double v = from[f.name].toDouble(NAN); std::isfinite(v))
            to.*f.field = std::clamp(v, f.low, f.high);
}
template <class Owner, size_t N> void read(const Object& from, Owner& to, const Word<Owner> (&table)[N]) {
    for (const auto& f : table)
        if (const auto v = from[f.name].toString().trimmed().toLower(); f.allowed().contains(v))
            to.*f.field = v;
}
// Only what differs from a plain element is saved.
template <class Owner, size_t N>
void write(const Owner& from, const Owner& plain, Object& to, const Number<Owner> (&table)[N]) {
    for (const auto& f : table)
        if (from.*f.field != plain.*f.field)
            to[f.name] = std::round(from.*f.field * 1e5) / 1e5;
}
template <class Owner, size_t N>
void write(const Owner& from, const Owner& plain, Object& to, const Word<Owner> (&table)[N]) {
    for (const auto& f : table)
        if (from.*f.field != plain.*f.field)
            to[f.name] = from.*f.field;
}
QString ink(const QJsonValue& value, const QString& usual) {
    if (!value.isString())
        return usual;
    const auto text = value.toString().trimmed().toLower();
    if (text.isEmpty() || text == "none" || text == "transparent")
        return {};
    if (text.size() == 2 && text[0] == '@' && text[1].isDigit())
        return text;
    return QColor(text).isValid() ? text : usual;
}
constexpr std::pair<const char*, QString Element::*> inks[] = {{"fill", &Element::fill},
                                                               {"fill2", &Element::fill2},
                                                               {"stroke", &Element::stroke},
                                                               {"box", &Element::box}};
Moves readMoves(const Object& data, Moves moves) {
    read(data, moves, moveNumbers);
    read(data, moves, moveWords);
    return moves;
}
Object writeMoves(const Moves& moves, const Moves& plain) {
    Object result;
    write(moves, plain, result, moveNumbers);
    write(moves, plain, result, moveWords);
    return result;
}
Element readElement(const Object& data) {
    Element e;
    read(data, e, numbers);
    read(data, e, words);
    for (const auto& [name, field] : inks)
        e.*field = ink(data[name], e.*field);
    e.id = data["id"].toString().simplified().left(40);
    e.name = data["name"].toString().simplified().left(60);
    e.text = data["text"].toString().remove(QChar::Null).left(maxText);
    e.path = data["path"].toString().simplified().left(4000);
    e.mask = data["mask"].toString().simplified().left(40);
    if (const auto font = data["font"].toString().simplified(); !font.isEmpty())
        e.font = font.left(60);
    e.weight = std::clamp(data["weight"].toInt(e.weight), 100, 900);
    e.decimals = std::clamp(data["decimals"].toInt(e.decimals), 0, 4);
    e.amount = std::clamp(data["amount"].toInt(e.amount), 1, 300);
    e.caps = data["caps"].toBool(e.caps);
    e.italic = data["italic"].toBool(e.italic);
    e.picture = QByteArray::fromBase64(data["picture"].toString().toLatin1());
    e.in = readMoves(data["in"].toObject(), e.in);
    e.out = readMoves(data["out"].toObject(), e.out);
    const auto loop = data["loop"].toObject();
    read(loop, e.loop, loopNumbers);
    read(loop, e.loop, loopWords);
    for (const auto& item : data["keys"].toArray()) {
        Keyframe key;
        read(item.toObject(), key, keyNumbers);
        read(item.toObject(), key, keyWords);
        if (!key.prop.isEmpty() && e.keys.size() < maxKeys)
            e.keys << key;
    }
    return e;
}
Object writeElement(const Element& e, const Element& plain) {
    Object data{{"id", e.id}, {"shape", e.shape}};
    write(e, plain, data, numbers);
    write(e, plain, data, words);
    for (const auto& [name, field] : inks)
        if (e.*field != plain.*field)
            data[name] = e.*field;
    const std::pair<const char*, QString Element::*> texts[] = {{"name", &Element::name},
                                                                {"text", &Element::text},
                                                                {"path", &Element::path},
                                                                {"mask", &Element::mask},
                                                                {"font", &Element::font}};
    for (const auto& [name, field] : texts)
        if (e.*field != plain.*field)
            data[name] = e.*field;
    if (e.weight != plain.weight)
        data["weight"] = e.weight;
    if (e.decimals != plain.decimals)
        data["decimals"] = e.decimals;
    if (e.amount != plain.amount)
        data["amount"] = e.amount;
    if (e.caps)
        data["caps"] = true;
    if (e.italic)
        data["italic"] = true;
    if (!e.picture.isEmpty())
        data["picture"] = QString::fromLatin1(e.picture.toBase64());
    if (e.in != plain.in)
        data["in"] = writeMoves(e.in, plain.in);
    if (e.out != plain.out)
        data["out"] = writeMoves(e.out, plain.out);
    if (e.loop != plain.loop) {
        Object loop;
        write(e.loop, plain.loop, loop, loopNumbers);
        write(e.loop, plain.loop, loop, loopWords);
        data["loop"] = loop;
    }
    if (!e.keys.isEmpty()) {
        QJsonArray keys;
        for (const auto& key : e.keys) {
            Object item{{"prop", key.prop}, {"at", key.at}, {"value", key.value}};
            if (key.ease != Keyframe{}.ease)
                item["ease"] = key.ease;
            keys.append(item);
        }
        data["keys"] = keys;
    }
    return data;
}
} // namespace
QStringList sceneShapes() {
    return {"text", "rect", "ellipse", "ring", "line", "path", "image", "particles"};
}
QStringList sceneMoves() {
    return {"none",   "fade",   "rise",   "drop",    "left",  "right", "pop",  "zoom", "grow",    "stretch",
            "wipe",   "reveal", "type",   "scramble", "blur", "draw",  "spin", "flip", "flicker"};
}
QStringList sceneLoops() {
    return {"none", "float", "pulse", "spin", "sway", "wiggle", "wave", "shimmer", "blink", "drift"};
}
QStringList sceneEases() {
    return {"linear", "in", "out", "inout", "expo", "back", "elastic", "bounce"};
}
QStringList sceneFonts() {
    return {"sans", "display", "condensed", "serif", "elegant", "mono", "hand", "round"};
}
QStringList sceneBlends() {
    return {"normal", "screen", "add", "multiply", "overlay"};
}
QStringList sceneParticles() {
    return {"dust", "snow", "rain", "confetti", "sparks", "bokeh", "stars", "bubbles"};
}
QStringList sceneKeys() {
    return {"x", "y", "w", "h", "scale", "angle", "opacity", "value"};
}
Scene readScene(const QByteArray& json) {
    const auto root = QJsonDocument::fromJson(json).object();
    const auto items = root["elements"].toArray();
    ensure(!items.isEmpty() && items.size() <= maxElements,
           "This graphic has no parts that can be drawn. Try again.");
    Scene scene;
    scene.name = root["name"].toString().simplified().left(80);
    for (const auto& color : root["palette"].toArray())
        if (scene.palette.size() < 10)
            scene.palette << (QColor(color.toString()).isValid() ? color.toString().toLower() : "#ffffff");
    QSet<QString> taken;
    for (const auto& item : items) {
        ensure(item.isObject(), "This graphic has a part that cannot be drawn. Try again.");
        auto e = readElement(item.toObject());
        for (int n = int(scene.elements.size()) + 1; e.id.isEmpty() || taken.contains(e.id); ++n)
            e.id = "e" + QString::number(n);
        taken << e.id;
        scene.elements << e;
    }
    for (auto& e : scene.elements)
        if (e.mask == e.id || !taken.contains(e.mask))
            e.mask.clear();
    return scene;
}
QByteArray writeScene(const Scene& scene) {
    QJsonArray elements;
    for (const auto& e : scene.elements)
        elements.append(writeElement(e, Element{}));
    return QJsonDocument(Object{{"name", scene.name},
                                {"palette", QJsonArray::fromStringList(scene.palette)},
                                {"elements", elements}})
        .toJson(QJsonDocument::Compact);
}
QJsonObject describeElement(const Element& e) {
    // Nothing equals this element, so nothing is left out.
    static const Element nothing = [] {
        Element odd;
        for (const auto& f : numbers)
            odd.*f.field = NAN;
        for (const auto& f : words)
            odd.*f.field = "?";
        for (const auto& [name, field] : inks)
            odd.*field = "?";
        odd.name = odd.text = odd.path = odd.mask = odd.font = "?";
        odd.weight = odd.decimals = odd.amount = -1;
        const Moves moves{"?", "?", NAN, NAN, NAN, "?"};
        odd.in = odd.out = moves;
        odd.loop = {"?", NAN, NAN};
        return odd;
    }();
    auto data = writeElement(e, nothing);
    data["caps"] = e.caps;
    data["italic"] = e.italic;
    data["hasPicture"] = !e.picture.isEmpty();
    data.remove("picture");
    if (!data.contains("keys"))
        data["keys"] = QJsonArray{};
    return data;
}
QColor sceneInk(const Scene& scene, const QString& ink) {
    if (ink.startsWith('@'))
        return QColor(scene.palette.value(ink.mid(1).toInt(), "#ffffff"));
    return ink.isEmpty() ? QColor(Qt::transparent) : QColor(ink);
}
std::shared_ptr<const Scene> sceneOf(const std::string& content) {
    thread_local std::map<std::string, std::shared_ptr<const Scene>> known;
    if (const auto it = known.find(content); it != known.end())
        return it->second;
    if (known.size() >= 48)
        known.clear();
    return known[content] = std::make_shared<Scene>(readScene(QByteArray::fromStdString(content)));
}
} // namespace aureon::media
