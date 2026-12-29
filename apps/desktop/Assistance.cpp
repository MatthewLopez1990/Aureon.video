#include "Dialogue.hpp"
#include "Film.hpp"
#include "Studio.hpp"
#include "creative/ClipReports.hpp"
#include "creative/FilmPlan.hpp"
#include "media/Codec.hpp"
#include "media/Sound.hpp"
#include <QRegularExpression>
#include <QSet>
#include <QTimer>
#include <algorithm>
#include <numeric>

namespace aureon::desktop {
using namespace creative;
using media::ensure;
namespace {
QString nameOf(const ProjectView& view, const Id& id) {
    const auto& c = view.sequence.get(id);
    return QString::fromStdString(c.label.empty() ? view.library.at(c.source.id).name : c.label);
}
void accept(Book& b, const Suggestion& draft, const QString& text) {
    if (draft.kind == "shots") {
        for (const auto& shot : draft.shots)
            b.saveShot({}, shot.title, shot.prompt, shot.seconds, shot.scene);
    } else if (draft.kind == "assets") {
        for (const auto& a : draft.assets) {
            auto existing = std::ranges::find_if(b.assets, [&](const auto& v) {
                return v.name.compare(a.name, Qt::CaseInsensitive) == 0;
            });
            if (existing == b.assets.end())
                b.addAsset(a.kind, a.name, a.notes);
        }
    } else
        b.script(text.isEmpty() ? draft.text : text);
}
QList<AssetCue> assetCuesFor(const Book& book) {
    QList<AssetCue> cues;
    for (const auto& a : book.assets)
        cues.append({a.alias, a.name, a.kind, referenceTraits(a.notes).left(140)});
    return cues;
}
} // namespace
QVariantMap Film::suggestion() const {
    if (!writing)
        return {};
    QVariantList shots, assets;
    QSet<QString> seen;
    static const QRegularExpression sequence(
        R"(\b(?:cut to|cuts to|jump cut|montage|crossfade to|time jump)\b)",
        QRegularExpression::CaseInsensitiveOption);
    for (const auto& item : writing->shots) {
        const auto direction = storyBeats.value(shots.size(), item).prompt;
        const auto key = item.scene.simplified().toLower() + "\n" + direction.simplified().toLower();
        QString advice;
        if (seen.contains(key))
            advice = "Repeated action. Give this angle a different moment or reaction.";
        else if (sequence.match(direction).hasMatch())
            advice =
                "Check for multiple shots in one take. A single continuous action is easier to cut.";
        else if (direction.size() > 600)
            advice = "Long direction. Consider keeping just the action, framing and end pose.";
        seen.insert(key);
        shots.append(QVariantMap{{"scene", item.scene},
                                 {"name", item.title},
                                 {"action", item.prompt},
                                 {"direction", direction},
                                 {"advice", advice},
                                 {"seconds", item.seconds},
                                 {"refs", describeRefs(item.references)}});
    }
    for (const auto& item : writing->assets)
        assets.append(QVariantMap{{"name", item.name}, {"type", item.kind}, {"notes", item.notes}});
    int count = 0, seconds = 0;
    for (const auto& shot : writing->shots)
        seconds += shot.seconds;
    for (const auto& asset : writing->assets)
        if (std::ranges::none_of(book.assets, [&](const auto& prior) {
                return prior.name.compare(asset.name, Qt::CaseInsensitive) == 0;
            }))
            count += int(requestedViews(asset.kind, asset.notes).size());
    return {{"issue", shotIssue},
            {"durationMismatch", draftDurationMismatch},
            {"startFrameWarning", draftStartFrameWarning},
            {"aspectRatio", book.aspectRatio},
            {"images", count},
            {"seconds", seconds},
            {"kind", writing->kind},
            {"source", passage},
            {"text", writing->text},
            {"shots", shots},
            {"assets", assets}};
}
QVariantMap Film::suggestCounts(const QString& text, bool fullStory) const {
    const auto pair = suggestPlanCounts(text, fullStory);
    return {{"scenes", pair.first}, {"shots", pair.second}};
}
QVariantList Film::storySections() const {
    QVariantList list;
    const auto full = book.scriptText().trimmed();
    if (full.isEmpty())
        return list;
    list << QVariantMap{{"label", "Full story"}, {"text", full}};
    const auto sections = outlineSections(full);
    for (const auto& section : sections) {
        if (section.text == full)
            continue;
        const auto label =
            section.heading.isEmpty() ? section.text.simplified().left(76) : section.heading.left(76);
        list << QVariantMap{{"label", QString::number(list.size()) + "  ·  " + label},
                            {"text", section.text}};
    }
    return list;
}
QList<int> Film::shotLengths(const QString& model, int seconds) const {
    if (!seconds)
        seconds = targetSeconds();
    auto timing = planFilm(seconds, model, "local.study", 0, limit(), queue.exposure());
    // A free, editable shot board is still useful with a zero API allowance.
    if (!timing.issue.isEmpty())
        timing = planFilm(seconds, model, "local.study", 0, -1, {});
    return timing.clips;
}
void Film::submitDraftRequest(DraftRequest request) {
    if (request.kind == "shots") {
        request.brief.durationStep = providers::route(defaults()["motion"].toString()).durationStep();
        request.brief.aspectRatio = book.aspectRatio;
        if (textPlan())
            request.brief.assets.clear();
    }
    if (request.service == "quick" || request.service == "apple")
        return makeDraft(request);
    try {
        writingPrompt(request.kind, request.text, request.brief);
        const bool manual = request.service.startsWith("web.");
        ensure(manual || online(), "Allow connections before using this writer.");
        const auto options = writers();
        ensure(std::ranges::any_of(
                   options, [&](const auto& row) { return row.toMap()["id"] == request.service; }),
               "Add the writer in Connections first.");
        request.binding = savedPlan(request.service)["binding"].toString();
        draftRequest = std::move(request);
        emit writingReviewChanged();
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
void Film::planShots(const QString& text, const QString& service, const QString& model, int scenes,
                     int shots, int clipSeconds) {
    if (editor.busy() || !editor.editing() || editor.readOnly())
        return;
    if (!canPlanShots())
        return editor.fail("Make a picture in Assets first, or choose Skip assets to plan without it.");
    if (scenes < 1 || scenes > 24 || shots < scenes || shots > 48 || clipSeconds < 0 || clipSeconds > 30)
        return editor.fail("Choose 1–24 scenes, at least as many shots (up to 48), and 1–30 s clips.");
    const auto motionId = defaults()["motion"].toString();
    const auto& motionRoute = providers::route(motionId.isEmpty() ? QStringLiteral("local.story")
                                                                  : motionId);
    DraftRequest request{"shots", text, service, model};
    request.customPlan = true;
    request.brief = {shots,
                     0,
                     scenes,
                     clipSeconds,
                     std::max(1, motionRoute.minSeconds),
                     std::clamp(motionRoute.maxSeconds, std::max(1, motionRoute.minSeconds), 30),
                     assetCuesFor(book)};
    submitDraftRequest(std::move(request));
}
void Film::assist(const QString& kind, const QString& text, const QString& service, const QString& model,
                  int seconds) {
    if (editor.busy() || !editor.editing() || editor.readOnly())
        return;

    if (kind == "shots" && !canPlanShots())
        return editor.fail("Make a picture in Assets first, or choose Skip assets to plan without it.");
    if (kind == "edit")
        return askForEdit(text, service, model);
    if (seconds < 0 || seconds > 1800)
        return editor.fail("Choose a length of up to 30 minutes.");
    DraftRequest request{kind, text, service, model};
    request.seconds = seconds;
    if (kind == "shots") {
        const auto motionId = defaults()["motion"].toString();
        const auto& motionRoute = providers::route(motionId.isEmpty() ? QStringLiteral("local.story")
                                                                      : motionId);
        const auto clips = shotLengths(motionRoute.id, seconds);
        request.brief = {std::max(1, std::min(48, int(clips.size()))),
                         std::accumulate(clips.begin(), clips.end(), 0),
                         1,
                         0,
                         std::max(1, motionRoute.minSeconds),
                         std::clamp(motionRoute.maxSeconds, std::max(1, motionRoute.minSeconds), 30),
                         assetCuesFor(book)};
        if (service == "quick" && !clips.isEmpty())
            request.brief.clipSeconds = clips.first();
    }
    submitDraftRequest(std::move(request));
}
void Film::askForEdit(const QString& text, const QString& service, const QString& model) {
    if (!editor.ready())
        return editor.fail("Add a clip to the timeline first.");
    const auto& state = *editor.state;
    auto cut = std::make_shared<EditCut>(EditCut{state.view.sequence, state.speech});
    for (const auto& [id, file] : state.view.library)
        cut->names.emplace(id, QString::fromStdString(file.name));
    if (editor.selected())
        cut->selected = editor.active;
    cut->playhead = editor.player()->position();
    if (state.view.sequence.clips.size() <= 48) {
        const media::Work quiet;
        cut->audioNotes = formatAudioSummary(analyzeAudio(state.view.sequence, state.sources, quiet));
        cut->visualNotes = formatVisualSummary(analyzeVisuals(state.view.sequence, state.sources, quiet));
    }
    try {
        DraftRequest request{"edit", describeCut(*cut, text), service, model};
        request.request = text;
        request.cut = std::move(cut);
        submitDraftRequest(std::move(request));
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
QVariantMap Film::writingReview() const {
    if (!draftRequest)
        return {};
    const auto& r = *draftRequest;
    const bool manual = r.service.startsWith("web.");
    const auto id = manual ? r.service.mid(4) : r.service;
    const auto prompt = writingPrompt(r.kind, r.text, r.brief);
    QString title = "Ollama", app;
    for (const auto& row : subscriptions()) {
        const auto option = row.toMap();
        if (option["id"] == id) {
            title = manual ? option["name"].toString() : option["label"].toString();
            app = option["app"].toString();
        }
    }
    return {{"title", title},
            {"service", r.service},
            {"model", r.model},
            {"material", r.text},
            {"manual", manual},
            {"app", app},
            {"prompt", manual ? prompt.forBrowser() : prompt.material},
            {"kind", r.kind},
            {"instruction", prompt.instruction}};
}
void Film::discardWriting() {
    if (!draftRequest)
        return;
    draftRequest.reset();
    emit writingReviewChanged();
}
void Film::approveWriting(const QString& pasted) {
    if (!draftRequest || editor.busy() || !editor.editing() || editor.readOnly())
        return;
    const auto request = *draftRequest;
    std::optional<Suggestion> imported;
    if (request.service.startsWith("web.")) {
        try {
            imported = pastedSuggestion(request.kind, pasted, request.brief);
        } catch (const std::exception& e) {
            return editor.fail(e.what());
        }
    } else if (!online() || request.binding != savedPlan(request.service)["binding"].toString()) {
        discardWriting();
        return editor.fail("The connection changed. Review this request again.");
    }
    discardWriting();
    makeDraft(request, std::move(imported));
}
void Film::makeDraft(const DraftRequest& request, std::optional<Suggestion> pasted) {
    const auto kind = request.kind;
    const auto text = request.text;
    const auto service = request.service;
    auto revision = book.versionStamp;
    const auto fullStory = book.scriptText();
    editor.run(
        kind == "shots"    ? "Planning shots"
        : kind == "assets" ? "Finding references"
        : kind == "edit"   ? "Reading your request"
                           : "Preparing a suggestion",
        true,
        [=, this, backend = runtime,
         sources = kind == "edit" ? editor.state->sources : media::PreviewMap{}](
            Workspace&, const media::Work& work) -> Studio::Finish {
            Suggestion draft;
            if (service == "quick" && kind == "edit")
                draft.steps = readRequest(request.request, *request.cut);
            else if (service == "apple")
                draft = appleSuggestion(kind, text, work);
            else if (service == "ollama")
                draft = ollamaSuggestion(kind, text, request.model, backend->wire, work, request.brief);
            else if (service == "quick")
                draft = templateSuggestion(
                    kind, text, kind == "shots" ? request.brief : ShotBrief{0, 0, 0, 0, 1, 30, {}});
            else if (pasted)
                draft = *pasted;
            else {
                const auto prompt = writingPrompt(kind, text, request.brief);
                const auto reply =
                    backend->clients.run({service, providers::SdkAction::Write, request.binding,
                                          prompt.material, prompt.structured(), prompt.schema},
                                         backend->gate, work);
                draft = parseSuggestion(kind, reply.output, request.brief);
            }
            work.check();
            if (kind == "edit") {
                auto cut = *request.cut;
                cut.quiet = [&](const Sequence& seq, double longerThan) {
                    return pausesIn(seq, cut.speech, sources, longerThan, .12, work);
                };
                cut.levelClip = [&](const Sequence& seq, const Clip& c, double targetLufs,
                                    double& clipGainOut, std::vector<VolumeKey>& keysOut) {
                    const auto srcIt = sources.find(c.audioSource().id);
                    if (srcIt == sources.end() || !srcIt->second || !c.sound)
                        return false;
                    const int audioSpeed = c.effectiveAudioSpeed();
                    const Sample first = seq.rate.sampleAt(c.sound->range.first) * audioSpeed / 100;
                    const Sample end = seq.rate.sampleAt(c.sound->range.end) * audioSpeed / 100;
                    keysOut = media::planClipLeveling(srcIt->second->pcm, first, end, seq.rate, audioSpeed,
                                                      clipGainOut, targetLufs);
                    return true;
                };
                cut.matchColor = [&](const Sequence& seq) {
                    return matchSequenceColor(seq, sources, work);
                };
                return [this, plan = planEdit(cut, draft.steps)]() mutable {
                    if (plan.base != editor.revision() ||
                        plan.sequence != editor.state->view.sequence.id)
                        return editor.fail("The cut changed. Ask again.");
                    proposal = std::move(plan);
                    proposalTarget.clear();
                    intent = "ask";
                    adjustment = 0;
                    emit changeChanged();
                };
            }
            return [this, text, revision, fullStory, seconds = request.seconds,
                    draft = std::move(draft)]() mutable {
                writing = draft;
                passage = text;
                draftStory = fullStory;
                passageSeconds = seconds;
                scriptBase = revision;
                shotIssue.clear();
                directed.clear();
                storyBeats = draft.shots;
                if (draft.kind == "shots")
                    return retimeDraft();
                emit suggestionChanged();
            };
        });
}
void Film::retimeDraft() {
    if (!writing || writing->kind != "shots")
        return;
    try {
        const auto model = defaults()["motion"].toString();
        const auto& route = providers::route(model);
        writing->shots = bindShots(storyBeats, book, route, passage, directed, textPlan());
        shotIssue.clear();
        draftDurationMismatch = false;
        draftStartFrameWarning = false;
        if (!route.aspectRatios.contains(book.aspectRatio))
            shotIssue = QString("%1 supports %2. Change the aspect ratio or pick another model.")
                            .arg(route.name, route.aspectRatios.join(", "));
        for (const auto& shot : writing->shots) {
            if (!providers::validDuration(route, shot.seconds)) {
                draftDurationMismatch = true;
                if (shotIssue.isEmpty())
                    shotIssue = QString("%1 does not support %2 s for %3. Edit the length or choose Fit "
                                        "lengths to model.")
                                    .arg(route.name)
                                    .arg(shot.seconds)
                                    .arg(shot.title);
            }
            if (shot.prompt.size() > route.promptLimit())
                shotIssue = QString("This model accepts up to %1 characters. Save the shots first to "
                                    "shorten the direction, or choose a different model.")
                                .arg(route.promptLimit());
            if (shot.references.size() < route.minRefs)
                shotIssue = "This model needs a start image. Choose a text model or add a reference.";
            if (shot.references.size() > route.maxRefs && !route.wordsOnly())
                shotIssue = "This model cannot use all the mentioned images. Choose another model or "
                            "edit the shots first.";
            if (route.referenceMode == providers::ReferenceMode::StartFrame && !shot.references.isEmpty())
                draftStartFrameWarning = true;
        }
        emit suggestionChanged();
    } catch (const std::exception& error) {
        discardSuggestion();
        editor.fail(error.what());
    }
}
QString Film::editDraftShot(int index, const QString& title, const QString& scene, const QString& text,
                            int seconds) {
    if (!writing || writing->kind != "shots" || index < 0 || index >= storyBeats.size() || editor.busy())
        return "Reopen the shot plan and try again.";
    try {
        auto next = book;
        const auto id = next.saveShot({}, title, text, seconds, scene);
        storyBeats[index] = next.shot(id).current();
        directed.insert(index);
        retimeDraft();
        return {};
    } catch (const std::exception& e) {
        return QString::fromUtf8(e.what());
    }
}
QString Film::setDraftDirection(int index, const QString& text) {
    if (!writing || writing->kind != "shots" || index < 0 || index >= storyBeats.size() || editor.busy())
        return "Reopen the shot plan and try again.";
    auto updated = storyBeats;
    updated[index].prompt = text.trimmed();
    if (updated[index].prompt.isEmpty() || text.size() > 3500 || text.contains(QChar::Null))
        return "Enter a direction of up to 3,500 characters.";
    try {
        bindShots(updated, book, providers::route(defaults()["motion"].toString()), passage);
    } catch (const std::exception& e) {
        return QString::fromUtf8(e.what());
    }
    storyBeats = std::move(updated);
    retimeDraft();
    return {};
}
void Film::setDraftShotSeconds(int index, int seconds) {
    if (!writing || writing->kind != "shots" || index < 0 || index >= storyBeats.size() || seconds < 1 ||
        seconds > 30)
        return;
    if (storyBeats[index].seconds == seconds)
        return;
    storyBeats[index].seconds = seconds;
    retimeDraft();
}
void Film::fitDraftLengths() {
    if (!writing || writing->kind != "shots")
        return;
    const auto& route = providers::route(defaults()["motion"].toString());
    for (auto& beat : storyBeats)
        beat.seconds = fitDurationToRoute(beat.seconds, route);
    retimeDraft();
}
void Film::discardSuggestion() {
    writing.reset();
    directed.clear();
    storyBeats.clear();
    shotIssue.clear();
    draftDurationMismatch = false;
    draftStartFrameWarning = false;
    passage.clear();
    draftStory.clear();
    passageSeconds = 0;
    emit suggestionChanged();
}
void Film::acceptSuggestion(const QString& text) {
    if (!writing || editor.busy())
        return;
    if (const auto limit = promptLimit(writing->kind)) {
        try {
            const auto prompt = text.trimmed();
            ensure(!prompt.isEmpty() && prompt.size() <= limit,
                   QString("Enter up to %1 characters for this prompt.").arg(limit));
            if (writing->kind == "videoPrompt")
                ensure(
                    book.resolve(passage) == book.resolve(prompt),
                    "Keep the original @references in order. You can change them in the shot editor.");
            const auto kind = writing->kind;
            discardSuggestion();
            emit promptAccepted(kind, prompt);
        } catch (const std::exception& e) {
            editor.fail(e.what());
        }
        return;
    }
    if (scriptBase != book.versionStamp &&
        book.scriptText() != (writing->kind == "shots" ? draftStory : passage)) {
        discardSuggestion();
        return editor.fail("The story changed. Request a fresh suggestion.");
    }
    if (writing->kind == "shots" && !canPlanShots())
        return editor.fail("Make a picture in Assets first, or choose Skip assets.");
    const auto draft = *writing;
    const auto original = passage;
    mutate(
        [=](Book& b, Project&) {
            if (draft.kind != "shots")
                b.script(original);
            accept(b, draft, text);
        },
        [this, draft] {
            discardSuggestion();
            if (draft.kind == "shots") {
                emit showRoom("Shots");
                emit focusShot(book.shots.at(book.shots.size() - draft.shots.size()).id);
            } else if (draft.kind == "assets")
                emit showRoom("Assets");
            else {
                emit scriptAccepted(script());
                emit editor.notice("Scene saved. The previous version is still in History.");
            }
        });
}
QVariantMap Film::change() const {
    if (!proposal || !editor.state)
        return {};
    QStringList affected;
    for (const auto& id : proposal->affected)
        if (editor.state->view.sequence.find(id.toStdString()))
            affected.append(nameOf(editor.state->view, id.toStdString()));
    return {{"summary", proposal->summary},
            {"before", proposal->beforeLabel},
            {"after", proposal->afterLabel},
            {"changes", affected},
            {"steps", proposal->steps},
            {"skipped", proposal->skipped},
            {"action", intent},
            {"seconds", adjustment},
            {"revision", qlonglong(proposal->base)}};
}
void Film::discardChange() {
    proposal.reset();
    proposalTarget.clear();
    emit changeChanged();
}
void Film::previewChange(const QString& action, double seconds) {
    if (!editor.canTrim())
        return editor.fail("Select an unlocked clip first.");
    try {
        proposal = propose(editor.state->view.sequence, editor.active,
                           Suggestion{"edit", {}, action, {}, {}, seconds});
        proposalTarget = editor.active;
        intent = action;
        adjustment = seconds;
        emit changeChanged();
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
void Film::previewReplacement(const QString& source, int first, bool closeGap) {
    if (!editor.canTrim())
        return editor.fail("Select an unlocked picture in Edit first.");
    try {
        proposal = replacement(editor.state->view, editor.active, source.toStdString(), first, closeGap);
        proposalTarget = editor.active;
        intent = "replace";
        adjustment = 0;
        emit changeChanged();
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
namespace {
int firstDifference(const Sequence& before, const Sequence& after) {
    int first = std::max(before.length(), after.length());
    const auto visit = [&](const Sequence& from, const Sequence& other) {
        for (const auto& c : from.clips)
            if (const auto* same = other.find(c.id); !same || *same != c)
                first = std::min(first, c.lead().at);
    };
    visit(before, after);
    visit(after, before);
    return first == std::max(before.length(), after.length()) ? 0 : first;
}
} // namespace
void Film::tryChange(bool after) {
    if (!proposal || !editor.ready() || editor.busy())
        return;
    if (proposal->base != editor.revision() || proposal->sequence != editor.state->view.sequence.id)
        return editor.fail("The edit changed. Make a new proposal.");
    const auto& state = *editor.state;
    auto sequence = after ? proposal->after : state.view.sequence;
    const int moment = proposalTarget.empty() ? firstDifference(state.view.sequence, proposal->after)
                                              : sequence.get(proposalTarget).lead().at;
    auto from = std::clamp(moment - int(1.5 * sequence.rate.fps()), 0, sequence.length() - 1);
    editor.run("Preparing preview", true,
               [this, sequence, from,
                timeline = media::Timeline{state.folder, sequence, state.view.library, state.speech},
                sources = state.sources,
                engine = editor.mediaEngine()](Workspace&, const media::Work& work) mutable {
                   for (const auto& clip : sequence.clips) {
                       if (!sources.contains(clip.source.id))
                           sources[clip.source.id] =
                               engine.open(timeline.project, timeline.files.at(clip.source.id), work);
                       if (clip.soundSource && !sources.contains(clip.soundSource->id))
                           sources[clip.soundSource->id] = engine.open(
                               timeline.project, timeline.files.at(clip.soundSource->id), work);
                   }
                   const auto media = media::compose(timeline, sources, work);
                   return [this, media, sequence, from] {
                       stopComparison();
                       auto compiled = compile(sequence);
                       span = compiled.frames.size();
                       firstPlayer = std::make_unique<Transport>();
                       connect(firstPlayer.get(), &Transport::pictureChanged, this,
                               &Film::framesChanged);
                       connect(firstPlayer.get(), &Transport::moved, this, &Film::framesChanged);
                       connect(firstPlayer.get(), &Transport::stateChanged, this, &Film::framesChanged);
                       firstPlayer->setClip(compiled, media, from);
                       emit comparisonChanged();
                       firstPlayer->toggle();
                   };
               });
}
void Film::applyChange(bool duplicate) {
    if (!proposal || !editor.state || editor.busy())
        return;
    const bool asked = intent == "ask";
    if (proposal->base != editor.revision() || proposal->sequence != editor.state->view.sequence.id ||
        (!asked && (editor.active != proposalTarget || !editor.selected()))) {
        discardChange();
        return editor.fail("The timeline or selection changed. Review the edit again.");
    }
    auto edits = proposal->edits;
    auto extensions = proposal->extensions;
    const bool replace = intent == "replace";
    auto target = proposalTarget;
    discardChange();
    if (!extensions.empty()) {
        editor.run("Applying changes", true,
                   [this, edits = std::move(edits), extensions = std::move(extensions), duplicate,
                    target, engine = editor.mediaEngine(),
                    sources = editor.state->sources](Workspace& w, const media::Work& work) mutable {
                       State next = [&] {
                           if (duplicate) {
                               auto view = w.current().read();
                               const auto name = "Alternate " + std::to_string(editor.sequenceList().size());
                               return w.edit(view.command(Draft{newId(), name, std::move(edits)}), {});
                           }
                           if (!edits.empty()) {
                               auto view = w.current().read();
                               return w.edit(view.command(std::move(edits)), {});
                           }
                           return w.refresh(work);
                       }();
                       auto result =
                           Studio::extendInTurn(w, engine, std::move(next), sources, extensions, work);
                       return [this, result = std::move(result), target]() mutable {
                           result.state.focus = target;
                           editor.publish(std::move(result));
                       };
                   });
        return;
    }
    Operation operation = std::move(edits);
    if (duplicate)
        operation = Draft{newId(), "Alternate " + std::to_string(editor.sequenceList().size()),
                          std::move(std::get<Edits>(operation))};
    editor.dispatch(std::move(operation), target, replace, [this, replace] {
        if (replace)
            emit showRoom("Edit");
    });
}
QVariantMap Film::assembly() const {
    if (!plan)
        return {};
    QVariantList beats;
    int cards = 0;
    for (const auto& beat : plan->shots) {
        if (beat.take.isEmpty())
            ++cards;
        beats.append(QVariantMap{{"name", beat.name},
                                 {"placeholder", beat.take.isEmpty()},
                                 {"frames", beat.frames},
                                 {"seconds", QString::number(beat.frames / plan->rate.fps(), 'g', 5)},
                                 {"short", beat.shortened},
                                 {"old", beat.earlier},
                                 {"start", beat.first}});
    }
    return {{"shots", beats},
            {"previews", cards},
            {"winter", plan->winterAvailable},
            {"length", QString::number(plan->length / plan->rate.fps(), 'g', 5)}};
}
void Film::planAssembly(bool buildReady) {
    if (!editor.state || editor.readOnly())
        return;
    try {
        plan = creative::planAssembly(editor.state->view, book);
        if (buildReady && std::ranges::all_of(plan->shots, [](const Beat& beat) {
                return !beat.take.isEmpty() && !beat.shortened && !beat.earlier;
            }))
            return createAssembly(false);
        emit assemblyChanged();
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
void Film::discardAssembly() {
    plan.reset();
    emit assemblyChanged();
}
void Film::createAssembly(bool useWinterSample) {
    if (!plan || editor.busy() || !editor.state)
        return;
    auto copy = *plan;
    copy.illustrateWinter = useWinterSample;
    discardAssembly();
    editor.run("Building your starter cut", true,
               [this, copy, engine = editor.mediaEngine()](Workspace& w, const media::Work& work) {
                   const auto command = buildAssembly(w.current(), copy, engine, work);
                   work.check();
                   auto result = w.edit(command, {});
                   return [this, result = std::move(result)] {
                       editor.publish(result);
                       emit showRoom("Edit");
                       emit editor.notice("New cut created. Switch versions in the project bin.");
                   };
               });
}
} // namespace aureon::desktop
