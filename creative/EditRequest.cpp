#include "Assistant.hpp"
#include "GraphicLayers.hpp"
#include "GraphicTemplates.hpp"
#include "media/Codec.hpp"
#include <QHash>
#include <QJsonArray>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <set>
#include <span>
#include <tuple>

namespace aureon::creative {
namespace {
using media::ensure;
constexpr int requestLimit = 1500, materialLimit = 7500;

QString seconds(double value) {
    return QString::number(value, 'f',
                           value < 10 && std::abs(value * 10 - std::round(value * 10)) > .01 ? 2 : 1) +
           " s";
}
int percent(double share) {
    return int(std::lround(share * 100));
}
std::vector<std::string> plainWords(const std::string& text) {
    std::vector<std::string> words;
    for (const auto& piece : QString::fromStdString(text).split(' ', Qt::SkipEmptyParts)) {
        QString word;
        for (const auto letter : piece)
            if (letter.isLetterOrNumber() || letter == '\'')
                word += letter.toLower();
        if (!word.isEmpty())
            words.push_back(word.toStdString());
    }
    return words;
}
std::vector<Id> separateSounds(const Sequence& seq) {
    std::vector<Id> sounds;
    for (const auto& c : seq.clips)
        if (!c.picture)
            sounds.push_back(c.id);
    return sounds;
}
std::vector<Span> pictureGaps(const Sequence& seq) {
    std::vector<Span> covered;
    for (const auto& c : seq.clips)
        if (c.picture)
            covered.push_back({c.picture->at, c.picture->end()});
    std::ranges::sort(covered, {}, &Span::first);
    std::vector<Span> gaps;
    int reached = 0;
    for (auto span : covered) {
        if (span.first > reached)
            gaps.push_back({reached, span.first});
        reached = std::max(reached, span.end);
    }
    return gaps;
}

// Bring the level down to `level` over `inner`, with a ramp of `edge` frames outside it. The level
// on either side stays what it was.
void dip(Mix& mix, Span inner, int edge, int length, double level) {
    const auto levelAt = [keys = mix.volume](int frame) {
        if (keys.empty())
            return 1.0;
        const auto next = std::ranges::lower_bound(keys, frame, {}, &VolumeKey::frame);
        if (next == keys.end())
            return keys.back().gain;
        if (next == keys.begin())
            return next->gain;
        const auto before = std::prev(next);
        return std::lerp(before->gain, next->gain,
                         double(frame - before->frame) / (next->frame - before->frame));
    };
    const Span outer{std::max(0, inner.first - edge), std::min(length, inner.end + edge)};
    std::erase_if(mix.volume,
                  [&](const VolumeKey& k) { return k.frame >= outer.first && k.frame <= outer.end; });
    if (outer.first < inner.first)
        mix.volume.push_back({outer.first, levelAt(outer.first)});
    mix.volume.insert(mix.volume.end(), {{inner.first, level}, {inner.end, level}});
    if (outer.end > inner.end)
        mix.volume.push_back({outer.end, levelAt(outer.end)});
    std::ranges::sort(mix.volume, {}, &VolumeKey::frame);
}
// Spoken words said again right away: “I I think”, “we should we should go”. The last try stays, and
// so does a word that people double on purpose.
std::vector<int> stutters(const std::vector<Spoken>& said, Rate rate) {
    static const QSet<QString> meant{"very", "really", "so",   "no",  "yes", "yeah",
                                     "ha",   "bye",    "that", "had", "now", "well"};
    std::vector<int> found;
    for (const auto& [first, last] : repeatedWords(said, rate)) {
        const auto plain = plainWords(said[size_t(first)].text);
        if (first == last && plain.size() == 1 && meant.contains(QString::fromStdString(plain.front())))
            continue;
        for (int i = first; i <= last; ++i)
            found.push_back(i);
    }
    return found;
}

// Carries out steps one at a time on a working copy. Each step adds its edits and says in plain
// words what it did, or throws the reason it could not.
class Planner {
  public:
    explicit Planner(const EditCut& source)
        : cut(source), next(source.sequence), numbered(numberedClips(source.sequence)) {}
    Proposal plan(EditSteps steps);
    static QStringList operations() { return handlers().keys(); }

  private:
    using Handler = QString (Planner::*)(const EditStep&);
    static const QHash<QString, Handler>& handlers();

    double fps() const { return next.rate.fps(); }
    int frames(double value) const {
        ensure(value > 0 && value <= maxProgramSeconds, "Choose a length in seconds.");
        return std::max(1, int(std::lround(value * fps())));
    }
    static QString who(const EditStep& s) {
        return s.clip ? QString("clip %1").arg(s.clip) : "every clip";
    }
    static bool anything(const Clip&) { return true; }
    static bool pictured(const Clip& c) { return bool(c.picture); }
    static bool heard(const Clip& c) { return bool(c.sound); }
    std::vector<Clip> chosen(const EditStep& s, bool (*fits)(const Clip&)) const;
    Clip only(const EditStep& s, bool (*fits)(const Clip&)) const;
    void commit(Edits group);
    int now(int frame) const;
    Span stretch(double from, double to) const;
    void removeTime(std::vector<Span> spans, std::vector<Id> continuous);
    std::vector<Spoken> spoken() const;
    // Every time a phrase is heard, as positions in what was said.
    std::vector<std::vector<int>> heardAt(const std::vector<Spoken>& said, const QString& phrase) const;
    Clip reference(const EditStep&, bool (*fits)(const Clip&)) const;
    std::vector<Clip> running(int lane) const;
    void place(const Id& clip, std::ptrdiff_t position);
    bool splitPicture(int at);

    QString trimStart(const EditStep& s) { return trim(s, true); }
    QString trimEnd(const EditStep& s) { return trim(s, false); }
    QString trim(const EditStep&, bool start);
    QString setLength(const EditStep&);
    QString remove(const EditStep&);
    QString move(const EditStep&);
    QString speed(const EditStep&);
    QString dissolve(const EditStep& s) { return transition(s, true, false, "dissolve"); }
    QString audioCrossfade(const EditStep& s) {
        return transition(s, false, true, "audio crossfade");
    }
    QString avCrossfade(const EditStep& s) { return transition(s, true, true, "A/V crossfade"); }
    QString transition(const EditStep&, bool wantVideo, bool wantAudio, const QString& label);
    QString fadeIn(const EditStep& s) { return fade(s, true, true, true); }
    QString fadeOut(const EditStep& s) { return fade(s, false, true, true); }
    QString videoFadeIn(const EditStep& s) { return fade(s, true, true, false); }
    QString videoFadeOut(const EditStep& s) { return fade(s, false, true, false); }
    QString audioFadeIn(const EditStep& s) { return fade(s, true, false, true); }
    QString audioFadeOut(const EditStep& s) { return fade(s, false, false, true); }
    QString fade(const EditStep&, bool in, bool wantVideo, bool wantAudio);
    QString volume(const EditStep&);
    QString levelAudio(const EditStep&);
    QString volumeKey(const EditStep&);
    QString audioDip(const EditStep&);
    QString pan(const EditStep&);
    QString eq(const EditStep&);
    QString reduceNoise(const EditStep&);
    QString audioBypass(const EditStep&);
    QString limiter(const EditStep&);
    QString trackMix(const EditStep&);
    QString unlinkAudio(const EditStep&);
    QString linkAudio(const EditStep&);
    QString duck(const EditStep&);
    QString soundEarly(const EditStep& s) { return soundEdge(s, "lead"); }
    QString soundLate(const EditStep& s) { return soundEdge(s, "tail"); }
    QString soundEdge(const EditStep&, const QString& action);
    QString exposure(const EditStep&);
    QString contrast(const EditStep&);
    QString warmth(const EditStep&);
    QString saturation(const EditStep&);
    QString colorGrade(const EditStep&);
    QString matchColor(const EditStep&);
    QString motionKey(const EditStep&);
    QString graphic(const EditStep&);
    QString addGraphic(const QString& name, const QStringList& words, const QString& palette, Span span,
                       double x, double y, double scale);
    QString removeGraphic(const EditStep&);
    QString extendClip(const EditStep&);
    QString grade(const EditStep&, double Look::* setting, double low, double high, const QString& name);
    QString title(const EditStep&);
    QString captions(const EditStep&);
    QString shape(const EditStep&);
    QString pauses(const EditStep&);
    QString fillers(const EditStep&);
    QString words(const EditStep&);
    QString time(const EditStep&);
    QString split(const EditStep&);
    QString marker(const EditStep&);
    QString gaps(const EditStep&);
    QString copyLook(const EditStep&);
    QString copySound(const EditStep&);
    QString clearVoice(const EditStep&);
    QString limitLength(const EditStep&);
    QString dropShort(const EditStep&);
    QString fitSpeed(const EditStep&);
    QString swap(const EditStep&);
    QString duplicate(const EditStep&);
    QString overlay(const EditStep&);
    QString insertGap(const EditStep&);
    QString keepTime(const EditStep&);
    QString markCuts(const EditStep&);
    QString markWords(const EditStep&);
    QString clearMarkers(const EditStep&);
    QString splitMarkers(const EditStep&);
    QString muteWords(const EditStep&);
    QString repeats(const EditStep&);
    QString captionStyle(const EditStep&);
    QString hideJumpCuts(const EditStep&);
    QString endSound(const EditStep&);
    QString unsupported(const EditStep&);

