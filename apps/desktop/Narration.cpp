#include "Film.hpp"
#include "Scoring.hpp"
#include "Studio.hpp"
#include "creative/Listener.hpp"
#include "creative/LocalMedia.hpp"
#include "creative/LocalProvider.hpp"
#include "media/Codec.hpp"
#include "media/Sound.hpp"
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace aureon::desktop {
using namespace creative;
using media::ensure;
using media::Moment;
using media::Work;
namespace {
constexpr auto narratorRoute = "fal.narrator", readyRoute = "fal.voices";
constexpr int firstSeed = 7; // The same for every line, so they sound like one session.

void saveNarration(Workspace& w, const Narration& n) {
    w.current().put({{narrationKey, w.current().document(narrationKey).version, writeNarration(n)}});
}
// The recordings behind earlier narrations. One that was deleted leaves the narrated sound as it is.
std::map<Id, Source> recordings(const Library& library, const std::map<Id, Id>& originals) {
    std::map<Id, Source> found;
    for (const auto& [sound, source] : originals)
        if (const auto file = library.find(source); file != library.end())
            found.emplace(source, file->second.source);
    return found;
}
// The cut as its shots came, which is what every new voice starts from. Music that was taken out is in it again.
Sequence withOwnSound(const ProjectView& view, const Narration& n, const Clearing& c) {
    return restored(withOwnMusic(view.sequence, c, view.library), n, recordings(view.library, n.originals));
}
// How much the cut turns a line up or down, in dB.
double gainOf(const Sequence& seq, const Line& line) {
    for (const auto& clip : seq.clips)
        if (clip.sound && clip.audioSource().id == line.source && clip.sound->covers(line.frames.first))
            return 20 * std::log10(std::max(.01, clip.mix.gain * volumeOf(clip, seq.rate, line.at) * seq.audio[clip.sound->lane].gain));
    return 0;
}
// Every line is as loud in the film as the usual old one, whatever its shot was turned to.
std::vector<double> levelsFor(const Sequence& seq, const std::vector<Line>& lines, Tape& tape) {
    constexpr double usual = -20;
    std::vector<double> heard, gains;
    for (const auto& line : lines) {
        gains.push_back(gainOf(seq, line));
        if (const double level = media::integratedLoudness(tape.voice(line.source), line.at.first, line.at.end); level > -60)
            heard.push_back(level + gains.back());
    }
    std::ranges::sort(heard);
    const double target = heard.empty() ? usual : heard[heard.size() / 2];
    for (auto& gain : gains)
        gain = std::clamp(target - gain, -40., -12.);
    return gains;
}
struct Placed {
    size_t line;
    NewLine sound;
};
// The new readings of one recording, each in its moment. `order` holds every line of it, said again or not.
std::vector<Placed> fitted(const Sequence& seq, const std::vector<Line>& lines, const std::vector<size_t>& order,
                           const std::map<size_t, QByteArray>& readings, const std::vector<double>& levels) {
    std::vector<Placed> result;
    Sample previous = 0;
    for (const auto i : order) {
        const auto& old = lines[i].at;
        if (const auto reading = readings.find(i); reading == readings.end())
            previous = old.end;
        else {
            result.push_back({i, {old, reading->second, fitLine(old, roomFor(seq, lines, i, previous), reading->second.size() / 4), levels[i]}});
            previous = result.back().sound.at().end;
        }
    }
    return result;
}
// What the finished recording says and when. Marks the lines that need another listen.
Transcript transcriptOf(Transcript words, const std::vector<Placed>& fresh, const Transcript& heard, std::vector<Line>& lines) {
    std::erase_if(words, [&](const Word& word) {
        return std::ranges::any_of(fresh, [&](const Placed& p) { return word.start < p.sound.old.end && p.sound.old.first < word.end; });
    });
    for (const auto& placed : fresh) {
        auto& line = lines[placed.line];
        const auto place = placed.sound.at();
        Transcript mine;
        for (const auto& word : heard)
            if (const auto middle = (word.start + word.end) / 2; place.first <= middle && middle < place.end)
                mine.push_back(word);
        line.note = placed.sound.fit.over                     ? "Longer than its shot. Shorten the text and record it again."
                    : !heard.empty() && !says(line.text, mine) ? "This may say something else. Listen to it."
                                                               : "";
        std::ranges::copy(wordsFor(line.text, place, mine), std::back_inserter(words));
    }
    std::ranges::stable_sort(words, {}, &Word::start);
    return words;
}
QString placedNotice(const Narration& n, size_t placed, size_t wanted) {
    auto told = placed < wanted ? QString("One voice now says %1 of %2 lines. Open One narrator to record the rest.").arg(placed).arg(wanted)
                : wanted == 1   ? QString("One voice now says the line. Undo brings the other back.")
                                : QString("One voice now says %1 lines. Undo brings the others back.").arg(wanted);
    const auto marked = std::ranges::count_if(n.lines, [](const Line& line) { return line.wanted && !line.note.isEmpty(); });
    if (marked)
        told += QString(" Check %1 in One narrator.").arg(marked == 1 ? QString("one line") : QString("%1 lines").arg(marked));
    return told;
}
} // namespace

const Take* Film::readingOf(const Line& line, const QString& route, const QString& voice) const {
    for (auto job = queue.entries.crbegin(); job != queue.entries.crend(); ++job) {
        const auto& q = job->request;
        if (job->phase != providers::Phase::Ready || q.route != route || q.prompt != line.text)
            continue;
        const auto place = QJsonDocument::fromJson(q.model.toUtf8()).object();
        const Line told{place["source"].toString().toStdString(), {place["first"].toInteger(), place["end"].toInteger()}, {}, {}};
        if (place["voice"].toString() != voice || !sameLine(told, line))
            continue;
        const auto take = std::ranges::find(book.takes, job->id, &Take::operation);
        if (take != book.takes.end() && !take->removed && !take->cancelled)
            return &*take;
    }
    return nullptr;
}
int Film::voicesUnderway() const {
    return int(std::ranges::count_if(queue.entries, [](const providers::Job& job) { return job.request.voice() && job.underway(); }));
}
QVariantMap Film::narration() const {
    if (!editor.state)
        return {};
    const auto& seq = editor.state->view.sequence;
    const auto voices = withOwnMusic(seq, clearing, editor.state->view.library);
    const bool narrated = std::ranges::any_of(voices.clips, [&](const Clip& c) { return c.sound && narrator.originals.contains(c.audioSource().id); });
    const bool current = heardLines && heardLines->cut == seq.id && heardLines->revision == seq.revision;
    QVariantList rows;
    int chosen = -1, longest = 0, speaker = -1;
    if (current)
        for (size_t i = 0; i < heardLines->lines.size(); ++i) {
            const auto& line = heardLines->lines[i];
            const auto* take = readingOf(line, narrator.route, narrator.voice);
            const int voice = heardLines->voice[i], length = int(line.at.size() / 100);
            if (sameLine(line, narrator.speaker))
                speaker = int(i);
            if (voice == 0 && length > longest) {
                longest = length;
                chosen = int(i);
            }
            rows.append(QVariantMap{{"text", line.text}, {"said", line.said}, {"wanted", line.wanted}, {"first", line.frames.first},
                                    {"end", line.frames.end}, {"voice", voice},
                                    {"height", voice > 0 ? heardLines->pitch[i] > heardLines->narratorPitch ? 1 : -1 : 0},
                                    {"take", take ? take->id : QString()}, {"note", take ? line.note : QString()}});
        }
    return {{"supported", media::canLiftVoices()},
            {"ready", current},
            {"narrated", narrated},
            {"underway", voicesUnderway()},
            {"lines", rows},
            {"voices", current ? 1 + std::max(0, std::ranges::max(heardLines->voice.empty() ? std::vector<int>{0} : heardLines->voice)) : 0},
            {"route", narrator.route},
            {"name", narrator.route == readyRoute ? narrator.voice : QString()},
            {"speaker", speaker >= 0 ? speaker : chosen}};
}
QVariantList Film::readyVoices() const {
    QVariantList list;
    for (const auto& voice : providers::readyVoices())
        list.append(QVariantMap{{"name", voice.name}, {"about", voice.about}});
    return list;
}

Listener Film::listener() const {
    return {editor.paths.listener.isEmpty() ? Listener::systemProgram() : editor.paths.listener,
            editor.settings.value("dialogue/language").toString(), false};
}
void Film::readNarration() {
    if (editor.busy() || editor.readOnly() || !editor.ready())
        return;
    if (!media::canLiftVoices())
        return editor.fail("One narrator needs Aureon on a Mac.");
    editor.run("Listening for every line", true,
               [this, listener = listener(), earlier = narrator, known = clearing, view = editor.state->view, sources = editor.state->sources, speech = editor.state->speech,
                engine = editor.mediaEngine()](Workspace& w, const Work& work) mutable -> Studio::Finish {
                   const auto seq = withOwnSound(view, earlier, known);
                   Tape tape(w.current().folder(), view.library, sources, engine, Work{work.cancelled, {}});
                   Speech fresh;
                   const auto silent = unheardSources(seq, speech);
                   try {
                       for (size_t i = 0; i < silent.size(); ++i)
                           fresh[silent[i]] = listener.hear(tape.sound(silent[i]), stepOf(work, int(60 * i / silent.size()), int(60 * (i + 1) / silent.size())));
                   } catch (const LanguageNeeded&) {
                       throw std::runtime_error("Aureon needs the speech model for this language first. Open Transcript and choose Listen.");
                   }
                   HeardLines heard{view.sequence.id, view.sequence.revision, {}, {}, {}, 0};
                   for (const auto& [id, words] : fresh)
                       speech.insert_or_assign(id, words);
                   heard.lines = linesIn(seq, speech);
                   keepChoices(heard.lines, earlier);
                   std::vector<double> seconds;
                   for (const auto& line : heard.lines) {
                       const auto done = int(60 + 40 * seconds.size() / heard.lines.size());
                       if (work.progress)
                           work.progress(done);
                       heard.pitch.push_back(media::pitchOf(tape.voice(line)));
                       seconds.push_back(double(line.at.size()) / sampleRate);
                   }
                   heard.voice = voicesOf(heard.pitch, seconds);
                   if (const auto main = std::ranges::find(heard.voice, 0); main != heard.voice.end())
                       heard.narratorPitch = heard.pitch[size_t(main - heard.voice.begin())];
                   std::optional<State> state;
                   if (!fresh.empty())
                       state = w.keepSpeech(fresh, work);
                   return [this, heard = std::move(heard), state = std::move(state)]() mutable {
                       if (state)
                           editor.publish(std::move(*state));
                       heardLines = std::move(heard);
                       emit narrationChanged();
                   };
               });
}

// What has to be recorded for these choices, and what is here already.
Film::NarrationOrder Film::orderFor(const QVariantList& rows, const QVariantMap& voice) const {
    ensure(editor.state && heardLines && heardLines->cut == editor.state->view.sequence.id && rows.size() == qsizetype(heardLines->lines.size()),
           "The film changed. Open One narrator again.");
    NarrationOrder order{narrator, {}, {}, false};
    auto& next = order.next;
    next.cut = heardLines->cut;
    next.route = voice["route"].toString();
    next.lines = heardLines->lines;
    ensure(providers::saysLines(next.route), "Choose a voice.");
    if (next.route == narratorRoute) {
        const auto chosen = voice["line"].toInt();
        ensure(chosen >= 0 && chosen < int(next.lines.size()), "Choose a line spoken by your narrator.");
        const auto speaker = next.lines[size_t(chosen)];
        order.sample = narrator.route != narratorRoute || !sameLine(speaker, narrator.speaker) ||
                       !QFileInfo::exists(folder + "/Assets/" + narrator.voice + ".wav");
        next.speaker = speaker;
        next.voice = order.sample ? QString() : narrator.voice;
    } else
        next.voice = next.route == readyRoute ? voice["name"].toString() : QString();
    for (qsizetype i = 0; i < rows.size(); ++i) {
        const auto row = rows[i].toMap();
        auto& line = next.lines[size_t(i)];
        line.wanted = row["wanted"].toBool();
        line.text = row["text"].toString().simplified();
        if (!line.wanted)
            continue;
        const auto* take = order.sample ? nullptr : readingOf(line, next.route, next.voice);
        if (take && !row["again"].toBool())
            order.ready.push_back(size_t(i));
        else
            order.missing.push_back(size_t(i));
    }
    return order;
}
providers::Request Film::lineRequest(const Narration& n, size_t index) const {
    const auto& line = n.lines[index];
    providers::Request q;
    q.route = n.route;
    q.title = QString("One narrator · line %1").arg(index + 1);
    q.prompt = line.text;
    // A new reading of the same words needs another seed.
    q.seed = firstSeed + int(std::ranges::count_if(queue.entries, [&](const providers::Job& job) { return job.request.route == n.route && job.request.prompt == line.text; }));
    q.model = QJsonDocument(QJsonObject{{"voice", n.voice}, {"source", QString::fromStdString(line.source)}, {"first", line.at.first}, {"end", line.at.end}})
                  .toJson(QJsonDocument::Compact);
    return q;
}
QVariantMap Film::estimateNarration(const QVariantList& rows, const QVariantMap& voice) const {
    try {
        const auto order = orderFor(rows, voice);
        const auto& r = providers::route(order.next.route);
        providers::Money total = 0;
        QString issue;
        for (const auto i : order.missing) {
            const auto q = lineRequest(order.next, i);
            total += providers::quote(q);
            if (q.prompt.isEmpty() || q.prompt.size() > r.promptLimit())
                issue = QString("Line %1 needs between 1 and %2 characters.").arg(i + 1).arg(r.promptLimit());
        }
        if (order.missing.empty() && order.ready.empty())
            issue = "Choose at least one line.";
        auto terms = orderTerms(r, total, issue, !order.missing.empty());
        terms.insert({{"missing", int(order.missing.size())}, {"ready", int(order.ready.size())}});
        return terms;
    } catch (const std::exception& e) {
        return {{"issue", QString::fromUtf8(e.what())}};
    }
}
void Film::recordNarration(const QVariantList& rows, const QVariantMap& voice) {
    if (editor.busy() || editor.readOnly() || !editor.ready())
        return;
    if (const auto issue = estimateNarration(rows, voice)["issue"].toString(); !issue.isEmpty())
        return editor.fail(issue);
    auto order = orderFor(rows, voice);
    const auto& seq = editor.state->view.sequence;
    std::vector<Line> speakers; // The chosen line first, then the longest ones by the same voice.
    if (order.sample) {
        const auto& all = heardLines->lines;
        const auto chosen = size_t(voice["line"].toInt());
        speakers.push_back(all[chosen]);
        for (size_t i = 0; i < all.size(); ++i)
            if (i != chosen && heardLines->voice[i] == heardLines->voice[chosen] && heardLines->voice[i] >= 0)
                speakers.push_back(all[i]);
        std::stable_sort(speakers.begin() + 1, speakers.end(), [](const Line& a, const Line& b) { return a.at.size() > b.at.size(); });
    }
    for (const auto& clip : withOwnSound(editor.state->view, narrator, clearing).clips)
        if (clip.sound && seq.locked(clip))
            for (const auto& line : order.next.lines)
                if (line.wanted && line.source == clip.audioSource().id && line.frames.first < clip.sound->end() && clip.sound->at < line.frames.end)
                    return editor.fail("Unlock the tracks with these lines first, so the new voice can go in.");
    editor.run(order.sample ? "Learning your narrator’s voice" : "Preparing the lines", true,
               [this, order, speakers, project = folder, view = editor.state->view, sources = editor.state->sources,
                engine = editor.mediaEngine()](Workspace& w, const Work& work) mutable {
                   if (order.sample) {
                       Tape tape(project, view.library, sources, engine, Work{work.cancelled, {}});
                       std::vector<QByteArray> parts;
                       for (const auto& line : speakers)
                           parts.push_back(tape.voice(line));
                       QTemporaryDir stage;
                       ensure(stage.isValid() && QDir().mkpath(project + "/Assets"), "Cannot prepare the voice sample.");
                       const auto file = stage.filePath("voice.wav");
                       QFile sample(file);
                       const auto wave = voiceWave(voiceSample(parts));
                       ensure(sample.open(QIODevice::WriteOnly) && sample.write(wave) == wave.size() && sample.flush(), "Cannot prepare the voice sample.");
                       sample.close();
                       order.next.voice = QString::fromStdString(media::hashFile(file, work));
                       if (const auto kept = project + "/Assets/" + order.next.voice + ".wav"; !QFileInfo::exists(kept))
                           media::publish(file, kept);
                   }
                   order.next.waiting = true;
                   saveNarration(w, order.next);
                   return [this, order] {
                       narrator = order.next;
                       emit narrationChanged();
                       if (order.missing.empty())
                           return placeNarration();
                       QList<providers::Request> requests;
                       for (const auto i : order.missing)
                           requests << lineRequest(narrator, i);
                       idle(generation, [this, requests] {
                           try {
                               enqueue(book, requests, false);
                           } catch (const std::exception& e) {
                               editor.fail(QString::fromUtf8(e.what()));
                           }
                       });
                   };
               });
}
void Film::settleNarration() {
    if (!voiceArrived || voicesUnderway())
        return;
    voiceArrived = false;
    if (narrator.waiting)
        placeNarration();
}

void Film::placeNarration() {
    if (editor.busy())
        return idle(generation, [this] { placeNarration(); });
    if (!editor.ready() || editor.readOnly())
        return;
    if (editor.state->view.sequence.id != narrator.cut)
        return emit editor.notice("The new voice is recorded. Open the cut it is for, choose One narrator, and put it in.");
    std::map<size_t, Take> takes;
    size_t wanted = 0;
    for (size_t i = 0; i < narrator.lines.size(); ++i) {
        wanted += narrator.lines[i].wanted;
        if (const auto* take = narrator.lines[i].wanted ? readingOf(narrator.lines[i], narrator.route, narrator.voice) : nullptr)
            takes.emplace(i, *take);
    }
    if (takes.empty())
        return;
    editor.run("Putting the new voice in your film", true,
               [this, takes, wanted, listener = listener(), next = narrator, known = clearing, view = editor.state->view, sources = editor.state->sources,
                speech = editor.state->speech, engine = editor.mediaEngine()](Workspace& w, const Work& work) mutable -> Studio::Finish {
                   const auto project = w.current().folder();
                   const Work quiet{work.cancelled, {}};
                   const auto seq = withOwnSound(view, next, known);
                   auto cut = seq;
                   findAgain(next.lines, seq, speech);
                   Tape tape(project, view.library, sources, engine, quiet);
                   const auto levels = levelsFor(seq, next.lines, tape);
                   std::map<size_t, QByteArray> readings;
                   for (const auto& [line, take] : takes) {
                       readings[line] = trimmed(materialize(project, take, engine, quiet).preview->pcm);
                       ensure(!readings[line].isEmpty(), QString("Line %1 came back silent. Record it again.").arg(line + 1));
                   }
                   std::map<Id, std::vector<size_t>> bySource;
                   for (size_t i = 0; i < next.lines.size(); ++i)
                       bySource[next.lines[i].source].push_back(i);
                   // Shots that play without their music get the new voice without it too.
                   const auto clear = clearedClips(view.sequence, known);
                   auto cleared = clearMusic(tape, onlyClips(seq, clear), known, {}, speech, stepOf(work, 0, 60));
                   auto sounds = std::move(cleared.incoming);
                   auto words = std::move(cleared.words);
                   known = std::move(cleared.known);
                   size_t done = 0;
                   for (auto& [source, order] : bySource) {
                       if (work.progress)
                           work.progress(int(60 + 30 * done++ / bySource.size()));
                       std::ranges::sort(order, {}, [&](size_t i) { return next.lines[i].at.first; });
                       const auto fresh = fitted(seq, next.lines, order, readings, levels);
                       if (fresh.empty())
                           continue;
                       std::vector<NewLine> lines;
                       std::vector<Moment> old;
                       for (const auto& placed : fresh) {
                           const auto mine = std::ranges::find(order, placed.line);
                           const Moment between{mine == order.begin() ? 0 : next.lines[*std::prev(mine)].at.end,
                                                std::next(mine) == order.end() ? tape.sound(source).size() / 4 : next.lines[*std::next(mine)].at.first};
                           lines.push_back(placed.sound);
                           old.push_back(media::wholeLine(tape.voice(source), placed.sound.old, between));
                       }
                       std::vector<Clip*> shots;
                       for (auto& clip : cut.clips)
                           if (clip.sound && clip.audioSource().id == source && !cut.locked(clip))
                               shots.push_back(&clip);
                       // The recording with the new lines in it, mixed for the shots that play it.
                       const auto voiced = [&](const Id& sound, const auto& mixed) {
                           auto place = media::withoutVoice(tape.sound(sound), tape.voice(sound), old, quiet);
                           for (auto* shot : shots)
                               mixed(*shot, openedFor(*shot, cut.rate, lines, place));
                           return revoiced(std::move(place), lines, quiet);
                       };
                       const auto now = cleared.now.find(source);
                       const auto still = now == cleared.now.end() ? QByteArray{} : voiced(now->second.id, [](const Clip&, const Mix&) {});
                       const auto pcm = voiced(source, [&](Clip& shot, const Mix& mix) {
                           auto& [was, is] = next.tones[shot.id];
                           was = toneOf(shot.mix);
                           shot.mix = mix;
                           is = toneOf(mix);
                       });
                       const auto sound = tape.keep(source, pcm, "one narrator");
                       const auto& id = sound.source.id;
                       Transcript heard;
                       try {
                           heard = listener.hear(tape.sound(id), quiet);
                       } catch (const std::exception&) {
                           work.check(); // The film does not depend on this check.
                       }
                       words.emplace(id, transcriptOf(speech[source], fresh, heard, next.lines));
                       next.originals.emplace(id, source);
                       sounds.push_back(sound);
                       for (auto* shot : shots)
                           playSound(*shot, sound.source);
                       const auto listened = known.heard.find(source);
                       if (listened != known.heard.end() && (listened->second.without.empty() || !still.isEmpty()))
                           known.heard[id] = {listened->second.parts, {}}; // The new voice brings no music.
                       if (still.isEmpty())
                           continue;
                       const auto calm = tape.keep(source, still, "one narrator, without its music");
                       words.emplace(calm.source.id, words.at(id));
                       known.originals.emplace(calm.source.id, id);
                       known.heard[id].without = calm.source.id;
                       sounds.push_back(calm);
                       for (auto* shot : shots)
                           if (clear.contains(shot->id))
                               playSound(*shot, calm.source);
                   }
                   cut = withSounds(std::move(cut), cleared.now, clear); // Shots where nobody speaks.
                   auto spoken = speech;
                   for (const auto& [sound, said] : words)
                       spoken.insert_or_assign(sound, said);
                   moveMusic(cut, linesSaid(seq, speech), linesSaid(cut, spoken), next.tones);
                   next.waiting = takes.size() < wanted;
                   work.check();
                   keepSounds(w, sounds, known);
                   w.edit(view.command(changesBetween(view.sequence, cut)), work);
                   saveNarration(w, next);
                   auto state = w.keepSpeech(words, work);
                   return [this, next = std::move(next), known = std::move(known), state = std::move(state), placed = takes.size(), wanted]() mutable {
                       narrator = std::move(next);
                       clearing = std::move(known);
                       editor.publish(std::move(state));
                       emit narrationChanged();
                       emit editor.notice(placedNotice(narrator, placed, wanted));
                   };
               });
}
void Film::originalVoices() {
    if (editor.busy() || editor.readOnly() || !editor.ready())
        return;
    if (changesBetween(withOwnMusic(editor.state->view.sequence, clearing, editor.state->view.library), withOwnSound(editor.state->view, narrator, clearing)).empty())
        return editor.fail("The original recordings are no longer in this project.");
    editor.run("Bringing the original voices back", true,
               [this, earlier = narrator, known = clearing, view = editor.state->view, sources = editor.state->sources, speech = editor.state->speech,
                engine = editor.mediaEngine()](Workspace& w, const Work& work) -> Studio::Finish {
                   auto cut = withOwnSound(view, earlier, known);
                   // Shots that play without their music stay that way.
                   const auto clear = clearedClips(view.sequence, known);
                   Tape tape(w.current().folder(), view.library, sources, engine, Work{work.cancelled, {}});
                   auto cleared = clearMusic(tape, onlyClips(cut, clear), known, {}, speech, work);
                   cut = withSounds(std::move(cut), cleared.now, clear);
                   work.check();
                   keepSounds(w, cleared.incoming, cleared.known);
                   w.edit(view.command(changesBetween(view.sequence, cut)), work);
                   return [this, known = std::move(cleared.known), state = w.keepSpeech(cleared.words, work)]() mutable {
                       clearing = std::move(known);
                       editor.publish(std::move(state));
                       emit editor.notice("The original voices are back. Your new readings are kept.");
                   };
               });
}
} // namespace aureon::desktop
