#include "Film.hpp"
#include "Scoring.hpp"
#include "Studio.hpp"
#include "media/Codec.hpp"
#include "media/Graphics.hpp"
#include "media/Music.hpp"

namespace aureon::desktop {
namespace {
using namespace creative;
using media::ensure;
using media::Work;
// What the filmmaker should know once the cut is on the timeline.
struct Outcome {
    int shots = 0;
    bool deaf = false, firstPass = false, ownScore = false;
    QString score;
};
QString summary(const Outcome& o, const QString& seconds) {
    QStringList parts{QString("%1 shots · %2 s").arg(o.shots).arg(seconds)};
    if (!o.score.isEmpty())
        parts << QString("“%1” on the Score track").arg(o.score);
    QString text = parts.join(" · ") + ". Your original is in the project bin.";
    if (o.deaf)
        text += " Your ChatGPT plan could not hear the sound, so it judged the pictures.";
    if (o.firstPass)
        text += " The second look was unavailable, so this is the first pass.";
    if (o.ownScore)
        text += " The composer was unavailable, so the built-in one wrote the score.";
    return text;
}
Pace paceNamed(const QString& name) {
    return name == "dialogue" ? Pace::Dialogue : name == "highlights" ? Pace::Highlights : Pace::Story;
}
// Watch everything, decide, then watch the result once more.
EditPlan direct(const Dailies& footage, const Assignment& a, const Sequence& original, const media::PreviewMap& sources,
                const std::string& logo, const QString& binding, const providers::Runtime& backend, const Work& work, Outcome& outcome) {
    const Work quiet{work.cancelled, {}};
    const auto ask = [&](const providers::SdkRequest& request, int percent) {
        work.check();
        if (work.progress)
            work.progress(percent);
        return backend.clients.run(request, backend.gate, work);
    };
    const auto first = ask(askForPlan(footage, a, binding, quiet), 18);
    outcome.deaf = !first.heard;
    const auto plan = readPlan(first.output, footage, a);
    try {
        const auto cut = applyEdits(blankFrom(original), produce(footage, plan, a, original, sources, logo, quiet));
        return revisePlan(ask(askForReview(footage, a, plan, cut, sources, binding, quiet), 52).output, plan, footage, a);
    } catch (const std::exception&) {
        work.check();
        ensure(backend.gate->load(), "Online editing was disabled.");
        outcome.firstPass = true;
        return plan;
    }
}
Score scoreFor(const Composer& who, const Scoring& s, const providers::Runtime& backend, const Work& work, Outcome& outcome) {
    try {
        return compose(who, s, backend, work);
    } catch (const std::exception&) {
        work.check();
        ensure(backend.gate->load(), "Online editing was disabled.");
        outcome.ownScore = true;
        return compose({}, s, backend, work);
    }
}
} // namespace
void Film::quickEdit(const QString& brief, bool useAstra, const QUrl& logo, const QString& pacing, int seconds, bool keepShots, bool score) {
    if (editor.busy() || editor.readOnly() || !editor.ready())
        return;
    const auto binding = savedPlan("chatgpt")["binding"].toString();
    if (useAstra && (!online() || binding.isEmpty()))
        return editor.fail("Enable online connections and connect ChatGPT in Connections first.");
    if (seconds < 0 || seconds > maxProgramSeconds || brief.size() > 1600)
        return editor.fail("Choose up to 1,800 seconds and a direction up to 1,600 characters.");
    const Assignment wanted{brief.trimmed(), book.scriptText(), paceNamed(pacing), seconds, keepShots, score, !logo.isEmpty()};
    const auto name = QString(keepShots ? "Polished cut %1" : useAstra ? "Director’s cut %1" : "Quick cut %1").arg(editor.sequenceList().size() + 1);
    const bool clear = score && media::canLiftMusic();
    editor.run(useAstra ? "Astra is watching and editing your film" : keepShots ? "Polishing your cut" : "Making a quick cut", true,
               [this, wanted, name, logo, useAstra, binding, clear, voices = narrator.originals, known = clearing, view = editor.state->view, sources = editor.state->sources,
                speech = editor.state->speech, book = book, listener = editor.paths.listener, engine = editor.mediaEngine(),
                backend = runtime](Workspace& w, const Work& whole) mutable -> Studio::Finish {
                   const auto folder = w.current().folder();
                   const auto mark = logo.isEmpty() ? std::string{} : media::readLogo(logo);
                   // A film with one score starts from shots without music of their own.
                   const int start = clear ? 35 : 0;
                   const auto work = stepOf(whole, start, 100);
                   auto words = listenTo(w, listener, speech, stepOf(work, 0, 12));
                   Tape tape(folder, view.library, sources, engine, Work{work.cancelled, {}});
                   auto cleared = clear ? clearMusic(tape, view.sequence, known, voices, words, stepOf(whole, 8, start)) : Cleared{known, {}, {}, {}};
                   for (const auto& [sound, source] : cleared.now)
                       sources.try_emplace(source.id, tape.opened(source.id));
                   auto said = cleared.words;
                   words.insert(said.begin(), said.end());
                   const auto shown = withSounds(view.sequence, cleared.now);
                   // A new score takes the place of an old one. An old one that stays still covers the whole film.
                   const auto earlier = filmScore(view, folder, engine);
                   const auto original = rejoined(wanted.score ? withoutScore(shown, earlier) : shown, recordingsBehind(cleared.known, voices));
                   auto a = wanted;
                   a.score = wanted.score || earlier;
                   Outcome outcome;
                   const auto footage = gather(original, words, sources, notesFrom(book), a.keepShots, work);
                   const auto plan = useAstra ? direct(footage, a, original, sources, mark, binding, *backend, work, outcome)
                                              : localPlan(footage, a, work);
                   outcome.shots = int(plan.cuts.size());
                   auto edits = produce(footage, plan, a, original, sources, mark, Work{work.cancelled, {}});
                   auto command = view.command(Draft{newId(), name.toStdString(), {}, true});
                   if (wanted.score) {
                       if (work.progress)
                           work.progress(68);
                       const auto cut = applyEdits(blankFrom(original), edits);
                       const auto shots = shotsOf(cut);
                       Scoring s{commissionFor(footage, plan, shots, cut, words), useAstra ? showFilm(footage, plan, shots, work) : QByteArray{}, {}, {}, {}};
                       s.film.direction = a.brief;
                       s.film.story = a.story;
                       const auto music = scoreFor(useAstra ? Composer{"chatgpt", binding} : Composer{}, s, *backend, work, outcome);
                       work.check();
                       if (work.progress)
                           work.progress(92);
                       said.merge(layScore(folder, engine, cut, music, playScore(music, s.film.seconds, Work{work.cancelled, {}}), s.film.lines, nullptr, edits, command.incoming, work));
                       outcome.score = music.title;
                   }
                   std::get<Draft>(command.operation).edits = std::move(edits);
                   work.check();
                   keepSounds(w, cleared.incoming, cleared.known);
                   auto next = w.edit(command, work);
                   if (!said.empty())
                       next = w.keepSpeech(said, work);
                   return [this, outcome, known = std::move(cleared.known), next = std::move(next)]() mutable {
                       clearing = std::move(known);
                       editor.publish(std::move(next));
                       emit showRoom("Edit");
                       emit editor.notice(summary(outcome, editor.seconds(editor.duration())));
                   };
               });
}
} // namespace aureon::desktop