    const EditCut& cut;
    Sequence next;
    std::vector<Id> numbered;
    Edits edits;
    std::vector<ExtensionPlan> extensions;
};
const QHash<QString, Planner::Handler>& Planner::handlers() {
    static const QHash<QString, Handler> table{{"trim_start", &Planner::trimStart},
                                               {"trim_end", &Planner::trimEnd},
                                               {"set_length", &Planner::setLength},
                                               {"delete", &Planner::remove},
                                               {"move", &Planner::move},
                                               {"speed", &Planner::speed},
                                               {"dissolve", &Planner::dissolve},
                                               {"audio_crossfade", &Planner::audioCrossfade},
                                               {"av_crossfade", &Planner::avCrossfade},
                                               {"fade_in", &Planner::fadeIn},
                                               {"fade_out", &Planner::fadeOut},
                                               {"video_fade_in", &Planner::videoFadeIn},
                                               {"video_fade_out", &Planner::videoFadeOut},
                                               {"audio_fade_in", &Planner::audioFadeIn},
                                               {"audio_fade_out", &Planner::audioFadeOut},
                                               {"volume", &Planner::volume},
                                               {"level_audio", &Planner::levelAudio},
                                               {"volume_key", &Planner::volumeKey},
                                               {"audio_dip", &Planner::audioDip},
                                               {"pan", &Planner::pan},
                                               {"eq", &Planner::eq},
                                               {"reduce_noise", &Planner::reduceNoise},
                                               {"audio_bypass", &Planner::audioBypass},
                                               {"limiter", &Planner::limiter},
                                               {"track_mix", &Planner::trackMix},
                                               {"unlink_audio", &Planner::unlinkAudio},
                                               {"link_audio", &Planner::linkAudio},
                                               {"duck", &Planner::duck},
                                               {"sound_early", &Planner::soundEarly},
                                               {"sound_late", &Planner::soundLate},
                                               {"exposure", &Planner::exposure},
                                               {"contrast", &Planner::contrast},
                                               {"warmth", &Planner::warmth},
                                               {"saturation", &Planner::saturation},
                                               {"color_grade", &Planner::colorGrade},
                                               {"match_color", &Planner::matchColor},
                                               {"motion_key", &Planner::motionKey},
                                               {"graphic", &Planner::graphic},
                                               {"remove_graphic", &Planner::removeGraphic},
                                               {"extend_clip", &Planner::extendClip},
                                               {"title", &Planner::title},
                                               {"captions", &Planner::captions},
                                               {"shape", &Planner::shape},
                                               {"remove_pauses", &Planner::pauses},
                                               {"remove_fillers", &Planner::fillers},
                                               {"remove_words", &Planner::words},
                                               {"cut_time", &Planner::time},
                                               {"split", &Planner::split},
                                               {"marker", &Planner::marker},
                                               {"close_gaps", &Planner::gaps},
                                               {"copy_look", &Planner::copyLook},
                                               {"copy_sound", &Planner::copySound},
                                               {"clear_voice", &Planner::clearVoice},
                                               {"limit_length", &Planner::limitLength},
                                               {"drop_short", &Planner::dropShort},
                                               {"fit_speed", &Planner::fitSpeed},
                                               {"swap", &Planner::swap},
                                               {"duplicate", &Planner::duplicate},
                                               {"overlay", &Planner::overlay},
                                               {"insert_gap", &Planner::insertGap},
                                               {"keep_time", &Planner::keepTime},
                                               {"mark_cuts", &Planner::markCuts},
                                               {"mark_words", &Planner::markWords},
                                               {"clear_markers", &Planner::clearMarkers},
                                               {"split_markers", &Planner::splitMarkers},
                                               {"mute_words", &Planner::muteWords},
                                               {"remove_repeats", &Planner::repeats},
                                               {"caption_style", &Planner::captionStyle},
                                               {"hide_jump_cuts", &Planner::hideJumpCuts},
                                               {"end_sound", &Planner::endSound},
                                               {"unsupported", &Planner::unsupported}};
    return table;
}
std::vector<Clip> Planner::chosen(const EditStep& s, bool (*fits)(const Clip&)) const {
    std::vector<Clip> found;
    if (s.clip == 0) {
        for (const auto& id : numbered)
            if (const auto* c = next.find(id); c && fits(*c))
                found.push_back(*c);
        ensure(!found.empty(), "There is no clip to change.");
        return found;
    }
    ensure(s.clip > 0 && s.clip <= int(numbered.size()), QString("There is no clip %1.").arg(s.clip));
    const auto* c = next.find(numbered[size_t(s.clip) - 1]);
    ensure(c != nullptr, QString("Clip %1 was already removed.").arg(s.clip));
    ensure(fits(*c),
           QString(fits == heard ? "Clip %1 has no sound." : "Clip %1 has no picture.").arg(s.clip));
    return {*c};
}
Clip Planner::only(const EditStep& s, bool (*fits)(const Clip&)) const {
    ensure(s.clip > 0, "Say which clip to change.");
    return chosen(s, fits).front();
}
void Planner::commit(Edits group) {
    next = applyEdits(next, group);
    edits.insert(edits.end(), std::make_move_iterator(group.begin()),
                 std::make_move_iterator(group.end()));
}
// Where a moment of the described cut plays in the working copy.
int Planner::now(int frame) const {
    const auto& before = cut.sequence;
    const auto part = [](const Clip& c) -> const Part& { return c.lead(); };
    const Clip* origin = nullptr;
    for (int lane = 0; lane < videoTracks && !origin; ++lane)
        origin = before.at(lane, frame);
    for (const auto& c : before.clips)
        if (!origin && c.sound && c.sound->covers(frame))
            origin = &c;
    if (!origin)
        return std::min(frame, next.length());
    const double moment = double(part(*origin).sourceFrame(frame)) * origin->speed;
    std::optional<int> best;
    for (const auto& c : next.clips) {
        if (c.source.id != origin->source.id || bool(c.picture) != bool(origin->picture))
            continue;
        const int local = int(moment / c.speed);
        if (local < part(c).range.first || local >= part(c).range.end)
            continue;
        const int at = part(c).at + local - part(c).range.first;
        if (c.id == origin->id)
            return at;
        if (!best || std::abs(at - frame) < std::abs(*best - frame))
            best = at;
    }
    if (best)
        return *best;
    const auto* rest = next.find(origin->id);
    ensure(rest != nullptr, "That moment was removed by another step.");
    return moment / rest->speed < part(*rest).range.first ? part(*rest).at : part(*rest).end();
}
Span Planner::stretch(double from, double to) const {
    const auto length = cut.sequence.length();
    const int first = std::max(0, int(std::lround(from * fps())));
    const int end = std::min(length, int(std::lround(to * fps())));
    ensure(first < end,
           QString("The film is %1 long. Choose a stretch inside it.").arg(seconds(length / fps())));
    const Span span{now(first), now(end - 1) + 1};
    ensure(span.first < span.end, "Another step rearranged that stretch.");
    return {span.first, std::min(span.end, next.length())};
}
void Planner::removeTime(std::vector<Span> spans, std::vector<Id> continuous) {
    commit(Edits{CutTime{std::move(spans), newId(), std::move(continuous)}});
}
std::vector<Spoken> Planner::spoken() const {
    auto words = spokenWords(next, cut.speech);
    ensure(!words.empty(), "Transcribe the film in Words first.");
    return words;
}

std::vector<std::vector<int>> Planner::heardAt(const std::vector<Spoken>& said,
                                               const QString& phrase) const {
    const auto wanted = plainWords(phrase.toStdString());
    ensure(!wanted.empty(), "Quote the words as they are said.");
    // One heard word can hold several spoken ones, such as “let us”.
    std::vector<std::pair<std::string, int>> heardWords;
    for (size_t i = 0; i < said.size(); ++i)
        for (auto& word : plainWords(said[i].text))
            heardWords.emplace_back(std::move(word), int(i));
    std::vector<std::vector<int>> times;
    for (size_t i = 0; i + wanted.size() <= heardWords.size(); ++i)
        if (std::ranges::equal(wanted, std::span(heardWords).subspan(i, wanted.size()), {}, {},
                               &std::pair<std::string, int>::first)) {
            auto& found = times.emplace_back();
            for (size_t n = 0; n < wanted.size(); ++n)
                found.push_back(heardWords[i + n].second);
        }
    ensure(!times.empty(), QString("“%1” was not heard in this cut.").arg(phrase.trimmed().left(80)));
    return times;
}
// The second clip of a step that is about two. Its number is the step's value.
Clip Planner::reference(const EditStep& s, bool (*fits)(const Clip&)) const {
    ensure(s.value >= 1 && s.value <= maxClips && s.value == std::floor(s.value),
           "Give the number of the other clip.");
    const int other = int(s.value);
    ensure(other != s.clip, "Choose two different clips.");
    return chosen({s.op, other}, fits).front();
}
// The pictures of one track, first to last.
std::vector<Clip> Planner::running(int lane) const {
    std::vector<Clip> order;
    for (const auto& c : next.clips)
        if (c.picture && c.picture->lane == lane)
            order.push_back(c);
    std::ranges::sort(order, {}, [](const Clip& c) { return c.picture->at; });
    return order;
}
void Planner::place(const Id& clip, std::ptrdiff_t position) {
    const auto c = next.get(clip);
    const auto order = running(c.picture->lane);
    const auto from = std::ranges::find(order, clip, &Clip::id) - order.begin();
    if (from == position)
        return;
    // Reorder takes the place a clip is dropped. Past the middle of a neighbour trades places.
    const auto& passed = *order[size_t(position)].picture;
    const int at =
        position < from ? passed.at : passed.at - c.picture->range.size() + passed.range.size() / 2;
    commit(Edits{Reorder{clip, at}});
}
bool Planner::splitPicture(int at) {
    for (const auto& c : running(0))
        if (c.picture->at < at && at < c.picture->end()) {
            commit(Edits{Split{c.id, at, newId()}});
            return true;
        }
    return false;
}

QString Planner::trim(const EditStep& s, bool start) {
    const int cutaway = frames(s.value);
    Edits group;
    for (const auto& c : chosen(s, s.clip ? anything : pictured)) {
        const auto range = c.lead().range;
        if (!s.clip && range.size() <= cutaway)
            continue;
        ensure(range.size() > cutaway, QString("Clip %1 needs at least one frame left.").arg(s.clip));
        const Span kept =
            start ? Span{range.first + cutaway, range.end} : Span{range.first, range.end - cutaway};
        group.emplace_back(Trim{c.id, kept, bool(c.picture)});
    }
    ensure(!group.empty(), "Every clip is shorter than that.");
    commit(std::move(group));
    return QString("Trim %1 from the %2 of %3").arg(seconds(s.value), start ? "start" : "end", who(s));
}
QString Planner::setLength(const EditStep& s) {
    const int length = frames(s.value);
    Edits group;
    for (const auto& c : chosen(s, s.clip ? anything : pictured)) {
        const auto range = c.lead().range;
        const int room = c.available(next.rate) - range.first;
        ensure(length <= room || !s.clip, QString("Clip %1 has only %2 of footage from its first frame.")
                                              .arg(s.clip)
                                              .arg(seconds(room / fps())));
        const Span wanted{range.first, range.first + std::min(length, room)};
        if (wanted != range)
            group.emplace_back(Trim{c.id, wanted, bool(c.picture)});
    }
    ensure(!group.empty(), "It is already that long.");
    commit(std::move(group));
    return QString("Make %1 %2 long").arg(who(s), seconds(s.value));
}
QString Planner::remove(const EditStep& s) {
    const auto c = only(s, anything);
    commit(Edits{Remove{c.id, c.picture && c.picture->lane == 0}});
    return QString("Remove clip %1").arg(s.clip);
}
QString Planner::move(const EditStep& s) {
    const auto c = only(s, pictured);
    const auto order = running(c.picture->lane);
    const auto from = std::ranges::find(order, c.id, &Clip::id) - order.begin();
    const auto to =
        std::clamp<std::ptrdiff_t>(std::ptrdiff_t(s.value) - 1, 0, std::ptrdiff_t(order.size()) - 1);
    ensure(from != to, QString("Clip %1 is already there.").arg(s.clip));
    place(c.id, to);
    return to == 0 ? QString("Move clip %1 to the start").arg(s.clip)
           : to + 1 == std::ptrdiff_t(order.size())
               ? QString("Move clip %1 to the end").arg(s.clip)
               : QString("Make clip %1 number %2 in the film").arg(s.clip).arg(to + 1);
}
QString Planner::speed(const EditStep& s) {
    const int rate = int(std::lround(s.value));
    ensure(rate >= minSpeed && rate <= maxSpeed, "Choose a speed from 25% to 400%.");
    Edits group;
    for (const auto& c : chosen(s, s.clip ? anything : pictured))
        if (c.speed != rate)
            group.emplace_back(Retime{c.id, rate, bool(c.picture)});
    ensure(!group.empty(), "It already plays at that speed.");
    commit(std::move(group));
    return QString("Play %1 at %2%").arg(who(s)).arg(rate);
}
QString Planner::transition(const EditStep& s, bool wantVideo, bool wantAudio, const QString& label) {
    const int wanted = s.value > 0 ? frames(s.value) : 0;
    bool changed = false;
    if (s.clip > 0) {
        const auto c = only(s, wantVideo ? pictured : heard);
        const auto plan = planTransition(next, wantVideo ? c.id : Id{}, wantAudio ? c.id : Id{}, wantVideo,
                                         wantAudio, wanted);
        ensure(plan.ok, QString::fromStdString(plan.error));
        if (!plan.edits.empty()) {
            commit(plan.edits);
            changed = true;
        }
    } else {
        std::vector<std::pair<int, Id>> targets;
        for (const auto& c : next.clips) {
            const bool vSeam = wantVideo && c.picture && next.before(c) != nullptr;
            const bool aSeam = wantAudio && c.sound && next.audioBefore(c) != nullptr;
            if (vSeam || aSeam)
                targets.emplace_back(c.lead().at, c.id);
        }
        std::ranges::sort(targets, {}, &std::pair<int, Id>::first);
        for (const auto& [at, id] : targets) {
            (void)at;
            const auto* c = next.find(id);
            if (!c)
                continue;
            const bool vUse = wantVideo && c->picture && next.before(*c) != nullptr;
            const bool aUse = wantAudio && c->sound && next.audioBefore(*c) != nullptr;
            if (!vUse && !aUse)
                continue;
            const auto plan = planTransition(next, vUse ? c->id : Id{}, aUse ? c->id : Id{}, vUse, aUse,
                                             wanted);
            if (plan.ok && !plan.edits.empty()) {
                commit(plan.edits);
                changed = true;
            }
        }
    }
    ensure(changed, "No cut needs that change.");
    if (!wanted)
        return s.clip ? QString("Remove %1 on clip %2").arg(label).arg(s.clip)
                      : QString("Remove %1s").arg(label);
    return s.clip ? QString("Add %1 on clip %2 over %3").arg(label).arg(s.clip).arg(seconds(s.value))
                  : QString("Add %1 at every cut over %2").arg(label, seconds(s.value));
}
QString Planner::fade(const EditStep& s, bool in, bool wantVideo, bool wantAudio) {
    const int length = s.value > 0 ? frames(s.value) : 0;
    const auto adjust = [&](auto effect, int size) {
        auto& edge = in ? effect.fadeIn : effect.fadeOut;
        edge = std::min(length, size - (in ? effect.fadeOut : effect.fadeIn));
        return effect;
    };
    int last = 0;
    for (const auto& c : next.clips)
        if (c.picture)
            last = std::max(last, c.picture->end());
    const auto atEdge = [&](const Part& part, int slack) {
        return s.clip || (in ? part.at <= slack : part.end() >= (last ? last : next.length()) - slack);
    };
    Edits group;
    for (const auto& c : chosen(s, (wantVideo && wantAudio) ? anything : wantVideo ? pictured : heard)) {
        if (wantVideo && c.picture && atEdge(*c.picture, 0))
            if (const auto look = adjust(c.look, c.picture->range.size()); look != c.look)
                group.emplace_back(AdjustLook{c.id, look});
        if (wantAudio && c.sound && atEdge(*c.sound, c.picture ? 0 : std::max(1, length)))
            if (const auto mix = adjust(c.mix, c.sound->range.size()); mix != c.mix)
                group.emplace_back(AdjustSound{c.id, mix});
    }
    ensure(!group.empty(), "That fade is already there.");
    commit(std::move(group));
    const QString what = (wantVideo && wantAudio) ? "" : wantVideo ? " picture" : " audio";
    return length ? QString("Fade %1%2 %3 over %4")
                        .arg(s.clip ? who(s) : "the film", what, in ? "in" : "out", seconds(s.value))
                  : QString("Remove%1 fade-%2 on %3").arg(what, in ? "in" : "out", who(s));
}
QString Planner::volume(const EditStep& s) {
    ensure(s.value >= 0 && s.value <= 400, "Choose a volume from 0% to 400%.");
    Edits group;
    for (const auto& c : chosen(s, heard)) {
        auto mix = c.mix;
        mix.gain = s.value / 100;
        if (mix != c.mix)
            group.emplace_back(AdjustSound{c.id, mix});
    }
    ensure(!group.empty(), "The volume is already there.");
    commit(std::move(group));
    return s.value > 0
               ? QString("Set the volume of %1 to %2%").arg(who(s)).arg(int(std::lround(s.value)))
               : QString("Mute %1").arg(who(s));
}
QString Planner::levelAudio(const EditStep& s) {
    ensure(bool(cut.levelClip), "Audio leveling is unavailable.");
    const double targetLufs = (s.value <= -1.0 && s.value >= -40.0) ? s.value : -16.0;
    Edits group;
    for (const auto& c : chosen(s, heard)) {
        if (next.audio[c.sound->lane].locked)
            continue;
        double clipGain = c.mix.gain;
        std::vector<VolumeKey> keys;
        if (!cut.levelClip(next, c, targetLufs, clipGain, keys))
            continue;
        auto mix = c.mix;
        mix.gain = std::clamp(std::round(clipGain * 100.0) / 100.0, 0.1, 4.0);
        mix.volume = std::move(keys);
        if (mix != c.mix)
            group.emplace_back(AdjustSound{c.id, mix});
    }
    ensure(!group.empty(), "Audio is already balanced.");
    commit(std::move(group));
    return QString("Level audio on %1 to %2 LUFS").arg(who(s)).arg(targetLufs, 0, 'f', 0);
}
QString Planner::volumeKey(const EditStep& s) {
    const auto c = only(s, heard);
    const auto action = s.text.trimmed().toLower();
    auto mix = c.mix;
    if (action == "clear") {
        ensure(!mix.volume.empty(), "No volume keyframes to clear.");
        mix.volume.clear();
        commit(Edits{AdjustSound{c.id, mix}});
        return QString("Clear volume keyframes on clip %1").arg(s.clip);
    }
    const int len = c.sound->range.size();
    const int at = std::clamp(now(int(std::lround(s.from * fps()))) - c.sound->at, 0, std::max(0, len - 1));
    if (action == "remove") {
        const auto it = std::ranges::min_element(
            mix.volume, {}, [&](const VolumeKey& k) { return std::abs(k.frame - at); });
        ensure(it != mix.volume.end() && std::abs(it->frame - at) <= std::max(2, int(fps() / 4)),
               "No volume keyframe near that time.");
        mix.volume.erase(it);
        commit(Edits{AdjustSound{c.id, mix}});
        return QString("Remove volume keyframe on clip %1").arg(s.clip);
    }
    ensure(s.value >= 0 && s.value <= 400, "Choose a volume keyframe from 0% to 400%.");
    const double gain = s.value / 100.0;
    std::erase_if(mix.volume, [&](const VolumeKey& k) { return k.frame == at; });
    mix.volume.push_back({at, gain});
    std::ranges::sort(mix.volume, {}, &VolumeKey::frame);
    ensure(mix != c.mix, "That volume keyframe is already set.");
    commit(Edits{AdjustSound{c.id, mix}});
    return QString("Set volume keyframe on clip %1 to %2%").arg(s.clip).arg(int(std::lround(s.value)));
}
QString Planner::audioDip(const EditStep& s) {
    const auto c = only(s, heard);
    ensure(s.value >= 0 && s.value <= 100, "Choose a dip level from 0% to 100%.");
    const int len = c.sound->range.size();
    const int start = std::clamp(now(int(std::lround(s.from * fps()))) - c.sound->at, 0, len);
    const int end = std::clamp(now(int(std::lround(s.to * fps()))) - c.sound->at, 0, len);
    const int edge = std::max(1, std::min(int(std::lround(fps() * 0.25)), (end - start - 1) / 2));
    ensure(end - start > 2 * edge, "Choose a longer dip range inside the clip.");
    auto mix = c.mix;
    dip(mix, {start + edge, end - edge}, edge, len, s.value / 100.0);
    commit(Edits{AdjustSound{c.id, mix}});
    return QString("Dip clip %1 to %2% from %3 to %4")
        .arg(s.clip)
        .arg(int(std::lround(s.value)))
        .arg(seconds(s.from), seconds(s.to));
}
QString Planner::pan(const EditStep& s) {
    ensure(s.value >= -1 && s.value <= 1, "Choose pan from -1 to 1.");
    Edits group;
    for (const auto& c : chosen(s, heard)) {
        auto mix = c.mix;
        mix.pan = s.value;
        if (mix != c.mix)
            group.emplace_back(AdjustSound{c.id, mix});
    }
    ensure(!group.empty(), "Pan is already at that setting.");
    commit(std::move(group));
    return QString("Set pan on %1 to %2").arg(who(s)).arg(s.value, 0, 'f', 2);
}
QString Planner::eq(const EditStep& s) {
    const auto spec = s.text.trimmed().toLower();
    Edits group;
    for (const auto& c : chosen(s, heard)) {
        auto mix = c.mix;
        if (spec == "flat" || spec == "reset")
            mix.eq = {0, 0, 0};
        else if (spec == "low" || spec == "mid" || spec == "high") {
            ensure(s.value >= -12 && s.value <= 12, "Choose EQ from -12 to +12 dB.");
            mix.eq[spec == "low" ? 0 : spec == "mid" ? 1 : 2] = s.value;
        } else {
            const auto parts = spec.split(',', Qt::SkipEmptyParts);
            ensure(parts.size() == 3, "Use low, mid, high, flat, or \"low,mid,high\" dB.");
            for (int i = 0; i < 3; ++i) {
                bool ok = false;
                const double db = parts[i].trimmed().toDouble(&ok);
                ensure(ok && db >= -12 && db <= 12, "Choose EQ from -12 to +12 dB.");
                mix.eq[i] = db;
            }
        }
        if (mix != c.mix)
            group.emplace_back(AdjustSound{c.id, mix});
    }
    ensure(!group.empty(), "EQ is already set that way.");
    commit(std::move(group));
    return QString("Adjust EQ on %1").arg(who(s));
}
QString Planner::reduceNoise(const EditStep& s) {
    const bool on = s.value != 0;
    Edits group;
    for (const auto& c : chosen(s, heard)) {
        auto mix = c.mix;
        mix.reduceNoise = on;
        if (mix != c.mix)
            group.emplace_back(AdjustSound{c.id, mix});
    }
    ensure(!group.empty(), on ? "Noise reduction is already on." : "Noise reduction is already off.");
    commit(std::move(group));
    return QString("%1 noise reduction on %2").arg(on ? "Enable" : "Disable", who(s));
}
QString Planner::audioBypass(const EditStep& s) {
    const bool on = s.value != 0;
    Edits group;
    for (const auto& c : chosen(s, heard)) {
        auto mix = c.mix;
        mix.bypass = on;
        if (mix != c.mix)
            group.emplace_back(AdjustSound{c.id, mix});
    }
    ensure(!group.empty(), on ? "Audio bypass is already on." : "Audio bypass is already off.");
    commit(std::move(group));
    return QString("%1 audio bypass on %2").arg(on ? "Enable" : "Disable", who(s));
}
QString Planner::limiter(const EditStep& s) {
    const bool on = s.value != 0;
    ensure(next.limiter != on, on ? "Limiter is already on." : "Limiter is already off.");
    commit(Edits{SetLimiter{on}});
    return on ? "Turn on the master limiter" : "Turn off the master limiter";
}
QString Planner::trackMix(const EditStep& s) {
    const auto parts = s.text.trimmed().toLower().split(':', Qt::SkipEmptyParts);
    ensure(parts.size() == 2 && parts[0].size() >= 2, "Use track format like a1:mute or v1:lock.");
    const bool isAudio = parts[0][0] == 'a';
    const bool isVideo = parts[0][0] == 'v';
    bool ok = false;
    const int number = parts[0].mid(1).toInt(&ok);
    ensure(ok && (isAudio || isVideo) && number >= 1 &&
               number <= next.trackCount(isAudio ? Lane::Audio : Lane::Video),
           "Choose an existing track number.");
    const int lane = number - 1;
    const auto& action = parts[1];
    if (action == "lock" || action == "unlock") {
        commit(Edits{Lock{isAudio ? Lane::Audio : Lane::Video, action == "lock", lane}});
        return QString("%1 %2").arg(action == "lock" ? "Lock" : "Unlock", parts[0].toUpper());
    }
    ensure(isAudio, "Gain, pan, mute, solo and duck apply to audio tracks.");
    Track track = next.audio[size_t(lane)];
    if (action == "mute" || action == "unmute")
        track.muted = (action == "mute" && s.value != 0);
    else if (action == "solo" || action == "unsolo")
        track.solo = (action == "solo" && s.value != 0);
    else if (action == "gain") {
        ensure(s.value >= 0 && s.value <= 4, "Choose track gain from 0 to 4.");
        track.gain = s.value;
    } else if (action == "pan") {
        ensure(s.value >= -1 && s.value <= 1, "Choose track pan from -1 to 1.");
        track.pan = s.value;
    } else if (action == "duck") {
        ensure(s.value >= 0 && s.value <= 1, "Choose track ducking from 0 to 1.");
        track.duck = s.value;
    } else {
        throw std::invalid_argument("Unknown track control.");
    }
    ensure(track != next.audio[size_t(lane)], "That track already has that setting.");
    commit(Edits{TrackMix{lane, track}});
    return QString("Update %1 %2").arg(parts[0].toUpper(), action);
}
QString Planner::unlinkAudio(const EditStep& s) {
    Edits group;
    for (const auto& c : chosen(s, pictured))
        if (c.sound)
            group.emplace_back(SeparateAudio{c.id, newId()});
    ensure(!group.empty(), "No linked audio to unlink.");
    commit(std::move(group));
    return QString("Unlink audio on %1").arg(who(s));
}
QString Planner::linkAudio(const EditStep& s) {
    const auto c = only(s, anything);
    ensure(bool(c.picture) != bool(c.sound), "Choose an unlinked picture or sound clip.");
    const Clip* match = nullptr;
    const int baseAt = c.lead().at;
    const int baseEnd = c.lead().end();
    for (const auto& other : next.clips) {
        if (other.id == c.id || bool(other.picture) == bool(c.picture) ||
            bool(other.sound) == bool(c.sound))
            continue;
        if (other.lead().at < baseEnd && other.lead().end() > baseAt) {
            if (!match || other.lead().at == baseAt)
                match = &other;
            if (other.lead().at == baseAt)
                break;
        }
    }
    ensure(match != nullptr, "No overlapping unlinked clip to link with.");
    const Id vid = c.picture ? c.id : match->id;
    const Id aud = c.sound ? c.id : match->id;
    commit(Edits{LinkClips{vid, aud}});
    return QString("Link audio with clip %1").arg(s.clip);
}
QString Planner::colorGrade(const EditStep& s) {
    const auto spec = s.text.trimmed();
    const auto lower = spec.toLower();
    auto applyParam = [](Look& look, const QString& key, const QString& raw, double fallback,
                         bool relative) {
        const auto k = key.trimmed().toLower();
        if (k == "blend") {
            const auto b = raw.trimmed().toLower();
            look.blend = b == "screen" ? Blend::Screen : b == "multiply" ? Blend::Multiply : Blend::Normal;
            return;
        }
        bool ok = false;
        const double v = raw.isEmpty() ? fallback : raw.trimmed().toDouble(&ok);
        ensure(raw.isEmpty() || ok, "Invalid color grade value.");
        auto set = [&](double& dst, double lo, double hi) {
            dst = std::clamp(relative ? dst + v : v, lo, hi);
        };
        if (k == "exposure")
            set(look.exposure, -4, 4);
        else if (k == "contrast")
            set(look.contrast, 0, 3);
        else if (k == "warmth")
            set(look.warmth, -1, 1);
        else if (k == "saturation")
            set(look.saturation, 0, 3);
        else if (k == "midtones")
            set(look.midtones, -1, 1);
        else if (k == "shadows")
            set(look.tones.shadows, -1, 1);
        else if (k == "highlights")
            set(look.tones.highlights, -1, 1);
        else if (k == "tint")
            set(look.tones.tint, -1, 1);
        else if (k == "blacks")
            set(look.tones.blacks, -1, 1);
        else if (k == "whites")
            set(look.tones.whites, -1, 1);
        else
            throw std::invalid_argument("Unknown color control.");
    };
    Edits group;
    for (const auto& c : chosen(s, pictured)) {
        auto look = c.look;
        if (lower == "reset") {
            look.exposure = 0;
            look.contrast = 1;
            look.warmth = 0;
            look.saturation = 1;
            look.midtones = 0;
            look.tones = {};
            look.blend = Blend::Normal;
        } else if (spec.contains('=')) {
            for (const auto& pair : spec.split(',', Qt::SkipEmptyParts)) {
                const auto kv = pair.split('=');
                ensure(kv.size() == 2, "Use key=value pairs for color_grade.");
                applyParam(look, kv[0], kv[1], 0, false);
            }
        } else {
            applyParam(look, lower, {}, s.value, true);
        }
        if (look != c.look)
            group.emplace_back(AdjustLook{c.id, look});
    }
    ensure(!group.empty(), "Color grade is already set that way.");
    commit(std::move(group));
    return QString("Grade %1").arg(who(s));
}
QString Planner::matchColor(const EditStep&) {
    ensure(bool(cut.matchColor), "Color matching is unavailable.");
    auto group = cut.matchColor(next);
    ensure(!group.empty(), "Shots are already color balanced.");
    commit(std::move(group));
    return "Balance color across V1 shots";
}
QString Planner::motionKey(const EditStep& s) {
    const auto spec = s.text.trimmed();
    const auto lower = spec.toLower();
    Edits group;
    for (const auto& c : chosen(s, pictured)) {
        auto look = c.look;
        const int len = c.picture->range.size();
        const int last = std::max(0, len - 1);
        if (lower == "clear" || lower == "reset") {
            look.motion.clear();
        } else if (lower == "zoom_in" || lower == "ken_burns") {
            look.motion = {{0, 0.5, 0.5, 1.0, 1.0}, {last, 0.5, 0.5, 1.15, 1.0}};
        } else if (lower == "zoom_out") {
            look.motion = {{0, 0.5, 0.5, 1.15, 1.0}, {last, 0.5, 0.5, 1.0, 1.0}};
        } else if (lower == "pan_left") {
            look.motion = {{0, 0.56, 0.5, 1.12, 1.0}, {last, 0.44, 0.5, 1.12, 1.0}};
        } else if (lower == "pan_right") {
            look.motion = {{0, 0.44, 0.5, 1.12, 1.0}, {last, 0.56, 0.5, 1.12, 1.0}};
        } else {
            const int at =
                std::clamp(now(int(std::lround(s.from * fps()))) - c.picture->at, 0, last);
            if (lower == "remove") {
                const auto it = std::ranges::min_element(
                    look.motion, {}, [&](const Motion& m) { return std::abs(m.frame - at); });
                ensure(it != look.motion.end() && std::abs(it->frame - at) <= std::max(2, int(fps() / 4)),
                       "No motion keyframe near that time.");
                look.motion.erase(it);
            } else {
                Motion m = motionAt(look, at);
                for (const auto& pair : spec.split(',', Qt::SkipEmptyParts)) {
                    const auto kv = pair.split('=');
                    ensure(kv.size() == 2, "Use scale=...,x=...,y=...,opacity=... for motion_key.");
                    bool ok = false;
                    const double v = kv[1].trimmed().toDouble(&ok);
                    ensure(ok, "Invalid motion keyframe number.");
                    const auto k = kv[0].trimmed().toLower();
                    if (k == "x")
                        m.x = std::clamp(v, 0.0, 1.0);
                    else if (k == "y")
                        m.y = std::clamp(v, 0.0, 1.0);
                    else if (k == "scale")
                        m.scale = std::clamp(v, 0.1, 4.0);
                    else if (k == "opacity")
                        m.opacity = std::clamp(v, 0.0, 1.0);
                    else
                        throw std::invalid_argument("Unknown motion property.");
                }
                std::erase_if(look.motion, [&](const Motion& k) { return k.frame == at; });
                look.motion.push_back(m);
                std::ranges::sort(look.motion, {}, &Motion::frame);
            }
        }
        if (look != c.look)
            group.emplace_back(AdjustLook{c.id, look});
    }
    ensure(!group.empty(), "Motion keyframes are already set that way.");
    commit(std::move(group));
    return QString("Animate motion on %1").arg(who(s));
}
QString Planner::graphic(const EditStep& s) {
    const auto parts = s.text.split('|');
    auto name = parts.first().trimmed().toLower();
    const auto& known = graphicTemplates();
    const bool named = std::ranges::find(known, name, &GraphicTemplate::id) != known.end();
    if (!named)
        name = templateFor(name);
    QStringList words;
    QString palette;
    double x = 0, y = 0, scale = 1;
    for (const auto& raw : parts.mid(named ? 1 : 0)) {
        const auto part = raw.trimmed();
        const auto key = part.section('=', 0, 0).trimmed().toLower(), value = part.section('=', 1).trimmed();
        bool number = false;
        const double amount = value.toDouble(&number);
        if (key == "palette")
            palette = value.toLower();
        else if (number && key == "x")
            x = std::clamp(amount, -1., 1.);
        else if (number && key == "y")
            y = std::clamp(amount, -1., 1.);
        else if (number && key == "scale")
            scale = std::clamp(amount, .2, 3.);
        else
            words << part;
    }
    const auto from = std::max(0., s.from);
    return addGraphic(name, words, palette, stretch(from, s.to > from ? s.to : from + templateSeconds(name)), x, y,
                      scale);
}
QString Planner::addGraphic(const QString& name, const QStringList& words, const QString& palette, Span span,
                            double x, double y, double scale) {
    ensure(next.layers.size() < size_t(maxLayers), "Remove a graphic before adding another.");
    const auto scene = filledTemplate(name, words, palette, next.frame.height > next.frame.width);
    auto layer = placedScene(scene, span, next.layers);
    layer.x += x;
    layer.y += y;
    layer.width = scale;
    auto values = next.layers;
    values.push_back(layer);
    commit(Edits{SetLayers{values}});
    return QString("Add “%1” on the graphics track (%2–%3)")
        .arg(scene.name, seconds(span.first / fps()), seconds(span.end / fps()));
}
QString Planner::removeGraphic(const EditStep& s) {
    auto values = next.layers;
    ensure(!values.empty(), "There are no graphics to remove.");
    if (s.text.trimmed().compare("all", Qt::CaseInsensitive) == 0 || s.value == 0) {
        commit(Edits{SetLayers{}});
        return "Remove all graphics";
    }
    const int index = int(std::lround(s.value)) - 1;
    ensure(index >= 0 && index < int(cut.sequence.layers.size()), "Choose a graphic from the list.");
    const auto id = cut.sequence.layers[index].id;
    std::erase_if(values, [&](const GraphicLayer& l) { return l.id == id; });
    commit(Edits{SetLayers{values}});
    return QString("Remove graphic %1").arg(index + 1);
}
QString Planner::extendClip(const EditStep& s) {
    const auto c = only(s, anything);
    const int extra = frames(s.value > 0 ? s.value : 2.0);
    const auto lower = s.text.trimmed().toLower();
    const bool atStart = lower.contains("start") || lower.contains("head");
    const int target = lower.contains("video")   ? 0
                       : lower.contains("audio") ? 1
                       : (c.picture && c.sound)  ? 2
                       : c.picture               ? 0
                                                 : 1;
    const auto lead = c.lead();
    const int availV = c.picture ? c.available(next.rate) : maxFrames;
    const int availA = c.sound ? c.audioAvailable(next.rate) : maxFrames;
    const bool fitHead = atStart && (!c.picture || c.picture->range.first >= extra) &&
                         (!c.sound || c.sound->range.first >= extra);
    const bool fitTail = !atStart && (!c.picture || c.picture->range.end + extra <= availV) &&
                         (!c.sound || c.sound->range.end + extra <= availA);
    if (fitHead || fitTail) {
        const Span span =
            atStart ? Span{lead.range.first - extra, lead.range.end} : Span{lead.range.first, lead.range.end + extra};
        commit(Edits{Trim{c.id, span, true}});
        return QString("Extend clip %1 by %2 from footage").arg(s.clip).arg(seconds(s.value > 0 ? s.value : 2.0));
    }
    extensions.push_back({c.id, target, atStart, extra, 1});
    return QString("Extend clip %1 by %2").arg(s.clip).arg(seconds(s.value > 0 ? s.value : 2.0));
}
QString Planner::duck(const EditStep& s) {
    ensure(s.value >= 0 && s.value <= 100, "Choose how far to lower the music, up to 100%.");
    const auto voices = voicesIn(next, cut.speech).clips;
    QSet<int> lanes;
    for (const auto& c : chosen(s, heard))
        if (s.clip || (!c.picture && std::ranges::find(voices, c.id) == voices.end()))
            lanes.insert(c.sound->lane);
    ensure(!lanes.isEmpty(), "There is no separate music to lower.");
    Edits group;
    for (int lane : lanes) {
        auto track = next.audio[size_t(lane)];
        track.duck = s.value / 100;
        if (track != next.audio[size_t(lane)])
            group.emplace_back(TrackMix{lane, track});
    }
    ensure(!group.empty(), "The music is already lowered.");
    commit(std::move(group));
    return s.value > 0
               ? QString("Lower the music by %1% while someone speaks").arg(int(std::lround(s.value)))
               : "Keep the music at one level";
}
QString Planner::soundEdge(const EditStep& s, const QString& action) {
    Suggestion wanted;
    wanted.kind = "edit";
    wanted.action = action;
    wanted.seconds = s.value;
    commit(propose(next, only(s, heard).id, wanted).edits);
    return QString(action == "lead" ? "Hear clip %1 %2 before its picture"
                                    : "Hear clip %1 %2 past its picture")
        .arg(s.clip)
        .arg(seconds(s.value));
}
QString Planner::grade(const EditStep& s, double Look::* setting, double low, double high,
                       const QString& name) {
    ensure(std::isfinite(s.value) && s.value != 0 && std::abs(s.value) <= 4,
           "Choose how much to change the color.");
    Edits group;
    for (const auto& c : chosen(s, pictured)) {
        auto look = c.look;
        look.*setting = std::clamp(look.*setting + s.value, low, high);
        if (look != c.look)
            group.emplace_back(AdjustLook{c.id, look});
    }
    ensure(!group.empty(), "The color cannot go further that way.");
    commit(std::move(group));
    const auto change = QString("%1%2%").arg(s.value > 0 ? "+" : "−").arg(std::abs(percent(s.value)));
    return QString("%1 %2 on %3").arg(name, change, who(s));
}
QString Planner::exposure(const EditStep& s) {
    return grade(s, &Look::exposure, -4, 4, "Brightness");
}
QString Planner::contrast(const EditStep& s) {
    return grade(s, &Look::contrast, 0, 3, "Contrast");
}
QString Planner::warmth(const EditStep& s) {
    return grade(s, &Look::warmth, -1, 1, "Warmth");
}
QString Planner::saturation(const EditStep& s) {
    const auto done = grade(s, &Look::saturation, 0, 3, "Color");
    return s.value <= -1 ? QString("Make %1 black and white").arg(who(s)) : done;
}
QString Planner::title(const EditStep& s) {
    const auto text = s.text.trimmed();
    ensure(text.size() <= 160, "Keep the title under 160 characters.");
    auto c = chosen({s.op, std::max(1, s.clip)}, pictured).front();
    const Span shown{c.picture->at, c.picture->end()};
    if (!text.isEmpty()) {
        const QString name = s.value > 0 ? "title" : "name";
        const int length = std::min(shown.size(), frames(templateSeconds(name)));
        return addGraphic(name, text.split('|'), {}, {shown.first, shown.first + length}, 0, 0, 1);
    }
    auto values = next.layers;
    std::erase_if(values, [&](const GraphicLayer& l) { return l.span.first >= shown.first && l.span.first < shown.end; });
    Edits edits;
    if (values.size() != next.layers.size())
        edits.emplace_back(SetLayers{values});
    if (!c.look.graphic.title.empty()) {
        c.look.graphic = {};
        edits.emplace_back(AdjustLook{c.id, c.look});
    }
    ensure(!edits.empty(), "There is no title over that clip.");
    commit(edits);
    return QString("Remove the title from clip %1").arg(std::max(1, s.clip));
}
QString Planner::captions(const EditStep& s) {
    const auto wanted = s.text.trimmed().toLower();
    ensure(QStringList{"on", "off", "top", "center", "bottom"}.contains(wanted),
           "Choose where captions go.");
    auto style = next.captions;
    style.on = wanted != "off";
    if (style.on)
        spoken();
    if (wanted == "top")
        style.place = CaptionPlace::Top;
    if (wanted == "center")
        style.place = CaptionPlace::Center;
    if (wanted == "bottom")
        style.place = CaptionPlace::Bottom;
    ensure(style != next.captions, style.on ? "Captions already show." : "Captions are already off.");
    commit(Edits{SetCaptions{style}});
    return !style.on        ? QString("Hide the captions")
           : wanted == "on" ? QString("Show captions")
                            : "Show captions at the " + wanted;
}
QString Planner::shape(const EditStep& s) {
    static const QHash<QString, QPair<int, int>> shapes{{"original", {0, 0}}, {"16:9", {16, 9}},
                                                        {"9:16", {9, 16}},    {"1:1", {1, 1}},
                                                        {"4:5", {4, 5}},      {"21:9", {21, 9}}};
    const auto wanted = s.text.trimmed().toLower();
    ensure(shapes.contains(wanted), "Choose 16:9, 9:16, 1:1, 4:5, 21:9 or the original shape.");
    const auto [width, height] = shapes.value(wanted);
    ensure(next.frame.width != width || next.frame.height != height, "The film already has that shape.");
    commit(Edits{SetFrame{Frame{width, height, next.frame.fill}}});
    return width ? "Change the frame to " + wanted : QString("Return to the original frame");
}
QString Planner::pauses(const EditStep& s) {
    ensure(bool(cut.quiet), "Open the film’s sound first.");
    const double longest = s.value > 0 ? s.value : .6;
    const auto spans = cut.quiet(next, longest);
    ensure(!spans.empty(), QString("There are no pauses longer than %1.").arg(seconds(longest)));
    removeTime(spans, voicesIn(next, cut.speech).beds);
    return spans.size() == 1 ? QString("Remove 1 pause") : QString("Remove %1 pauses").arg(spans.size());
}
QString Planner::fillers(const EditStep&) {
    const auto said = spoken();
    const auto found = fillerWords(said);
    ensure(!found.empty(), "No filler words were heard.");
    removeTime(wordSpans(said, found, next.rate), voicesIn(next, cut.speech).beds);
    return found.size() == 1 ? QString("Remove 1 filler word")
                             : QString("Remove %1 filler words").arg(found.size());
}
QString Planner::words(const EditStep& s) {
    const auto said = spoken();
    const auto times = heardAt(said, s.text);
    std::vector<int> found;
    for (const auto& time : times)
        found.insert(found.end(), time.begin(), time.end());
    removeTime(wordSpans(said, found, next.rate), voicesIn(next, cut.speech).beds);
    return QString("Cut “%1”").arg(s.text.trimmed().left(80)) +
           (times.size() > 1 ? QString(" %1 times").arg(times.size()) : "");
}
QString Planner::time(const EditStep& s) {
    removeTime({stretch(s.from, s.to)}, voicesIn(next, cut.speech).beds);
    return QString("Cut %1 to %2").arg(seconds(s.from), seconds(s.to));
}
QString Planner::split(const EditStep& s) {
    ensure(splitPicture(now(int(std::lround(s.from * fps())))),
           "Choose a moment inside a picture clip to split.");
    return "Split at " + seconds(s.from);
}
QString Planner::marker(const EditStep& s) {
    commit(Edits{Marker{now(int(std::lround(s.from * fps()))), true}});
    return "Mark " + seconds(s.from);
}
QString Planner::gaps(const EditStep&) {
    const auto empty = pictureGaps(next);
    ensure(!empty.empty(), "There are no gaps between the pictures.");
    removeTime(empty, separateSounds(next));
    return empty.size() == 1 ? QString("Close 1 gap") : QString("Close %1 gaps").arg(empty.size());
}
QString Planner::copyLook(const EditStep& s) {
    const auto from = reference(s, pictured);
    Edits group;
    for (const auto& c : chosen(s, pictured)) {
        if (c.id == from.id)
            continue;
        auto look = c.look;
        look.exposure = from.look.exposure;
        look.contrast = from.look.contrast;
        look.warmth = from.look.warmth;
        look.saturation = from.look.saturation;
        look.midtones = from.look.midtones;
        look.tones = from.look.tones;
        if (look != c.look)
            group.emplace_back(AdjustLook{c.id, look});
    }
    ensure(!group.empty(),
           QString("The color settings of clip %1 are already used there.").arg(s.value));
    commit(std::move(group));
    return QString("Copy the color settings of clip %1 to %2").arg(s.value).arg(who(s));
}
QString Planner::copySound(const EditStep& s) {
    const auto from = reference(s, heard);
    Edits group;
    for (const auto& c : chosen(s, heard)) {
        if (c.id == from.id)
            continue;
        auto mix = c.mix;
        mix.gain = from.mix.gain;
        mix.pan = from.mix.pan;
        mix.eq = from.mix.eq;
        mix.bypass = from.mix.bypass;
        mix.reduceNoise = from.mix.reduceNoise;
        if (mix != c.mix)
            group.emplace_back(AdjustSound{c.id, mix});
    }
    ensure(!group.empty(),
           QString("The sound settings of clip %1 are already used there.").arg(s.value));
    commit(std::move(group));
    return QString("Copy the volume, pan and tone of clip %1 to %2").arg(s.value).arg(who(s));
}
QString Planner::clearVoice(const EditStep& s) {
    std::set<Id> talking;
    for (const auto& word : spoken())
        talking.insert(word.clip);
    bool speaks = false;
    Edits group;
    for (const auto& c : chosen(s, heard)) {
        if (!talking.contains(c.id))
            continue;
        speaks = true;
        auto mix = c.mix;
        mix.eq = {-3, 2, 3}; // Less rumble, more of what makes words easy to follow.
        if (mix != c.mix)
            group.emplace_back(AdjustSound{c.id, mix});
    }
    ensure(speaks, QString("No speech was heard in %1.").arg(who(s)));
    ensure(!group.empty(), "The voice is already set that way.");
    const auto count = group.size();
    commit(std::move(group));
    return s.clip ? QString("Clear up the voice in clip %1 with EQ").arg(s.clip)
                  : QString("Clear up the voice in %1 %2 with EQ")
                        .arg(count)
                        .arg(count == 1 ? "clip" : "clips");
}
QString Planner::limitLength(const EditStep& s) {
    const int longest = frames(s.value);
    Edits group;
    for (const auto& c : chosen(s, s.clip ? anything : pictured))
        if (const auto range = c.lead().range; range.size() > longest)
            group.emplace_back(Trim{c.id, {range.first, range.first + longest}, bool(c.picture)});
    ensure(!group.empty(), QString("Nothing there is longer than %1.").arg(seconds(s.value)));
    const auto count = group.size();
    commit(std::move(group));
    return s.clip ? QString("Shorten clip %1 to %2").arg(s.clip).arg(seconds(s.value))
                  : QString("Shorten %1 %2 to %3")
                        .arg(count)
                        .arg(count == 1 ? "clip" : "clips", seconds(s.value));
}
QString Planner::dropShort(const EditStep& s) {
    const int shortest = frames(s.value);
    Edits group;
    size_t pictures = 0;
    for (const auto& c : chosen(s, pictured)) {
        ++pictures;
        // Shortened by an earlier step is not the same as short.
        if (cut.sequence.get(c.id).picture->range.size() < shortest)
            group.emplace_back(Remove{c.id, c.picture->lane == 0});
    }
    ensure(!group.empty(), QString("No clip is shorter than %1.").arg(seconds(s.value)));
    ensure(group.size() < pictures, "That would remove every clip.");
    const auto count = group.size();
    commit(std::move(group));
    return QString("Remove %1 %2 shorter than %3")
        .arg(count)
        .arg(count == 1 ? "clip" : "clips", seconds(s.value));
}
QString Planner::fitSpeed(const EditStep& s) {
    const auto c = only(s, anything);
    const auto fit = Retime::fit(c, frames(s.value), bool(c.picture));
    commit(Edits{fit});
    auto text = QString("Fit clip %1 to %2 frames (%3) at %4% speed")
                    .arg(s.clip)
                    .arg(fit.fittedFrames)
                    .arg(seconds(fit.fittedFrames / fps()))
                    .arg(fit.speed);
    if (const int trim = fit.edgeTrim(c))
        text += QString(" and trim %1 retimed %2").arg(trim).arg(trim == 1 ? "frame" : "frames");
    return text;
}
QString Planner::swap(const EditStep& s) {
    const auto a = only(s, pictured), b = reference(s, pictured);
    ensure(a.picture->lane == b.picture->lane, "Choose two clips on the same track.");
    const auto order = running(a.picture->lane);
    const auto position = [&](const Clip& c) {
        return std::ranges::find(order, c.id, &Clip::id) - order.begin();
    };
    const std::pair<std::ptrdiff_t, std::ptrdiff_t> ends = std::minmax(position(a), position(b));
    const auto [early, late] = ends;
    place(order[size_t(early)].id, late);
    place(order[size_t(late)].id, early);
    return QString("Swap clips %1 and %2").arg(s.clip).arg(s.value);
}
QString Planner::duplicate(const EditStep& s) {
    const auto c = only(s, anything);
    const int copies = s.value > 0 ? int(std::lround(s.value)) : 1;
    ensure(copies >= 1 && copies <= 20, "Choose up to 20 copies.");
    const int length = c.lead().range.size();
    // Only the main track makes room. Elsewhere the copy needs a free place.
    const auto mode = c.picture && c.picture->lane == 0 ? Placement::Insert : Placement::Gap;
    Edits group;
    for (int n = 1; n <= copies; ++n) {
        auto copy = c;
        copy.id = newId();
        copy.dissolve = 0;
        copy.mix.crossfade = 0;
        for (auto* part : {&copy.picture, &copy.sound})
            if (*part)
                (*part)->at += n * length;
        group.emplace_back(Place{std::move(copy), mode});
    }
    commit(std::move(group));
    return copies == 1 ? QString("Repeat clip %1 right after itself").arg(s.clip)
                       : QString("Add %1 copies of clip %2 after it").arg(copies).arg(s.clip);
}
QString Planner::overlay(const EditStep& s) {
    const auto c = only(s, pictured), base = reference(s, pictured);
    ensure(c.picture->range.size() <= base.picture->range.size(),
           QString("Clip %1 is longer than clip %2. Trim it first.").arg(s.clip).arg(s.value));
    const Remove lift{c.id, c.picture->lane == 0};
    const auto rest = applyEdits(next, {lift});
    const auto& under = *rest.get(base.id).picture;
    auto top = c;
    const int shift = under.at - c.picture->at, length = c.picture->range.size();
    top.dissolve = 0;
    top.mix.crossfade = 0;
    top.picture->at = under.at;
    const auto open = [&](int lane) {
        return !rest.video[size_t(lane)].locked &&
               std::ranges::none_of(rest.clips, [&](const Clip& other) {
                   return other.picture && other.picture->lane == lane &&
                          other.picture->at < under.at + length && other.picture->end() > under.at;
               });
    };
    int lane = under.lane + 1;
    while (lane < videoTracks && !open(lane))
        ++lane;
    ensure(lane < videoTracks,
           QString("Every picture track above clip %1 is in use there.").arg(s.value));
    top.picture->lane = lane;
    if (top.sound) {
        top.sound->at += shift;
        ensure(top.sound->at >= 0,
               QString("The sound of clip %1 starts too early to go there.").arg(s.clip));
        top.sound->lane = freeAudioLane(rest, top.sound->at, top.sound->end(), top.sound->lane);
    }
    commit(Edits{lift, Place{std::move(top)}});
    return QString("Lay clip %1 over the start of clip %2").arg(s.clip).arg(s.value);
}
QString Planner::insertGap(const EditStep& s) {
    const auto c = only(s, pictured);
    ensure(c.picture->lane == 0, "Choose a clip on the main track.");
    const int length = frames(s.value), from = c.picture->at;
    std::vector<Clip> later;
    for (const auto& other : next.clips)
        if (other.lead().at >= from)
            later.push_back(other);
    // The last ones first, so no clip lands on the next.
    std::ranges::sort(later, std::ranges::greater{}, [](const Clip& other) { return other.lead().at; });
    Edits group;
    if (c.dissolve)
        group.emplace_back(Dissolve{c.id, 0});
    if (c.mix.crossfade) {
        auto mix = c.mix;
        mix.crossfade = 0;
        group.emplace_back(AdjustSound{c.id, mix});
    }
    for (const auto& other : later)
        group.emplace_back(Move{other.id, other.lead().at + length,
                                other.picture ? other.picture->lane : 0,
                                other.sound ? other.sound->lane : 0});
    commit(std::move(group));
    return QString("Leave %1 of black before clip %2").arg(seconds(s.value)).arg(s.clip);
}
QString Planner::keepTime(const EditStep& s) {
    const auto kept = stretch(s.from, s.to);
    std::vector<Span> gone;
    if (kept.first > 0)
        gone.push_back({0, kept.first});
    if (kept.end < next.length())
        gone.push_back({kept.end, next.length()});
    ensure(!gone.empty(), "That is the whole film already.");
    removeTime(std::move(gone), voicesIn(next, cut.speech).beds);
    return QString("Keep only %1 to %2").arg(seconds(s.from), seconds(s.to));
}
QString Planner::markCuts(const EditStep&) {
    Edits group;
    for (const auto& c : running(0))
        if (c.picture->at > 0 && std::ranges::find(next.markers, c.picture->at) == next.markers.end())
            group.emplace_back(Marker{c.picture->at, true});
    ensure(!group.empty(), "There is no unmarked cut.");
    const auto count = group.size();
    commit(std::move(group));
    return QString("Mark %1 %2").arg(count).arg(count == 1 ? "cut" : "cuts");
}
QString Planner::markWords(const EditStep& s) {
    const auto said = spoken();
    Edits group;
    for (const auto& time : heardAt(said, s.text))
        if (const int at = said[size_t(time.front())].frames.first;
            std::ranges::find(next.markers, at) == next.markers.end())
            group.emplace_back(Marker{at, true});
    ensure(!group.empty(), "Those words are already marked.");
    commit(std::move(group));
    return QString("Mark where “%1” is said").arg(s.text.trimmed().left(80));
}
QString Planner::clearMarkers(const EditStep& s) {
    ensure(!next.markers.empty(), "There are no markers to remove.");
    const auto which = s.text.trimmed().toLower();
    ensure(which.isEmpty() || which == "all" || which == "at",
           "Choose every marker or the one at a time.");
    Edits group;
    if (which == "at") {
        const int at = int(std::lround(s.from * fps()));
        const auto near =
            std::ranges::min_element(next.markers, {}, [&](int m) { return std::abs(m - at); });
        ensure(std::abs(*near - at) <= std::max(1, int(fps() / 4)),
               QString("There is no marker at %1.").arg(seconds(s.from)));
        group.emplace_back(Marker{*near, false});
    } else
        for (int at : next.markers)
            group.emplace_back(Marker{at, false});
    commit(std::move(group));
    return which == "at" ? "Remove the marker at " + seconds(s.from) : QString("Remove every marker");
}
QString Planner::splitMarkers(const EditStep&) {
    ensure(!cut.sequence.markers.empty(), "There are no markers to split at.");
    int count = 0;
    for (int marker : cut.sequence.markers)
        count += splitPicture(now(marker));
    ensure(count > 0, "Every marker is already at a cut.");
    return QString("Split at %1 %2").arg(count).arg(count == 1 ? "marker" : "markers");
}
QString Planner::muteWords(const EditStep& s) {
    const auto said = spoken();
    const auto times = heardAt(said, s.text);
    std::map<Id, std::vector<int>> byClip;
    for (const auto& time : times)
        for (int word : time)
            byClip[said[size_t(word)].clip].push_back(word);
    Edits group;
    for (const auto& [id, found] : byClip) {
        const auto& c = next.get(id);
        if (!c.sound)
            continue;
        auto mix = c.mix;
        for (const auto& span : wordSpans(said, found, next.rate))
            dip(mix, {span.first - c.sound->at, span.end - c.sound->at}, 1, c.sound->range.size(), 0);
        if (mix != c.mix)
            group.emplace_back(AdjustSound{id, mix});
    }
    ensure(!group.empty(), "Those words are already silent.");
    commit(std::move(group));
    return QString("Silence “%1”").arg(s.text.trimmed().left(80)) +
           (times.size() > 1 ? QString(" %1 times").arg(times.size()) : "");
}
QString Planner::repeats(const EditStep&) {
    const auto said = spoken();
    const auto found = stutters(said, next.rate);
    ensure(!found.empty(), "No repeated words were heard.");
    removeTime(wordSpans(said, found, next.rate), voicesIn(next, cut.speech).beds);
    return QString("Remove %1 repeated %2").arg(found.size()).arg(found.size() == 1 ? "word" : "words");
}
QString Planner::captionStyle(const EditStep& s) {
    const auto what = s.text.trimmed().toLower();
    ensure(what == "size" || what == "box" || what == "highlight",
           "Choose caption size, box or highlight.");
    ensure(next.captions.on, "Show the captions first.");
    auto style = next.captions;
    if (what == "size") {
        ensure(s.value >= 50 && s.value <= 200, "Choose a caption size from 50% to 200%.");
        style.size = int(std::lround(s.value));
    } else
        (what == "box" ? style.boxed : style.highlight) = s.value != 0;
    ensure(style != next.captions, "The captions already look that way.");
    commit(Edits{SetCaptions{style}});
    if (what == "size")
        return QString("Set the caption size to %1%").arg(style.size);
    return what == "box" ? QString(style.boxed ? "Put a box behind the captions"
                                               : "Remove the box behind the captions")
                         : QString(style.highlight ? "Highlight each caption word as it is said"
                                                   : "Stop highlighting caption words");
}
// Two pieces of one shot that skip some footage look like a jump. Showing every other piece a
// little closer makes the skip read as a change of framing.
QString Planner::hideJumpCuts(const EditStep& s) {
    const double percent = s.value > 0 ? s.value : 112;
    ensure(percent >= 101 && percent <= 150, "Choose a punch-in from 101% to 150%.");
    Edits group;
    const auto order = running(0);
    bool closer = false;
    for (size_t i = 1; i < order.size(); ++i) {
        const auto &a = order[i - 1], &b = order[i];
        const bool sameShot = a.source.id == b.source.id && a.picture->end() == b.picture->at;
        const bool continues =
            sameShot && a.speed == b.speed && a.picture->range.end == b.picture->range.first;
        if (!continues)
            closer = sameShot && !closer;
        if (!closer || !b.look.motion.empty())
            continue;
        auto look = b.look;
        look.motion = {{0, .5, .5, percent / 100, 1}};
        group.emplace_back(AdjustLook{b.id, look});
    }
    ensure(!group.empty(), "No jump cuts were found on the main track.");
    const auto count = group.size();
    commit(std::move(group));
    return QString("Punch in on %1 %2 to hide jump cuts").arg(count).arg(count == 1 ? "clip" : "clips");
}
QString Planner::endSound(const EditStep& s) {
    int last = 0;
    for (const auto& c : next.clips)
        if (c.picture)
            last = std::max(last, c.picture->end());
    ensure(last > 0, "There is no picture to end with.");
    const int fade = s.value > 0 ? frames(s.value) : 0;
    Edits group;
    for (const auto& c : next.clips) {
        if (c.picture || c.sound->end() <= last)
            continue;
        const int length = last - c.sound->at;
        if (length <= 0) {
            group.emplace_back(Remove{c.id});
            continue;
        }
        group.emplace_back(Trim{c.id, {c.sound->range.first, c.sound->range.first + length}, false});
        if (fade) {
            auto trimmed = applyEdits(next, {group.back()}).get(c.id).mix;
            trimmed.fadeOut = std::min(fade, length - trimmed.fadeIn);
            group.emplace_back(AdjustSound{c.id, trimmed});
        }
    }
    ensure(!group.empty(), "The sound already ends with the picture.");
    commit(std::move(group));
    return fade ? QString("End the sound with the last picture, fading over %1").arg(seconds(s.value))
                : QString("End the sound with the last picture");
}
QString Planner::unsupported(const EditStep& s) {
    const auto text = s.text.simplified().left(200);
    throw std::runtime_error((text.isEmpty()
                                  ? QString("Part of the request is not an edit Aureon can make.")
                                  : "Not something Aureon can edit: " + text)
                                 .toStdString());
}
Proposal Planner::plan(EditSteps steps) {
    ensure(!steps.isEmpty(), "There is nothing to change in that request.");
    ensure(steps.size() <= 40, "That is too many changes at once. Ask for fewer.");
    // Whole clips first, while each still has its number. Moments are then found by their footage.
    // What depends on the final cut comes last.
    static const QSet<QString> momentary{
        "remove_pauses", "remove_fillers", "remove_words", "cut_time",       "split",
        "marker",        "close_gaps",     "graphic",      "remove_graphic", "keep_time",
        "split_markers", "mark_words",     "mute_words",   "remove_repeats"},
        finishing{"mark_cuts", "hide_jump_cuts", "end_sound"};
    std::ranges::stable_sort(steps, {}, [](const EditStep& s) {
        return finishing.contains(s.op) ? 2 : momentary.contains(s.op) ? 1 : 0;
    });
    QStringList done, skipped;
    for (const auto& step : steps) {
        const auto handler = handlers().value(step.op);
        ensure(handler != nullptr, "That change isn’t supported.");
        // A step is carried out whole or not at all, like the review says.
        const auto before = next;
        const auto edited = edits.size(), extended = extensions.size();
        try {
            done << (this->*handler)(step);
        } catch (const std::exception& e) {
            next = before;
            edits.resize(edited);
            extensions.resize(extended);
            skipped << QString::fromUtf8(e.what());
        }
    }
    ensure(!done.isEmpty(), skipped.value(0));
    auto after = edits.empty() ? next : applyEdits(cut.sequence, edits);
    QStringList affected;
    for (const auto& c : cut.sequence.clips)
        if (const auto* kept = after.find(c.id); !kept || *kept != c)
            affected << QString::fromStdString(c.id);
    const auto label = [](const Sequence& seq) {
        const auto count = seq.clips.size();
        return QString("%1 s · %2 %3")
            .arg(seq.length() / seq.rate.fps(), 0, 'f', 1)
            .arg(count)
            .arg(count == 1 ? "clip" : "clips");
    };
    const auto summary = done.size() == 1 ? done.first() : QString("%1 changes").arg(done.size());
    const auto ending = label(after);
    return {cut.sequence.id,
            cut.sequence.revision,
            std::move(edits),
            std::move(after),
            summary,
            label(cut.sequence),
            ending,
            affected,
            done,
            skipped,
            std::move(extensions)};
}
} // namespace

std::vector<Id> numberedClips(const Sequence& seq) {
    std::vector<const Clip*> clips;
    for (const auto& c : seq.clips)
        clips.push_back(&c);
    const auto place = [](const Clip* c) {
        return std::tuple(!c->picture, c->picture ? c->picture->lane : 0, c->lead().at, c->lead().lane);
    };
    std::ranges::stable_sort(clips, {}, place);
    std::vector<Id> ids;
    for (const auto* c : clips)
        ids.push_back(c->id);
    return ids;
}
QString describeCut(const EditCut& cut, const QString& request) {
    const auto wanted = request.trimmed();
    ensure(!wanted.isEmpty(), "Describe the change you want.");
    ensure(wanted.size() <= requestLimit, "Keep the request under 1,500 characters.");
    const auto& seq = cut.sequence;
    const auto time = [&](int frame) { return QString::number(frame / seq.rate.fps(), 'f', 2); };
    std::map<Id, QString> said;
    for (const auto& word : spokenWords(seq, cut.speech))
        said[word.clip] += (said[word.clip].isEmpty() ? "" : " ") + QString::fromStdString(word.text);
    auto text = QString("Request\n%1\n\nFilm\n%2 s long, playhead at %3 s\n\nClips\n")
                    .arg(wanted, time(seq.length()), time(cut.playhead));
    const auto numbered = numberedClips(seq);
    QStringList lines, speech;
    for (size_t i = 0; i < numbered.size(); ++i) {
        const auto& c = seq.get(numbered[i]);
        const auto name = c.label.empty() && cut.names.contains(c.source.id)
                              ? cut.names.at(c.source.id)
                              : QString::fromStdString(c.label);
        auto line = QString("%1. %2–%3 s %4%5")
                        .arg(i + 1)
                        .arg(time(c.lead().at), time(c.lead().end()))
                        .arg(c.picture ? "V" : "A")
                        .arg(c.lead().lane + 1);
        if (!name.isEmpty())
            line += ", " + name.simplified().left(60);
        if (c.picture && !c.sound)
            line += ", silent";
        if (c.speed != 100)
            line += QString(", %1% speed").arg(c.speed);
        if (c.dissolve > 0)
            line += QString(", dissolve %1f").arg(c.dissolve);
        if (c.mix.crossfade > 0)
            line += QString(", xfade %1f").arg(c.mix.crossfade);
        if (c.look.fadeIn > 0 || c.look.fadeOut > 0)
            line += QString(", vfade %1/%2").arg(c.look.fadeIn).arg(c.look.fadeOut);
        if (c.mix.fadeIn > 0 || c.mix.fadeOut > 0)
            line += QString(", afade %1/%2").arg(c.mix.fadeIn).arg(c.mix.fadeOut);
        if (c.sound && std::abs(c.mix.gain - 1.0) >= 0.01)
            line += QString(", vol %1%").arg(int(std::lround(c.mix.gain * 100)));
        if (!c.mix.volume.empty())
            line += QString(", %1 vkeys").arg(c.mix.volume.size());
        if (!c.look.motion.empty())
            line += QString(", %1 mkeys").arg(c.look.motion.size());
        if (!c.look.graphic.title.empty())
            line += QString(", title \"%1\"").arg(QString::fromStdString(c.look.graphic.title).left(24));
        if (c.id == cut.selected)
            line += ", selected";
        lines << line;
        if (said.contains(c.id))
            speech << QString("%1. %2").arg(i + 1).arg(said.at(c.id));
    }
    if (seq.limiter)
        text.replace("\n\nClips\n", ", limiter on\n\nClips\n");
    QString extras;
    if (!seq.layers.empty()) {
        QStringList layerLines;
        for (size_t i = 0; i < seq.layers.size(); ++i) {
            const auto& l = seq.layers[i];
            layerLines << QString("%1. %2–%3 s %4")
                              .arg(i + 1)
                              .arg(time(l.span.first), time(l.span.end), graphicTitle(l).left(40));
        }
        extras += "\n\nGraphics\n" + layerLines.join('\n');
    }
    if (!seq.markers.empty()) {
        QStringList times;
        for (int marker : std::span(seq.markers).first(std::min<size_t>(40, seq.markers.size())))
            times << time(marker);
        extras += "\n\nMarkers\n" + times.join(", ");
    }
    if (!cut.audioNotes.isEmpty())
        extras += "\n\nAudio analysis\n" + cut.audioNotes;
    if (!cut.visualNotes.isEmpty())
        extras += "\n\nVisual analysis\n" + cut.visualNotes;
    const QString more = "\n…", heading = "\n\nWords in each clip\n";
    qsizetype room = materialLimit - text.size() - extras.size() - heading.size() - 2 * more.size();
    const auto listed = lines.join('\n');
    text += listed.size() <= room ? listed : listed.left(std::max<qsizetype>(0, room)) + more;
    text += extras.left(std::max<qsizetype>(0, materialLimit - text.size() - heading.size() - more.size()));
    room = materialLimit - text.size() - heading.size() - 2 * more.size();
    if (speech.isEmpty() || room < 200)
        return text;
    // Long transcripts share the space that is left, so every clip keeps its opening words.
    const auto share = room / speech.size() - 2;
    if (speech.join('\n').size() > room)
        for (auto& line : speech)
            if (line.size() > share)
                line = line.left(std::max<qsizetype>(0, share - 1)) + QChar(0x2026);
    return text + heading + speech.join('\n').left(room);
}
QStringList editOperations() {
    static const QStringList names = [] {
        auto list = Planner::operations();
        list.sort();
        return list;
    }();
    return names;
}
namespace {
QString graphicKinds() {
    QStringList kinds;
    for (const auto& t : graphicTemplates()) {
        QStringList words;
        for (const auto& e : t.scene.elements)
            if (e.id.size() == 2 && e.id[0] == 't')
                words << e.name.toLower();
        words.sort();
        kinds << t.id + (words.isEmpty() ? QString() : " (" + words.join(", ") + ")");
    }
    return kinds.join("; ");
}
} // namespace
QString editInstructions() {
    return "Turn the filmmaker's request into the fewest edit steps that do exactly what was asked. "
           "The material lists numbered clips with their times in seconds, and the words said in them. "
           "Clip numbers and times always refer to the film as listed, before any step. Each step has "
           "op, clip, value, from, to and text. Use 0 or an empty text where an op needs nothing. Clip "
           "0 "
           "means every clip, or the whole film for a fade. Never invent a change that was not asked "
           "for. "
           "Ops: "
           "trim_start and trim_end remove value seconds from that end of a clip. "
           "set_length makes a clip value seconds long. "
           "delete removes a clip and closes its gap. "
           "move makes a clip the value-th picture in the film, 1 is first. "
           "speed plays a clip at value percent, 25 to 400, 100 is normal. "
           "dissolve blends across a cut seam over value seconds (auto-trims handles if full-length), 0 "
           "removes. "
           "audio_crossfade and av_crossfade add centered audio-only or linked A/V crossfades "
           "(auto-trims handles). "
           "fade_in and fade_out last value seconds on picture+audio; video_fade_in/video_fade_out and "
           "audio_fade_in/audio_fade_out fade independently. "
           "volume sets a clip to value percent (0-400). "
           "level_audio normalizes loudness and smooths intra-clip drop-offs via keyframes (value "
           "target LUFS, default -16). "
           "volume_key sets a volume keyframe at film second from to value percent (text remove or "
           "clear). "
           "audio_dip dips audio from..to seconds down to value percent. "
           "pan sets stereo balance -1..1. eq takes text flat, low/mid/high with value dB (-12..12), or "
           "\"l,m,h\". "
           "reduce_noise, audio_bypass, and limiter toggle on (value 1) or off (value 0). "
           "track_mix sets track text like a1:mute, a1:unmute, a1:solo, a1:gain, a1:pan, a1:duck, "
           "v1:lock with value. "
           "unlink_audio separates linked audio; link_audio reattaches overlapping unlinked clip. "
           "duck lowers music by value percent while someone speaks, usually 70. "
           "sound_early and sound_late let a clip's sound start before or continue after its picture by "
           "value seconds. "
           "exposure, contrast, warmth and saturation change by value, from -1 to 1. Use about 0.2 for "
           "a "
           "bit. Saturation -1 is black and white. "
           "title puts animated words on the graphics track over a clip, value 1 for a large centered "
           "title, 0 for a "
           "lower third; \"Name | Role\" fills two lines, empty text removes it. "
           "color_grade sets text reset, single tone with delta value "
           "(shadows/highlights/midtones/tint/blacks/whites/etc.), or key=val list (incl. "
           "blend=normal|screen|multiply). "
           "match_color balances color across V1 shots for continuity. "
           "motion_key sets text zoom_in/zoom_out/pan_left/pan_right/clear/remove, or "
           "scale=..,x=..,y=..,opacity=.. at film second from. "
           "graphic adds an animated graphic to the graphics track from..to seconds, about 4 to 6 "
           "seconds long. Text is "
           "\"kind | words | more words | palette=.. | scale=.. | x=.. | y=..\"; x and y shift it by "
           "parts of the "
           "frame. Kinds: " +
           graphicKinds() +
           ". Palettes: gold, mint, coral, neon, noir, red, forest, paper. Pick the kind that suits the "
           "moment, use "
           "one palette for a film, and only words from the request, the clips or what is said. "
           "remove_graphic deletes the value-th graphic listed, 0 deletes all. "
           "extend_clip extends clip by value seconds (uses footage handles or queues local extension; "
           "text start/video/audio). "
           "captions has text on, off, top, center or bottom. "
           "shape has text 16:9, 9:16, 1:1, 4:5, 21:9 or original. "
           "remove_pauses cuts silences longer than value seconds, usually 0.6. "
           "remove_fillers cuts ums and uhs. "
           "remove_words cuts the exact words in text wherever they are said. "
           "cut_time removes the film from from to to, in seconds. "
           "split and marker act at from, in seconds. "
           "close_gaps closes empty spaces between pictures. "
           "Ops about two clips take the other clip's number as value: copy_look and copy_sound give "
           "clip the "
           "color, or the volume, pan and tone, of clip value; swap trades their places; overlay lays "
           "clip over "
           "the start of clip value as a cutaway. "
           "duplicate adds value copies after a clip. "
           "limit_length shortens only clips longer than value seconds. drop_short deletes clips "
           "shorter than "
           "value seconds. fit_speed changes a clip's speed so it lasts value seconds. "
           "insert_gap leaves value seconds of black before a clip. "
           "keep_time keeps only from..to and cuts the rest. "
           "clear_voice makes speech easier to understand. "
           "mute_words silences the exact words in text without cutting. remove_repeats cuts stutters "
           "and "
           "restarts. "
           "mark_words marks where text is said. mark_cuts marks every cut. clear_markers removes all "
           "markers, or "
           "with text at the one at from. split_markers splits at every marker. "
           "caption_style has text size (value 50 to 200), box or highlight (value 1 or 0). "
           "hide_jump_cuts punches in on every other piece of a shot, value percent, usually 112. "
           "end_sound stops separate sound with the last picture, value seconds of fade. "
           "unsupported says in text what cannot be done with these ops.";
}
EditSteps parseSteps(const QJsonObject& data) {
    const QStringList fields{"op", "clip", "value", "from", "to", "text"};
    const auto unexpected = "The reply has unexpected fields. Try again or edit manually.";
    ensure(data.size() == 1 && data["steps"].isArray(), unexpected);
    EditSteps steps;
    for (const auto& item : data["steps"].toArray()) {
        const auto entry = item.toObject();
        ensure(entry.size() == fields.size() &&
                   std::ranges::all_of(fields, [&](const auto& name) { return entry.contains(name); }),
               unexpected);
        const EditStep step{entry["op"].toString(),        entry["clip"].toInt(-1),
                            entry["value"].toDouble(-1e9), entry["from"].toDouble(-1),
                            entry["to"].toDouble(-1),      entry["text"].toString().trimmed()};
        ensure(editOperations().contains(step.op),
               "That change isn’t supported. Try describing it another way.");
        ensure(step.clip >= 0 && step.clip <= maxClips && std::abs(step.value) <= maxProgramSeconds &&
                   step.from >= 0 && step.to >= 0 && step.from <= maxProgramSeconds &&
                   step.to <= maxProgramSeconds && step.text.size() <= 1000 &&
                   !step.text.contains(QChar::Null),
               "The reply has numbers that do not fit this film. Try again.");
        steps << step;
    }
    ensure(!steps.isEmpty(), "There is nothing to change in that request.");
    return steps;
}
Proposal planEdit(const EditCut& cut, const EditSteps& steps) {
    return Planner(cut).plan(steps);
}
} // namespace aureon::creative
