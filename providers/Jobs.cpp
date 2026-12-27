#include "Jobs.hpp"
#include "FalCatalog.hpp"
#include "media/Codec.hpp"
#include <QDateTime>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>
#include <algorithm>
namespace aureon::providers {
namespace {
using media::ensure;
bool validRemote(const QString& value) {
    static const QRegularExpression safe("\\A[A-Za-z0-9_-]{1,128}\\z");
    return safe.match(value).hasMatch();
}
QJsonObject entry(const Job& job) {
    return {{"id", job.id},          {"seal", job.seal},         {"remote", job.remote},
            {"note", job.note},      {"created", job.created},   {"request", description(job.request)},
            {"terms", job.terms},    {"phase", int(job.phase)},  {"estimate", job.estimate},
            {"actual", job.actual},  {"attempts", job.attempts}, {"cancel", job.cancel},
            {"autoUse", job.autoUse}};
}
Job read(const QJsonObject& o) {
    Job j{o["id"].toString(),
          o["seal"].toString(),
          o["remote"].toString(),
          o["note"].toString(),
          o["created"].toString(),
          parseRequest(o["request"].toObject(), true),
          Phase(o["phase"].toInt(-1)),
          o["estimate"].toInteger(-2),
          o["actual"].toInteger(-2),
          o["attempts"].toInt(-1),
          o["cancel"].toBool(),
          o["terms"].toObject(),
          true,
          o["autoUse"].toBool()};
    ensure(!QUuid(j.id).isNull() && (j.remote.isEmpty() || validRemote(j.remote)) &&
               j.phase >= Phase::Approved && j.phase <= Phase::Uncertain && j.attempts >= 0 &&
               j.attempts < 100000 && j.actual >= -1 && j.actual <= 100000000000LL && j.estimate >= -1 &&
               j.estimate <= 100000000000LL && j.note.size() <= 1024 && j.created.size() <= 64,
           "Invalid job record. Check provider history.");
    const bool known = offered(j.request.route);
    if (!o.contains("terms")) {
        // The first ledger bound the endpoint and estimate but did not record a display label.
        ensure(known && j.seal == legacyDigest(j.request, j.estimate),
               "Cannot verify this older job record.");
        j.terms = termsFor(j.request);
        j.seal = approvalDigest(j.request, j.terms, j.estimate);
    }
    ensure(!j.terms.isEmpty() && j.terms["remote"].isBool() && j.terms["adapter"].toInt() > 0 &&
               j.terms["model"].toString().size() <= 160 &&
               j.terms["provider"].toString().size() <= 80 &&
               j.terms["endpoint"].toString().size() <= 280 && j.terms["currency"] == "USD" &&
               j.seal == approvalDigest(j.request, j.terms, j.estimate),
           "Invalid saved request or terms.");
    // The stored values are for display and accounting. Only our current catalog can authorize work.
    j.available = known && j.terms == termsFor(j.request) && j.estimate == quote(j.request) &&
                  explain(j.request).isEmpty();
    return j;
}
void recoverJob(Job& job) {
    if (job.phase == Phase::Approved && !job.attempts && job.remote.isEmpty()) {
        job.phase = Phase::Cancelled;
        job.cancel = true;
        job.note = "Stopped before submission when the project closed. No request was sent.";
        return;
    }
    if (terminal(job.phase) || !job.available)
        return;
    if (route(job.request.route).subscription()) {
        job.phase = Phase::Failed;
        job.note = "Interrupted. Check plan usage before making another image. No request will repeat.";
        return;
    }
    const auto live = job.online();
    if (live && job.remote.isEmpty() &&
        (job.phase == Phase::Submitting || job.phase == Phase::CancelRequested)) {
        job.phase = Phase::Uncertain;
        job.note = "Check the provider before doing anything else. The submit response was lost.";
    } else if (!live || job.phase == Phase::Approved) {
        job.phase = job.cancel ? Phase::Cancelled : Phase::Paused;
        job.note = "Interrupted. Resume when ready.";
    }
}
} // namespace
QString statusLabel(Phase phase) {
    const QStringList labels{"Waiting",         "Submitting", "Queued",        "Running",
                             "Verifying media", "Ready",      "Failed",        "Cancel requested",
                             "Cancelled",       "Paused",     "Check provider"};
    return labels.value(int(phase), "Unknown");
}
bool terminal(Phase phase) {
    return phase == Phase::Ready || phase == Phase::Failed || phase == Phase::Cancelled;
}
QString jobGuidance(const Job& job) {
    if (!job.available)
        return "This model or price changed. Check the original provider’s history before ordering "
               "again.";
    if (job.phase == Phase::Uncertain)
        return "The provider may have accepted this order. Check its history, then use Request ID in "
               "Jobs to recover it without another purchase.";
    if (job.phase == Phase::Cancelled && !job.attempts)
        return "Stopped before submission. No request was sent for this item.";
    auto reason = job.note;
    if (reason.startsWith("This build supports SDR Rec. 709"))
        reason = "The previous app could not import the video’s color format. This version also "
                 "supports a BT.601 matrix.";
    if (job.phase == Phase::Paused && !job.remote.isEmpty()) {
        const auto action = job.cancel ? "Resume to check the cancellation."
                                       : "Choose Resume to retrieve this result using the saved "
                                         "receipt. This does not buy another generation.";
        return (reason + " " + action).trimmed();
    }
    return reason;
}
QString pendingMessage(const Job& job) {
    auto reason = jobGuidance(job);
    if (reason.isEmpty())
        reason = "Open Jobs to check its progress before trying again.";
    return QString("“%1” · %2 · %3 · %4. This request is still pending. %5")
        .arg(job.request.title, job.terms["provider"].toString(), job.terms["model"].toString(),
             statusLabel(job.phase), reason);
}
const Job* Jobs::pendingFor(const Request& request) const {
    for (const auto& job : entries) {
        if (terminal(job.phase))
            continue;
        const auto& other = job.request;
        if (!request.asset.isEmpty() && request.asset == other.asset && request.view == other.view)
            return &job;
        if (!request.shot.isEmpty() && request.shot == other.shot && request.revision == other.revision)
            return &job;
    }
    return nullptr;
}
const Job& Jobs::at(const QString& id) const {
    auto it = std::ranges::find(entries, id, &Job::id);
    ensure(it != entries.end(), "Unknown operation.");
    return *it;
}
Job& Jobs::get(const QString& id) {
    auto it = std::ranges::find(entries, id, &Job::id);
    ensure(it != entries.end(), "Unknown operation.");
    return *it;
}
Exposure Jobs::exposure() const {
    Exposure amount;
    for (const auto& job : entries) {
        if (job.actual >= 0)
            amount.settled += job.actual;
        else if (job.phase != Phase::Cancelled && job.phase != Phase::Failed) {
            if (job.estimate < 0)
                ++amount.unknown;
            else
                amount.reserved += job.estimate;
        }
    }
    return amount;
}
QString Jobs::approve(const Request& request, const QString& seal, Money limit) {
    ensure(issue.isEmpty(), issue);
    const auto problem = explain(request);
    ensure(problem.isEmpty(), problem);
    ensure(seal == digest(request), "Request changed. Please review it again.");
    auto price = quote(request);
    auto existing = exposure();
    if (route(request.route).api() && limit >= 0) {
        ensure(price >= 0 && !existing.unknown,
               "A price is unknown. A hard budget cannot cover this request.");
        ensure(existing.reserved + existing.settled + price <= limit,
               "The project spending limit would be exceeded.");
    }
    if (const auto* existingJob = pendingFor(request))
        throw std::runtime_error(pendingMessage(*existingJob).toStdString());
    ensure(entries.size() < 2500, "This project has reached the job history limit.");
    Job record;
    record.request = request;
    record.terms = termsFor(request);
    record.id = creative::fresh();
    record.seal = seal;
    record.estimate = price;
    record.created = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    entries.append(record);
    shortenHistory();
    return record.id;
}
// A project document holds 4 MB. When the ledger nears that, its oldest finished jobs keep their
// receipts, amounts and results, and only the opening words of their requests.
void Jobs::shortenHistory() {
    constexpr qsizetype crowded = 3500000, settled = 3000000, opening = 200;
    // The fixed fields of a saved job, and each picture it refers to, by their usual size.
    const auto weight = [](const Job& job) {
        return job.request.prompt.toUtf8().size() + job.request.model.toUtf8().size() + 1100 +
               240 * job.request.references.size();
    };
    qsizetype size = 0;
    for (const auto& job : entries)
        size += weight(job);
    if (size <= crowded)
        return;
    for (auto& job : entries) {
        if (size <= settled)
            break;
        if (!terminal(job.phase) ||
            (job.request.prompt.size() <= opening && !liveFalRoute(job.request.route)))
            continue;
        size -= weight(job);
        if (job.request.prompt.size() > opening)
            job.request.prompt = job.request.prompt.left(opening - 1) + QChar(0x2026);
        if (liveFalRoute(job.request.route))
            job.request.model.clear();
        job.seal = approvalDigest(job.request, job.terms, job.estimate);
        size += weight(job);
    }
}
QStringList Jobs::approveBatch(const QList<Request>& requests, Money limit) {
    ensure(!requests.isEmpty(), "There is nothing new to generate.");
    auto next = *this;
    QStringList ids;
    for (const auto& request : requests) {
        ids << next.approve(request, digest(request), limit);
        next.entries.last().autoUse = true;
    }
    *this = std::move(next);
    return ids;
}
void Jobs::begin(const QString& id) {
    auto& job = get(id);
    ensure(job.available, "This provider route is unavailable. Check the original provider history.");
    ensure(job.phase == Phase::Approved && job.remote.isEmpty() && !job.cancel &&
               job.seal == digest(job.request),
           "This operation cannot be submitted again.");
    job.phase = Phase::Submitting;
    ++job.attempts;
}
void Jobs::acknowledge(const QString& id, const QString& remote) {
    auto& job = get(id);
    ensure(validRemote(remote) &&
               (job.phase == Phase::Submitting || job.phase == Phase::CancelRequested) &&
               job.remote.isEmpty(),
           "Unexpected provider receipt.");
    job.remote = remote;
    job.phase = job.cancel ? Phase::CancelRequested : Phase::Queued;
    job.note.clear();
}
void Jobs::running(const QString& id) {
    auto& job = get(id);
    ensure(job.phase == Phase::Queued || job.phase == Phase::Running ||
               job.phase == Phase::CancelRequested ||
               (job.phase == Phase::Submitting && !route(job.request.route).api()),
           "No active generation.");
    job.phase = job.cancel ? Phase::CancelRequested : Phase::Running;
}
void Jobs::downloading(const QString& id) {
    auto& job = get(id);
    ensure(job.phase == Phase::Queued || job.phase == Phase::Running ||
               job.phase == Phase::CancelRequested || job.phase == Phase::Downloading,
           "No output is expected for this operation.");
    job.phase = Phase::Downloading;
}
void Jobs::requestCancel(const QString& id) {
    auto& job = get(id);
    ensure(job.available, "This provider route is unavailable. Check the original provider history.");
    if (terminal(job.phase))
        return;
    ensure(job.phase == Phase::Approved || route(job.request.route).canCancel(),
           "This provider does not support cancellation here.");
    ensure(job.phase != Phase::Uncertain, "Check provider history first.");
    job.cancel = true;
    if (job.phase == Phase::Approved || (job.phase == Phase::Paused && job.remote.isEmpty()))
        job.phase = Phase::Cancelled;
    else
        job.phase = Phase::CancelRequested;
}
void Jobs::cancelled(const QString& id) {
    auto& job = get(id);
    if (terminal(job.phase))
        return;
    job.cancel = true;
    job.phase = Phase::Cancelled;
}
void Jobs::uncertain(const QString& id) {
    auto& job = get(id);
    ensure(job.remote.isEmpty() && !terminal(job.phase), "A remote ID is already available.");
    job.phase = Phase::Uncertain;
    job.note = "Check provider history. Do not submit again.";
}
void Jobs::pause(const QString& id, const QString& message) {
    auto& job = get(id);
    if (terminal(job.phase) || job.phase == Phase::Uncertain)
        return;
    if (job.remote.isEmpty() && job.phase == Phase::Submitting && route(job.request.route).remote())
        return uncertain(id);
    job.phase = Phase::Paused;
    job.note = message.left(400);
}
void Jobs::fail(const QString& id, const QString& message) {
    auto& job = get(id);
    if (terminal(job.phase))
        return;
    job.phase = Phase::Failed;
    job.note = message.left(400);
}
void Jobs::resume(const QString& id) {
    auto& job = get(id);
    ensure(job.available, "This provider route is unavailable. Check the original provider history.");
    ensure(job.phase == Phase::Paused,
           "Check the provider first. Never repeat an uncertain submission.");
    ensure(!job.cancel || !job.remote.isEmpty(), "The operation was cancelled.");
    ensure(!route(job.request.route).remote() || !job.remote.isEmpty() || job.attempts == 0,
           "Confirm the provider receipt before resuming.");
    job.phase = job.remote.isEmpty() ? Phase::Approved
                : job.cancel         ? Phase::CancelRequested
                                     : Phase::Queued;
    job.note.clear();
}
void Jobs::reconcile(const QString& id, const QString& remote) {
    auto& job = get(id);
    ensure(job.available, "This provider route is unavailable. Check the original provider history.");
    ensure(job.phase == Phase::Uncertain && validRemote(remote),
           "Enter the request ID shown by your provider.");
    for (const auto& other : entries)
        ensure(other.remote != remote, "That provider ID belongs to another operation.");
    job.remote = remote;
    job.phase = job.cancel ? Phase::CancelRequested : Phase::Queued;
    job.note.clear();
}
void Jobs::settle(const QString& id, Money value) {
    auto& job = get(id);
    ensure(job.online() && job.terms["unit"] != "plan", "Only API jobs can record a dollar charge.");
    ensure(terminal(job.phase) && value >= 0 && value <= 100000000000LL,
           "Enter a confirmed amount for a finished job.");
    job.actual = value;
}
Jobs Jobs::open(const Project& project, bool recover) {
    Jobs result;
    auto record = project.document("operations");
    if (!record.version)
        return result;
    result.versionStamp = record.version;
    const auto data = QJsonDocument::fromJson(QByteArray::fromStdString(record.body));
    ensure(data.isArray() && data.array().size() <= 2500, "Invalid job history.");
    QSet<QString> seen;
    for (auto item : data.array()) {
        auto job = read(item.toObject());
        ensure(!seen.contains(job.id), "Duplicate job ID.");
        seen.insert(job.id);
        if (recover)
            recoverJob(job);
        result.entries.append(job);
    }
    return result;
}
Document Jobs::document() const {
    ensure(issue.isEmpty(), issue);
    QJsonArray json;
    for (const auto& job : entries)
        json.append(entry(job));
    return {"operations", versionStamp,
            QJsonDocument(json).toJson(QJsonDocument::Compact).toStdString()};
}
void Jobs::store(Project& project) {
    project.put({document()});
    ++versionStamp;
}

namespace {
void bindFront(Jobs& jobs, const Job& first, const creative::View& front, const QStringList& batch) {
    const auto& source = first.request;
    if (front.view != "Front" || (source.route != "chatgpt.image" && source.route != "local.playground"))
        return;
    // Bind only the first result of this set, before a sibling has ever been submitted.
    // Existing library images and results from other sets are never sent automatically.
    for (const auto& id : batch) {
        auto& sibling = jobs.get(id);
        auto& q = sibling.request;
        if (sibling.phase != Phase::Approved || q.asset != source.asset || q.view == "Front")
            continue;
        ensure(!sibling.attempts && q.route == source.route && q.binding == source.binding &&
                   sibling.seal == digest(q) && sibling.estimate == quote(q),
               "The image set changed. Request the remaining views again.");
        q.references = {{q.asset, front.id, front.view, front.digest}};
        sibling.seal = digest(q);
    }
}
} // namespace
bool finish(Project& project, Jobs& jobs, creative::Book& book, const QString& id, const Result& result,
            const QStringList& batch) {
    auto updated = jobs;
    auto next = book;
    auto& job = updated.get(id);
    if (terminal(job.phase))
        return false;
    ensure(job.phase == Phase::Running || job.phase == Phase::Downloading ||
               job.phase == Phase::CancelRequested ||
               (job.phase == Phase::Submitting && !route(job.request.route).api()),
           "This job is not accepting an output.");
    if (result.take) {
        auto take = *result.take;
        ensure(take.operation == id && take.shot == job.request.shot &&
                   take.revision == job.request.revision && take.references == job.request.references &&
                   take.route == job.request.route,
               "The result does not belong to this request.");
        take.cancelled = job.cancel;
        if (!next.attach(std::move(take)))
            return false;
    } else {
        ensure(route(job.request.route).task == Task::Image && creative::validDigest(result.image),
               "Expected an image result.");
        if (job.request.cover()) {
            next.addCover({id, result.image, job.request.prompt, route(job.request.route).name});
        } else if (const auto version =
                       next.offer(job.request.asset, job.request.view, result.image,
                                  route(job.request.route).name);
                   (job.autoUse || batch.contains(id)) && !job.cancel) {
            next.approve(version);
            bindFront(updated, job, next.version(version), batch);
        }
    }
    job.phase = Phase::Ready;
    job.note = job.cancel ? "Completed after cancel. Review only." : QString();
    project.put({next.document(), updated.document()});
    ++next.versionStamp;
    ++updated.versionStamp;
    jobs = std::move(updated);
    book = std::move(next);
    return true;
}
} // namespace aureon::providers
