#include "Film.hpp"
#include "Studio.hpp"
#include "Workspace.hpp"
#include "creative/LocalProvider.hpp"
#include "media/Composition.hpp"

// Trim, retime, frame and color a take on the shot board, before it reaches the timeline.
namespace aureon::desktop {
using creative::Shape;
using creative::shapedClip;

creative::Shape Film::takeShape(const QString& id) const {
    const auto* take = findTake(id);
    return unsavedShapes.value(id, take ? take->shape : Shape{});
}
// A new timeline runs at the rate of its first clip.
Rate Film::shapeRate() const {
    const auto& cut = editor.state->view.sequence;
    return cut.rateFor(shaped->asset.file.source);
}
QVariantMap Film::shaping() const {
    if (!shaped)
        return {};
    const auto& source = shaped->asset.file.source;
    // How much of the picture lies outside the frame at normal size, as a factor of the frame.
    Sequence sequence("shape");
    sequence.rate = shapeRate();
    sequence.frame = editor.state->view.sequence.frame;
    sequence.clips = {shapedClip("shape", source, {}, sequence.rate)};
    const auto canvas = media::Timeline{folder, sequence, {{source.id, shaped->asset.file}}}.canvas();
    const double ratio = double(canvas.width()) / canvas.height();
    const double spare = double(shaped->asset.file.width) / shaped->asset.file.height / ratio;
    auto values = encodeShape(shaped->shape).toVariantMap();
    if (shaped->shape.part == Span{})
        values["end"] = source.frames;
    return {{"id", shaped->id},
            {"shape", values},
            {"plain", shaped->shape == Shape{}},
            {"frames", source.frames},
            {"fps", source.rate.fps()},
            {"hasAudio", source.hasAudio},
            {"canvas", ratio},
            {"spareX", sequence.frame.fill ? std::max(1., spare) : 1.},
            {"spareY", sequence.frame.fill ? std::max(1., 1 / spare) : 1.},
            {"length", shaped->length},
            {"seconds", shaped->length / shapeRate().fps()},
            {"tiles", int(shaped->asset.preview->thumbnails.size())}};
}
QImage Film::shapeTile(double place) const {
    if (!shaped || shaped->asset.preview->thumbnails.isEmpty())
        return {};
    const auto& tiles = shaped->asset.preview->thumbnails;
    return tiles[std::clamp(int(place * double(tiles.size())), 0, int(tiles.size()) - 1)];
}
void Film::openShape(const QString& id) {
    if (!editor.editing() || editor.busy() || (shaped && shaped->id == id))
        return;
    closeShape();
    if (editor.busy()) // Still saving the take that was open.
        return;
    const auto* take = findTake(id);
    if (!take || take->sound || take->removed)
        return editor.fail("Choose a picture take.");
    editor.run("Opening take", true,
               [this, take = *take, engine = editor.mediaEngine()](Workspace& w, const media::Work& work) {
                   const auto view = w.current().read();
                   const auto known = view.library.find(take.id.toStdString());
                   auto asset = known != view.library.end()
                                    ? media::Asset{known->second,
                                                   engine.open(w.current().folder(), known->second, work)}
                                    : creative::materialize(w.current().folder(), take, engine, work);
                   return [this, id = take.id, asset = std::move(asset)] {
                       shaped = std::make_unique<ShapedTake>();
                       shaped->id = id;
                       shaped->asset = asset;
                       shaped->shape = takeShape(id);
                       shaped->player = std::make_unique<Transport>();
                       connect(shaped->player.get(), &Transport::warning, this,
                               [this](const QString& text) { emit editor.notice(text); });
                       showShape(0);
                       emit shapePlayerChanged();
                       emit shapingChanged();
                   };
               });
}
void Film::closeShape() {
    if (!shaped)
        return;
    if (shaped->shape != takeShape(shaped->id)) {
        unsavedShapes.insert(shaped->id, shaped->shape);
        saveShapes();
    }
    leaveShape();
}
void Film::leaveShape() {
    shaped.reset();
    emit shapePlayerChanged();
    emit shapingChanged();
}
// Build the take as one clip of a cut, so what plays here is what the edit will show.
void Film::showShape(int position) {
    auto& now = *shaped;
    const auto& source = now.asset.file.source;
    Sequence sequence("shape");
    sequence.rate = shapeRate();
    sequence.frame = editor.state->view.sequence.frame;
    sequence.clips = {shapedClip("shape", source, now.shape, sequence.rate)};
    const auto& range = sequence.clips.front().picture->range;
    now.first = range.first;
    now.length = range.size();
    const auto signature = media::audioSignature(sequence);
    const bool same = signature == now.sound && !now.pcm.isEmpty();
    const auto preview = media::compose({folder, sequence, {{source.id, now.asset.file}}},
                                        {{source.id, now.asset.preview}}, {}, same ? &now.pcm : nullptr);
    if (preview != now.asset.preview) {
        now.sound = signature;
        now.pcm = preview->pcm;
    }
    const bool playing = now.player->playing();
    now.player->setClip(compile(sequence), preview, std::min(position, now.length - 1));
    if (playing)
        now.player->toggle();
}
void Film::setShape(const QVariantMap& values, bool save) {
    if (!shaped || editor.readOnly())
        return;
    auto next = creative::parseShape(QJsonObject::fromVariantMap(values));
    if (next.part == Span{0, shaped->asset.file.source.frames})
        next.part = {};
    try {
        validateShape(next, shaped->asset.file.source);
    } catch (const std::exception& e) {
        return editor.fail(e.what());
    }
    if (next != shaped->shape) {
        // Stay on the picture that is showing, wherever it lands after a trim or a new speed.
        auto& now = *shaped;
        const int frame = (now.first + now.player->position()) * now.shape.speed / next.speed;
        now.shape = next;
        const auto clip = shapedClip("shape", now.asset.file.source, next, shapeRate());
        showShape(std::clamp(frame - clip.picture->range.first, 0, clip.picture->range.size() - 1));
    }
    if (save && next != takeShape(shaped->id)) {
        unsavedShapes.insert(shaped->id, next);
        saveShapes();
    }
    emit shapingChanged();
}
void Film::saveShapes() {
    if (unsavedShapes.isEmpty() || editor.busy() || editor.readOnly() || !editor.editing())
        return;
    mutate([changes = std::exchange(unsavedShapes, {})](creative::Book& b, Project&) {
        for (auto it = changes.cbegin(); it != changes.cend(); ++it)
            b.shape(it.key(), it.value());
    });
}
void Film::peekShape(int frame) {
    if (shaped)
        shaped->player->previewFrom(shaped->asset.preview,
                                    std::clamp(frame, 0, shaped->asset.file.source.frames - 1));
}
void Film::sendToEdit(const QString& id, const QString& shot) {
    if (kept(id))
        return insert(id, "append");
    keepThen(id, shot, [this, id] { insert(id, "append"); });
}
} // namespace aureon::desktop
