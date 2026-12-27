#include "Film.hpp"
#include "Studio.hpp"
#include "creative/ShotFix.hpp"
#include <QDateTime>

// What the timeline shows on a clip while a new version of it is made.
namespace aureon::desktop {
using namespace providers;
namespace {
const QString seenKey = QStringLiteral("seenClipWork");
constexpr int seenMost = 400;
struct Stage {
    QString name, text;
};
Stage stageOf(const Job& job, bool running) {
    if (job.cancel && !terminal(job.phase))
        return {"making", "Stopping…"};
    switch (job.phase) {
    case Phase::Approved:
        return {"waiting", "Waiting for the clip before it"};
    case Phase::Submitting:
        return {"making", "Sending the shot"};
    case Phase::Queued:
        return {"making", "In line at " + serviceName(route(job.request.route).service)};
    case Phase::Running:
        return {"making", "Making the new version"};
    case Phase::Downloading:
        return {"making", "Bringing it in"};
    case Phase::Ready:
        return {"ready", "New version ready"};
    case Phase::Failed:
        return {"failed", "This version was not made"};
    case Phase::Paused:
    case Phase::Uncertain:
        return running ? Stage{"making", "Making the new version"} : Stage{"attention", "Needs a look in Jobs"};
    case Phase::CancelRequested:
        return {"making", "Stopping…"};
    case Phase::Cancelled:
        return {};
    }
    return {};
}
} // namespace

QVariantList Film::clipWork() const {
    QVariantList rows;
    if (!editor.ready())
        return rows;
    const auto& seq = editor.state->view.sequence;
    const auto seen = editor.settings.value(seenKey).toStringList();
    QSet<QString> shown;
    // The newest job speaks for a clip.
    for (auto job = queue.entries.crbegin(); job != queue.entries.crend(); ++job) {
        const auto target = shotTarget(job->request);
        const auto extension = clipExtensions.constFind(job->id);
        const bool extending = extension != clipExtensions.cend();
        if (!target && !extending)
            continue;
        const auto clipId = target ? target->clip : extension->clipId;
        if ((target ? target->sequence : extension->sequenceId) != editor.sequenceId())
            continue;
        const auto* clip = seq.find(clipId.toStdString());
        if (!clip || (target && (!clip->picture || QString::fromStdString(clip->source.id) != target->source)))
            continue;
        const auto stage = stageOf(*job, running.contains(job->id));
        if (stage.name.isEmpty())
            continue;
        QVariantMap row{{"jobId", job->id},
                        {"stage", stage.name},
                        {"text", stage.text},
                        {"kind", extending ? "extend" : target->remake ? "remake" : "edit"},
                        {"model", route(job->request.route).name},
                        {"issue", jobGuidance(*job)},
                        {"started", QDateTime::fromString(job->created, Qt::ISODateWithMs).toMSecsSinceEpoch()}};
        if (stage.name == "ready") {
            const auto take = std::ranges::find(book.takes, job->id, &creative::Take::operation);
            if (take == book.takes.end() || take->removed || take->cancelled)
                continue;
            row["takeId"] = take->id;
        }
        std::vector<Clip> pieces{*clip};
        if (target && target->remake)
            pieces = creative::wholeShot(seq, clip->id);
        for (const auto& piece : pieces) {
            const auto id = QString::fromStdString(piece.id);
            if (shown.contains(id))
                continue;
            shown.insert(id);
            if (terminal(job->phase) && seen.contains(job->id))
                continue;
            row["clipId"] = id;
            const auto& part = piece.lead();
            row["at"] = part.at;
            row["end"] = part.end();
            row["lane"] = part.lane;
            row["audio"] = !piece.picture;
            row["from"] = part.at;
            row["to"] = part.end();
            if (target && !target->remake) {
                const auto shownFrames = creative::footageOf(piece, seq.rate).shown;
                row["from"] = creative::timelineFrame(piece, seq.rate,
                                                      std::max(shownFrames.first, target->edited.first));
                row["to"] = creative::timelineFrame(piece, seq.rate,
                                                    std::min(shownFrames.end, target->edited.end) - 1) + 1;
            }
            rows.append(row);
        }
    }
    return rows;
}
void Film::dismissWork(const QString& jobId) {
    auto seen = editor.settings.value(seenKey).toStringList();
    if (jobId.isEmpty() || seen.contains(jobId))
        return;
    seen.append(jobId);
    editor.settings.setValue(seenKey, seen.mid(std::max<qsizetype>(0, seen.size() - seenMost)));
    emit clipWorkChanged();
}
} // namespace aureon::desktop
