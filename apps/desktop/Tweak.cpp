#include "Film.hpp"
#include "Studio.hpp"
#include "creative/LocalProvider.hpp"
#include "media/Codec.hpp"
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <cmath>

// Improve a shot before the edit: find a model that can make it, and tweak a take that is almost right.
namespace aureon::desktop {
using namespace providers;
using creative::ShotOrder;
using media::ensure;
using media::Work;
namespace {
constexpr int captionRoom = 260; // Room for the captions that name reference pictures.
// Models of one family share the first two parts of their address, such as kling/v4.
QString family(const Route& r) {
    return r.endpoint.section('/', 0, 1);
}
bool samePicture(const creative::Asset& asset, const QString& digest) {
    return std::ranges::any_of(asset.versions, [&](const auto& version) { return version.digest == digest; });
}
} // namespace

const Route* Film::closest(const QString& current, const QList<const Route*>& usable) const {
    const auto* now = offered(current) ? &route(current) : nullptr;
    const auto distance = [&](const Route* r) {
        return std::tuple{!now || family(*r) != family(*now), !now || r->service != now->service,
                          r->unitCost < 0, r->unitCost};
    };
    const auto best = std::ranges::min_element(usable, {}, distance);
    return best == usable.end() ? nullptr : *best;
}
QVariantMap Film::modelAdvice(const QString& current, const QString& prompt, int seconds) const {
    if (current.isEmpty() || prompt.trimmed().isEmpty())
        return {};
    try {
        const auto& now = route(current);
        const auto refs = book.resolve(prompt).size();
        // Length and price have their own controls. This is only about the pictures.
        if (!now.remote() || (refs >= now.minRefs && refs <= now.maxRefs))
            return {};
        const auto usable = [&](ReferenceMode mode) {
            QList<const Route*> routes;
            for (const auto& r : catalog())
                if (r.api() && r.task == Task::Motion && r.referenceMode == mode && available(r) &&
                    refs >= r.minRefs && refs <= r.maxRefs && validDuration(r, seconds) &&
                    r.aspectRatios.contains(book.aspectRatio))
                    routes << &r;
            return routes;
        };
        const auto* fit = closest(current, usable(refs ? ReferenceMode::References : ReferenceMode::None));
        if (!fit && refs)
            fit = closest(current, usable(ReferenceMode::StartFrame));
        const bool words = now.wordsOnly();
        const auto reason =
            !refs   ? now.name + " needs a picture and this shot has none."
            : words ? now.name + (refs == 1 ? " works from words, so it won’t see this shot’s picture."
                                            : " works from words, so it won’t see this shot’s pictures.")
                    : QString("%1 takes %2 picture%3 and this shot has %4.")
                          .arg(now.name)
                          .arg(now.maxRefs)
                          .arg(now.maxRefs == 1 ? "" : "s")
                          .arg(refs);
        return {{"reason", reason},
                {"blocking", !words},
                {"id", fit ? fit->id : QString()},
                {"name", fit ? fit->name : QString()}};
    } catch (const std::exception&) {
        return {};
    }
}

int Film::takeSeconds(const creative::Take& take) const {
    const auto job = std::ranges::find(queue.entries, take.operation, &Job::id);
    if (job != queue.entries.end() && job->request.seconds > 0)
        return job->request.seconds;
    return std::max(1, int(std::ceil(take.frames / std::max(1., editor.fps()) - .05)));
}
QString Film::takeStory(const QString& takeId) const {
    const auto* take = findTake(takeId);
    if (!take)
        return {};
    const auto words = creative::describedBy(take->prompt);
    // An edited take shows what the take before it showed, with one change.
    if (!take->base.isEmpty() && take->base != takeId && offered(take->route) &&
        route(take->route).referenceMode == ReferenceMode::VideoEdit)
        return (words + "\n\n" + takeStory(take->base)).trimmed();
    if (words.isEmpty() && !take->shot.isEmpty())
        return creative::describedBy(book.shot(take->shot).current().prompt);
    return words;
}
QVariantList Film::tweakModels(const QString& takeId, const QString& way) const {
    QVariantList rows;
    const auto* take = findTake(takeId);
    if (!take || take->sound)
        return rows;
    const int seconds = takeSeconds(*take);
    const auto refs = way == "look" ? 1 : take->shot.isEmpty() ? 0 : book.shot(take->shot).current().references.size();
    for (const auto& r : way == "edit" ? editCatalog() : catalog()) {
        if (!r.api() || r.task != Task::Motion || !available(r) || seconds > r.maxSeconds)
            continue;
        const bool fits = way == "edit"   ? seconds >= r.minSeconds
                          : way == "look" ? r.referenceMode == ReferenceMode::References
                                          : r.referenceMode == (refs ? ReferenceMode::References : ReferenceMode::None) &&
                                                refs <= r.maxRefs;
        if (fits && (way == "edit" || r.aspectRatios.contains(book.aspectRatio)))
            rows << modelRow(r);
    }
    return rows;
}
QString Film::preferredTweak(const QString& takeId, const QString& way) const {
    const auto rows = tweakModels(takeId, way);
    const auto* take = findTake(takeId);
    if (rows.isEmpty() || !take)
        return {};
    const auto first = rows.first().toMap()["id"].toString();
    const auto current = take->route.isEmpty() || take->route == "import" ? defaults()["motion"].toString() : take->route;
    QList<const Route*> routes;
    for (const auto& row : rows)
        routes << &route(row.toMap()["id"].toString());
    const auto* best = closest(current, routes);
    // Edit models are listed best first, and the cheapest one is noticeably softer.
    return way == "edit" && (!offered(current) || family(*best) != family(route(current))) ? first : best->id;
}
QVariantMap Film::estimateTweak(const QString& takeId, const QString& way, const QString& model) const {
    try {
        const auto* take = findTake(takeId);
        ensure(take, "Choose a take to change.");
        const auto& r = route(model);
        const int seconds = way == "edit" ? takeSeconds(*take) : coveringSeconds(r, takeSeconds(*take));
        auto result = estimate(model, 1, seconds);
        result["seconds"] = seconds;
        return result;
    } catch (const std::exception& e) {
        return {{"issue", QString::fromUtf8(e.what())}};
    }
}
void Film::tweakTake(const QString& takeId, const QString& way, const QString& direction,
                     const QString& detail, const QString& model) {
    if (!editor.editing() || editor.readOnly() || editor.busy())
        return;
    try {
        const auto* found = findTake(takeId);
        ensure(found && !found->sound && !found->shot.isEmpty(), "Choose a take of a shot to change.");
        ensure(!direction.trimmed().isEmpty(), "Describe what should be different in this take.");
        const auto take = *found;
        const auto& r = route(model);
        const auto& card = book.shot(take.shot);
        Request request = motion(card, model, int(book.takes.size()) + 1, book.aspectRatio);
        request.title = card.current().title;
        request.references.clear();
        QJsonObject origin{{"take", take.id}};
        if (way == "edit") {
            ensure(r.referenceMode == ReferenceMode::VideoEdit, "Choose a model that edits video.");
            request.prompt = creative::shotOrder({direction, detail, ShotOrder::Edit}, r.promptLimit());
            request.seconds = takeSeconds(take);
            editor.run("Preparing the take", true,
                       [this, request, take, origin, side = model.endsWith("-hd") ? 1080 : 720, project = folder,
                        path = takeFile(takeId), engine = editor.mediaEngine()](Workspace& w, const Work& work) mutable {
                           const auto file = creative::materialize(w.current().folder(), take, engine, work).file;
                           const int most = int(std::floor(request.seconds * file.source.rate.fps() + .5));
                           QTemporaryDir stage;
                           ensure(stage.isValid(), "Cannot stage this take.");
                           const auto excerpt = stage.filePath("take.mp4");
                           media::writeExcerpt(path, file, {0, std::min(file.source.frames, most)}, side,
                                               excerpt, work);
                           const auto digest = QString::fromStdString(media::hashFile(excerpt, work));
                           const auto kept = project + "/Assets/" + digest + ".mp4";
                           ensure(QDir().mkpath(project + "/Assets"), "Cannot prepare this take.");
                           if (!QFileInfo::exists(kept))
                               media::publish(excerpt, kept);
                           origin["video"] = digest;
                           request.model = QJsonDocument(origin).toJson(QJsonDocument::Compact);
                           return [this, request, epoch = generation] {
                               idle(epoch, [this, request] {
                                   try {
                                       enqueue(book, {request}, false);
                                   } catch (const std::exception& e) {
                                       editor.fail(QString::fromUtf8(e.what()));
                                   }
                               });
                           };
                       });
            return;
        }
        request.model = QJsonDocument(origin).toJson(QJsonDocument::Compact);
        request.seconds = coveringSeconds(r, takeSeconds(take));
        const bool look = way == "look";
        ensure(!look || r.referenceMode == ReferenceMode::References, "Choose a model that uses reference pictures.");
        request.prompt = creative::shotOrder(
            {direction, detail, look ? ShotOrder::NewOpening : ShotOrder::SameOpening}, r.promptLimit() - captionRoom);
        auto next = book;
        if (look) {
            ensure(creative::validDigest(take.poster), "This take has no picture to work from.");
            auto known = std::ranges::find_if(next.assets,
                                              [&](const creative::Asset& a) { return samePicture(a, take.poster); });
            QString asset = known == next.assets.end() ? QString() : known->id;
            if (asset.isEmpty()) {
                asset = next.addAsset("Set", uniqueAssetName(next, take.label + " look"), "Frame of a take");
                next.approve(next.offer(asset, "Wide", take.poster, "Take"));
            }
            for (const auto& version : next.asset(asset).versions)
                if (version.digest == take.poster && request.references.isEmpty())
                    request.references << creative::Reference{asset, version.id, version.view, version.digest};
        }
        for (const auto& ref : card.current().references)
            if (request.references.size() < r.maxRefs && !request.references.contains(ref))
                request.references << ref;
        enqueue(std::move(next), {request}, look);
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}
void Film::askAboutTake(const QString& takeId, const QString& text) {
    const auto wanted = text.trimmed();
    const auto* found = findTake(takeId);
    if (!found || found->sound || !mayConsult(wanted))
        return;
    creative::ShotQuestion question;
    question.request = wanted;
    question.frames = found->frames;
    question.fps = editor.fps();
    question.description = takeStory(takeId).left(6000);
    question.speeds = {100};
    consult(question,
            [take = *found, engine = editor.mediaEngine()](Workspace& w, const Work& work) {
                const auto asset = creative::materialize(w.current().folder(), take, engine, work);
                return std::pair{asset.preview, Span{0, asset.file.source.frames}};
            },
            [this, takeId](const creative::ShotAdvice& advice) {
                using Way = creative::ShotAdvice::Way;
                emit takeAdvised({{"takeId", takeId},
                                  {"method", advice.way == Way::Edit     ? "edit"
                                             : advice.way == Way::Remake ? "look"
                                             : advice.way == Way::Smooth ? "smooth"
                                                                         : "leave"},
                                  {"note", advice.note},
                                  {"prompt", advice.prompt}});
            });
}
} // namespace aureon::desktop
