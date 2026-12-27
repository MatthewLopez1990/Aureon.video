#include "Film.hpp"
#include "Studio.hpp"
#include "creative/LocalProvider.hpp"
#include "creative/ShotFix.hpp"
#include "media/Codec.hpp"
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <cmath>

namespace aureon::desktop {
using namespace providers;
using creative::footageOf;
using creative::ShotAdvice;
using media::ensure;
using media::Glitch;
using media::GlitchKind;
using media::Work;
namespace {
const QString smoothed = QStringLiteral("smoothed"); // Ends the name of a repaired file.
QString kindName(GlitchKind kind) {
    return kind == GlitchKind::StepBack ? "back" : kind == GlitchKind::Repeat ? "held" : "flash";
}
QString methodName(ShotAdvice::Way way) {
    switch (way) {
    case ShotAdvice::Way::Smooth:
        return "smooth";
    case ShotAdvice::Way::Edit:
        return "edit";
    case ShotAdvice::Way::Remake:
        return "remake";
    case ShotAdvice::Way::Leave:
        return "leave";
    }
    return {};
}
// Frames count from the start of the shot, so they stay valid when the clip moves.
QVariantList listed(const QList<Glitch>& glitches, const Clip& clip, Rate project, int origin) {
    QVariantList rows;
    for (const auto& glitch : glitches) {
        const int at = creative::timelineFrame(clip, project, origin + glitch.first);
        rows << QVariantMap{{"kind", kindName(glitch.kind)},
                            {"first", glitch.first},
                            {"count", glitch.count},
                            {"at", at},
                            {"text", creative::describe(glitch)},
                            {"time", QString::fromStdString(project.timecode(at))}};
    }
    return rows;
}
QList<Glitch> readList(const QVariantList& rows) {
    QList<Glitch> glitches;
    for (const auto& value : rows) {
        const auto row = value.toMap();
        const auto kind = row["kind"].toString();
        glitches.append({kind == "back"   ? GlitchKind::StepBack
                         : kind == "held" ? GlitchKind::Repeat
                                          : GlitchKind::Flash,
                         row["first"].toInt(), row["count"].toInt()});
    }
    return glitches;
}
// Whole seconds, except that 72 frames at 23.976 fps still count as three.
int billedSeconds(Span span, Rate rate) {
    return std::max(1, int(std::ceil(span.size() / rate.fps() - .02)));
}
// Room for the captions that name reference pictures.
constexpr int captionRoom = 260;
// Write a repaired copy beside the original and show it in the clip's place, as one undoable edit.
const QString shotChanged = QStringLiteral(
    "This shot has changed since its new version was made. Use Undo to return to it, or find the new "
    "version in Generation history.");
using Repair = std::function<void(const QString& source, const MediaFile& file,
                                  const creative::Footage& footage, const QString& destination)>;
State swapPicture(Workspace& w, const media::Engine& engine, const State& before, const Id& clipId,
                  const QString& note, const Work& work, const Repair& repair) {
    const auto& seq = before.view.sequence;
    const auto& clip = seq.get(clipId);
    const auto footage = footageOf(clip, seq.rate);
    const auto& file = before.view.library.at(clip.source.id);
    const auto folder = w.current().folder();
    QTemporaryDir stage;
    ensure(stage.isValid(), "Cannot stage the repaired shot.");
    // Name the new file after its shot, so several repairs stay easy to tell apart in the bin.
    auto name = clipName(clip, before.view.library).remove(QRegularExpression("[/:\\x00-\\x1f]")).left(80);
    if (name.endsWith(" - " + note))
        name.chop(note.size() + 3);
    const auto destination = stage.filePath(name + " - " + note + ".mov");
    repair(engine.sourcePath(folder, file), file, footage, destination);
    work.check();
    auto asset = engine.ingest(folder, destination, Origin::Copy, {}, Work{work.cancelled, {}});
    ensure(asset.file.source.frames == footage.written.size(),
           "The repaired shot has a different length. Your cut was not changed.");
    auto fixed = creative::withPicture(clip, asset.file.source, footage);
    fixed.label = clipName(clip, before.view.library).toStdString();
    auto command = w.current().read().command(Edits{Replace{fixed}});
    command.incoming = {asset.file};
    work.check();
    auto next = w.edit(command, {});
    next.focus = clipId;
    return next;
}
} // namespace

QString clipName(const Clip& clip, const Library& library) {
    if (!clip.label.empty())
        return QString::fromStdString(clip.label);
    const auto file = library.find(clip.source.id);
    return file == library.end() ? "Shot"
                                 : QFileInfo(QString::fromStdString(file->second.name)).completeBaseName();
}

void Studio::inspectShot(const QString& clipId) {
    inspection.cancel();
    if (!ready())
        return;
    const auto* found = state->view.sequence.find(clipId.toStdString());
    if (!found || !found->picture)
        return;
    const auto picture = preview(QString::fromStdString(found->source.id));
    if (!picture)
        return;
    inspection = {};
    inspectors.start([this, work = inspection, clip = *found, project = rate(), picture] {
        QVariantMap report{{"clipId", QString::fromStdString(clip.id)},
                           {"source", QString::fromStdString(clip.source.id)}};
        try {
            const auto shown = footageOf(clip, project).shown;
            auto glitches = creative::scanMotion(*picture, shown, work);
            for (auto& glitch : glitches)
                glitch.first -= shown.first;
            report["glitches"] = listed(glitches, clip, project, shown.first);
        } catch (const std::exception& e) {
            report["issue"] = QString::fromUtf8(e.what());
        }
        QMetaObject::invokeMethod(this, [this, work, report] {
            if (!work.cancelled->load())
                emit shotInspected(report);
        });
    });
}

void Studio::smoothShot(const QString& clipId, const QVariantList& frames) {
    const auto id = clipId.toStdString();
    if (!ready() || readOnly() || busy())
        return;
    const auto* clip = state->view.sequence.find(id);
    if (!clip || !clip->picture || frames.isEmpty())
        return fail("Select a shot and the frames to smooth.");
    const int count = int(frames.size());
    run("Smoothing the motion", true,
        [this, id, count, glitches = readList(frames), before = *state,
         engine = mediaEngine()](Workspace& w, const Work& work) mutable {
            auto next = swapPicture(w, engine, before, id, smoothed, work,
                                    [&](const QString& source, const MediaFile& file,
                                        const creative::Footage& footage, const QString& destination) {
                                        for (auto& glitch : glitches)
                                            glitch.first += footage.shown.first;
                                        media::repairMotion(source, file, footage.shown,
                                                            footage.written, glitches, destination,
                                                            work);
                                    });
            return [this, next = std::move(next), count]() mutable {
                publish(std::move(next));
                emit notice(QString("Motion smoothed in %1 place%2. Length and sound are unchanged.")
                                .arg(count)
                                .arg(count == 1 ? "" : "s"));
            };
        });
}

void Studio::applyShotEdit(const QString& takeId) {
    if (!ready() || readOnly() || busy())
        return;
    const auto edit = production->shotEdit(takeId);
    if (!edit)
        return fail("This take was not made from a shot on your timeline.");
    if (edit->sequence != sequenceId())
        return fail("Open the cut this shot belongs to, then use its new version.");
    const auto id = edit->clip.toStdString();
    if (edit->remake)
        return placeRemake(id, edit->source, takeId);
    const auto* clip = state->view.sequence.find(id);
    if (!clip || !clip->picture || QString::fromStdString(clip->source.id) != edit->source)
        return fail(shotChanged);
    const auto shown = footageOf(*clip, rate()).shown;
    if (edit->edited.first >= shown.end || edit->edited.end <= shown.first)
        return fail("The edited part was trimmed away. Lengthen the shot to show it again.");
    run("Placing the new version", true,
        [this, id, edited = edit->edited, take = production->takeFile(takeId), before = *state,
         engine = mediaEngine()](Workspace& w, const Work& work) {
            auto next = swapPicture(w, engine, before, id, "AI edit", work,
                                    [&](const QString& source, const MediaFile& file,
                                        const creative::Footage& footage, const QString& destination) {
                                        media::applyEditedFootage(source, file, footage.shown,
                                                                  footage.written, edited, take,
                                                                  destination, work);
                                    });
            return [this, next = std::move(next)]() mutable {
                publish(std::move(next));
                emit notice("The new version is in your shot. Undo brings the earlier one back.");
            };
        });
}

// The shot may have been split since. The new take covers every piece of it.
void Studio::placeRemake(const Id& id, const QString& source, const QString& takeId) {
    const auto& seq = state->view.sequence;
    const auto* clip = seq.find(id);
    if (!clip || !clip->picture || QString::fromStdString(clip->source.id) != source)
        return fail(shotChanged);
    run("Placing the new version", true,
        [this, id, take = *production->findTake(takeId), before = *state,
         engine = mediaEngine()](Workspace& w, const Work& work) {
            const auto name = clipName(before.view.sequence.get(id), before.view.library);
            auto command = w.current().read().command(Edits{});
            const auto known = before.view.library.find(take.id.toStdString());
            const auto file = known != before.view.library.end()
                                  ? known->second
                                  : creative::materialize(w.current().folder(), take, engine, work).file;
            auto edits = creative::remakeShot(before.view.sequence, id, file.source);
            auto& whole = std::get<Replace>(edits.back()).value;
            whole.label = name.toStdString();
            command.operation = std::move(edits);
            if (known == before.view.library.end())
                command.incoming = {file};
            work.check();
            auto next = w.edit(command, {});
            next.focus = whole.id;
            return [this, next = std::move(next)]() mutable {
                publish(std::move(next));
                emit notice("The new version is in your cut. Undo brings the earlier one back.");
            };
        });
}

QVariantList Film::editModels() const {
    QVariantList rows;
    for (const auto& r : editCatalog())
        if (available(r))
            rows.append(modelRow(r));
    return rows;
}

// The part of the source a model will see. A model with a minimum length borrows nearby frames.
Span Film::editSpan(const Clip& clip, int first, int end, const Route& r) const {
    const auto rate = editor.rate();
    const auto footage = footageOf(clip, rate);
    const auto& part = *clip.picture;
    const int from = std::clamp(first, part.at, part.end() - 1);
    const int to = std::clamp(end, from + 1, part.end());
    Span span{clip.frameAt(part.sourceFrame(from), rate), clip.frameAt(part.sourceFrame(to - 1), rate) + 1};
    const double fps = clip.source.rate.fps();
    const int least = int(std::ceil(r.minSeconds * fps - .001)), most = int(r.maxSeconds * fps);
    if (span.size() < least) {
        const int extra = least - span.size();
        span.first = std::max(footage.written.first, span.first - extra / 2);
        span.end = std::min(footage.written.end, span.first + least);
        span.first = std::max(footage.written.first, span.end - least);
    }
    ensure(span.size() >= least, QString("%1 needs at least %2 seconds of footage. Choose another model.")
                                     .arg(r.name)
                                     .arg(r.minSeconds));
    ensure(span.size() <= most, QString("%1 changes up to %2 seconds at a time. Choose a shorter range.")
                                    .arg(r.name)
                                    .arg(r.maxSeconds));
    return span;
}
QVariantMap Film::estimateShotEdit(const QString& clipId, int first, int end, const QString& model) const {
    try {
        const auto* clip =
            editor.ready() ? editor.state->view.sequence.find(clipId.toStdString()) : nullptr;
        ensure(clip && clip->picture, "Select a shot with a picture.");
        const auto span = editSpan(*clip, first, end, route(model));
        const int seconds = billedSeconds(span, clip->source.rate);
        auto result = estimate(model, 1, seconds);
        result["seconds"] = seconds;
        return result;
    } catch (const std::exception& e) {
        return {{"issue", QString::fromUtf8(e.what())}};
    }
}
void Film::planShotEdit(const QString& clipId, int first, int end, const QString& model,
                        const QString& direction, const QString& detail) {
    if (!editor.ready() || editor.readOnly() || editor.busy())
        return;
    try {
        const auto* clip = editor.state->view.sequence.find(clipId.toStdString());
        ensure(clip && clip->picture, "Select a shot with a picture.");
        const auto& r = route(model);
        ensure(r.referenceMode == ReferenceMode::VideoEdit, "Choose a model that edits video.");
        ensure(!working(), "One take is still being made. You can keep editing while it finishes.");
        const auto span = editSpan(*clip, first, end, r);
        const auto& file = editor.state->view.library.at(clip->source.id);
        Request request;
        request.route = model;
        request.title = (clipName(*clip, editor.state->view.library) + " · new version").left(180);
        request.prompt = creative::shotOrder({direction, detail, creative::ShotOrder::Edit}, r.promptLimit());
        request.seconds = billedSeconds(span, clip->source.rate);
        request.seed = int(book.takes.size()) + 1;
        const QJsonObject target{{"clip", clipId},
                                 {"sequence", editor.sequenceId()},
                                 {"source", QString::fromStdString(clip->source.id)},
                                 {"first", span.first},
                                 {"end", span.end}};
        editor.run("Preparing the shot", true,
                   [this, request, target, span, file, project = folder,
                    source = editor.mediaEngine().sourcePath(folder, file),
                    side = model.endsWith("-hd") ? 1080 : 720](Workspace&, const Work& work) mutable {
                       QTemporaryDir stage;
                       ensure(stage.isValid(), "Cannot stage this shot.");
                       const auto excerpt = stage.filePath("shot.mp4");
                       media::writeExcerpt(source, file, span, side, excerpt, work);
                       const auto digest = QString::fromStdString(media::hashFile(excerpt, work));
                       const auto kept = project + "/Assets/" + digest + ".mp4";
                       ensure(QDir().mkpath(project + "/Assets"), "Cannot prepare this shot.");
                       if (!QFileInfo::exists(kept))
                           media::publish(excerpt, kept);
                       auto details = target;
                       details["video"] = digest;
                       request.model = QJsonDocument(details).toJson(QJsonDocument::Compact);
                       return [this, request] {
                           try {
                               showRequest(request);
                           } catch (const std::exception& e) {
                               editor.fail(QString::fromUtf8(e.what()));
                           }
                       };
                   });
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}

bool Film::changesOpening(const QString& direction) const {
    return creative::changesOpening(direction);
}
QVariantList Film::remakeModels(bool newOpening) const {
    const auto mode = newOpening ? ReferenceMode::References : ReferenceMode::StartFrame;
    QVariantList rows;
    for (const auto& r : catalog())
        if (r.api() && r.task == Task::Motion && r.referenceMode == mode && available(r))
            rows.append(modelRow(r));
    return rows;
}
QString Film::preferredRemake(const QString& clipId, bool newOpening) const {
    const auto rows = remakeModels(newOpening);
    const auto pref = preferredExtensionModel(clipId, 0, true);
    QString best;
    int rating = -1;
    for (const auto& value : rows) {
        const auto row = value.toMap();
        if (pref["matched"].toBool() && row["id"] == pref["routeId"])
            return row["id"].toString();
        if (const int elo = row["elo"].toInt(); elo > rating) {
            rating = elo;
            best = row["id"].toString();
        }
    }
    return best;
}
// The takes a shot came from: its own, then one that extended it. An extended or repaired shot is a
// new file, so its name leads back to them.
QList<creative::Take> Film::shotTakes(const Clip& clip) const {
    const auto name = clipName(clip, editor.state->view.library);
    const auto& digest = editor.state->view.library.at(clip.source.id).digest;
    QList<creative::Take> takes;
    for (const auto& label : {name, name + " · ext"}) {
        const auto take = std::ranges::find_if(book.takes, [&](const creative::Take& t) {
            return !t.sound && !t.removed && !t.route.isEmpty() && t.route != "import" &&
                   (t.label == label || (label == name && t.digest.toStdString() == digest));
        });
        if (take != book.takes.end())
            takes << *take;
    }
    return takes;
}
QStringList Film::shotPrompts(const Clip& clip) const {
    QStringList prompts;
    for (const auto& take : shotTakes(clip))
        if (const auto text = creative::describedBy(take.prompt); !text.isEmpty())
            prompts << text;
    return prompts;
}
QString Film::shotStory(const QString& clipId) const {
    const auto* clip = editor.ready() ? editor.state->view.sequence.find(clipId.toStdString()) : nullptr;
    if (!clip || !clip->picture)
        return {};
    // What was asked of an edit says little about the shot it changed.
    for (const auto& take : shotTakes(*clip))
        if (!offered(take.route) || route(take.route).referenceMode != ReferenceMode::VideoEdit)
            return shotPrompts(*clip).value(0);
    return {};
}
// The shortest length a model offers that covers what a shot needs.
int Film::coveringSeconds(const Route& r, int needed) {
    const int step = std::max(1, r.durationStep()), least = std::max(1, r.minSeconds);
    needed = std::max(least, needed);
    const int seconds = least + (needed - least + step - 1) / step * step;
    ensure(seconds <= r.maxSeconds,
           QString("%1 makes up to %2 seconds and this shot needs %3. Choose another model or split the shot.")
               .arg(r.name)
               .arg(r.maxSeconds)
               .arg(needed));
    return seconds;
}
int Film::remakeSeconds(const Clip& clip, const Route& r) const {
    const auto pieces = creative::wholeShot(editor.state->view.sequence, clip.id);
    return coveringSeconds(r, billedSeconds({pieces.front().picture->at, pieces.back().picture->end()},
                                            editor.rate()));
}
QVariantMap Film::estimateRemake(const QString& clipId, const QString& model) const {
    try {
        const auto* clip =
            editor.ready() ? editor.state->view.sequence.find(clipId.toStdString()) : nullptr;
        ensure(clip && clip->picture, "Select a shot with a picture.");
        const int seconds = remakeSeconds(*clip, route(model));
        auto result = estimate(model, 1, seconds);
        result["seconds"] = seconds;
        return result;
    } catch (const std::exception& e) {
        return {{"issue", QString::fromUtf8(e.what())}};
    }
}
void Film::planRemake(const QString& clipId, const QString& model, const QString& direction,
                      const QString& story) {
    if (!editor.ready() || editor.readOnly() || editor.busy())
        return;
    try {
        const auto& seq = editor.state->view.sequence;
        const auto* clip = seq.find(clipId.toStdString());
        ensure(clip && clip->picture, "Select a shot with a picture.");
        const auto& r = route(model);
        const bool newOpening = r.referenceMode == ReferenceMode::References;
        ensure(r.api() && r.task == Task::Motion && (newOpening || r.referenceMode == ReferenceMode::StartFrame),
               "Choose a model that starts from a picture.");
        const auto order = creative::shotOrder(
            {direction, story, newOpening ? creative::ShotOrder::NewOpening : creative::ShotOrder::SameOpening},
            r.promptLimit() - captionRoom);
        ensure(!working(), "One take is still being made. You can keep editing while it finishes.");
        const auto first = creative::wholeShot(seq, clip->id).front();
        const auto preview = editor.preview(QString::fromStdString(first.source.id));
        ensure(preview != nullptr, "Preview unavailable for this shot.");
        const auto opening = fitEdgeFrame(preview->frame(first.frameAt(first.picture->range.first, seq.rate)));
        ensure(!opening.isNull(), "Could not read the first frame of this shot.");
        const auto name = clipName(*clip, editor.state->view.library);
        const QJsonObject target{{"clip", clipId},
                                 {"sequence", editor.sequenceId()},
                                 {"source", QString::fromStdString(clip->source.id)},
                                 {"first", first.frameAt(first.picture->range.first, seq.rate)},
                                 {"end", clip->source.frames},
                                 {"remake", true}};
        const int seconds = remakeSeconds(*clip, r);
        const auto aspect = r.aspectRatios.contains(book.aspectRatio) ? book.aspectRatio : r.aspectRatios.first();
        mutate(
            [name, seconds, text = order,
             digest = creative::storeReference(folder, opening)](creative::Book& next, Project&) {
                const auto asset = next.addAsset("Set", uniqueAssetName(next, name + " start"),
                                                 "First frame of a shot made again");
                next.approve(next.offer(asset, "Wide", digest, "Timeline"));
                next.saveShot({}, name + " · new take", text + "\n@" + next.asset(asset).alias + ".wide",
                              seconds, {});
            },
            [this, model, aspect, target] {
                try {
                    auto request = motion(book.shots.last(), model, int(book.takes.size()) + 1, aspect);
                    request.model = QJsonDocument(target).toJson(QJsonDocument::Compact);
                    showRequest(request);
                } catch (const std::exception& e) {
                    editor.fail(QString::fromUtf8(e.what()));
                }
            });
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}

const creative::Take* Film::findTake(const QString& id) const {
    const auto take = std::ranges::find(book.takes, id, &creative::Take::id);
    return take == book.takes.end() ? nullptr : &*take;
}
std::optional<Film::ShotEdit> Film::shotEdit(const QString& takeId) const {
    const auto* take = findTake(takeId);
    if (!take)
        return {};
    const auto job = std::ranges::find(queue.entries, take->operation, &Job::id);
    return job == queue.entries.end() ? std::nullopt : shotTarget(job->request);
}
// The timeline shot a request was made for. Its place is saved with the request.
std::optional<Film::ShotEdit> Film::shotTarget(const Request& request) {
    const auto target = QJsonDocument::fromJson(request.model.toUtf8()).object();
    ShotEdit edit{target["clip"].toString(), target["sequence"].toString(), target["source"].toString(),
                  {target["first"].toInt(-1), target["end"].toInt(-1)},
                  target["remake"].toBool()};
    if (edit.clip.isEmpty() || edit.source.isEmpty() || edit.edited.first < 0 || edit.edited.size() <= 0)
        return {};
    return edit;
}
QVariantMap Film::shotEditInfo(const creative::Take& take) const {
    const auto edit = shotEdit(take.id);
    if (!edit || take.removed)
        return {};
    return {{"takeId", take.id},   {"clipId", edit->clip},      {"sequenceId", edit->sequence},
            {"name", take.label},  {"prompt", take.prompt},     {"poster", image(take.poster)},
            {"source", edit->source},  {"remake", edit->remake}};
}
QVariantList Film::shotEdits(const QString& clipId) const {
    QVariantList rows;
    if (!editor.ready())
        return rows;
    const auto* clip = editor.state->view.sequence.find(clipId.toStdString());
    if (!clip)
        return rows;
    for (auto take = book.takes.crbegin(); take != book.takes.crend(); ++take) {
        const auto info = shotEditInfo(*take);
        if (info["clipId"] == clipId && info["source"] == QString::fromStdString(clip->source.id))
            rows << info;
    }
    return rows;
}

void Film::askAboutShot(const QString& clipId, const QString& text, const QVariantList& suspects) {
    const auto wanted = text.trimmed();
    if (!editor.ready() || !mayConsult(wanted))
        return;
    const auto& seq = editor.state->view.sequence;
    const auto* clip = seq.find(clipId.toStdString());
    const auto picture =
        clip && clip->picture ? editor.preview(QString::fromStdString(clip->source.id)) : nullptr;
    if (!picture)
        return editor.fail("Select a shot with a picture.");
    const auto shown = footageOf(*clip, seq.rate).shown;
    const auto& part = *clip->picture;
    const int playhead = std::clamp(editor.transport.position(), part.at, part.end() - 1);
    creative::ShotQuestion question{wanted, shown.size(),
                                    clip->frameAt(part.sourceFrame(playhead), seq.rate) - shown.first,
                                    clip->source.rate.fps(), readList(suspects),
                                    shotPrompts(*clip).join("\n\n").left(6000)};
    for (const auto& piece : creative::wholeShot(seq, clip->id))
        question.speeds << piece.speed;
    question.repaired = QFileInfo(QString::fromStdString(
                                      editor.state->view.library.at(clip->source.id).name))
                            .completeBaseName()
                            .endsWith(" - " + smoothed);
    consult(question, [picture, shown](Workspace&, const Work&) { return std::pair{picture, shown}; },
            [this, clip = *clip, project = seq.rate, shown](const ShotAdvice& advice) {
                const auto at = [&](int frame) {
                    return creative::timelineFrame(clip, project, shown.first + frame);
                };
                QVariantMap result{{"clipId", QString::fromStdString(clip.id)},
                                   {"source", QString::fromStdString(clip.source.id)},
                                   {"method", methodName(advice.way)},
                                   {"note", advice.note},
                                   {"prompt", advice.prompt},
                                   {"newOpening", advice.newOpening},
                                   {"glitches", listed(advice.remove, clip, project, shown.first)}};
                if (advice.way == ShotAdvice::Way::Edit) {
                    result["from"] = at(advice.range.first);
                    result["to"] = at(advice.range.end - 1) + 1;
                }
                emit shotAdvised(result);
            });
}
// Show frames of a shot to ChatGPT and read which way of changing it can do what was asked.
void Film::consult(creative::ShotQuestion question, OpenFootage open,
                   std::function<void(const ShotAdvice&)> answer) {
    editor.run("ChatGPT is looking at the shot", true,
               [question = std::move(question), open = std::move(open), answer = std::move(answer),
                binding = savedPlan("chatgpt")["binding"].toString(),
                backend = runtime](Workspace& w, const Work& work) mutable -> Studio::Finish {
                   const auto [picture, shown] = open(w, work);
                   question.frames = shown.size();
                   auto pages = creative::shotPictures(*picture, shown, question, work);
                   if (work.progress)
                       work.progress(35);
                   SdkRequest request{"chatgpt",
                                      SdkAction::Write,
                                      binding,
                                      creative::shotMaterial(question),
                                      creative::shotInstructions(),
                                      creative::shotSchema(),
                                      pages.takeFirst(),
                                      "gpt-6.3-astra"};
                   request.extraSheets = std::move(pages);
                   const auto advice = creative::parseAdvice(
                       backend->clients.run(request, backend->gate, work).output, question);
                   work.check();
                   return [answer, advice] { answer(advice); };
               });
}
bool Film::mayConsult(const QString& wanted) {
    if (!editor.ready() && !editor.editing())
        return false;
    if (editor.busy())
        return false;
    if (!online() || savedPlan("chatgpt")["binding"].toString().isEmpty())
        editor.fail("Enable online connections and connect ChatGPT in Connections first.");
    else if (wanted.size() > 2000)
        editor.fail("Describe what looks wrong in up to 2,000 characters.");
    else
        return true;
    return false;
}
} // namespace aureon::desktop
