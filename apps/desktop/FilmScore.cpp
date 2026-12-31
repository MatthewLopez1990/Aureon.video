#include "Film.hpp"
#include "Scoring.hpp"
#include "Studio.hpp"
#include "creative/LocalMedia.hpp"
#include "creative/LocalProvider.hpp"
#include "media/Codec.hpp"
#include "media/Music.hpp"
#include <QJsonDocument>
#include <algorithm>
#include <cmath>

// One score for the whole film, in place of the music its shots came with.
namespace aureon::desktop {
using namespace creative;
using media::ensure;
using media::Work;
namespace {
double secondsIn(const Sequence& seq) { return seq.length() / seq.rate.fps(); }
// Shots on locked tracks keep their sound, and the editor should know why.
QString keptSounds(int locked) {
    return !locked ? QString() : locked == 1 ? QString(" One shot on a locked track kept its own sound.") : QString(" %1 shots on locked tracks kept their own sound.").arg(locked);
}
QString scoreNotice(const QString& title, const Cleared& cleared) {
    return QString("“%1” is under your film on its own track").arg(title) +
           (cleared.now.empty() ? "." : ", and the music your shots came with is gone.") + keptSounds(cleared.locked) + " Undo takes it back.";
}
} // namespace

QVariantMap Film::score() const {
    if (!editor.state)
        return {};
    const auto found = filmScore(editor.state->view, editor.state->folder, editor.mediaEngine());
    if (!found)
        return {};
    return {{"title", found->notes.title}, {"about", found->notes.about}, {"clip", QString::fromStdString(found->clip.id)}};
}
QVariantMap Film::scoring() const {
    const bool open = editor.state.has_value();
    return {{"canClear", media::canLiftMusic()},
            {"cleared", open && !clearedClips(editor.state->view.sequence, clearing).empty()},
            {"shots", open && !soundsToClear(editor.state->view.sequence, clearing, narrator.originals, editor.state->view.library).empty()},
            {"underway", scoreUnderway()},
            {"waiting", !scoreUnderway() && waitingScore() != nullptr}};
}
QVariantList Film::composers() const {
    QVariantList list;
    for (const auto& value : subscriptions()) {
        const auto plan = value.toMap();
        const auto id = plan["id"].toString();
        if (online() && plan["connected"].toBool() && plan["installed"].toBool() && (id == "chatgpt" || id == "claude"))
            list.append(QVariantMap{{"id", id}, {"name", (id == "chatgpt" ? "GPT-6.3 Astra · " : "Claude · ") + plan["label"].toString()}});
    }
    list.append(QVariantMap{{"id", "local"}, {"name", "Built in · no AI"}});
    return list;
}
QVariantList Film::performers() const {
    QVariantList list;
    for (const auto& r : providers::scoreCatalog())
        list.append(QVariantMap{{"id", r.id}, {"name", r.name}});
    list.append(QVariantMap{{"id", ""}, {"name", "Built-in orchestra"}});
    return list;
}
QVariantMap Film::estimateScore(const QString& performer) const {
    if (!editor.state || !providers::playsScores(performer))
        return {{"price", providers::amount(0)}, {"cost", 0}};
    const auto& r = providers::route(performer);
    const double seconds = secondsIn(editor.state->view.sequence);
    providers::Request q;
    q.route = performer;
    q.seconds = int(std::ceil(seconds));
    const QString issue = seconds < shortestPlayed   ? "Music needs a cut of at least 3 seconds."
                          : seconds > longestPlayed ? "A score can be up to 10 minutes long. Shorten the cut, or let the built-in orchestra play."
                                                    : "";
    return orderTerms(r, providers::quote(q), issue);
}
int Film::scoreUnderway() const {
    return int(std::ranges::count_if(queue.entries, [](const providers::Job& job) { return job.request.score() && job.underway(); }));
}
const providers::Job* Film::orderedScore() const {
    const auto last = std::find_if(queue.entries.crbegin(), queue.entries.crend(), [](const providers::Job& job) { return job.request.score(); });
    return last == queue.entries.crend() ? nullptr : &*last;
}
const Take* Film::waitingScore() const {
    const auto* job = orderedScore();
    if (!job || job->phase != providers::Phase::Ready || job->id == placedScore)
        return nullptr;
    const auto take = std::ranges::find(book.takes, job->id, &Take::operation);
    return take == book.takes.end() || take->removed || take->cancelled ? nullptr : &*take;
}

void Film::makeScore(const QString& direction, const QString& service, bool revise, const QString& performer, bool clear) {
    if (editor.busy() || editor.readOnly() || !editor.ready())
        return;
    Composer who;
    if (service != "local") {
        who = {service, savedPlan(service)["binding"].toString()};
        if (!online() || who.binding.isEmpty())
            return editor.fail("Turn on online access and connect this composer in Connections first.");
    }
    if (direction.size() > 1000)
        return editor.fail("Shorten the direction to 1,000 characters.");
    if (scoreUnderway())
        return editor.fail("A score is being played for this film. It goes in when it is ready.");
    if (const auto issue = estimateScore(performer)["issue"].toString(); !issue.isEmpty())
        return editor.fail(issue);
    clear = clear && media::canLiftMusic();
    const auto label = clear ? "Replacing the music in your film" : who.service.isEmpty() ? "Writing a score" : "Composing a score to your film";
    editor.run(
        label, true,
        [this, who, direction, revise, performer, clear, voices = narrator.originals, known = clearing, view = editor.state->view, sources = editor.state->sources,
         speech = editor.state->speech, book = book, listener = editor.paths.listener, engine = editor.mediaEngine(),
         backend = runtime](Workspace& w, const Work& work) -> Studio::Finish {
            const auto folder = w.current().folder();
            const auto earlier = filmScore(view, folder, engine);
            const auto cut = withoutScore(view.sequence, earlier);
            const auto words = listenTo(w, listener, speech, stepOf(work, 0, 8));
            auto s = scoringOf(rejoined(cut, recordingsBehind(known, voices)), words, sources, book, who.service == "chatgpt", Work{work.cancelled, {}});
            s.film.direction = direction;
            s.performer = performer.isEmpty() ? Performer::Orchestra : Performer::Service;
            if (earlier && (revise || who.service.isEmpty()))
                s.previous = writeScore(earlier->notes);
            if (earlier && revise && who.service == "chatgpt")
                s.heard = hearFilm(view.sequence, sources, Work{work.cancelled, {}});
            if (work.progress)
                work.progress(12);
            Tape tape(folder, view.library, sources, engine, Work{work.cancelled, {}});
            auto [cleared, score] = together(
                stepOf(work, 12, 85),
                [&](const Work& side) { return clear ? clearMusic(tape, cut, known, voices, words, side) : Cleared{known, {}, {}, {}}; },
                [&](const Work& main) { return compose(who, s, *backend, main); });
            work.check();
            if (work.progress)
                work.progress(88);
            if (s.performer == Performer::Service) {
                // The sounds without music wait in the project, and go in together with the score.
                const auto request = scoreRequest(performer, score, view.sequence, clear);
                keepSounds(w, cleared.incoming, cleared.known);
                auto state = w.keepSpeech(cleared.words, work);
                return [this, request, known = std::move(cleared.known), state = std::move(state)]() mutable {
                    clearing = std::move(known);
                    editor.publish(std::move(state));
                    idle(generation, [this, request] {
                        try {
                            enqueue(this->book, {request}, false);
                        } catch (const std::exception& e) {
                            editor.fail(QString::fromUtf8(e.what()));
                        }
                    });
                };
            }
            const auto pcm = playScore(score, s.film.seconds, Work{work.cancelled, {}});
            return putIn(w, engine, view, score, pcm, s.film.lines, std::move(cleared), work);
        });
}
providers::Request Film::scoreRequest(const QString& performer, const Score& score, const Sequence& cut, bool clear) {
    const double seconds = secondsIn(cut);
    providers::Request q;
    q.route = performer;
    q.title = "Score · " + (score.title.isEmpty() ? QString("Untitled") : score.title);
    q.prompt = (score.about.isEmpty() ? q.title : score.about).left(providers::route(performer).promptLimit());
    q.seconds = int(std::ceil(seconds));
    q.model = QJsonDocument(QJsonObject{{"plan", musicPlan(score, seconds)},
                                        {"score", QString::fromUtf8(scoreNote(score, seconds))},
                                        {"cut", QString::fromStdString(cut.id)},
                                        {"clear", clear}})
                  .toJson(QJsonDocument::Compact);
    return q;
}
// Puts a score and the shots without their music into the cut, as one step that undo takes back.
std::function<void()> Film::putIn(Workspace& w, const media::Engine& engine, const ProjectView& view, const Score& score, const QByteArray& pcm,
                                  const std::vector<std::pair<double, double>>& lines, Cleared cleared, const Work& work, const QString& order) {
    const auto folder = w.current().folder();
    const auto earlier = filmScore(view, folder, engine);
    auto edits = changesBetween(view.sequence, withSounds(view.sequence, cleared.now));
    std::vector<MediaFile> incoming;
    cleared.words.merge(layScore(folder, engine, view.sequence, score, pcm, lines, earlier ? &earlier->clip : nullptr, edits, incoming, work));
    auto command = view.command(std::move(edits));
    command.incoming = std::move(incoming);
    work.check();
    keepSounds(w, cleared.incoming, cleared.known);
    w.edit(command, work);
    if (!order.isEmpty())
        w.current().put({{placedScoreKey, w.current().document(placedScoreKey).version, order.toStdString()}});
    auto state = w.keepSpeech(cleared.words, work);
    return [this, order, state = std::move(state), known = std::move(cleared.known), told = scoreNotice(score.title, cleared)]() mutable {
        clearing = std::move(known);
        if (!order.isEmpty())
            placedScore = order;
        editor.publish(std::move(state));
        emit editor.notice(told);
    };
}
void Film::settleScore() {
    if (!scoreArrived || scoreUnderway())
        return;
    scoreArrived = false;
    if (waitingScore())
        placeScore();
}
void Film::placeScore() {
    if (editor.busy())
        return idle(generation, [this] { placeScore(); });
    const auto* take = waitingScore();
    if (!take || !editor.ready() || editor.readOnly())
        return;
    const auto order = QJsonDocument::fromJson(orderedScore()->request.model.toUtf8()).object();
    if (order["cut"].toString().toStdString() != editor.state->view.sequence.id)
        return emit editor.notice("Your score is ready. Open the cut it is for, choose Score in Sound, and put it in.");
    editor.run("Putting the score in your film", true,
               [this, take = *take, order, voices = narrator.originals, known = clearing, view = editor.state->view, sources = editor.state->sources,
                speech = editor.state->speech, engine = editor.mediaEngine()](Workspace& w, const Work& work) -> Studio::Finish {
                   const Work quiet{work.cancelled, {}};
                   const auto folder = w.current().folder();
                   const auto score = readNote(order["score"].toString().toUtf8());
                   ensure(score.has_value(), "This score lost its description. Make it again.");
                   const auto pcm = materialize(folder, take, engine, quiet).preview->pcm;
                   Tape tape(folder, view.library, sources, engine, quiet);
                   const bool clear = order["clear"].toBool();
                   const auto cut = withoutScore(view.sequence, filmScore(view, folder, engine));
                   auto cleared = clear ? clearMusic(tape, cut, known, voices, speech, stepOf(work, 0, 90)) : Cleared{known, {}, {}, {}};
                   return putIn(w, engine, view, *score, pcm, linesSaid(cut, speech), std::move(cleared), work, take.operation);
               });
}
void Film::takeMusicOut() {
    if (editor.busy() || editor.readOnly() || !editor.ready())
        return;
    if (!media::canLiftMusic())
        return editor.fail("Taking music out of shots needs Aureon on a Mac.");
    editor.run("Taking the music out of your shots", true,
               [this, voices = narrator.originals, known = clearing, view = editor.state->view, sources = editor.state->sources, speech = editor.state->speech,
                engine = editor.mediaEngine()](Workspace& w, const Work& work) -> Studio::Finish {
                   Tape tape(w.current().folder(), view.library, sources, engine, Work{work.cancelled, {}});
                   auto cleared = clearMusic(tape, view.sequence, known, voices, speech, work);
                   auto edits = changesBetween(view.sequence, withSounds(view.sequence, cleared.now));
                   const bool found = !edits.empty();
                   work.check();
                   keepSounds(w, cleared.incoming, cleared.known);
                   if (found)
                       w.edit(view.command(std::move(edits)), work);
                   auto state = w.keepSpeech(cleared.words, work);
                   const auto told = (found ? QString("The music your shots came with is gone. Voices, water, wind and rooms stay.") : QString("There is no music in your shots.")) +
                                     keptSounds(cleared.locked) + (found ? " Undo brings it back." : "");
                   return [this, told, known = std::move(cleared.known), state = std::move(state)]() mutable {
                       clearing = std::move(known);
                       editor.publish(std::move(state));
                       emit editor.notice(told);
                   };
               });
}
void Film::ownMusic() {
    if (editor.busy() || editor.readOnly() || !editor.ready())
        return;
    const auto& view = editor.state->view;
    auto edits = changesBetween(view.sequence, withOwnMusic(view.sequence, clearing, view.library));
    if (edits.empty())
        return editor.fail("Your shots already play their own sound.");
    editor.run("Bringing your shots’ music back", true, [this, command = view.command(std::move(edits))](Workspace& w, const Work& work) {
        return [this, state = w.edit(command, work)]() mutable {
            editor.publish(std::move(state));
            emit editor.notice("Your shots play their own music again.");
        };
    });
}
} // namespace aureon::desktop
