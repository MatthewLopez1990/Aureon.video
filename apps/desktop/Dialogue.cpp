#include "Dialogue.hpp"
#include "Studio.hpp"
#include "creative/Listener.hpp"
#include "media/Codec.hpp"
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <algorithm>
#include <set>
#include <utility>

namespace aureon::desktop {
namespace {
// Only the voices, at the levels the cut gives them, so music cannot hide a pause.
QByteArray voiceMix(Sequence seq, const Voices& voices, const media::PreviewMap& sources,
                    const media::Work& work) {
    std::erase_if(seq.clips, [&](const Clip& c) {
        return std::ranges::find(voices.clips, c.id) == voices.clips.end();
    });
    for (auto& track : seq.audio)
        track.duck = 0;
    return media::mixSamples(seq, [&](const Id& id) { return sources.at(id)->pcm; }, work);
}
// Search ignores capitals, accents and punctuation in every language the listener knows.
std::string searched(std::string_view text) {
    const auto plain =
        QString::fromUtf8(text.data(), qsizetype(text.size())).normalized(QString::NormalizationForm_KD);
    QString kept, accents;
    for (const auto c : plain.toCaseFolded())
        if (c.unicode() >= 0x300 && c.unicode() <= 0x36F)
            accents += c;
        else if (c.isLetterOrNumber() || c.isMark() || c.isSurrogate())
            kept += c;
    // An accent stored on its own still belongs to the letter before it, unlike punctuation.
    return (kept.isEmpty() ? accents : kept).toStdString();
}
QString problem(const CaptionIssue& issue) {
    switch (issue.kind) {
    case CaptionIssue::Fast:
        return QString("Too fast to read: %1 letters a second").arg(qRound(issue.value));
    case CaptionIssue::Brief:
        return QString("On screen for only %1 s").arg(issue.value, 0, 'f', 1);
    case CaptionIssue::Wide:
        break;
    }
    return QString("One line is %1 letters long").arg(qRound(issue.value));
}
QString counted(size_t count, const QString& one, const QString& many) {
    return count == 1 ? "1 " + one : QString::number(count) + " " + many;
}
constexpr size_t keptChanges = 50;
constexpr int reviewContext = 3; // Words shown on each side of a change.
} // namespace
std::vector<Span> pausesIn(const Sequence& seq, const Speech& speech, const media::PreviewMap& sources,
                           double longerThan, double keep, const media::Work& work) {
    const auto voices = voicesIn(seq, speech);
    media::ensure(!voices.clips.empty(), "Add a clip with someone speaking first.");
    const auto levels = media::soundLevels(voiceMix(seq, voices, sources, work));
    return intersect(quietSpans(levels, seq.rate, longerThan, keep), voices.heard);
}

Dialogue::Dialogue(Studio& studio)
    : editor(studio), tongue(studio.settings.value("dialogue/language").toString()),
      twoLineFiles(studio.settings.value("dialogue/twoLines", true).toBool()) {
    connect(&editor, &Studio::timelineChanged, this, &Dialogue::refresh);
}
bool Dialogue::supported() const {
    return !editor.paths.listener.isEmpty() || !creative::Listener::systemProgram().isEmpty();
}
void Dialogue::setLanguage(const QString& next) {
    if (next == tongue)
        return;
    tongue = next;
    offerDownload = false;
    editor.settings.setValue("dialogue/language", next);
    emit languageChanged();
}
void Dialogue::refresh() {
    const auto earlier = std::exchange(words, {});
    hesitations.clear();
    stumbles.clear();
    rows.clear();
    hardToRead.clear();
    waiting = 0;
    if (const auto& state = editor.state) {
        const auto& seq = state->view.sequence;
        words = spokenWords(seq, state->speech);
        hesitations = fillerWords(words);
        stumbles = repeatedWords(words, seq.rate);
        std::erase_if(stumbles, [&](Phrase p) {
            const auto next = std::ranges::lower_bound(hesitations, p.first);
            return next != hesitations.end() && *next <= p.last;
        });
        waiting = unheardSources(seq, state->speech).size();
        int index = 0;
        auto filler = hesitations.begin();
        const auto cues = captionCues(words, seq.rate);
        for (const auto& cue : cues) {
            QVariantList line;
            for (const auto& word : cue.words) {
                const bool hesitation = filler != hesitations.end() && *filler == index;
                if (hesitation)
                    ++filler;
                line.append(QVariantMap{{"index", index++},
                                        {"text", QString::fromStdString(word.text)},
                                        {"first", word.frames.first},
                                        {"end", word.frames.end},
                                        {"filler", hesitation}});
            }
            rows.append(QVariantMap{{"first", cue.words.front().frames.first},
                                    {"end", cue.frames.end},
                                    {"time", editor.timecode(cue.frames.first)},
                                    {"words", line}});
        }
        for (const auto& issue : aureon::captionIssues(cues, seq.rate)) {
            const auto line = rows[issue.cue].toMap()["words"].toList();
            hardToRead.append(
                QVariantMap{{"first", line.first().toMap()["index"]},
                            {"last", line.last().toMap()["index"]},
                            {"text", QString::fromStdString(cues[size_t(issue.cue)].text())},
                            {"problem", problem(issue)}});
        }
        if (silence && (silence->sequence != seq.id || silence->base != seq.revision))
            discardPauses();
    } else
        discardPauses();
    if (words != earlier)
        discardReview();
    refreshHistory();
    emit changed();
}
void Dialogue::transcribe(bool download) {
    if (!editor.ready() || editor.busy() || editor.readOnly())
        return;
    if (waiting == 0 && !everything)
        return emit editor.notice("Every sound in this cut has been transcribed.");
    creative::Listener listener{editor.paths.listener.isEmpty() ? creative::Listener::systemProgram()
                                                                : editor.paths.listener,
                                tongue, download};
    offerDownload = false;
    emit languageChanged();
    editor.run(download ? "Downloading the speech model and listening" : "Listening to your footage",
               true,
               [this, listener, again = everything](Workspace& worker,
                                                    const media::Work& work) -> Studio::Finish {
                   try {
                       return [this, again, heard = worker.hear(listener, again, work)] {
                           everything = false;
                           if (again)
                               record(editor.state->speech, heard.speech);
                           editor.publish(heard);
                           emit editor.notice(words.empty()
                                                  ? QString("No speech was found in this cut.")
                                                  : QString("Transcribed %1 words").arg(words.size()));
                       };
                   } catch (const creative::LanguageNeeded&) {
                       return [this] {
                           offerDownload = true;
                           emit languageChanged();
                       };
                   }
               });
}
void Dialogue::listenAgain() {
    everything = true;
    transcribe();
}
void Dialogue::dismissDownload() {
    offerDownload = everything = false;
    emit languageChanged();
}
int Dialogue::wordAt(int frame) const {
    const auto next =
        std::ranges::upper_bound(words, frame, {}, [](const Spoken& w) { return w.frames.first; });
    if (next == words.begin())
        return -1;
    const auto found = next - 1;
    return frame < found->frames.end ? int(found - words.begin()) : -1;
}
int Dialogue::frameOf(int index) const {
    return index < 0 || index >= wordCount() ? 0 : words[size_t(index)].frames.first;
}
int Dialogue::endOf(int index) const {
    return index < 0 || index >= wordCount() ? 0 : words[size_t(index)].frames.end;
}
QVariantList Dialogue::find(const QString& query, bool wholeWords) const {
    QVariantList found;
    for (const auto& match : findPhrases(words, query.toStdString(), wholeWords, searched))
        found.append(QVariantMap{{"first", match.first}, {"last", match.last}});
    return found;
}
QVariantMap Dialogue::sentence(int index) const {
    if (!holds(index, index))
        return {};
    const auto whole = sentenceAt(words, index, editor.rate());
    return {{"first", whole.first}, {"last", whole.last}};
}
QString Dialogue::phrase(int first, int last) const {
    QStringList text;
    for (int i = std::max(0, first); i <= last && i < int(words.size()); ++i)
        text << QString::fromStdString(words[size_t(i)].text);
    return text.join(' ');
}
void Dialogue::cutTime(std::vector<Span> spans, const QString& done) {
    if (spans.empty() || !editor.state)
        return;
    const auto& seq = editor.state->view.sequence;
    int frames = 0;
    for (auto s : spans)
        frames += s.size();
    const auto message = done + QString(" · %1 s shorter").arg(frames / seq.rate.fps(), 0, 'f', 1);
    const int start = spans.front().first;
    editor.dispatch(Edits{CutTime{std::move(spans), newId(), voicesIn(seq, editor.state->speech).beds}},
                    {}, false, [this, message, start] {
                        editor.transport.seek(start);
                        emit editor.notice(message);
                    });
}
void Dialogue::keepOnly(int first, int last) {
    if (!holds(first, last))
        return;
    Span keep = words[size_t(first)].frames;
    for (int i = first; i <= last; ++i)
        keep.end = std::max(keep.end, words[size_t(i)].frames.end);
    const auto spans = outside(keep, editor.duration());
    if (spans.empty())
        return emit editor.notice("These words are already the whole cut.");
    cutTime(spans, "Kept " + counted(size_t(last - first + 1), "word", "words"));
}
bool Dialogue::holds(int first, int last) const {
    return first >= 0 && last >= first && last < wordCount();
}
void Dialogue::cut(int first, int last) {
    if (!holds(first, last))
        return;
    std::vector<int> chosen;
    for (int i = first; i <= last; ++i)
        chosen.push_back(i);
    const int count = last - first + 1;
    cutTime(wordSpans(words, chosen, editor.rate()),
            count == 1 ? QString("Removed 1 word") : QString("Removed %1 words").arg(count));
}
void Dialogue::removeFillers() {
    const auto count = hesitations.size();
    cutTime(wordSpans(words, hesitations, editor.rate()),
            count == 1 ? QString("Removed 1 filler word")
                       : QString("Removed %1 filler words").arg(count));
}
bool Dialogue::writable() const {
    return editor.state && !editor.busy() && !editor.readOnly();
}
void Dialogue::correct(int index, const QString& value) {
    if (!holds(index, index) || !writable())
        return;
    const auto& word = words[size_t(index)];
    const auto text = value.simplified().left(120).toStdString();
    if (text == word.text)
        return;
    const auto& source = wordSource(editor.state->view.sequence.get(word.clip));
    auto transcript = editor.state->speech.at(source);
    if (text.empty())
        transcript.erase(transcript.begin() + word.index);
    else
        transcript.at(size_t(word.index)).text = text;
    keepText({{source, std::move(transcript)}});
}
void Dialogue::rewrite(int first, int last, const QString& value) {
    if (!holds(first, last) || !writable())
        return;
    const auto text = value.simplified().left(2000).toStdString();
    keepText(
        rewriteWords(editor.state->view.sequence, editor.state->speech, words, {{{first, last}, text}}));
}
void Dialogue::keepText(Speech change, const QString& done) {
    if (change.empty())
        return;
    editor.run({}, false,
               [this, change = std::move(change), done](Workspace& worker, const media::Work& work) {
                   return [this, change, done, next = worker.keepSpeech(change, work)] {
                       record(editor.state->speech, change);
                       editor.publish(next);
                       if (!done.isEmpty())
                           emit editor.notice(done);
                   };
               });
}
// A first import is reversible too. Undo must make those sources eligible for transcription again.
void Dialogue::record(const Speech& before, const Speech& after) {
    TextEdit edit;
    for (const auto& [id, text] : after) {
        const auto old = before.find(id);
        if (old == before.end())
            edit.introduced.push_back(id);
        else if (old->second != text)
            edit.before.insert(*old);
        else
            continue;
        edit.after.emplace(id, text);
    }
    if (edit.after.empty())
        return;
    past.push_back(std::move(edit));
    if (past.size() > keptChanges)
        past.erase(past.begin());
    future.clear();
}
bool Dialogue::matches(const Speech& text) const {
    return std::ranges::all_of(text, [&](const auto& entry) {
        const auto now = editor.state->speech.find(entry.first);
        return now != editor.state->speech.end() && now->second == entry.second;
    });
}
void Dialogue::refreshHistory() {
    const auto folder = editor.state ? editor.state->folder : QString();
    if (folder != historyFolder) {
        historyFolder = folder;
        past.clear();
        future.clear();
    }
    undoable = !past.empty() && matches(past.back().after);
    redoable = !future.empty() && matches(future.back().before) &&
               std::ranges::none_of(future.back().introduced, [this](const auto& id) {
                   return editor.state->speech.contains(id);
               });
}
void Dialogue::travel(History& from, History& to, Speech TextEdit::* target) {
    const auto forget = target == &TextEdit::before ? from.back().introduced : std::vector<Id>{};
    editor.run({}, false,
               [this, &from, &to, text = from.back().*target, forget](Workspace& worker,
                                                                      const media::Work& work) {
                   return [this, &from, &to, next = worker.keepSpeech(text, work, forget)] {
                       to.push_back(std::move(from.back()));
                       from.pop_back();
                       editor.publish(next);
                   };
               });
}
void Dialogue::undoText() {
    if (undoable && writable())
        travel(past, future, &TextEdit::before);
}
void Dialogue::redoText() {
    if (redoable && writable())
        travel(future, past, &TextEdit::after);
}

QVariantMap Dialogue::review() const {
    if (!pending)
        return {};
    QVariantList items;
    for (size_t i = 0; i < pending->items.size(); ++i) {
        const auto& item = pending->items[i];
        items.append(QVariantMap{{"first", item.first},
                                 {"last", item.last},
                                 {"time", editor.timecode(frameOf(item.first))},
                                 {"lead", phrase(item.first - reviewContext, item.first - 1)},
                                 {"before", phrase(item.first, item.last)},
                                 {"after", QString::fromStdString(item.text)},
                                 {"trail", phrase(item.last + 1, item.last + reviewContext)},
                                 {"suggested", bool(pending->suggested[i])}});
    }
    return {{"kind", pending->tidy ? "tidy" : "replace"}, {"items", items}};
}
void Dialogue::present(Review next) {
    if (next.items.empty())
        return discardReview();
    pending = std::move(next);
    emit reviewChanged();
}
void Dialogue::discardReview() {
    if (!pending)
        return;
    pending.reset();
    emit reviewChanged();
}
void Dialogue::reviewReplace(const QString& query, const QString& with) {
    Review next{false, {}, {}};
    const auto text = with.simplified().left(120).toStdString();
    for (const auto& match : findPhrases(words, query.toStdString(), true, searched)) {
        auto after = replacement(words, match, text, searched);
        if (QString::fromStdString(after) != phrase(match.first, match.last))
            next.items.push_back({match, std::move(after)});
    }
    next.suggested.assign(next.items.size(), true);
    present(std::move(next));
}
void Dialogue::reviewTidy() {
    std::vector<std::pair<Phrase, bool>> found;
    for (int i : hesitations)
        found.push_back({{i, i}, true});
    // People also repeat a word on purpose, so those wait to be chosen.
    for (auto repeat : stumbles)
        found.push_back({repeat, false});
    std::ranges::sort(found, {}, [](const auto& item) { return item.first.first; });
    Review next{true, {}, {}};
    for (const auto& [place, sure] : found) {
        next.items.push_back({place, {}});
        next.suggested.push_back(sure);
    }
    present(std::move(next));
}
void Dialogue::applyReview(const QVariantList& chosen) {
    if (!pending || !writable())
        return;
    std::set<int> places;
    for (const auto& row : chosen)
        if (const int i = row.toInt(); i >= 0 && i < int(pending->items.size()))
            places.insert(i);
    if (places.empty())
        return;
    std::vector<Rewrite> items;
    for (int i : places)
        items.push_back(pending->items[size_t(i)]);
    if (!pending->tidy)
        return keepText(rewriteWords(editor.state->view.sequence, editor.state->speech, words, items),
                        "Changed the text in " + counted(items.size(), "place", "places"));
    std::vector<int> removed;
    for (const auto& item : items)
        for (int i = item.first; i <= item.last; ++i)
            removed.push_back(i);
    cutTime(wordSpans(words, removed, editor.rate()),
            "Removed " + counted(items.size(), "stumble", "stumbles"));
}

QVariantMap Dialogue::pauses() const {
    if (!silence)
        return {};
    int frames = 0;
    for (auto s : silence->spans)
        frames += s.size();
    return {{"count", int(silence->spans.size())}, {"seconds", frames / editor.fps()}};
}
void Dialogue::discardPauses() {
    if (!silence)
        return;
    silence.reset();
    emit pausesChanged();
}
void Dialogue::findPauses(double longerThan, double keep) {
    if (!editor.ready() || editor.busy())
        return;
    editor.run(
        "Finding pauses", true,
        [this, seq = editor.state->view.sequence, speech = editor.state->speech, longerThan, keep,
         sources = editor.state->sources](Workspace&, const media::Work& work) -> Studio::Finish {
            auto spans = pausesIn(seq, speech, sources, longerThan, keep, work);
            work.check();
            return [this, found = Silence{seq.id, seq.revision, std::move(spans)}] {
                silence = found;
                emit pausesChanged();
            };
        },
        false);
}
void Dialogue::removePauses() {
    if (!silence || silence->spans.empty())
        return;
    const auto spans = silence->spans;
    const auto count = spans.size();
    if (silence->base != editor.revision())
        return editor.fail("The cut changed. Find its pauses again.");
    cutTime(spans, count == 1 ? QString("Removed 1 pause") : QString("Removed %1 pauses").arg(count));
}

QUrl Dialogue::suggestedCaptions(const QString& extension) const {
    const auto movie = editor.localPath(editor.suggestedMovie());
    const QFileInfo file(movie);
    return movie.isEmpty() ? QUrl()
                           : QUrl::fromLocalFile(file.absolutePath() + "/" + file.completeBaseName() +
                                                 "." + extension);
}
void Dialogue::setBreakLines(bool on) {
    if (on == twoLineFiles)
        return;
    twoLineFiles = on;
    editor.settings.setValue("dialogue/twoLines", on);
    emit breakLinesChanged();
}
bool Dialogue::writeCaptions(const QString& path) {
    if (path.isEmpty() || words.empty())
        return false;
    const auto rate = editor.rate();
    const auto suffix = QFileInfo(path).suffix().toLower();
    const auto text = suffix == "txt"   ? readingText(words, rate)
                      : suffix == "vtt" ? webVtt(captionCues(words, rate), rate, twoLineFiles)
                                        : subRip(captionCues(words, rate), rate, twoLineFiles);
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) &&
        file.write(text.data(), qint64(text.size())) == qint64(text.size()) && file.commit())
        return true;
    editor.fail("Could not save the subtitles here. Choose another folder.");
    return false;
}
void Dialogue::saveCaptions(const QUrl& destination) {
    const auto path = editor.localPath(destination);
    if (writeCaptions(path))
        emit editor.notice("Saved " + QFileInfo(path).fileName());
}
QUrl Dialogue::captionsBeside(const QUrl& movie) {
    const QFileInfo info(editor.localPath(movie));
    const auto base = info.absolutePath() + "/" + info.completeBaseName();
    auto path = base + ".srt";
    for (int number = 2; QFileInfo::exists(path); ++number)
        path = base + " " + QString::number(number) + ".srt";
    return info.isFile() && writeCaptions(path) ? QUrl::fromLocalFile(path) : QUrl();
}
void Dialogue::importCaptions(const QUrl& location) {
    if (!editor.ready() || editor.busy() || editor.readOnly())
        return;
    QFile file(editor.localPath(location));
    if (!file.open(QIODevice::ReadOnly) || file.size() > 4 * 1024 * 1024)
        return editor.fail("Choose an SRT or WebVTT file up to 4 MB.");
    try {
        const auto bytes = file.readAll();
        const auto imported = parseSubtitles(std::string_view(bytes.constData(), size_t(bytes.size())));
        auto placed = placeWords(editor.state->view.sequence, imported);
        size_t kept = 0;
        for (const auto& [id, list] : placed)
            kept += list.size();
        if (kept == 0)
            return editor.fail("These subtitles do not overlap the footage in this cut.");
        const auto missing = imported.size() - kept;
        // The file replaces everything said in this cut, including words on other tracks.
        for (const auto& word : words)
            placed.try_emplace(wordSource(editor.state->view.sequence.get(word.clip)));
        keepText(std::move(placed),
                 QString("Imported %1 words").arg(kept) +
                     (missing ? QString(" · %1 fell outside the cut").arg(missing) : QString()));
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}
} // namespace aureon::desktop
