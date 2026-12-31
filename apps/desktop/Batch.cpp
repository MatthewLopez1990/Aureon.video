#include "Film.hpp"
#include "Studio.hpp"
#include "creative/ShotWords.hpp"
#include "media/Codec.hpp"
#include <algorithm>

namespace aureon::desktop {
using namespace providers;
using media::ensure;
namespace {
void launch(Jobs& jobs, const QString& id) {
    jobs.begin(id);
    if (!route(jobs.at(id).request.route).api())
        jobs.running(id);
}
void checkCard(const creative::Book& book, const Request& request) {
    if (request.shot.isEmpty())
        return;
    const auto& shot = book.shot(request.shot);
    ensure(!shot.archived && shot.number() == request.revision && !book.outdated(shot),
           "A shot changed. Update it before generating a video.");
}
} // namespace

void Film::enqueue(creative::Book next, QList<Request> requests, bool saveBook,
                   std::function<void()> after) {
    ensure(editor.editing() && !editor.readOnly(), "Open a writable project first.");
    ensure(!editor.busy(), "The project is being saved. Try again in a moment.");
    ensure(queue.issue.isEmpty(), queue.issue);
    for (auto& q : requests) {
        checkCard(next, q);
        if (const auto* prior = queue.pendingFor(q))
            return editor.fail(pendingMessage(*prior), prior->id);
        bindAccount(q);
        q.prompt = creative::wordsFor(q, next);
        const auto issue = conflict(q);
        ensure(issue.isEmpty(), issue);
    }
    auto jobs = queue;
    auto ids = jobs.approveBatch(requests, limit());
    // Reserve the entire set in the same transaction as its cards. Dispatch separately
    // so adding work never replaces another set's receipts or cancellation handles.
    editor.run(
        {}, false,
        [this, next = std::move(next), jobs = std::move(jobs), ids, saveBook,
         after = std::move(after)](Workspace& w, const media::Work&) mutable {
            if (saveBook) {
                w.current().put({next.document(), jobs.document()});
                ++jobs.versionStamp;
                ++next.versionStamp;
            } else
                jobs.store(w.current());
            return [this, jobs = std::move(jobs), next = std::move(next), ids, saveBook, after] {
                if (!working()) {
                    groups.clear();
                    batchIds.clear();
                    withdrawn.clear();
                }
                queue = jobs;
                batchIds.append(ids);
                for (const auto& id : ids)
                    groups.insert(id, ids);
                if (saveBook)
                    book = next;
                discardReview();
                emit jobsChanged();
                if (saveBook)
                    emit updated();
                if (after)
                    after();
                dispatch();
            };
        },
        false);
}

void Film::resetTasks() {
    ++generation;
    for (const auto& task : std::as_const(running)) {
        task.maySubmit->store(false);
        task.work.cancel();
    }
    withdrawn.clear();
    running.clear();
    groups.clear();
    batchIds.clear();
}
bool Film::permitted(const Job& job) const {
    if (withdrawn.contains(job.id))
        return false;
    const auto& r = route(job.request.route);
    if (r.remote() && !online())
        return false;
    if (!r.api() || limit() < 0)
        return true;
    const auto costs = queue.exposure();
    return !costs.unknown && costs.settled + costs.reserved <= limit();
}
void Film::revokeUnsent() {
    for (const auto& job : queue.entries) {
        if (!job.available || (job.phase != Phase::Approved && job.phase != Phase::Submitting))
            continue;
        if (permitted(job))
            continue;
        withdrawn.insert(job.id);
        const auto it = running.constFind(job.id);
        if (it != running.cend())
            it->maySubmit->store(false);
    }
}
bool Film::working() const {
    return !running.isEmpty() ||
           (queue.issue.isEmpty() && std::ranges::any_of(queue.entries, [](const Job& job) {
                return job.phase == Phase::Approved && job.available;
            }));
}
bool Film::videoWorking() const {
    return videoSlotBusy({});
}
bool Film::videoSlotBusy(const QString& model) const {
    return std::ranges::any_of(queue.entries, [&](const Job& job) {
        return !job.request.picture() && !job.request.forFilm() &&
               (model.isEmpty() || (model == "local.canvas") == (job.request.route == "local.canvas")) &&
               (running.contains(job.id) ||
                (job.phase == Phase::Approved && job.available && queue.issue.isEmpty()));
    });
}
QString Film::activeJob() const {
    for (const auto& id : batchIds)
        if (running.contains(id))
            return id;
    return running.isEmpty() ? QString() : running.firstKey();
}
int Film::progress() const {
    const auto it = running.constFind(activeJob());
    return it == running.cend() ? 0 : it->percent;
}
QVariantMap Film::batch() const {
    if (batchIds.isEmpty())
        return {};
    int ready = 0, waiting = 0, active = 0, activeImages = 0, activeVoices = 0, activeScores = 0, failed = 0;
    bool canCancel = false;
    const Job* focus = nullptr;
    for (const auto& item : queue.entries) {
        if (!groups.contains(item.id))
            continue;
        ready += item.phase == Phase::Ready;
        waiting += item.phase == Phase::Approved;
        failed +=
            item.phase == Phase::Failed || item.phase == Phase::Uncertain || item.phase == Phase::Paused;
        if (running.contains(item.id)) {
            ++active;
            activeImages += item.request.picture();
            activeVoices += item.request.voice();
            activeScores += item.request.score();
            if (!focus)
                focus = &item;
            canCancel |= !item.cancel && route(item.request.route).canCancel();
        }
    }
    if (!focus)
        focus = &queue.at(batchIds.last());
    return {{"total", int(batchIds.size())},
            {"ready", ready},
            {"waiting", waiting},
            {"active", active},
            {"activeImages", activeImages},
            {"activeVoices", activeVoices},
            {"activeScores", activeScores},
            {"activeVideos", active - activeImages - activeVoices - activeScores},
            {"failed", failed},
            {"index", active ? ready + 1 : ready},
            {"running", bool(active || waiting)},
            {"name", focus->request.title},
            {"image", focus->request.picture()},
            {"asset", focus->request.asset},
            {"shot", focus->request.shot},
            {"view", focus->request.view},
            {"canStop", bool(waiting || canCancel)},
            {"canCancel", canCancel}};
}
void Film::stopBatch() {
    if (!queue.issue.isEmpty())
        return;
    QStringList ids;
    for (const auto& job : queue.entries) {
        if (!groups.contains(job.id) || job.cancel)
            continue;
        if (job.phase == Phase::Approved ||
            (running.contains(job.id) && route(job.request.route).canCancel() && !terminal(job.phase)))
            ids << job.id;
    }
    cancelRequests(ids);
}
QStringList Film::readyRequests() const {
    int images = 0, voices = 0;
    bool playground = false, motion = false, canvas = false;
    for (auto it = running.cbegin(); it != running.cend(); ++it) {
        const auto& request = queue.at(it.key()).request;
        if (request.picture())
            ++images;
        else if (request.forFilm())
            ++voices;
        else if (request.route == "local.canvas")
            canvas = true;
        else
            motion = true;
        playground |= request.route == "local.playground";
    }
    QStringList ready;
    for (const auto& job : queue.entries) {
        if (job.phase != Phase::Approved || !groups.contains(job.id) || running.contains(job.id))
            continue;
        const auto& q = job.request;
        if (q.forFilm()) {
            if (voices >= 5)
                continue;
            ++voices;
        } else if (!q.picture()) {
            auto& occupied = q.route == "local.canvas" ? canvas : motion;
            if (occupied)
                continue;
            occupied = true;
        } else {
            if (images >= 5 || (playground && q.route == "local.playground"))
                continue;
            if (q.view != "Front" && (q.route == "local.playground" || q.route == "chatgpt.image")) {
                const auto& set = groups.value(job.id);
                const bool needsFront = std::ranges::any_of(set, [&](const QString& key) {
                    const auto& source = queue.at(key);
                    return source.request.asset == q.asset && source.request.view == "Front" &&
                           !terminal(source.phase);
                });
                if (needsFront)
                    continue;
            }
            ++images;
            playground |= q.route == "local.playground";
        }
        ready << job.id;
    }
    return ready;
}
void Film::dispatch() {
    if (!queue.issue.isEmpty() || !editor.editing())
        return;
    if (editor.busy())
        return idle(generation, [this] { dispatch(); });
    auto candidates = readyRequests();
    if (candidates.isEmpty())
        return settleScore(), settleNarration();
    QStringList ready, skipped;
    QString message;
    const auto held = queue.exposure();
    for (const auto& id : candidates) {
        const auto& q = queue.at(id).request;
        try {
            checkCard(book, q);
            auto check = q;
            bindAccount(check);
            ensure(check.binding == q.binding && check.account == q.account,
                   "The account changed. Generate the remaining items again.");
            if (route(q.route).api() && limit() >= 0)
                ensure(!held.unknown && held.reserved + held.settled <= limit(),
                       "The project limit cannot cover the remaining requests.");
            ready << id;
        } catch (const std::exception& e) {
            skipped.append(groups.value(id));
            message = QString::fromUtf8(e.what());
        }
    }
    ready.removeIf([&](const QString& id) { return skipped.contains(id); });
    changeJobs(
        [ready, skipped](Jobs& jobs) {
            for (const auto& id : skipped)
                if (jobs.at(id).phase == Phase::Approved)
                    jobs.cancelled(id);
            for (const auto& id : ready)
                launch(jobs, id);
        },
        [this, ready, message] {
            for (const auto& id : ready)
                start(id);
            if (!message.isEmpty()) {
                emit editor.notice(message);
                dispatch();
            }
        });
}
void Film::endTask(const QString& id, bool stopWaiting) {
    running.remove(id);
    withdrawn.remove(id);
    voiceArrived |= queue.at(id).request.voice();
    scoreArrived |= queue.at(id).request.score();
    emit jobsChanged();
    if (stopWaiting) {
        QStringList waiting;
        for (const auto& sibling : groups.value(id))
            if (queue.at(sibling).phase == Phase::Approved)
                waiting << sibling;
        if (!waiting.isEmpty())
            return changeJobs(
                [waiting](Jobs& jobs) {
                    for (const auto& key : waiting) {
                        jobs.cancelled(key);
                        jobs.get(key).note = "Not sent because another job in this batch stopped.";
                    }
                },
                [this] { dispatch(); });
    }
    dispatch();
}
void Film::holdTake(const QString& id) {
    // Make the first current result available to the cut. Never replace a decision or a live edit.
    editor.run(
        {}, false,
        [this, id, next = book](Workspace& w, const media::Work& work) mutable {
            const auto& take = next.take(id);
            next.choose(take.shot, id);
            auto state = w.keep(take, next, work);
            ++next.versionStamp;
            return [this, id, next = std::move(next), state = std::move(state)] {
                book = next;
                editor.publish(state);
                emit updated();
                endTask(id);
            };
        },
        false, [this, id] { endTask(id, true); });
}
} // namespace aureon::desktop
