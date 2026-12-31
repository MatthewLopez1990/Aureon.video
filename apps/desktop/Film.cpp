#include "Film.hpp"
#include "Studio.hpp"
#include "creative/FilmPlan.hpp"
#include "creative/ShotWords.hpp"
#include "creative/LocalProvider.hpp"
#include "creative/MotionCut.hpp"
#include "media/Codec.hpp"
#include <QDir>
#include <QFileInfo>
#include <QTimer>
#include <algorithm>

namespace aureon::desktop {
using namespace creative;
using media::ensure;
Film::Film(Studio& owner)
    : editor(owner),
      runtime(owner.paths.runtime ? owner.paths.runtime : std::make_shared<providers::Runtime>()),
      connections(owner.settings) {
    runtime->gate->store(owner.settings.value("connection/online", false).toBool());
    // Up to five images, one video model, one local render and a coalesced preview.
    producers.setMaxThreadCount(8);
    connect(this, &Film::jobsChanged, this, &Film::clipWorkChanged);
    connect(this, &Film::updated, this, &Film::clipWorkChanged);
    connect(&owner, &Studio::timelineChanged, this, &Film::clipWorkChanged);
    connect(this, &Film::updated, this, &Film::planningChanged);
    connect(this, &Film::jobsChanged, this, &Film::planningChanged);
    connect(this, &Film::connectionsChanged, this, &Film::planningChanged);
    connect(this, &Film::connectionsChanged, this, &Film::retimeDraft);
    connect(this, &Film::planningChanged, this, &Film::discardMatches);
    connect(this, &Film::suggestionChanged, this, &Film::discardMatches);
    connect(&editor, &Studio::jobsChanged, this, &Film::saveShapes);
}
Film::~Film() {
    resetTasks();
    producers.waitForDone();
}
void Film::reset(const State* state) {
    closeMotion();
    motionDrafts = state ? state->motionDrafts : QJsonArray{};
    narrator = state ? state->narration : Narration{};
    clearing = state ? state->clearing : creative::Clearing{};
    placedScore = state ? state->placedScore : QString();
    heardLines.reset();
    voiceArrived = scoreArrived = false;
    resetTasks();
    stillsWork.cancel();
    stopComparison();
    unsavedShapes.clear();
    leaveShape();
    discardReview();
    discardChange();
    discardWriting();
    discardSuggestion();
    discardAssembly();
    assetsSkipped = false;
    pendingExtension.reset();
    clipExtensions.clear();
    clipOriginRoutes.clear();
    livePreferences.clear();
    falInputs.clear();
    restoreLiveModels();
    falEndpoints.clear();
    preparedEndpoint.clear();
    book = state && state->production ? *state->production : Book{};
    queue = state && state->operations ? *state->operations : providers::Jobs{};
    folder = state ? state->folder : QString();
    emit connectionsChanged();
    emit jobsChanged();
    emit updated();
}
QUrl Film::image(const QString& digest) const {
    if (folder.isEmpty() || !validDigest(digest))
        return {};
    return QUrl::fromLocalFile(folder + "/Assets/" + digest + ".png");
}
bool Film::kept(const QString& id) const {
    return editor.state && editor.state->view.library.contains(id.toStdString());
}
QVariantList Film::assets() const {
    QVariantList rows;
    for (const auto& a : book.assets) {
        const auto views = a.views();
        int missing = 0;
        int approved = 0;
        QString poster;
        for (const auto& name : views) {
            if (!a.latest(name, false) && !a.omitted(name))
                ++missing;
            if (a.latest(name))
                ++approved;
            if (poster.isEmpty() && a.latest(name, false))
                poster = a.latest(name, false)->digest;
        }
        rows.append(QVariantMap{
            {"id", a.id},
            {"name", a.name},
            {"alias", a.alias},
            {"type", a.kind},
            {"notes", a.notes},
            {"approved", approved},
            {"needed", a.kind == "Character"
                           ? std::max(1, 3 - int(std::ranges::count_if(
                                                 viewsFor(a.kind),
                                                 [&](const QString& name) { return a.omitted(name); })))
                           : 1},
            {"missing", missing},
            {"count", int(views.size())},
            {"image", image(poster)}});
    }
    return rows;
}
QVariantList Film::views(const QString& asset) const {
    QVariantList rows;
    if (asset.isEmpty())
        return rows;
    for (const auto& a : book.assets)
        if (a.id == asset)
            for (const auto& name : a.views()) {
                auto* v = a.latest(name, false);
                auto* approved = a.latest(name);
                QVariantList history;
                for (const auto& prior : a.versions)
                    if (prior.view == name && !prior.removed)
                        history.append(QVariantMap{{"id", prior.id},
                                                   {"number", prior.number},
                                                   {"image", image(prior.digest)},
                                                   {"approved", prior.approved}});
                rows.append(QVariantMap{{"name", name},
                                        {"direction", a.directions.value(name)},
                                        {"omitted", a.omitted(name)},
                                        {"id", v ? v->id : QString()},
                                        {"number", v ? v->number : 0},
                                        {"approved", v && v->approved},
                                        {"inUse", approved ? approved->number : 0},
                                        {"image", image(v ? v->digest : QString())},
                                        {"origin", v ? v->origin : QString()},
                                        {"history", history}});
            }
    return rows;
}
QString Film::aspectRatio() const {
    return book.aspectRatio;
}
void Film::setAspectRatio(const QString& ratio) {
    try {
        const auto normalized = normalizeAspectRatio(ratio);
        if (book.aspectRatio == normalized)
            return;
        mutate([normalized](Book& b, Project&) { b.setAspectRatio(normalized); });
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}
QVariantList Film::aspectRatios() const {
    QVariantList list;
    for (const auto& spec : creative::aspectRatios())
        list.append(QVariantMap{{"id", spec.id}, {"label", spec.label}});
    return list;
}
QVariantList Film::describeRefs(const References& refs) const {
    QVariantList list;
    for (const auto& ref : refs) {
        auto& asset = book.asset(ref.asset);
        const auto& v = book.version(ref.version);
        list.append(QVariantMap{{"name", asset.name},
                                {"alias", asset.alias},
                                {"kind", asset.kind},
                                {"index", int(list.size()) + 1},
                                {"view", ref.view},
                                {"version", v.number},
                                {"id", ref.version},
                                {"image", image(ref.digest)}});
    }
    return list;
}
QVariantMap Film::resolve(const QString& prompt, const QString& routeId, bool sound) const {
    try {
        const auto pinned = book.resolve(prompt);
        const auto chosen = routeId.isEmpty() ? defaults()["motion"].toString() : routeId;
        const auto& model = providers::route(chosen.isEmpty() ? QStringLiteral("local.story") : chosen);
        const bool words = model.wordsOnly();
        providers::Request sent;
        sent.route = model.id;
        sent.prompt = words ? creative::withoutPictures(book, prompt.trimmed()) : prompt.trimmed();
        sent.references = words ? creative::References{} : pinned;
        sent.nativeAudio = sound;
        return {{"refs", describeRefs(pinned)},
                {"sent", describeRefs(sent.references)},
                {"direction", creative::wordsFor(sent, book)},
                {"aspectRatio", book.aspectRatio},
                {"referenceMode", referenceModeName(model.referenceMode)},
                {"error", QString()}};
    } catch (const std::exception& e) {
        return {{"refs", QVariantList{}}, {"error", QString::fromUtf8(e.what())}};
    }
}
QVariantList Film::refs(const QString& id) const {
    for (const auto& s : book.shots)
        if (s.id == id)
            return describeRefs(s.current().references);
    return {};
}
QVariantList Film::shots() const {
    QVariantList list;
    for (const auto& shot : book.shots) {
        if (shot.archived)
            continue;
        const auto& rev = shot.current();
        auto poster = !shot.choice.isEmpty()     ? book.take(shot.choice).poster
                      : rev.references.isEmpty() ? QString()
                                                 : rev.references.first().digest;
        list.append(QVariantMap{{"id", shot.id},
                                {"number", shot.number()},
                                {"name", rev.title},
                                {"scene", rev.scene},
                                {"prompt", rev.prompt},
                                {"seconds", rev.seconds},
                                {"choice", shot.choice},
                                {"outdated", book.outdated(shot)},
                                {"refs", describeRefs(rev.references)},
                                {"image", image(poster)}});
    }
    return list;
}
QVariantList Film::takes() const {
    QVariantList list;
    for (auto i = book.takes.crbegin(); i != book.takes.crend(); ++i) {
        const auto& t = *i;
        if (t.removed || providers::forFilm(t.route)) // Narration and scores are kept in their own places.
            continue;
        bool old = t.late;
        if (!t.shot.isEmpty()) {
            const auto& s = book.shot(t.shot);
            old = old || s.archived || s.number() != t.revision || book.outdated(s);
        }
        list.append(QVariantMap{{"id", t.id},
                                {"name", t.label},
                                {"shot", t.shot},
                                {"revision", t.revision},
                                {"late", old},
                                {"cancelled", t.cancelled},
                                {"sample", t.sample},
                                {"imported", t.route == "import"},
                                {"sound", t.sound},
                                {"frames", t.frames},
                                {"prompt", t.prompt},
                                {"refs", describeRefs(t.references)},
                                {"image", image(t.poster)},
                                {"route", t.route},
                                {"operation", t.operation},
                                {"shaped", t.shape != creative::Shape{}},
                                {"timed", t.shape.timed()},
                                {"kept", kept(t.id)}});
    }
    return list;
}
void Film::mutate(Mutation change, std::function<void()> after) {
    if (!editor.editing() || editor.busy() || editor.readOnly())
        return;
    editor.run(
        {}, false,
        [this, change = std::move(change), after = std::move(after),
         next = book](Workspace& workspace, const media::Work&) mutable {
            change(next, workspace.current());
            next.store(workspace.current());
            return [this, next = std::move(next), after]() mutable {
                book = std::move(next);
                emit updated();
                if (after)
                    after();
            };
        },
        false);
}
void Film::storeScript(const QString& text) {
    if (text == book.scriptText())
        return;
    mutate([text](Book& b, Project&) { b.draft(text); });
}
void Film::restoreScript(const QString& text) {
    if (text == book.scriptText())
        return;
    mutate([text](Book& b, Project&) { b.script(text); });
}
void Film::addAsset(const QString& kind, const QString& name, const QString& notes) {
    mutate([=](Book& b, Project&) { b.addAsset(kind, name, notes); },
           [this] { emit focusAsset(book.assets.last().id); });
}
void Film::editAsset(const QString& id, const QString& name, const QString& notes) {
    if (imagePending(id))
        return editor.fail(
            "A view is pending. Edit another view, or wait to change the shared details.");
    mutate([id, name, notes](Book& next, Project&) { next.describeAsset(id, name, notes); },
           [this, id] { emit focusAsset(id); });
}
QVariantList Film::shotHistory(const QString& id) const {
    QVariantList versions;
    for (const auto& card : book.shots)
        if (card.id == id) {
            for (int version = card.number(); version > 0; --version) {
                const auto& item = card.history.at(version - 1);
                versions.append(QVariantMap{{"number", version},
                                            {"title", item.title},
                                            {"scene", item.scene},
                                            {"seconds", item.seconds},
                                            {"text", item.prompt},
                                            {"refs", describeRefs(item.references)}});
            }
        }
    return versions;
}
void Film::restoreShot(const QString& id, int version) {
    mutate([id, version](Book& next, Project&) { next.restoreShot(id, version); },
           [this, id] {
               emit focusShot(id);
               emit editor.notice("Restored as a new shot version. Your cut is unchanged.");
           });
}
void Film::importView(const QString& asset, const QString& view, const QUrl& location) {
    if (imagePending(asset, view))
        return editor.fail("A request for this view is still pending. Check Jobs first.");
    mutate([asset, view, file = editor.localPath(location)](Book& b, Project& p) {
        auto hash = storeReference(p.folder(), loadPicture(file));
        b.offer(asset, view, hash, "Imported");
    });
}
void Film::approveView(const QString& id) {
    mutate([id](Book& b, Project& p) {
        auto& v = b.version(id);
        ensure(media::hashFile(referencePath(p.folder(), v.digest), {}) == v.digest.toStdString(),
               "The reference changed. Import it again.");
        b.approve(id);
    });
}
void Film::removeView(const QString& version) {
    mutate([version](Book& b, Project&) { b.removeView(version); },
           [this] { emit editor.notice("Image removed. Earlier edits keep their original frames."); });
}
void Film::removeTake(const QString& id) {
    if (!videoWorking())
        mutate([id](Book& b, Project&) { b.removeTake(id); },
               [this] { emit editor.notice("Removed from Takes. Your bin and edits are unchanged."); });
}
void Film::variant(const QString& id, const QString& title, const QString& prompt, bool lock) {
    mutate(
        [=](Book& b, Project&) {
            const auto source = b.shot(id).current();
            auto direction = prompt.trimmed();
            if (lock) {
                auto references = b.resolve(direction);
                if (references.isEmpty()) {
                    for (const auto& pin : source.references)
                        direction += "\n@" + b.asset(pin.asset).alias + "." + pin.view.toLower();
                    references = b.resolve(direction);
                }
                ensure(references == source.references,
                       "Keep the same approved @name.view references, or unlock the variant.");
            }
            b.saveShot({}, title, direction, source.seconds, source.scene);
        },
        [this] { emit focusShot(book.shots.last().id); });
}
void Film::gapShot(const QString& prompt, int seconds, const QString& model) {
    const auto issue = shotIssueFor(model, prompt, seconds);
    if (!issue.isEmpty())
        return editor.fail(issue);
    mutate([=](Book& b, Project&) { b.saveShot({}, "Gap take", prompt, seconds, {}); },
           [this, model] {
               const auto id = book.shots.last().id;
               emit focusShot(id);
               planMotion(id, model, {}, int(book.takes.size() + 1), false);
           });
}
void Film::storeShot(const QString& id, const QString& name, const QString& prompt, int seconds,
                     const QString& scene) {
    mutate([=](Book& b, Project&) { b.saveShot(id, name, prompt, seconds, scene); },
           [this, id] { emit focusShot(id.isEmpty() ? book.shots.last().id : id); });
}
void Film::setShotSeconds(const QString& id, int seconds) {
    mutate(
        [id, seconds](Book& b, Project&) {
            const auto& rev = b.shot(id).current();
            b.saveShot(id, rev.title, rev.prompt, seconds, rev.scene);
        },
        [this, id] { emit focusShot(id); });
}
void Film::archive(const QString& id) {
    mutate([id](Book& b, Project&) { b.archive(id); });
}
void Film::moveShot(const QString& id, int delta) {
    mutate([=](Book& b, Project&) { b.reorder(id, delta); });
}

void Film::importTake(const QString& shot, const QUrl& location) {
    if (!editor.editing() || editor.readOnly() || editor.busy())
        return;
    editor.run("Importing a take", true,
               [this, id = shot, source = editor.localPath(location), engine = editor.mediaEngine(),
                next = book](Workspace& w, const media::Work& work) mutable {
                   auto take = importFootage(w.current().folder(), next.shot(id), engine, source, work);
                   ensure(next.attach(take), "Could not attach this take.");
                   work.check();
                   next.store(w.current());
                   return [this, key = take.id, next = std::move(next)]() mutable {
                       book = std::move(next);
                       emit updated();
                       emit takeReady(key);
                       emit editor.notice("Take imported. Choose Keep when you’re ready.");
                   };
               });
}
void Film::keep(const QString& id, const QString& shotId) {
    keepThen(id, shotId, [this] { emit editor.notice("Kept in the project bin"); });
}
void Film::keepThen(const QString& id, const QString& shotId, std::function<void()> after) {
    if (!editor.editing() || editor.busy() || editor.readOnly())
        return;
    editor.run("Keeping take", true,
               [this, next = book, id, shotId, after = std::move(after)](Workspace& w, const media::Work& work) mutable {
                   auto& item = next.take(id);
                   if (!item.sound && !shotId.isEmpty())
                       next.choose(shotId, id);
                   auto state = w.keep(item, next, work);
                   ++next.versionStamp;
                   return [this, next = std::move(next), state = std::move(state), after] {
                       book = next;
                       editor.publish(state);
                       emit updated();
                       after();
                   };
               });
}
void Film::insert(const QString& id, const QString& mode, int length) {
    if (!kept(id))
        return editor.fail("Keep the take in the bin before inserting it.");
    if (mode != "scenes")
        return editor.placeWithResult(id, mode, 0, length, [this] { emit inserted(); });
    try {
        const auto& take = book.take(id);
        const auto& request = queue.at(take.operation).request;
        ensure(!take.removed && request.route == "local.canvas" && take.route == request.route,
               "Choose a Motion Studio video with its original recipe.");
        const auto pictures = int(request.references.size());
        const auto recipe = request.model.isEmpty() ? directMotion(request.prompt, pictures)
                                                    : readMotion(request.model.toUtf8(), pictures);
        const auto& view = editor.state->view;
        const auto& seq = view.sequence;
        const auto& source = view.library.at(id.toStdString()).source;
        const auto clip = shapedClip(fresh().toStdString(), source, takeShape(id), seq.rateFor(source),
                                     seq.length(), 0, -1);
        editor.dispatch(motionCut(seq, clip, recipe), clip.id, true, [this] { emit inserted(); });
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}

void Film::compare(const QString& a, const QString& b) {
    if (!editor.editing() || editor.busy())
        return;
    editor.run(
        "Opening preview", true,
        [this, a, b, copy = book, engine = editor.mediaEngine()](Workspace& w, const media::Work& work) {
            auto view = w.current().read();
            auto load = [&](const QString& id) {
                auto found = view.library.find(id.toStdString());
                if (found != view.library.end())
                    return media::Asset{found->second,
                                        engine.open(w.current().folder(), found->second, work)};
                return materialize(w.current().folder(), copy.take(id), engine, work);
            };
            auto first = load(a);
            std::optional<media::Asset> second;
            if (!b.isEmpty())
                second = load(b);
            return [this, first, second] {
                stopComparison();
                const auto& source = first.file.source;
                audioOnly = source.audioOnly;
                span = source.frames;
                leftRate = source.rate;
                firstPlayer = std::make_unique<Transport>();
                if (second) {
                    auto other = second->file.source;
                    rightRate = other.rate;
                    span = std::min(span, other.available(source.rate));
                    secondPlayer = std::make_unique<Transport>();
                    secondPlayer->setClip({"compare-b", 0, other, {0, other.frames}}, second->preview);
                    connect(secondPlayer.get(), &Transport::pictureChanged, this, &Film::framesChanged);
                }
                connect(firstPlayer.get(), &Transport::pictureChanged, this, &Film::framesChanged);
                connect(firstPlayer.get(), &Transport::stateChanged, this, &Film::framesChanged);
                connect(firstPlayer.get(), &Transport::moved, this, [this] {
                    if (secondPlayer)
                        secondPlayer->seek(int(rightRate.frameAt(leftRate.sampleAt(compareAt()))));
                    emit framesChanged();
                });
                firstPlayer->setClip({"compare-a", 0, source, {0, span}}, first.preview);
                emit comparisonChanged();
            };
        });
}
void Film::seek(int frame) {
    if (firstPlayer)
        firstPlayer->seek(frame);
}
void Film::toggleCompare() {
    if (firstPlayer)
        firstPlayer->toggle();
}
void Film::stopComparison() {
    firstPlayer.reset();
    secondPlayer.reset();
    audioOnly = false;
    span = 0;
    emit comparisonChanged();
}
} // namespace aureon::desktop
