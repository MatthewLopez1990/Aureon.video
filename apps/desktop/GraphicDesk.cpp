#include "GraphicDesk.hpp"
#include "Film.hpp"
#include "Studio.hpp"
#include "creative/GraphicLayers.hpp"
#include "creative/GraphicTemplates.hpp"
#include "media/Codec.hpp"
#include <QBuffer>
#include <QImageReader>
#include <QJsonArray>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace aureon::desktop {
using creative::GraphicTemplate;
using media::Element;
using media::Scene;
namespace {
// Changes to one part arrive by name. Nested settings keep what was not named.
Element changed(const Scene& scene, const Element& element, const QVariantMap& changes) {
    Scene one{scene.name, scene.palette, {element}};
    auto root = QJsonDocument::fromJson(media::writeScene(one)).object();
    auto data = root["elements"].toArray().first().toObject();
    for (auto it = changes.begin(); it != changes.end(); ++it) {
        const auto value = QJsonValue::fromVariant(it.value());
        if (value.isObject()) {
            auto nested = data[it.key()].toObject();
            const auto wanted = value.toObject();
            for (auto field = wanted.begin(); field != wanted.end(); ++field)
                nested[field.key()] = field.value();
            data[it.key()] = nested;
        } else
            data[it.key()] = value;
    }
    root["elements"] = QJsonArray{data};
    auto next = media::readScene(QJsonDocument(root).toJson(QJsonDocument::Compact)).elements.first();
    next.id = element.id;
    next.mask = data["mask"].toString(); // Its partner is not in this one-part scene.
    return next;
}
QList<Element>::iterator partOf(Scene& scene, const QString& id) {
    const auto it = std::ranges::find(scene.elements, id, &Element::id);
    media::ensure(it != scene.elements.end(), "Select a part of the graphic.");
    return it;
}
QString freshId(const Scene& scene) {
    for (int n = 1;; ++n)
        if (const auto id = "e" + QString::number(n);
            std::ranges::none_of(scene.elements, [&](const Element& e) { return e.id == id; }))
            return id;
}
QByteArray readPicture(const QUrl& file) {
    QImageReader reader(file.toLocalFile());
    reader.setAutoTransform(true);
    media::ensure(file.isLocalFile() && reader.canRead(), "Choose a picture on this computer.");
    auto image = reader.read();
    media::ensure(!image.isNull(), "This picture cannot be read.");
    // A picture is saved with every version of the cut, so it stays small.
    for (int most = 900; most >= 200; most = most * 3 / 4) {
        if (image.width() > most || image.height() > most)
            image = image.scaled(most, most, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QBuffer out;
        out.open(QIODevice::WriteOnly);
        image.save(&out, image.hasAlphaChannel() ? "PNG" : "JPG", image.hasAlphaChannel() ? -1 : 88);
        if (out.size() > 0 && out.size() <= 130 * 1024)
            return out.data();
    }
    throw std::runtime_error("This picture is too detailed for a graphic. Choose a simpler one.");
}
// What people call a template, or use it for, besides its name.
QString purposes(const QString& id) {
    static const QHash<QString, QString> known{
        {"title", "intro opening film movie main epic elegant"},
        {"kinetic", "hype sport energetic reel short hook bold"},
        {"chapter", "section part number episode"},
        {"neon", "night club retro bar glow"},
        {"decoder", "tech hacker code glitch sci fi coordinates"},
        {"quote", "testimonial saying interview"},
        {"name", "lower third speaker person interview introduce"},
        {"glass", "lower third speaker person modern clean frosted"},
        {"place", "location city travel map date vlog"},
        {"social", "instagram tiktok youtube follow username lower third"},
        {"callout", "label arrow point product detail annotation"},
        {"counter", "percent statistic number progress"},
        {"bars", "graph statistics compare infographic"},
        {"countdown", "timer start launch 3 2 1"},
        {"news", "breaking headline ticker live lower third"},
        {"party", "birthday confetti congratulations win holiday"},
        {"dust", "overlay particles leak atmosphere"},
        {"endcard", "outro subscribe thanks credits youtube screen"},
    };
    return known.value(id);
}
QStringList wordsOf(const QString& text) {
    static const QRegularExpression between("[^\\p{L}\\p{N}]+");
    return text.toLower().split(between, Qt::SkipEmptyParts);
}
// How well a template answers a search: 0 is best, below zero is not at all.
int distance(const GraphicTemplate& t, const QString& wish) {
    const auto wanted = wordsOf(wish), name = wordsOf(t.name);
    const auto covered = [&](const QStringList& words) {
        return std::ranges::all_of(wanted, [&](const QString& start) {
            return std::ranges::any_of(words,
                                       [&](const QString& word) { return word.startsWith(start); });
        });
    };
    if (covered(name))
        return name.first().startsWith(wanted.value(0)) ? 0 : 1;
    return covered(name + wordsOf(t.group) + wordsOf(purposes(t.id))) ? 2 : -1;
}
constexpr auto favoriteKey = "graphics/favorites", recentKey = "graphics/recent";
constexpr int recentMost = 8;
} // namespace

GraphicDesk::GraphicDesk(Studio& studio) : editor(studio) {
    connect(&editor, &Studio::timelineChanged, this, &GraphicDesk::refresh);
    // Picking a clip lets go of the graphic, so Delete never means two things.
    connect(&editor, &Studio::changed, this, [this] {
        if (editor.selected() && !chosen.empty())
            select({});
    });
    connect(&editor, &Studio::jobsChanged, this, &GraphicDesk::flush, Qt::QueuedConnection);
}
const GraphicDesk::Layers& GraphicDesk::layers() const {
    static const Layers none;
    return editor.state ? editor.state->view.sequence.layers : none;
}
const GraphicLayer* GraphicDesk::find(const QString& id) const {
    return findLayer(layers(), id.toStdString());
}
void GraphicDesk::refresh() {
    if (!chosen.empty() && !findLayer(layers(), chosen))
        chosen.clear(), piece.clear();
    emit itemsChanged();
    emit selectionChanged();
    emit designingChanged();
}
QVariantList GraphicDesk::items() const {
    QVariantList rows;
    for (const auto& l : layers())
        rows.append(QVariantMap{{"id", text(l.id)},
                                {"name", creative::graphicTitle(l)},
                                {"track", l.track},
                                {"start", l.span.first},
                                {"end", l.span.end},
                                {"cutStart", l.skip > 0},
                                {"cutEnd", l.rest > 0}});
    return rows;
}
int GraphicDesk::trackCount() const {
    int count = 0;
    for (const auto& l : layers())
        count = std::max(count, l.track + 1);
    return count;
}
QVariantMap GraphicDesk::selected() const {
    const auto* layer = findLayer(layers(), chosen);
    if (!layer)
        return {};
    try {
        const double fps = editor.fps();
        const auto scene = creative::sceneFrom(*layer, fps, editor.canvasRatio());
        QVariantList parts;
        for (const auto& e : scene.elements)
            parts.append(media::describeElement(e).toVariantMap());
        const bool whole = layer->kind == GraphicLayer::Scene;
        return {{"id", text(layer->id)},
                {"name", creative::graphicTitle(*layer)},
                {"start", layer->span.first},
                {"end", layer->span.end},
                {"track", layer->track},
                {"skip", layer->skip},
                {"seconds", layerClock(*layer, layer->span.first).length / fps},
                {"x", whole ? layer->x : .5},
                {"y", whole ? layer->y : .5},
                {"scale", whole ? layer->width : 1.},
                {"palette", scene.palette},
                {"parts", parts},
                {"scene", QString::fromUtf8(media::writeScene(scene))}};
    } catch (const std::exception&) {
        return {{"id", text(layer->id)}, {"name", "Unreadable graphic"}, {"parts", QVariantList{}}};
    }
}
bool GraphicDesk::clipTitles() const {
    return editor.state && creative::hasClipGraphics(editor.state->view.sequence);
}
QVariantList GraphicDesk::templates() const {
    QVariantList rows;
    for (const auto& t : creative::graphicTemplates()) {
        QStringList names, words;
        for (int slot = 1; slot <= t.wordCount(); ++slot)
            for (const auto& e : t.scene.elements)
                if (e.id == "t" + QString::number(slot)) {
                    names << e.name;
                    words << e.text;
                }
        rows.append(QVariantMap{{"id", t.id},
                                {"name", t.name},
                                {"group", t.group},
                                {"seconds", t.seconds},
                                {"slots", names},
                                {"words", words},
                                {"scene", QString::fromUtf8(media::writeScene(t.scene))}});
    }
    return rows;
}
QVariantList GraphicDesk::palettes() const {
    QVariantList rows;
    for (const auto& p : creative::graphicPalettes())
        rows.append(QVariantMap{{"id", p.id}, {"name", p.name}, {"colors", p.colors}});
    return rows;
}
QVariantMap GraphicDesk::choices() const {
    return {{"shapes", media::sceneShapes()},       {"moves", media::sceneMoves()}, {"loops", media::sceneLoops()},
            {"eases", media::sceneEases()},         {"fonts", media::sceneFonts()}, {"blends", media::sceneBlends()},
            {"particles", media::sceneParticles()}, {"keys", media::sceneKeys()},
            {"by", QStringList{"all", "line", "word", "letter"}}};
}
QVariantList GraphicDesk::motions() const {
    QVariantList rows;
    for (const auto& m : creative::graphicMotions())
        rows.append(QVariantMap{{"id", m.id}, {"name", m.name}, {"hint", m.hint}});
    return rows;
}
QStringList GraphicDesk::favorites() const {
    return editor.settings.value(favoriteKey).toStringList();
}
void GraphicDesk::favorite(const QString& templateId, bool on) {
    auto kept = favorites();
    const auto& all = creative::graphicTemplates();
    if (kept.contains(templateId) == on ||
        std::ranges::find(all, templateId, &GraphicTemplate::id) == all.end())
        return;
    on ? kept.append(templateId) : void(kept.removeAll(templateId));
    editor.settings.setValue(favoriteKey, kept);
    emit libraryChanged();
}
QStringList GraphicDesk::findTemplates(const QString& wish, const QString& group) const {
    const auto kept = favorites(), recent = editor.settings.value(recentKey).toStringList();
    const auto belongs = [&](const GraphicTemplate& t) {
        return group == "Favorites" ? kept.contains(t.id)
               : group == "Recent"  ? recent.contains(t.id)
                                    : group == "All" || t.group == group;
    };
    std::vector<std::pair<int, QString>> found;
    for (const auto& t : creative::graphicTemplates())
        if (const int away = distance(t, wish); belongs(t) && away >= 0)
            found.push_back({away, t.id});
    if (group == "Recent")
        std::ranges::stable_sort(found, {}, [&](const auto& row) { return recent.indexOf(row.second); });
    std::ranges::stable_sort(found, {}, [](const auto& row) { return row.first; });
    QStringList ids;
    for (const auto& [away, id] : found)
        ids << id;
    // The words the offline designer understands. It answers "title" when it understands none.
    if (const auto near = creative::templateFor(wish); ids.isEmpty() && near != "title")
        for (const auto& t : creative::graphicTemplates())
            if (t.id == near && belongs(t))
                ids << near;
    return ids;
}
void GraphicDesk::select(const QString& id) {
    const auto next = find(id) ? id.toStdString() : Id{};
    if (next == chosen)
        return;
    chosen = next;
    piece.clear();
    if (!chosen.empty())
        editor.select(false);
    emit selectionChanged();
    emit designingChanged();
}

void GraphicDesk::setPart(const QString& id) {
    if (id == piece)
        return;
    piece = id;
    emit selectionChanged();
}

// ---- Changing the track

void GraphicDesk::change(std::function<void(Layers&)> edit, const Id& focus, bool show) {
    if (!editor.state || editor.readOnly())
        return;
    waiting.push_back({std::move(edit), focus, show});
    flush();
}
void GraphicDesk::flush() {
    if (waiting.empty() || editor.busy())
        return;
    const auto edits = std::exchange(waiting, {});
    if (!editor.state || editor.readOnly())
        return;
    auto values = layers();
    Id focus;
    bool look = false;
    for (const auto& next : edits) {
        const auto before = values;
        try {
            next.edit(values);
            if (!next.focus.empty())
                focus = next.focus, look = next.show;
        } catch (const std::exception& e) {
            values = before;
            editor.fail(QString::fromUtf8(e.what()));
        }
    }
    if (values == layers())
        return;
    editor.dispatch(Edits{SetLayers{values}}, {}, false, [this, focus, look] {
        if (!focus.empty())
            select(text(focus));
        if (look)
            show(focus);
    });
}
void GraphicDesk::show(const Id& id) {
    const auto* layer = findLayer(layers(), id);
    if (!layer || editor.transport.playing())
        return;
    // Not the first frame, where nothing has arrived yet.
    const int rested = layer->span.first + std::min(layer->span.size() * 2 / 5, qRound(1.6 * editor.fps()));
    if (const int now = editor.transport.position(); now < rested || now >= layer->span.end)
        editor.transport.seek(rested);
}
void GraphicDesk::changeOne(const QString& id, std::function<void(GraphicLayer&)> edit) {
    change([key = id.toStdString(), edit = std::move(edit)](Layers& values) {
        const auto it = std::ranges::find(values, key, &GraphicLayer::id);
        media::ensure(it != values.end(), "Select a graphic first.");
        edit(*it);
    });
}
void GraphicDesk::changeScene(const QString& id, std::function<void(Scene&)> edit) {
    changeOne(id, [edit = std::move(edit), fps = editor.fps(), ratio = editor.canvasRatio()](GraphicLayer& layer) {
        layer = creative::asScene(layer, fps, ratio);
        auto scene = *media::sceneOf(layer.content);
        edit(scene);
        media::ensure(!scene.elements.isEmpty(), "A graphic needs at least one part. Delete the graphic instead.");
        const auto content = media::writeScene(scene).toStdString();
        media::ensure(content.size() <= 262144, "This graphic is too large. Use a smaller picture.");
        layer.content = content;
    });
}
Id GraphicDesk::insert(Layers& values, const Scene& scene, Span span, int track) const {
    media::ensure(values.size() < size_t(maxLayers), "Remove a graphic before adding another.");
    values.push_back(creative::placedScene(scene, span, values, track));
    nameLayers(values);
    return values.back().id;
}
Span GraphicDesk::freshSpan(double seconds) const {
    // It starts where the playhead is. Only at the very end, with no time to read it, it starts earlier.
    const int film = editor.duration(), now = std::clamp(editor.transport.position(), 0, film - 1);
    const int wanted = std::clamp(qRound(seconds * editor.fps()), 1, film);
    const int least = std::min(wanted, qRound(1.5 * editor.fps()));
    const int start = std::min(now, film - least);
    return {start, std::min(film, start + wanted)};
}
void GraphicDesk::add(const QString& templateId, const QStringList& words, const QString& palette) {
    if (!editor.ready())
        return editor.fail("Add a clip to the timeline first.");
    remark.clear();
    noted.clear();
    try {
        const auto scene = creative::filledTemplate(templateId, words, palette, editor.canvasRatio() < 1);
        const auto span = freshSpan(creative::templateSeconds(templateId));
        const auto id = newId();
        auto recent = editor.settings.value(recentKey).toStringList();
        recent.removeAll(templateId);
        recent.prepend(templateId);
        editor.settings.setValue(recentKey, recent.mid(0, recentMost));
        emit libraryChanged();
        change(
            [=, this](Layers& values) {
                insert(values, scene, span);
                values.back().id = id;
            },
            id, true);
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}
void GraphicDesk::addPicture(const QUrl& file) {
    if (!editor.ready())
        return editor.fail("Add a clip to the timeline first.");
    try {
        Element e;
        e.id = "picture";
        e.name = QFileInfo(file.toLocalFile()).completeBaseName().left(40);
        e.shape = "image";
        e.w = .3;
        e.picture = readPicture(file);
        e.in = {"pop", "all", 0, .6, 0, "back"};
        e.out = {"fade", "all", 0, .3, 0, "out"};
        if (const auto* layer = findLayer(layers(), chosen))
            return changeScene(text(layer->id), [e](Scene& scene) mutable {
                e.id = freshId(scene);
                scene.elements << e;
            });
        const Scene scene{e.name, creative::graphicPalettes().first().colors, {e}};
        const auto id = newId();
        change(
            [=, this, span = freshSpan(4)](Layers& values) {
                insert(values, scene, span);
                values.back().id = id;
            },
            id, true);
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}
void GraphicDesk::place(const QString& id, int start, int end, int track) {
    change([=, this, key = id.toStdString()](Layers& values) {
        const auto it = std::ranges::find(values, key, &GraphicLayer::id);
        media::ensure(it != values.end(), "Select a graphic first.");
        const int most = editor.duration();
        const bool moved = end - start == it->span.size();
        Span span{std::clamp(start, 0, std::max(0, most - 1)), std::min(end, most)};
        if (moved) { // Moving never changes the length.
            const int size = std::min(it->span.size(), most);
            span.first = std::clamp(start, 0, most - size);
            span.end = span.first + size;
        }
        media::ensure(span.end > span.first, "Keep at least one frame of the graphic.");
        // Pulling an edge brings back what a split cut off, and only then stretches the animation.
        if (!moved) {
            it->skip = std::max(0, it->skip + span.first - it->span.first) * (it->skip > 0);
            it->rest = std::max(0, it->rest + it->span.end - span.end) * (it->rest > 0);
        }
        it->span = span;
        it->track = freeGraphicTrack(values, span, track, key);
    });
}
void GraphicDesk::position(const QString& id, double x, double y, double scale) {
    changeOne(id, [=, fps = editor.fps(), ratio = editor.canvasRatio()](GraphicLayer& layer) {
        layer = creative::asScene(layer, fps, ratio);
        layer.x = std::clamp(x, -2., 3.);
        layer.y = std::clamp(y, -2., 3.);
        layer.width = std::clamp(scale, .05, 5.);
    });
}
void GraphicDesk::split(const QString& id, int frame) {
    const auto right = newId();
    change([=, key = id.toStdString()](Layers& values) { values = splitLayer(values, key, frame, right); }, right);
}
void GraphicDesk::duplicate(const QString& id) {
    const auto copy = newId();
    change(
        [=, this, key = id.toStdString()](Layers& values) {
            const auto* source = findLayer(values, key);
            media::ensure(source && values.size() < size_t(maxLayers), "Select a graphic to copy.");
            auto next = *source;
            next.id = copy;
            const int size = next.span.size();
            // Right after the original, or above it when there is no room.
            if (next.span.end + size <= editor.duration())
                next.span = {next.span.end, next.span.end + size};
            next.track = freeGraphicTrack(values, next.span, next.track);
            values.push_back(next);
        },
        copy);
}
void GraphicDesk::remove(const QString& id) {
    change([key = id.toStdString()](Layers& values) {
        std::erase_if(values, [&](const GraphicLayer& l) { return l.id == key; });
    });
}
void GraphicDesk::recolor(const QString& id, const QStringList& palette) {
    changeScene(id, [palette](Scene& scene) {
        for (qsizetype i = 0; i < palette.size() && i < 10; ++i)
            if (QColor(palette[i]).isValid()) {
                while (scene.palette.size() <= i)
                    scene.palette << "#ffffff";
                scene.palette[i] = palette[i].toLower();
            }
    });
}
void GraphicDesk::moveTitles() {
    if (!editor.ready() || editor.readOnly() || editor.busy())
        return;
    try {
        editor.dispatch(creative::liftGraphics(editor.state->view.sequence, editor.canvasRatio()), {}, false,
                        [this] { emit editor.notice("Titles are now on the graphics track"); });
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}

// ---- Changing a part

void GraphicDesk::editPart(const QString& id, const QString& part, const QVariantMap& changes) {
    changeScene(id, [=](Scene& scene) {
        const auto it = partOf(scene, part);
        *it = changed(scene, *it, changes);
    });
}
void GraphicDesk::addPart(const QString& id, const QString& shape) {
    changeScene(id, [shape](Scene& scene) {
        media::ensure(scene.elements.size() < 60, "This graphic has as many parts as it can hold.");
        Element e;
        e.id = freshId(scene);
        e.shape = shape;
        e.in = {"pop", "all", .2, .5, 0, "back"};
        e.out = {"fade", "all", 0, .3, 0, "out"};
        if (shape == "text") {
            e.name = e.text = "New text";
            e.shadow = .5;
            e.in = {"reveal", "word", .2, .6, .08, "expo"};
        } else {
            e.name = shape == "particles" ? "Particles" : shape == "ring" ? "Ring" : shape == "ellipse" ? "Circle"
                     : shape == "line"    ? "Line"      : "Rectangle";
            e.fill = "@2";
            if (shape == "rect")
                e.radius = .02;
            if (shape == "ring" || shape == "line")
                e.in = {shape == "line" ? "stretch" : "draw", "all", .2, .7, 0, "expo"};
            if (shape == "particles") {
                e.in = {"fade", "all", 0, .8, 0, "out"};
                e.kind = "dust";
            }
        }
        scene.elements << e;
    });
}
void GraphicDesk::removePart(const QString& id, const QString& part) {
    changeScene(id, [part](Scene& scene) { scene.elements.erase(partOf(scene, part)); });
}
void GraphicDesk::copyPart(const QString& id, const QString& part) {
    changeScene(id, [part](Scene& scene) {
        const auto it = partOf(scene, part);
        auto copy = *it;
        copy.id = freshId(scene);
        copy.x += .02;
        copy.y += .03;
        scene.elements.insert(it + 1, copy);
    });
}
void GraphicDesk::raisePart(const QString& id, const QString& part, int by) {
    changeScene(id, [=](Scene& scene) {
        const auto from = partOf(scene, part) - scene.elements.begin();
        scene.elements.move(from, std::clamp<qsizetype>(from + by, 0, scene.elements.size() - 1));
    });
}
void GraphicDesk::addKey(const QString& id, const QString& part, const QString& prop, double value) {
    keep(id, part, prop, value, true);
}
void GraphicDesk::adjust(const QString& id, const QString& part, const QString& prop, double value) {
    keep(id, part, prop, value, prop == "scale"); // Scale exists only as keyframes.
}
void GraphicDesk::keep(const QString& id, const QString& part, const QString& prop, double value,
                       bool animated) {
    const auto* layer = find(id);
    if (!layer || !media::sceneKeys().contains(prop))
        return;
    const auto clock = layerClock(*layer, std::clamp(editor.transport.position(), layer->span.first, layer->span.end - 1));
    const double fps = editor.fps();
    changeScene(id, [=](Scene& scene) {
        const auto it = partOf(scene, part);
        auto& keys = it->keys;
        if (!animated && std::ranges::count(keys, prop, &media::Keyframe::prop) == 0) {
            *it = changed(scene, *it, {{prop, value}});
            return;
        }
        const double at = clock.at / fps;
        keys.removeIf([&](const media::Keyframe& k) {
            const double when = k.at < 0 ? clock.length / fps + k.at : k.at;
            return k.prop == prop && std::abs(when - at) < .6 / fps;
        });
        keys << media::Keyframe{prop, at, value, "inout"};
        std::ranges::stable_sort(keys, {}, [&](const media::Keyframe& k) { return k.at < 0 ? clock.length / fps + k.at : k.at; });
    });
}
void GraphicDesk::removeKeys(const QString& id, const QString& part, const QString& prop) {
    changeScene(id, [=](Scene& scene) {
        partOf(scene, part)->keys.removeIf([&](const media::Keyframe& k) { return prop.isEmpty() || k.prop == prop; });
    });
}
// ---- Tools

void GraphicDesk::align(const QString& id, const QString& part, const QString& edge,
                        const QString& beside) {
    changeOne(id, [=, fps = editor.fps(), ratio = editor.canvasRatio()](GraphicLayer& layer) {
        creative::alignGraphic(layer, fps, ratio, part, edge, beside);
    });
}
void GraphicDesk::placeAt(const QString& id, const QString& part, double left, double top) {
    changeOne(id, [=, fps = editor.fps(), ratio = editor.canvasRatio()](GraphicLayer& layer) {
        const auto box = creative::graphicBox(layer, fps, ratio, part);
        creative::shiftGraphic(layer, fps, ratio, part, QPointF(left, top) - box.topLeft());
    });
}
void GraphicDesk::mirror(const QString& id, const QString& part) {
    changeOne(id, [=, fps = editor.fps(), ratio = editor.canvasRatio()](GraphicLayer& layer) {
        creative::mirrorGraphic(layer, fps, ratio, part);
    });
}
void GraphicDesk::animate(const QString& id, const QString& part, const QString& motion) {
    changeScene(id, [=](Scene& scene) { creative::applyMotion(scene, part, motion); });
}
void GraphicDesk::cascade(const QString& id, double gap) {
    changeScene(id, [=, ratio = editor.canvasRatio()](Scene& scene) {
        creative::cascadeParts(scene, ratio, gap);
    });
}
void GraphicDesk::retime(const QString& id, const QString& part, double factor) {
    changeScene(id, [=](Scene& scene) { creative::retimeParts(scene, part, factor); });
}
void GraphicDesk::hold(const QString& id, const QString& part) {
    const auto* layer = find(id);
    if (!layer)
        return;
    const auto parts = creative::sceneFrom(*layer, editor.fps(), editor.canvasRatio()).elements;
    const auto it = std::ranges::find(parts, part, &Element::id);
    if (it == parts.end())
        return;
    sample = *it;
    if (sample->name.isEmpty())
        sample->name = "Layer";
    emit heldChanged();
}
void GraphicDesk::wear(const QString& id, const QString& part, const QString& what) {
    if (!sample)
        return;
    changeScene(id, [=, from = *sample](Scene& scene) {
        auto& to = *partOf(scene, part);
        if (what == "look")
            creative::copyLook(from, to);
        else if (what == "motion") {
            to.in = from.in;
            to.out = from.out;
            to.loop = from.loop;
        }
    });
}
void GraphicDesk::fit(const QString& id, const QString& to) {
    const auto* layer = find(id);
    if (!layer)
        return;
    if (to == "film")
        return place(id, 0, editor.duration(), layer->track);
    // The clip you see under the middle of the graphic.
    const int middle = layer->span.first + layer->span.size() / 2;
    const Clip* below = nullptr;
    for (const auto& clip : editor.state->view.sequence.clips)
        if (clip.picture && clip.picture->at <= middle && middle < clip.picture->end() &&
            (!below || clip.picture->lane > below->picture->lane))
            below = &clip;
    if (!below)
        return editor.fail("There is no clip under this graphic.");
    place(id, below->picture->at, below->picture->end(), layer->track);
}
QVariantMap GraphicDesk::box(const QString& id, const QString& part) const {
    const auto* layer = find(id);
    if (!layer)
        return {};
    try {
        const auto box = creative::graphicBox(*layer, editor.fps(), editor.canvasRatio(), part);
        return {{"x", box.x()}, {"y", box.y()}, {"width", box.width()}, {"height", box.height()}};
    } catch (const std::exception&) {
        return {};
    }
}
int GraphicDesk::snap(int frame, int tolerance, const QString& omit) const {
    int best = editor.snap(frame, tolerance, {});
    for (const auto& l : layers())
        if (text(l.id) != omit)
            for (const int edge : {l.span.first, l.span.end})
                if (std::abs(edge - frame) <= tolerance && (best == frame || std::abs(edge - frame) < std::abs(best - frame)))
                    best = edge;
    return best;
}
} // namespace aureon::desktop
