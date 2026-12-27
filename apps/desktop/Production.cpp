#include "Film.hpp"
#include "Studio.hpp"
#include "creative/FilmPlan.hpp"
#include "media/Codec.hpp"
#include <QSet>
#include <algorithm>

namespace aureon::desktop {
using namespace providers;
using namespace creative;
using media::ensure;

int Film::targetSeconds() const {
    return std::clamp(editor.settings.value("duration/" + budgetKey(), 15).toInt(), 1, 1800);
}
void Film::setTargetSeconds(int seconds) {
    if (!editor.editing() || editor.readOnly() || seconds < 1 || seconds > 1800 ||
        targetSeconds() == seconds)
        return;
    editor.settings.setValue("duration/" + budgetKey(), seconds);
    retimeDraft();
    emit planningChanged();
}
bool Film::textPlan() const {
    return editor.editing() && editor.settings.value("textPlan/" + budgetKey(), false).toBool();
}
void Film::setTextPlan(bool enabled) {
    if (!editor.editing() || editor.readOnly())
        return;
    editor.settings.setValue("textPlan/" + budgetKey(), enabled);
    retimeDraft();
    emit planningChanged();
}
QString Film::detachPictures(const QString& text, const QString& alias) const {
    return withoutPictures(book, text, alias);
}
bool Film::canPlanShots() const {
    return textPlan() || assetsSkipped || book.hasPictures() ||
           (editor.editing() && !route(defaults()["motion"].toString()).maxRefs);
}
void Film::skipAssets() {
    if (!editor.editing() || editor.readOnly())
        return;
    assetsSkipped = true;
    emit planningChanged();
}
QStringList Film::viewNames(const QString& kind, const QString& notes, const QString& existing) const {
    if (kind.isEmpty())
        return {};
    try {
        if (existing.isEmpty())
            return requestedViews(kind, notes);
        auto asset = book.asset(existing);
        asset.notes = notes;
        auto names = asset.views();
        names.removeIf([&](const QString& name) { return asset.omitted(name); });
        return names;
    } catch (const std::exception&) {
        return {};
    }
}

QVariantMap Film::estimate(const QString& model, int count, int seconds, bool sound) const {
    if (count < 1 || count > 2500 || seconds < 0 || seconds > 75000 || model.isEmpty())
        return {};
    if (model.startsWith("web."))
        return {{"price", "Create in your app"},
                {"manual", true},
                {"issue", "Use the copy and import option for this app."}};
    try {
        const auto& r = route(model);
        Request req;
        req.route = model;
        req.seconds = seconds;
        req.nativeAudio = sound;
        const auto unit = quote(req);
        const auto total = unit < 0 ? -1 : r.unit == "second" ? unit : unit * count;
        const auto exposure = queue.exposure();
        QString issue = queue.issue;
        const auto needed = exposure.settled + exposure.reserved + total;
        const auto cap = limit();
        const bool unknown = total < 0 || exposure.unknown;
        const bool blocked = r.api() && cap >= 0 && (unknown || needed > cap);
        // Round the complete reservation up to whole cents. Never increase a user's limit silently.
        const auto cents = std::max<Money>(25, (needed + 9999) / 10000);
        const double suggested = blocked && !unknown && cents <= 10000000 ? cents / 100. : 0.;
        if (!available(r))
            issue = "Check your connection first.";
        else if (blocked)
            issue = unknown    ? "Price unknown. Choose a priced model or a free preview."
                    : cap == 0 ? "Free only. Set a project limit or switch to a local model."
                               : "Over the project limit. Change the budget or model.";
        if (r.remote() && issue.isEmpty())
            bindAccount(req);
        return {{"price", r.subscription() ? QString("Plan usage") : amount(total)},
                {"issue", issue},
                {"budgetBlocked", blocked},
                {"suggestedLimit", suggested},
                {"api", r.api()},
                {"image", r.task == Task::Image},
                {"model", r.name},
                {"provider", serviceName(r.service)},
                {"remote", r.remote()},
                {"unknown", total < 0},
                {"account", req.account},
                {"count", count},
                {"cost", total}};
    } catch (const std::exception& e) {
        return {{"issue", QString::fromUtf8(e.what())}};
    }
}
QVariantMap Film::forecast() const {
    if (!editor.editing())
        return {};
    const auto models = defaults();
    const auto motion = models["motion"].toString();
    const auto image = models["image"].toString();
    const bool manual = image.startsWith("web.");
    int count = 0;
    QSet<QString> pendingViews;
    for (const auto& job : queue.entries)
        if (!terminal(job.phase) && !job.request.asset.isEmpty())
            pendingViews.insert(job.request.asset + "/" + job.request.view);
    for (const auto& asset : book.assets)
        for (const auto& name : asset.views())
            if (!asset.latest(name, false) && !asset.omitted(name) &&
                !pendingViews.contains(asset.id + "/" + name))
                ++count;
    try {
        if (textPlan() || !route(motion).maxRefs)
            count = 0;
        const auto preview = planFilm(targetSeconds(), motion, manual ? "local.study" : image, count,
                                      limit(), queue.exposure());
        const auto& model = route(motion);
        return {{"seconds", preview.seconds},
                {"count", int(preview.clips.size())},
                {"price", preview.issue.isEmpty() ? amount(preview.total()) : QString()},
                {"video", amount(preview.video)},
                {"images", count},
                {"imagePrice", manual                     ? QString("External")
                               : image == "chatgpt.image" ? QString("Plan usage")
                                                          : amount(preview.images)},
                {"unit", model.unitCost > 0 ? amount(model.unitCost) + " / " + model.unit
                                            : amount(model.unitCost)},
                {"issue", preview.issue},
                {"aspectRatio", book.aspectRatio},
                {"referenceMode", referenceModeName(model.referenceMode)},
                {"model", model.name}};
    } catch (const std::exception& error) {
        return {{"issue", QString::fromUtf8(error.what())}};
    }
}

QString Film::pictureCue(const QString& id, const QString& direction) const {
    try {
        return shotCue(book.asset(id), route("local.story"), direction);
    } catch (const std::exception&) {
        return {};
    }
}
QString Film::referenceForShot(const QString& id, const QString& direction) const {
    try {
        const auto model = defaults()["motion"].toString();
        return shotCue(book.asset(id), route(model), direction);
    } catch (const std::exception&) {
        return {};
    }
}
Request Film::imageRequest(const Asset& asset, const QString& view, const QString& model) const {
    ensure(route(model).task == Task::Image, "Choose an image model.");
    const bool matchFilm = asset.kind == "Set" || asset.kind == "Style" || view == "Wide";
    const QString imgRatio = matchFilm ? book.aspectRatio : QStringLiteral("1:1");
    Request req;
    req.route = model;
    req.asset = asset.id;
    req.view = view;
    req.style = asset.kind;
    req.title = asset.name + " • " + view;
    req.aspectRatio = imgRatio == "16:9" ? QString() : imgRatio;
    req.prompt = referencePrompt(asset, view, matchFilm ? book.aspectRatio : QString());
    req.seed = int(asset.versions.size()) + 1;
    if (falInputs.contains(model) && route(model).minRefs) {
        const auto* source = asset.latest(view);
        if (!source)
            source = asset.latest(asset.views().first());
        if (source)
            req.references.append({asset.id, source->id, source->view, source->digest});
    }
    if (model == "local.playground") {
        const auto base = asset.views().first();
        const auto* guide = asset.latest(base);
        if (view != base && guide)
            req.references.append({asset.id, guide->id, guide->view, guide->digest});
    }
    return req;
}

bool Film::imagePending(const QString& id, const QString& view) const {
    return !id.isEmpty() && std::ranges::any_of(queue.entries, [&](const Job& job) {
        return !terminal(job.phase) && job.request.asset == id &&
               (view.isEmpty() || view == job.request.view);
    });
}

void Film::createReference(const QString& kind, const QString& name, const QString& notes,
                           const QString& model, const QString& existing) {
    try {
        auto next = book;
        ensure(!imagePending(existing),
               "A view is pending. Edit another view, or wait to change the shared details.");
        const auto id = existing.isEmpty() ? next.addAsset(kind, name, notes) : existing;
        if (!existing.isEmpty())
            next.describeAsset(existing, name, notes);
        const auto& asset = next.asset(id);
        QList<Request> requests;
        for (const auto& view : viewNames(kind, notes, existing))
            requests << imageRequest(asset, view, model);
        enqueue(std::move(next), requests, true, [this, id] { emit focusAsset(id); });
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
void Film::directView(const QString& id, const QString& view, const QString& details,
                      const QString& model, bool matchFront) {
    try {
        ensure(!imagePending(id, view), "This view is pending. You can still edit the other views.");
        if (model.isEmpty()) {
            mutate([id, view, details](Book& next, Project&) { next.directView(id, view, details); },
                   [this, id] { emit focusAsset(id); });
            return;
        }
        auto next = book;
        next.directView(id, view, details);
        const auto& asset = next.asset(id);
        auto request = imageRequest(asset, view, model);
        if (matchFront) {
            const auto* front = asset.latest("Front");
            ensure(model == "chatgpt.image" && front && view != "Front",
                   "Choose an approved front view to match this character.");
            request.references = {{id, front->id, front->view, front->digest}};
        }
        enqueue(std::move(next), {request}, true, [this, id] { emit focusAsset(id); });
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
void Film::generateAllImages(const QString& model) {
    try {
        QList<Request> requests;
        for (const auto& asset : book.assets)
            for (const auto& name : asset.views()) {
                if (!imagePending(asset.id, name) && !asset.latest(name, false) && !asset.omitted(name))
                    requests << imageRequest(asset, name, model);
            }
        enqueue(book, requests, false);
    } catch (const std::exception& error) {
        editor.fail(error.what());
    }
}
void Film::generateViews(const QString& id, const QString& model, const QString& view) {
    try {
        const auto& asset = book.asset(id);
        QList<Request> requests;
        for (const auto& name : asset.views()) {
            if (view != name && (asset.omitted(name) || imagePending(id, name)))
                continue;
            if (view == name || view == "*" || (view.isEmpty() && !asset.latest(name, false)))
                requests << imageRequest(asset, name, model);
        }
        ensure(!requests.isEmpty() || !imagePending(id),
               "These views are already pending. Check Jobs before trying again.");
        enqueue(book, requests, false);
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
// A model that works from words can still make a shot that has pictures. The names stay in the
// direction, the pictures stay on the saved shot, and only this request goes without them.
Request Film::shotRequest(const Book& from, const Shot& card, const QString& model, int seed) const {
    auto q = motion(card, model, seed, from.aspectRatio);
    if (route(model).wordsOnly() && !q.references.isEmpty()) {
        q.prompt = withoutPictures(from, q.prompt);
        q.references.clear();
    }
    return q;
}
QString Film::shotIssueFor(const QString& model, const QString& prompt, int seconds) const {
    if (model.isEmpty() || prompt.trimmed().isEmpty())
        return {};
    try {
        Request q;
        const auto& r = route(model);
        q.route = model;
        q.prompt = prompt.trimmed();
        q.seconds = seconds;
        q.aspectRatio = book.aspectRatio == "16:9" ? QString() : book.aspectRatio;
        q.references = book.resolve(prompt);
        if (r.wordsOnly() && !q.references.isEmpty()) {
            q.prompt = withoutPictures(book, q.prompt);
            q.references.clear();
        }
        bindAccount(q);
        if (r.remote() && !q.references.isEmpty())
            q.prompt = expand(q.prompt, book, q.references, r);
        return conflict(q);
    } catch (const std::exception& e) {
        return QString::fromUtf8(e.what());
    }
}
void Film::createShotVideo(const QString& shot, const QString& name, const QString& prompt, int seconds,
                           const QString& model, const QString& scene, bool sound) {
    try {
        ensure(route(model).task == Task::Motion, "Choose a video model.");
        auto next = book;
        const auto id = next.saveShot(shot, name, prompt, seconds, scene);
        auto request = shotRequest(next, next.shot(id), model, int(next.takes.size()) + 1);
        request.nativeAudio = sound;
        enqueue(std::move(next), {request}, true, [this, id] { emit focusShot(id); });
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
QStringList Film::videoTargets(const QString& shot) const {
    QStringList ids;
    for (const auto& card : book.shots) {
        if (card.archived || (!shot.isEmpty() && card.id != shot))
            continue;
        if (shot.isEmpty() && std::ranges::any_of(book.takes, [&](const Take& take) {
                return take.shot == card.id && take.revision == card.number() && !take.removed &&
                       !take.cancelled && !take.late && !take.sound;
            }))
            continue;
        ids << card.id;
    }
    return ids;
}
void Film::generateVideos(const QString& model, const QString& shot, const QString& style, bool sound) {
    try {
        ensure(route(model).task == Task::Motion, "Choose a video model.");
        QList<Request> requests;
        for (const auto& id : videoTargets(shot)) {
            const auto& card = book.shot(id);
            auto q = shotRequest(book, card, model, int(book.takes.size() + requests.size() + 1));
            q.style = style;
            q.nativeAudio = sound;
            requests << q;
        }
        enqueue(book, requests, false);
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
void Film::generateSuggestion(const QString& model) {
    if (!writing || editor.busy())
        return;
    try {
        ensure(scriptBase == book.versionStamp ||
                   book.scriptText() == (writing->kind == "shots" ? draftStory : passage),
               "The story changed. Request a fresh suggestion.");
        submitDraft(*writing, model);
    } catch (const std::exception& e) {
        editor.fail(e.what());
    }
}
void Film::submitDraft(const Suggestion& draft, const QString& model) {
    auto next = book;
    QList<Request> requests;
    if (draft.kind == "assets") {
        next.script(passage);
        for (const auto& item : draft.assets) {
            if (std::ranges::any_of(next.assets, [&](const Asset& asset) {
                    return asset.name.compare(item.name, Qt::CaseInsensitive) == 0;
                }))
                continue;
            const auto id = next.addAsset(item.kind, item.name, item.notes);
            const auto& asset = next.asset(id);
            for (const auto& name : asset.views())
                requests << imageRequest(asset, name, model);
        }
    } else {
        ensure(draft.kind == "shots" && canPlanShots(), "Make images in Assets or skip Assets first.");
        ensure(route(model).task == Task::Motion, "Choose a video model.");
        for (const auto& item : draft.shots) {
            const auto id = next.saveShot({}, item.title, item.prompt, item.seconds, item.scene);
            requests << shotRequest(next, next.shot(id), model,
                                    int(next.takes.size() + requests.size() + 1));
        }
    }
    ensure(!requests.isEmpty(), "These references are already in Assets. Select one to add more views.");
    enqueue(std::move(next), requests, true, [this, first = requests.first()] {
        discardSuggestion();
        if (!first.shot.isEmpty()) {
            emit showRoom("Shots");
            emit focusShot(first.shot);
        } else {
            emit showRoom("Assets");
            emit focusAsset(first.asset);
        }
    });
}
} // namespace aureon::desktop
