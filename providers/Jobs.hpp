#pragma once
#include "Routes.hpp"
#include "media/Engine.hpp"
#include <optional>

namespace aureon::providers {
enum class Phase {
    Approved,
    Submitting,
    Queued,
    Running,
    Downloading,
    Ready,
    Failed,
    CancelRequested,
    Cancelled,
    Paused,
    Uncertain
};
QString statusLabel(Phase);
bool terminal(Phase);
struct Job {
    QString id, seal, remote, note, created;
    Request request;
    Phase phase = Phase::Approved;
    Money estimate = 0, actual = -1;
    int attempts = 0;
    bool cancel = false;
    QJsonObject terms;
    bool available = true;
    // Retain the original one-click user's choice across a close or lost receipt. A reviewed
    // single job from older versions still returns as a candidate for manual selection.
    bool autoUse = false;
    bool online() const { return terms.value("remote").toBool(); }
    // Still going on by itself. A paused or uncertain job waits for the editor.
    bool underway() const { return !terminal(phase) && phase != Phase::Paused && phase != Phase::Uncertain; }
};
QString jobGuidance(const Job&);
QString pendingMessage(const Job&);
struct Exposure {
    Money reserved = 0, settled = 0;
    int unknown = 0;
};
struct Workload {
    QString folder;
    Job job;
    // Revocable until the instant the billable POST starts. Subsequent receipt polling stays live.
    std::shared_ptr<std::atomic_bool> maySubmit = {};
    bool normalizeAudio = true;
};
struct Result {
    std::optional<creative::Take> take;
    QString image;
    bool declined = false;
};
struct Jobs {
    Revision versionStamp = 0;
    QList<Job> entries;
    QString issue;
    const Job* pendingFor(const Request&) const;
    const Job& at(const QString& id) const;
    QString approve(const Request&, const QString& seal, Money limit);
    QStringList approveBatch(const QList<Request>& requests, Money limit);
    void begin(const QString& id);
    void acknowledge(const QString& id, const QString& remote);
    void running(const QString& id);
    void downloading(const QString& id);
    void requestCancel(const QString& id);
    void cancelled(const QString& id);
    void pause(const QString& id, const QString& message);
    void uncertain(const QString& id);
    void fail(const QString& id, const QString& message);
    void resume(const QString& id);
    void reconcile(const QString& id, const QString& remote);
    void settle(const QString& id, Money amount);
    Exposure exposure() const;
    static Jobs open(const Project&, bool recover = true);
    Document document() const;
    void store(Project&);
    Job& get(const QString& id);

  private:
    void shortenHistory();
};
bool finish(Project&, Jobs&, creative::Book&, const QString& id, const Result&,
            const QStringList& batch = {});
} // namespace aureon::providers
