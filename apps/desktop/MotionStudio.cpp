#include "Film.hpp"
#include "Studio.hpp"
#include "creative/LocalProvider.hpp"
#include "creative/MotionRecipe.hpp"
#include "media/Codec.hpp"
#include <QFile>
#include <QJsonDocument>
#include <algorithm>
#include <utility>

namespace aureon::desktop {
using namespace creative;
using media::ensure;
namespace {
constexpr int motionFps = 24;
int frameCount(int seconds) {
    ensure(seconds >= 1 && seconds <= 30, "Choose a duration from 1 to 30 seconds.");
    return seconds * motionFps;
}
QVariantList rows(const MotionRecipe& recipe) {
    return QJsonDocument::fromJson(motionJson(recipe)).object()["beats"].toArray().toVariantList();
}
QVariantMap issue(const std::exception& e) {
    return {{"issue", QString::fromUtf8(e.what())}};
}
struct Design {
    QString name, brief;
    MotionRecipe recipe;
    int seconds, seed;
};
Design checked(const QVariantMap& design, const Book& book, const References& pins,
               bool rendering = true) {
    const auto name = design["name"].toString().trimmed();
    const auto text = design["brief"].toString().trimmed();
    ensure(!name.isEmpty() && name.size() <= 100, "Give the shot a name of up to 100 characters.");
    ensure((!rendering || !text.isEmpty()) && text.size() <= 3500,
           "Write a direction of up to 3,500 characters.");
    if (rendering)
        ensure(book.resolve(text) == pins,
               "The pictures changed. Refresh pictures to review the current images.");
    auto recipe = readMotion(design["json"].toString().toUtf8(), int(pins.size()));
    const int seconds = design["seconds"].toInt();
    frameCount(seconds);
    bool ok = false;
    const int seed = design["seed"].toInt(&ok);
    ensure(ok && seed >= 0, "Choose a non-negative seed.");
    return {name, text, recipe, seconds, seed};
}
} // namespace

void Film::closeMotion() {
    ++motionSession;
    motionNext.reset();
    motionReview.reset();
    motionPins.clear();
    motionPhotos.clear();
}
namespace {
QJsonArray shelved(const QJsonArray& previous, const Design& spec, const References& pictures,
                   const QString& shape) {
    QJsonObject item{{"name", spec.name},
                     {"brief", spec.brief},
                     {"seconds", spec.seconds},
                     {"seed", spec.seed},
                     {"shape", shape},
                     {"refs", pins(pictures)},
                     {"recipe", QJsonDocument::fromJson(motionJson(spec.recipe)).object()}};
    QJsonArray result;
    for (auto entry : previous) {
        auto compare = entry.toObject();
        compare.remove("id");
        if (compare != item && result.size() < 11)
            result.append(entry);
    }
    item.insert("id", fresh());
    result.prepend(item);
    return result;
}
Document draftDocument(Project& project, const QJsonArray& drafts) {
    auto doc = project.document("motion-drafts");
    doc.body = QJsonDocument(drafts).toJson(QJsonDocument::Compact).toStdString();
    return doc;
}
// A pin is identified by version. When an approval changes, keep the corresponding asset/view
// in the same beat and tell the filmmaker that this is now a different picture.
void remap(MotionRecipe& recipe, const References& old, const References& current) {
    for (auto& beat : recipe) {
        if (!beat.picture)
            continue;
        const auto& wanted = old.at(beat.picture - 1);
        const auto next = std::ranges::find_if(current, [&](const Reference& pin) {
            return pin.version == wanted.version ||
                   (pin.asset == wanted.asset && pin.view == wanted.view);
        });
        beat.picture = next == current.end() ? 0 : int(next - current.begin()) + 1;
    }
}
} // namespace
QVariantList Film::motionHistory() const {
    QVariantList rows;
    for (const auto& item : motionDrafts) {
        const auto doc = item.toObject();
        if (doc["id"].isString() && doc["recipe"].isObject())
            rows.append(QVariantMap{{"draft", true},
                                    {"id", doc["id"].toString()},
                                    {"name", doc["name"].toString()},
                                    {"seconds", doc["seconds"].toInt()},
                                    {"status", "Draft"}});
        if (rows.size() >= 12)
            break;
    }
    int recent = 0;
    for (auto it = queue.entries.crbegin(); it != queue.entries.crend() && recent < 12; ++it) {
        const auto& q = it->request;
        if (q.route != "local.canvas" || q.shot.isEmpty())
            continue;
        const auto* take = findTake(it->id);
        if (take && take->removed)
            continue;
        rows.append(QVariantMap{{"draft", false},
                                {"id", it->id},
                                {"name", q.title},
                                {"seconds", q.seconds},
                                {"status", providers::statusLabel(it->phase)}});
        ++recent;
    }
    return rows;
}
void Film::saveMotionDraft(const QVariantMap& design, const QString& resume) {
    if (!editor.editing() || editor.readOnly() || editor.busy())
        return;
    try {
        auto draft = design;
        if (draft["name"].toString().trimmed().isEmpty())
            draft["name"] = "Untitled motion";
        const auto spec = checked(draft, book, motionPins, false);
        const auto list = shelved(motionDrafts, spec, motionPins, book.aspectRatio);
        editor.run(
            {}, false,
            [this, list, resume](Workspace& w, const media::Work&) {
                auto& project = w.current();
                project.put({draftDocument(project, list)});
                return [this, list, resume] {
                    // Wait for a durable save before replacing the sheet. Look up the selected
                    // draft before eviction in case it was the last item on a full shelf.
                    if (!resume.isEmpty())
                        emit motionRestored(recoverMotion(resume));
                    motionDrafts = list;
                    emit motionHistoryChanged();
                    emit editor.notice("Motion draft saved in this project");
                };
            },
            false);
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}
QVariantMap Film::recoverMotion(const QString& id) {
    try {
        if (id == "new:motion")
            return loadMotion({}, "Untitled motion", 6, 1, {}, {}, false);
        if (id == "example:night-shift") {
            QFile recipe(":/motion/night-shift.json");
            ensure(recipe.open(QIODevice::ReadOnly), "The Night Shift example is unavailable.");
            auto plan = loadMotion("Neon city at night, lower third “02:17” “AFTER HOURS” → "
                                   "looping ribbons of light → reverse orbit “NIGHT SHIFT”",
                                   "Night Shift", 8, 19, recipe.readAll(), {}, false);
            if (book.aspectRatio != "9:16")
                plan["notice"] =
                    "Night Shift was designed for 9:16. Previewing it in your project’s frame shape.";
            return plan;
        }
        if (id == "example:first-light") {
            QFile recipe(":/motion/first-light.json");
            ensure(recipe.open(QIODevice::ReadOnly), "The First Light example is unavailable.");
            return loadMotion("Sunrise over a ridge “FIRST LIGHT” → Sunset ocean → Neon city → "
                              "Northern lights → Planet orbit → silk ribbon “Aureon.video”",
                              "First Light", 12, 7, recipe.readAll(), {}, false);
        }
        for (const auto& entry : motionDrafts) {
            const auto doc = entry.toObject();
            if (id.isEmpty() || doc["id"].toString() != id)
                continue;
            auto result =
                loadMotion(doc["brief"].toString(), doc["name"].toString(), doc["seconds"].toInt(),
                           doc["seed"].toInt(-1),
                           QJsonDocument(doc["recipe"].toObject()).toJson(QJsonDocument::Compact),
                           readPins(doc["refs"].toArray()), true);
            if (doc["shape"].toString() != book.aspectRatio)
                result["notice"] = "Using the current project shape. Check the framing.";
            return result;
        }
        const auto& request = queue.at(id).request;
        ensure(request.route == "local.canvas", "Choose a Motion Studio design.");
        const auto& shot = book.shot(request.shot);
        ensure(request.revision > 0 && request.revision <= shot.number(),
               "This shot version is unavailable.");
        const auto& version = shot.history.at(request.revision - 1);
        auto result = loadMotion(version.prompt, version.title, request.seconds, request.seed,
                                 request.model.toUtf8(), request.references, true);
        if (request.effectiveAspectRatio() != book.aspectRatio)
            result["notice"] = "Using the current project shape. Check the framing.";
        return result;
    } catch (const std::exception& e) {
        return issue(e);
    }
}
QVariantMap Film::motionPlan(const QString& brief, const QString& takeId) {
    try {
        if (!takeId.isEmpty()) {
            const auto& take = book.take(takeId);
            ensure(!take.removed && take.route == "local.canvas", "Select a Motion Studio take.");
            return recoverMotion(take.operation);
        }
        return loadMotion(brief.trimmed(), {}, 5, 1, {}, {}, false);
    } catch (const std::exception& e) {
        return issue(e);
    }
}
QVariantMap Film::updateMotionPictures(const QString& brief, const QString& json) {
    try {
        const auto before = motionPins;
        return loadMotion(brief.trimmed(), {}, 5, 1, json.toUtf8(), before, false);
    } catch (const std::exception& e) {
        return issue(e);
    }
}
QVariantMap Film::loadMotion(const QString& text, const QString& title, int seconds, int seed,
                             const QByteArray& json, const References& previous, bool recover) {
    ensure(editor.editing(), "Open a project first.");
    ensure(text.size() <= 3500 && title.size() <= 100 && seed >= 0,
           "Check the motion name, direction and seed.");
    frameCount(seconds);
    QString changed;
    References current;
    try {
        current = book.resolve(text);
        ensure(current.size() <= 6, "Use up to six approved pictures in Motion Studio.");
    } catch (const std::exception&) {
        if (!recover)
            throw;
        current.clear();
        changed = "Some references are unavailable. Edit the @mentions, then refresh pictures.";
    }
    auto recipe = json.isEmpty() ? directMotion(text, int(current.size()))
                                 : readMotion(json, int(previous.size()));
    if (!json.isEmpty() && previous != current) {
        remap(recipe, previous, current);
        if (changed.isEmpty())
            changed = "The approved pictures changed. Review the picture for each beat.";
    }
    if (current != motionPins) {
        ++motionSession;
        motionNext.reset();
        motionPins = current;
        motionPhotos.clear();
    }
    motionReview.reset();
    return {{"name", title},    {"brief", text},         {"seconds", seconds},
            {"seed", seed},     {"beats", rows(recipe)}, {"pictures", describeRefs(current)},
            {"notice", changed}};
}
QVariantMap Film::readMotionPlan(const QString& json, int seconds) const {
    try {
        const auto recipe = readMotion(json.toUtf8(), int(motionPins.size()));
        QVariantList times;
        for (int frame : motionBoundaries(recipe, frameCount(seconds)))
            times << frame;
        return {{"beats", rows(recipe)}, {"boundaries", times}};
    } catch (const std::exception& e) {
        return issue(e);
    }
}
// Keep one frame in flight and one destination, even when a high-resolution mouse sends
// hundreds of scrub events a second. Worker threads only see a snapshot of the design.
void Film::requestMotionFrame(const QString& json, int frame, int seconds, int seed) {
    motionNext = FrameRequest{json, frame, seconds, seed};
    paintMotion();
}
void Film::paintMotion() {
    if (motionPainting || !motionNext)
        return;
    auto request = std::exchange(motionNext, {});
    const auto size = aspectSpec(book.aspectRatio).frame720.scaled(560, 350, Qt::KeepAspectRatio);
    motionPainting = true;
    producers.start([this, draft = std::move(*request), photos = motionPhotos, pins = motionPins,
                     root = folder, epoch = motionSession, size]() mutable {
        QImage image;
        QString error;
        try {
            if (photos.size() != pins.size())
                photos = motionPictures(root, pins, {});
            auto recipe = readMotion(draft.json.toUtf8(), int(photos.size()));
            image =
                motionFrame(recipe, photos, draft.frame, frameCount(draft.seconds), draft.seed, size);
        } catch (const std::exception& e) {
            error = QString::fromUtf8(e.what());
        }
        QMetaObject::invokeMethod(this, [this, epoch, draft, error, photos = std::move(photos),
                                         image = std::move(image)] {
            motionPainting = false;
            if (epoch == motionSession)
                motionPhotos = photos;
            // Playing may have moved ahead. A late frame is useful only for the same design.
            const bool superseded =
                motionNext && (motionNext->json != draft.json || motionNext->seconds != draft.seconds ||
                               motionNext->seed != draft.seed);
            if (epoch == motionSession && !superseded) {
                if (error.isEmpty())
                    emit motionPreviewReady(draft.frame, image);
                else
                    emit motionPreviewFailed(error);
            }
            paintMotion();
        });
    });
}
QVariantMap Film::motionWriterReview(const QString& service, const QString& brief, int seconds,
                                     const QString& json) {
    motionReview.reset();
    try {
        ensure(editor.editing() && !editor.readOnly() && online(),
               "Enable online connections to use a writer.");
        const auto account = savedPlan(service);
        ensure(!account.isEmpty(), "Connect Codex or Claude Code in Connections first.");
        frameCount(seconds);
        ensure(!brief.trimmed().isEmpty() && brief.size() <= 3500,
               "Write a direction of up to 3,500 characters.");
        QJsonArray labels;
        for (const auto& pin : motionPins) {
            const auto& asset = book.asset(pin.asset);
            labels.append("@" + asset.alias + "." + pin.view.toLower());
        }
        QJsonObject material{{"brief", brief},
                             {"pictureOrder", labels},
                             {"seconds", seconds},
                             {"shape", book.aspectRatio},
                             {"availablePictures", int(motionPins.size())}};
        if (!json.isEmpty()) {
            const auto plan = readMotion(json.toUtf8(), int(motionPins.size()));
            material["previous"] = QJsonDocument::fromJson(motionJson(plan)).object();
        }
        const auto body = QString::fromUtf8(QJsonDocument(material).toJson(QJsonDocument::Compact));
        ensure(body.size() <= 7500, "Shorten the direction or send it without the previous design.");
        motionReview = MotionReview{fresh(), service, account["binding"].toString(), body};
        return {{"token", motionReview->token}, {"account", account["label"]}, {"material", body}};
    } catch (const std::exception& e) {
        return issue(e);
    }
}
void Film::approveMotionWriter(const QString& token) {
    if (editor.busy())
        return;
    const auto review = std::exchange(motionReview, {});
    if (!review || review->token != token || !editor.editing() || editor.readOnly() || !online() ||
        savedPlan(review->service)["binding"].toString() != review->binding)
        return editor.fail("Review the current writer and the direction again before sending.");
    editor.run("Designing motion", true,
               [this, backend = runtime, request = *review,
                pictures = int(motionPins.size())](Workspace&, const media::Work& work) {
                   const auto response = backend->clients.run(
                       {request.service, providers::SdkAction::Write, request.binding, request.material,
                        motionInstruction(), motionSchema(pictures)},
                       backend->gate, work);
                   work.check();
                   auto beats = rows(readMotion(response.output, pictures));
                   return [this, beats] { emit motionProposed(beats); };
               });
}
void Film::renderMotion(const QVariantMap& design) {
    try {
        const auto spec = checked(design, book, motionPins);
        auto next = book;
        auto id = design["shot"].toString();
        if (id.isEmpty())
            id = next.saveShot({}, spec.name, spec.brief, spec.seconds);
        else {
            const auto& shot = next.shot(id);
            const auto& detail = shot.current();
            ensure(shot.number() == design["version"].toInt() && detail.title == spec.name &&
                       detail.prompt == spec.brief && detail.seconds == spec.seconds &&
                       detail.references == motionPins,
                   "This direction changed. Open it again or make a separate shot.");
        }
        auto request = providers::motion(next.shot(id), "local.canvas", spec.seed, next.aspectRatio);
        request.model = QString::fromUtf8(motionJson(spec.recipe));
        enqueue(std::move(next), {request}, design["shot"].toString().isEmpty(), [this, id] {
            emit motionSaved();
            emit showRoom("Shots");
            emit focusShot(id);
        });
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}
namespace {
struct StartFrame {
    int frame;
    QString shot;
};
QList<StartFrame> frameChoices(const Design& spec, int frame, bool everyBeat) {
    const int total = frameCount(spec.seconds);
    ensure(frame >= 0 && frame < total, "Select a frame inside this take.");
    if (!everyBeat)
        return {{frame, spec.name.left(84) + " · continuation"}};
    const auto cuts = motionBoundaries(spec.recipe, total);
    QList<StartFrame> result;
    for (int i = 0; i < spec.recipe.size(); ++i) {
        auto scene = spec.recipe.at(i).scene;
        scene[0] = scene[0].toUpper();
        const auto name = spec.name.left(80) + " · " + QString::number(i + 1) + " " + scene;
        result.append({(cuts[i] + cuts[i + 1]) / 2, name});
    }
    return result;
}
QString startShot(Book& book, const QString& folder, const StartFrame& choice, const QImage& image,
                  const QString& direction, int seconds, const QString& scene) {
    const auto digest = storeReference(folder, image);
    const auto name =
        uniqueAssetName(book, choice.shot.left(60) + " frame " + QString::number(choice.frame));
    const auto asset = book.addAsset("Set", name, "Opening frame from Motion Studio");
    book.approve(book.offer(asset, "Wide", digest, "Motion Studio"));
    const auto prompt = "@" + book.asset(asset).alias + ".wide " + direction;
    return book.saveShot({}, choice.shot, prompt, seconds, scene);
}
} // namespace
void Film::motionStartFrames(const QVariantMap& design, const QVariantMap& options) {
    if (!editor.editing() || editor.readOnly() || editor.busy())
        return;
    try {
        auto spec = checked(design, book, motionPins);
        const auto direction = options["direction"].toString().trimmed();
        ensure(!direction.isEmpty() && direction.size() <= 3400 && book.resolve(direction).isEmpty(),
               "Describe the movement in words. The selected image is attached automatically.");
        const auto seconds = options["seconds"].toInt();
        frameCount(seconds);
        const bool all = options["everyBeat"].toBool();
        const auto choices = frameChoices(spec, options.value("frame", -1).toInt(), all);
        const auto drafts = shelved(motionDrafts, spec, motionPins, book.aspectRatio);
        // Only the references lose their lettering. The authored titles stay in the design.
        if (options["omitTitles"].toBool())
            for (auto& beat : spec.recipe) {
                beat.headline.clear();
                beat.detail.clear();
            }
        editor.run(
            all ? "Preparing start frames" : "Preparing start frame", true,
            [this, spec, choices, all, seconds, direction, drafts, refs = motionPins,
             next = book](Workspace& worker, const media::Work& work) mutable {
                auto& project = worker.current();
                const auto root = project.folder();
                const auto pictures = motionPictures(root, refs, work);
                const auto size = aspectSpec(next.aspectRatio).frame720;
                QString first;
                int done = 0;
                for (const auto& choice : choices) {
                    work.check();
                    const auto rendered = motionFrame(spec.recipe, pictures, choice.frame,
                                                      frameCount(spec.seconds), spec.seed, size);
                    work.check();
                    const auto id = startShot(next, root, choice, rendered, direction, seconds,
                                              all ? spec.name : QString{});
                    if (first.isEmpty())
                        first = id;
                    if (work.progress)
                        work.progress(++done * 100 / int(choices.size()));
                }
                work.check();
                project.put({next.document(), draftDocument(project, drafts)});
                ++next.versionStamp;
                return [this, next = std::move(next), first, drafts, count = choices.size()]() mutable {
                    book = std::move(next);
                    motionDrafts = drafts;
                    emit updated();
                    emit motionHistoryChanged();
                    emit motionSaved();
                    emit showRoom("Shots");
                    emit focusShot(first);
                    emit editor.notice(count == 1
                                           ? QString("Frame saved. Choose a start-image model and "
                                                     "review the shot before generating.")
                                           : QString("%1 shots prepared. Review the direction, model "
                                                     "and price for each shot before generating.")
                                                 .arg(count));
                };
            });
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}
} // namespace aureon::desktop
