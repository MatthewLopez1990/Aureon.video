#include "Film.hpp"
#include "Studio.hpp"
#include "creative/FilmPlan.hpp"
#include "creative/ShotWords.hpp"
#include "media/Codec.hpp"
#include <QRegularExpression>
#include <algorithm>
#include <tuple>

namespace aureon::desktop {
using namespace providers;
using media::ensure;
namespace {
struct Option {
    Request request;
    Money cost;
    int fit;
    QString reason;
};
using Choices = QList<Option>;

bool asksForStill(const QString& prompt) {
    static const QRegularExpression still(
        R"(\b(?:animate (?:this|the|my) (?:image|photo|still|frame)|(?:use|match|from) (?:the |this )?(?:start(?:ing)?|first|opening) frame|start (?:with|from) (?:this|the) (?:image|photo|still))\b)",
        QRegularExpression::CaseInsensitiveOption);
    return still.match(prompt).hasMatch();
}
bool compatibleInput(const Route& r, const creative::ShotVersion& shot) {
    if (shot.references.size() < r.minRefs || shot.references.size() > r.maxRefs)
        return false;
    // A character sheet or prop reference is not a composed opening frame.
    // Never interpret two unrelated subjects as first/last keyframes.
    if (shot.references.isEmpty())
        return r.referenceMode == ReferenceMode::None;
    if (asksForStill(shot.prompt))
        return r.referenceMode == ReferenceMode::StartFrame;
    return r.referenceMode == ReferenceMode::References;
}
int formatRank(const Route& model) {
    if (model.format.contains("480p") || model.name.contains("Draft"))
        return 0;
    if (model.format.contains("1080p"))
        return 3;
    return model.format.contains("Pro") ? 2 : 1;
}
QString reasonFor(const Route& r, const Request& request) {
    QString input = "Text only";
    if (r.referenceMode == ReferenceMode::References)
        input = request.references.size()==1 ? "New scene with 1 reference" : QString("New scene with %1 references").arg(request.references.size());
    if (r.referenceMode == ReferenceMode::StartFrame)
        input = "Animate the requested starting frame";
    return input + "  ·  " + r.format + "  ·  " + request.effectiveAspectRatio() +
           (request.nativeAudio ? "  ·  sound on" : "");
}
// Carry the cut point, not an entire neighboring prompt or an extra image upload.
QString linkDirection(const creative::Book& book, const creative::Shot& card) {
    QStringList lines{"Keep the same rendering style, subject proportions, palette and lighting."};
    const creative::Shot* prior = nullptr;
    for (const auto& candidate : book.shots) {
        if (candidate.id == card.id)
            break;
        if (!candidate.archived)
            prior = &candidate;
    }
    if (prior && prior->current().scene == card.current().scene) {
        const auto previous = creative::withoutPictures(book, prior->current().prompt)
                                  .section('\n', 0, 0)
                                  .simplified()
                                  .right(190);
        if (!previous.isEmpty())
            lines << "Previous shot ends here (context only, do not replay): " + previous;
    }
    return card.current().prompt + "\n" + lines.join('\n');
}

// Select a single endpoint that really fits every shot and the combined budget.
// If nothing fits the budget, return the cheapest common quote for review.
Money chooseConsistent(QList<Choices>& board, Money room, bool economy) {
    struct Common {
        QString id;
        Money cost;
        int fit;
    };
    QList<Common> common;
    for (const auto& option : board.first()) {
        Common candidate{option.request.route, 0, 0};
        bool fits = true;
        for (const auto& row : board) {
            auto found = std::ranges::find_if(
                row, [&](const Option& o) { return o.request.route == candidate.id; });
            if (found == row.end()) {
                fits = false;
                break;
            }
            candidate.cost += found->cost;
            candidate.fit += found->fit;
        }
        if (fits)
            common.append(candidate);
    }
    ensure(!common.empty(), "No single model fits every shot. Match the input types and lengths, "
                            "or turn off One model to allow different models.");
    const auto best = std::ranges::min_element(common, {}, [=](const Common& c) {
        return std::tuple(c.cost > room, c.cost <= room && !economy ? -c.fit : 0, c.cost, c.id);
    });
    for (auto& row : board) {
        auto match =
            std::ranges::find_if(row, [&](const Option& o) { return o.request.route == best->id; });
        std::iter_swap(row.begin(), match);
    }
    return best->cost;
}
// A complete, affordable set takes precedence over spending the whole budget
// on the first shot. Start with the cheapest compatible set, then spend the
// remaining allowance on the smallest upgrades first.
Money choose(QList<Choices>& board, bool economy, Money room) {
    Money total = 0;
    struct Upgrade {
        int shot;
        int option;
        Money extra;
    };
    QList<Upgrade> upgrades;
    for (int i = 0; i < board.size(); ++i) {
        auto& row = board[i];
        std::ranges::sort(row, [](const Option& a, const Option& b) {
            return std::tuple(a.cost, -a.fit, a.request.route) <
                   std::tuple(b.cost, -b.fit, b.request.route);
        });
        total += row.first().cost;
        int best = row.first().fit;
        for (int j = 1; j < row.size(); ++j)
            if (row[j].fit > best) {
                upgrades.append({i, j, row[j].cost - row.first().cost});
                best = row[j].fit;
            }
    }
    if (economy)
        return total;
    std::ranges::stable_sort(upgrades, {}, &Upgrade::extra);
    for (auto u : upgrades) {
        auto& row = board[u.shot];
        const auto next = total - row.first().cost + row[u.option].cost;
        if (next <= room) {
            row.swapItemsAt(0, u.option);
            total = next;
        }
    }
    return total;
}
} // namespace

// Every shot is made on its own, so what the film shares is told to each of them.
QVariantMap Film::sharedDirection() const {
    // Earlier versions kept the look on one computer.
    const auto look = book.shared.look.isEmpty()
                          ? editor.settings.value("continuity/" + budgetKey()).toString()
                          : book.shared.look;
    return {{"look", look}, {"narrator", book.shared.narrator}, {"music", book.shared.music}};
}
void Film::shareDirection(const QString& look, const QString& narrator, bool music) {
    try {
        auto next = book;
        next.share({look, narrator, music});
        if (next.shared != book.shared)
            mutate([shared = next.shared](creative::Book& changed, Project&) { changed.shared = shared; });
        editor.settings.remove("continuity/" + budgetKey());
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}
QVariantMap Film::matchVideos(const QString& scope, const QString& id, bool sound, bool economy,
                              bool continuity, const QString& direction, const QString& styleId) {
    matches.reset();
    try {
        ensure(editor.editing() && !editor.readOnly() && !editor.busy() && !working(),
               "Finish the current task before matching video models.");
        ensure(online(), "Connect a video provider and enable online access first.");
        ensure(queue.issue.isEmpty(), queue.issue);
        ensure(direction.size() <= 320 && !direction.contains('@'),
               "Use a film direction up to 320 characters. Attach images on the shots themselves.");
        const bool draft = scope == "draft";
        const bool assets = scope == "assets";
        VideoReview review{creative::fresh(), book, {}, draft};
        if (continuity)
            review.next.share({direction, book.shared.narrator, book.shared.music});
        QStringList ids;
        if (draft) {
            ensure(writing && writing->kind == "shots" && canPlanShots() &&
                       (scriptBase == book.versionStamp || book.scriptText() == draftStory),
                   "The shot plan changed. Request a fresh plan.");
            // Bind the unabridged draft once. Binding to the manual model first could
            // silently lose every picture or truncate a cast to just one person.
            const auto& selected = route(defaults()["motion"].toString());
            const auto shots =
                creative::bindShots(storyBeats, book, selected.maxRefs ? route("local.story") : selected,
                                    passage, directed, textPlan());
            for (const auto& shot : shots)
                ids << review.next.saveShot({}, shot.title, shot.prompt, shot.seconds, shot.scene);
        } else {
            ensure((scope == "shot" && !id.isEmpty()) ||
                       ((scope == "missing" || assets) && id.isEmpty()),
                   "Choose a shot or the missing set.");
            ids = videoTargets(id);
        }
        ensure(!ids.isEmpty(), "No shots need a take.");
        QSet<QString> revisions;
        int previousOrders = 0;
        if (assets) {
            for (const auto& cardId : ids) {
                const auto original = book.shot(cardId).current();
                if (!original.references.isEmpty())
                    continue;
                const auto guided = creative::bindShots({original}, book, route("local.story")).first();
                ensure(!guided.references.empty(), QString("“%1” has no named approved image. Edit the "
                                                           "shot and add an @mention from Assets.")
                                                       .arg(original.title));
                review.next.saveShot(cardId, original.title, guided.prompt, original.seconds,
                                     original.scene);
                revisions.insert(cardId);
            }
        }
        if (continuity && !styleId.isEmpty()) {
            const auto& style = book.asset(styleId);
            ensure(style.kind == "Style" && style.latest("Look"), "Choose an approved style image.");
            for (const auto& cardId : ids) {
                const auto& card = review.next.shot(cardId);
                ensure(!review.next.outdated(card),
                       "Refresh the references for " + card.current().title + " first.");
                const auto shot = card.current();
                if (std::ranges::any_of(shot.references,
                                        [&](const auto& ref) { return ref.asset == styleId; }))
                    continue;
                ensure(!asksForStill(shot.prompt), "A starting frame cannot also serve as a shared "
                                                   "style. Clear the style image for this shot.");
                ensure(std::ranges::none_of(
                           shot.references,
                           [&](const auto& ref) { return book.asset(ref.asset).kind == "Style"; }),
                       "A different style is already pinned to “" + shot.title +
                           "”. Review its images first.");
                review.next.saveShot(cardId, shot.title, shot.prompt + "\n@" + style.alias + ".look",
                                     shot.seconds, shot.scene);
                if (!draft)
                    revisions.insert(cardId);
            }
        }
        for (const auto& cardId : revisions)
            if (queue.pendingFor(motion(book.shot(cardId), "local.story", 0)))
                ++previousOrders;
        const auto& preferred = route(defaults()["motion"].toString());
        QList<Choices> board;
        for (const auto& cardId : ids) {
            const auto& card = review.next.shot(cardId);
            const auto& shot = card.current();
            if (const auto* pendingJob = queue.pendingFor(motion(card, preferred.id, 0)))
                return {{"issue", pendingMessage(*pendingJob)}, {"jobId", pendingJob->id}};
            ensure(!review.next.outdated(card), "Refresh the references for " + shot.title + " first.");
            QSet<QString> actors;
            for (const auto& ref : shot.references)
                if (review.next.asset(ref.asset).kind == "Character")
                    actors.insert(ref.asset);
            const auto linked = continuity ? linkDirection(review.next, card) : QString();
            Choices row;
            for (const auto& r : catalog()) {
                if (r.task != Task::Motion || !r.api() || r.unitCost < 0 || !available(r) ||
                    !compatibleInput(r, shot) || !validDuration(r, shot.seconds) ||
                    !r.aspectRatios.contains(book.aspectRatio) || (sound && !r.audioToggle()))
                    continue;
                auto req =
                    motion(card, r.id, int(book.takes.size() + board.size() + 1), book.aspectRatio);
                if (continuity)
                    req.prompt = linked;
                bindAccount(req);
                req.nativeAudio = sound;
                auto sent = req;
                sent.prompt = creative::wordsFor(req, review.next);
                if (!explain(sent).isEmpty())
                    continue;
                const bool ensemble = actors.size() > 1 && r.id == "fal.kling4-reference";
                const int fit = (ensemble ? 4 : 0) + formatRank(r) * 4 +
                                (r.service == preferred.service ? 2 : 0) +
                                (r.id == preferred.id ? 1 : 0);
                row.append({req, quote(req), fit,
                            ensemble
                                ? "Separate image cues for multiple characters  ·  " + reasonFor(r, req)
                                : reasonFor(r, req)});
            }
            ensure(
                !row.empty(),
                QString(
                    "No priced, connected model fits “%1” (%2 s, %3, %4 images%5). "
                    "Adjust the length or inputs, connect another provider, or choose a model manually.")
                    .arg(shot.title)
                    .arg(shot.seconds)
                    .arg(book.aspectRatio)
                    .arg(shot.references.size())
                    .arg(sound ? ", sound on" : ""));
            board.append(std::move(row));
        }
        const auto spent = queue.exposure();
        const Money room = limit() < 0 ? std::numeric_limits<Money>::max()
                                       : std::max<Money>(0, limit() - spent.reserved - spent.settled);
        const Money total =
            continuity ? chooseConsistent(board, room, economy) : choose(board, economy, room);
        QVariantList rows;
        for (const auto& choices : board) {
            const auto& option = choices.first();
            auto& req = option.request;
            const auto& r = route(req.route);
            review.requests.append(req);
            rows.append(QVariantMap{{"route", r.id},
                                    {"name", r.name},
                                    {"provider", serviceName(r.service)},
                                    {"elo", modelElo(r)},
                                    {"account", req.account},
                                    {"price", amount(option.cost)},
                                    {"title", req.title},
                                    {"seconds", req.seconds},
                                    {"reason", option.reason},
                                    {"prompt", creative::wordsFor(req, review.next)},
                                    {"references", describeRefs(req.references)}});
        }
        QVariantMap result{{"price", amount(total)}, {"rows", rows}};
        if (!revisions.empty())
            result["revised"] = int(revisions.size());
        if (previousOrders)
            result["previousOrders"] = previousOrders;
        if (limit() >= 0 && spent.unknown)
            result["issue"] = "Resolve the unknown charge before generating.";
        else if (total > room)
            result["issue"] = QString(continuity ? "The lowest single-model total is "
                                                 : "The lowest compatible total is ") +
                              amount(total) + ". Remaining budget is " + amount(room) + ".";
        else {
            result["token"] = review.token;
            matches = std::move(review);
        }
        return result;
    } catch (const std::exception& e) {
        return {{"issue", QString::fromUtf8(e.what())}};
    }
}

void Film::generateMatched(const QString& token) {
    if (!matches || token != matches->token || editor.busy() || working())
        return editor.fail("This model review changed. Match the shots again.");
    auto review = std::move(*matches);
    matches.reset();
    try {
        const auto first = review.requests.first().shot;
        const bool saveShots =
            review.draft || review.next.shared != book.shared || std::ranges::any_of(review.requests, [this](const Request& request) {
                return request.revision != book.shot(request.shot).number();
            });
        enqueue(std::move(review.next), std::move(review.requests), saveShots,
                [this, first, draft = review.draft] {
                    if (draft)
                        discardSuggestion();
                    emit showRoom("Shots");
                    emit focusShot(first);
                });
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}
} // namespace aureon::desktop
