#include "Narrator.hpp"
#include "creative/Score.hpp"
#include "media/Codec.hpp"
#include "media/Sound.hpp"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <numeric>
#include <set>

namespace aureon::creative {
using media::Moment;
namespace {
Sample samples(double seconds) {
    return Sample(std::llround(seconds * sampleRate));
}
Sample lengthOf(const QByteArray& pcm) {
    return pcm.size() / 4;
}
QByteArray quiet(double seconds) {
    return QByteArray(samples(seconds) * 4, 0);
}
bool endsSentence(const std::string& text) {
    const auto end = text.find_last_not_of("\"')]”’");
    return end != std::string::npos && std::string_view(".?!").find(text[end]) != std::string_view::npos;
}
// As loud as asked, unless its loudest moment would distort.
QByteArray leveled(QByteArray pcm, double loudness) {
    int peak = 1;
    for (qsizetype i = 0; i + 1 < pcm.size(); i += 2)
        peak = std::max(peak, std::abs(int(qFromLittleEndian<qint16>(pcm.constData() + i))));
    const double level = media::integratedLoudness(pcm, 0, lengthOf(pcm));
    const double gain = std::min(29000. / peak, level < -70 ? 1. : std::pow(10, (loudness - level) / 20));
    for (qsizetype i = 0; i + 1 < pcm.size(); i += 2)
        qToLittleEndian(qint16(std::lround(qFromLittleEndian<qint16>(pcm.constData() + i) * gain)), pcm.data() + i);
    return pcm;
}
QString letters(const QString& text) {
    QString result;
    for (const auto c : text.toCaseFolded())
        if (c.isLetterOrNumber())
            result += c;
    return result;
}
// Which part of its recording a shot plays.
struct Playing {
    double perFrame; // Samples of the recording.
    int first, length, at;
    Playing(const Clip& clip, Rate rate)
        : perFrame(double(rate.sampleAt(1000)) / 1000 * clip.effectiveAudioSpeed() / 100), first(clip.sound->range.first),
          length(clip.sound->range.size()), at(clip.sound->at) {}
    double frame(Sample sample) const { return double(sample) / perFrame - first; }
    Sample sample(int frame) const { return std::llround((first + frame) * perFrame); }
    Sample inFilm(int frame) const { return sample(frame - at); }
    Span frames(Moment m) const { return {std::max(0, int(std::floor(frame(m.first)))), std::min(length, int(std::ceil(frame(m.end))))}; }
};
} // namespace

std::vector<Line> linesIn(const Sequence& seq, const Speech& speech) {
    constexpr double pause = .7, enough = 7, most = 18, before = .15, after = .3; // Seconds.
    std::map<Id, std::map<int, Span>> heard; // By source, the words the cut says and where.
    std::map<Id, Id> sourceOf;
    for (const auto& clip : seq.clips)
        sourceOf[clip.id] = wordSource(clip);
    for (const auto& word : spokenWords(seq, speech))
        heard[sourceOf.at(word.clip)].try_emplace(word.index, word.frames);
    std::vector<Line> lines;
    for (const auto& [source, spoken] : heard) {
        const auto& words = speech.at(source);
        const auto close = [&](int first, int last) {
            const auto& from = words[size_t(first)];
            const auto& to = words[size_t(last)];
            Line line{source, {std::max<Sample>(0, from.start - samples(before)), to.end + samples(after)}, {}, {}, true,
                      {spoken.at(first).first, std::max(spoken.at(first).end, spoken.at(last).end)}};
            // Never reach into the words on either side, said or not.
            if (first > 0)
                line.at.first = std::max(line.at.first, std::min(from.start, (words[size_t(first) - 1].end + from.start) / 2));
            if (size_t(last) + 1 < words.size())
                line.at.end = std::min(line.at.end, std::max(to.end, (to.end + words[size_t(last) + 1].start) / 2));
            QStringList said;
            for (int i = first; i <= last; ++i)
                said << QString::fromStdString(words[size_t(i)].text);
            line.said = line.text = said.join(' ');
            lines.push_back(std::move(line));
        };
        int first = -1, last = -1;
        for (const auto& [index, frames] : spoken) {
            if (first >= 0) {
                const auto& previous = words[size_t(last)];
                const double length = double(previous.end - words[size_t(first)].start) / sampleRate;
                if (index != last + 1 || words[size_t(index)].start - previous.end >= samples(pause) || length >= most ||
                    (length >= enough && endsSentence(previous.text))) {
                    close(first, last);
                    first = -1;
                }
            }
            if (first < 0)
                first = index;
            last = index;
        }
        if (first >= 0)
            close(first, last);
    }
    std::ranges::stable_sort(lines, {}, [](const Line& line) { return line.frames.first; });
    return lines;
}

std::vector<int> voicesOf(const std::vector<double>& pitch, const std::vector<double>& seconds) {
    // Semitones. In a few words a voice can be far from its usual pitch, so only longer lines tell close voices apart.
    constexpr double alike = 2.5, fromFewWords = 6, enough = 2.5;
    struct Voice {
        std::vector<size_t> lines;
        double height = 0, seconds = 0;
    };
    const auto heightOf = [&](size_t i) { return 12 * std::log2(pitch[i]); };
    std::vector<size_t> order;
    for (size_t i = 0; i < pitch.size(); ++i)
        if (pitch[i] > 0)
            order.push_back(i);
    const auto few = std::ranges::stable_partition(order, [&](size_t i) { return seconds[i] >= enough; });
    std::sort(order.begin(), few.begin(), [&](size_t a, size_t b) { return pitch[a] < pitch[b]; });
    std::ranges::stable_sort(few, std::greater{}, [&](size_t i) { return seconds[i]; });
    std::vector<Voice> voices;
    for (const auto i : order) {
        const auto apart = [&](const Voice& voice) { return std::abs(heightOf(i) - voice.height); };
        auto voice = std::ranges::min_element(voices, {}, apart);
        if (voice == voices.end() || apart(*voice) > (seconds[i] >= enough ? alike : fromFewWords))
            voice = voices.insert(voices.end(), Voice{{}, heightOf(i), 0});
        voice->seconds += seconds[i];
        voice->height += (heightOf(i) - voice->height) * seconds[i] / voice->seconds;
        voice->lines.push_back(i);
    }
    std::ranges::stable_sort(voices, std::greater{}, &Voice::seconds);
    std::vector<int> result(pitch.size(), -1);
    for (size_t v = 0; v < voices.size(); ++v)
        for (const auto i : voices[v].lines)
            result[i] = int(v);
    return result;
}

QByteArray voiceSample(const std::vector<QByteArray>& lines) {
    constexpr double most = 15, enough = 10, least = 4, gap = .35, loudness = -20;
    QByteArray sample;
    for (const auto& line : lines) {
        const auto part = trimmed(line);
        const double have = double(lengthOf(sample)) / sampleRate, more = double(lengthOf(part)) / sampleRate;
        if (have >= enough && have + gap + more > most)
            break;
        if (!sample.isEmpty())
            sample += quiet(gap);
        sample += leveled(part, loudness);
    }
    sample.truncate(samples(most) * 4);
    media::ensure(lengthOf(sample) >= samples(least), "This voice needs at least four seconds of clear speech. Choose another voice.");
    return sample;
}

Fit fitLine(Moment line, Moment room, Sample length) {
    constexpr Sample early = sampleRate / 2;
    constexpr int fastest = 120;
    const auto lengthAt = [&](Sample speed) { return (length * 100 + speed - 1) / speed; };
    const auto start = std::max(room.first, line.first), earliest = std::max(room.first, line.first - early);
    if (earliest + length <= room.end)
        return {std::min(start, room.end - length)};
    const auto left = std::max<Sample>(1, room.end - earliest);
    if (const auto needed = (length * 100 + left - 1) / left; needed <= fastest)
        return {std::max(earliest, room.end - lengthAt(needed)), int(needed)};
    const auto at = room.end - lengthAt(fastest);
    return {std::max(room.first, at), fastest, at < room.first};
}
Moment roomFor(const Sequence& seq, const std::vector<Line>& lines, size_t index, Sample previousEnd) {
    constexpr double breath = .15, edge = .05;
    const auto& line = lines[index];
    const auto middle = (line.at.first + line.at.end) / 2;
    struct Part {
        Playing shot;
        Moment at, clear; // All of it, and what its fades leave alone.
    };
    std::vector<Part> parts;
    for (const auto& clip : seq.clips) {
        if (!clip.sound || clip.audioSource().id != line.source || clip.mix.gain <= 0 || !seq.audible(clip.sound->lane))
            continue;
        const Playing shot(clip, seq.rate);
        parts.push_back({shot, {shot.sample(0), shot.sample(shot.length)}, {shot.sample(clip.mix.fadeIn), shot.sample(shot.length - clip.mix.fadeOut)}});
    }
    std::ranges::sort(parts, {}, [](const Part& p) { return p.at.first; });
    // A shot that was split still plays on.
    std::vector<Part> whole;
    for (const auto& next : parts) {
        if (whole.empty() || next.at.first > whole.back().at.end + samples(edge)) {
            whole.push_back(next);
            continue;
        }
        auto& last = whole.back();
        if (next.at.end > last.at.end)
            last.at.end = next.at.end, last.clear.end = next.clear.end;
        if (next.at.first <= middle)
            last.shot = next.shot;
    }
    const auto here = std::ranges::find_if(whole, [&](const Part& p) { return p.at.first <= middle && middle < p.at.end; });
    if (here == whole.end())
        return line.at;
    const auto stop = here->at.end - samples(edge);
    Moment room{std::min(here->clear.first, std::max(here->at.first, line.at.first)), std::max(std::min(stop, here->clear.end), std::min(stop, line.at.end))};
    if (previousEnd > 0)
        room.first = std::max(room.first, previousEnd + samples(breath));
    // Lines of other shots share the quiet between them.
    const auto& shot = here->shot;
    for (const auto& other : lines) {
        const auto from = shot.inFilm(line.frames.first), to = shot.inFilm(line.frames.end);
        if (other.source == line.source) {
            if (other.at.first > line.at.first)
                room.end = std::min(room.end, other.at.first - samples(breath) / 2);
        } else if (other.frames.first >= line.frames.first)
            room.end = std::min(room.end, std::max(to, (to + shot.inFilm(other.frames.first)) / 2));
        else
            room.first = std::max(room.first, std::min(from, (from + shot.inFilm(other.frames.end)) / 2));
    }
    return room;
}

QByteArray trimmed(const QByteArray& pcm) {
    constexpr Sample block = sampleRate / 100;
    const auto count = lengthOf(pcm) / block;
    std::vector<double> power(size_t(count), 0);
    for (Sample b = 0; b < count; ++b)
        for (Sample i = b * block * 2; i < (b + 1) * block * 2; ++i)
            power[size_t(b)] += std::pow(qFromLittleEndian<qint16>(pcm.constData() + i * 2), 2) / double(block * 2);
    if (power.empty())
        return pcm;
    const double floor = std::max(30., *std::ranges::max_element(power) * 3e-4); // 35 dB below its loudest moment.
    const auto spoken = [&](double p) { return p > floor; };
    const auto first = std::ranges::find_if(power, spoken);
    if (first == power.end())
        return {};
    const auto last = std::find_if(power.rbegin(), power.rend(), spoken).base();
    constexpr Sample room = 3; // Blocks.
    const auto from = std::max<Sample>(0, first - power.begin() - room), to = std::min<Sample>(count, last - power.begin() + room);
    return pcm.mid(from * block * 4, (to - from) * block * 4);
}
double volumeOf(const Clip& clip, Rate rate, Moment line) {
    double loudest = 0;
    const auto frames = Playing(clip, rate).frames(line);
    for (int f = frames.first; f <= frames.end; ++f)
        loudest = std::max(loudest, volumeAt(clip.mix.volume, f));
    return loudest;
}
Mix openedFor(const Clip& clip, Rate rate, const std::vector<NewLine>& lines, QByteArray& place) {
    constexpr int ramp = 2; // Frames.
    constexpr double most = 8;
    const Playing shot(clip, rate);
    auto mix = clip.mix;
    mix.eq = {}; // It was set for the other voice.
    auto& keys = mix.volume;
    for (const auto& line : lines) {
        const auto now = shot.frames(line.at());
        const double level = volumeOf(clip, rate, line.old);
        if (now.size() <= 0 || level <= 0)
            continue;
        bool even = true;
        for (int f = now.first; f <= now.end; ++f)
            even = even && std::abs(volumeAt(keys, f) - level) <= level * .02;
        if (even)
            continue;
        const int before = now.first - ramp, after = now.end + ramp;
        std::vector<VolumeKey> steady{{now.first, level}, {now.end, level}};
        if (before >= 0)
            steady.push_back({before, volumeAt(keys, before)});
        if (after <= shot.length)
            steady.push_back({after, volumeAt(keys, after)});
        std::erase_if(keys, [&](const VolumeKey& k) { return k.frame >= before && k.frame <= after; });
        keys.insert(keys.end(), steady.begin(), steady.end());
        std::ranges::sort(keys, {}, &VolumeKey::frame);
    }
    if (keys == clip.mix.volume)
        return mix;
    for (auto i = std::max<Sample>(0, shot.sample(0)); i < std::min(lengthOf(place), shot.sample(shot.length)); ++i) {
        const double was = volumeAt(clip.mix.volume, shot.frame(i)), now = volumeAt(keys, shot.frame(i));
        if (was == now || now <= 0)
            continue;
        for (int c = 0; c < 2; ++c) {
            auto* at = place.data() + i * 4 + c * 2;
            qToLittleEndian(qint16(std::clamp(qRound(qFromLittleEndian<qint16>(at) * std::min(most, was / now)), -32768, 32767)), at);
        }
    }
    return mix;
}
QByteArray revoiced(QByteArray place, const std::vector<NewLine>& lines, const media::Work& work) {
    constexpr Sample ease = 240; // 5 ms
    for (const auto& line : lines) {
        work.check();
        const int speed = line.fit.speed;
        const auto said = leveled(speed == 100 ? line.pcm : media::stretch(line.pcm, speed, 0, lengthOf(line.pcm) * 100 / speed), line.loudness);
        const auto count = lengthOf(said);
        for (Sample i = std::max<Sample>(0, -line.fit.at); i < count && line.fit.at + i < lengthOf(place); ++i) {
            const double amount = std::min({1., double(i) / ease, double(count - 1 - i) / ease});
            for (int c = 0; c < 2; ++c) {
                auto* at = place.data() + (line.fit.at + i) * 4 + c * 2;
                const double sum = qFromLittleEndian<qint16>(at) + amount * qFromLittleEndian<qint16>(said.constData() + i * 4 + c * 2);
                qToLittleEndian(qint16(std::clamp(qRound(sum), -32768, 32767)), at);
            }
        }
    }
    return place;
}

Transcript wordsFor(const QString& text, Moment place, const Transcript& heard) {
    const auto words = text.simplified().split(' ', Qt::SkipEmptyParts);
    Transcript result;
    if (size_t(words.size()) == heard.size()) {
        for (qsizetype i = 0; i < words.size(); ++i)
            result.push_back({heard[size_t(i)].start, heard[size_t(i)].end, words[i].toStdString()});
        return result;
    }
    // Long words take longer to say.
    qsizetype all = 0, done = 0;
    for (const auto& word : words)
        all += word.size() + 1;
    for (const auto& word : words) {
        const auto from = place.first + place.size() * done / all;
        done += word.size() + 1;
        result.push_back({from, place.first + place.size() * done / all, word.toStdString()});
    }
    return result;
}
bool says(const QString& text, const Transcript& heard) {
    constexpr double alike = .25;
    QString words;
    for (const auto& word : heard)
        words += QString::fromStdString(word.text);
    const auto wanted = letters(text), got = letters(words);
    std::vector<qsizetype> row(size_t(got.size()) + 1);
    std::iota(row.begin(), row.end(), qsizetype(0));
    for (qsizetype i = 1; i <= wanted.size(); ++i) {
        auto corner = std::exchange(row[0], i);
        for (qsizetype j = 1; j <= got.size(); ++j)
            corner = std::exchange(row[size_t(j)], std::min({row[size_t(j)] + 1, row[size_t(j) - 1] + 1, corner + (wanted[i - 1] != got[j - 1])}));
    }
    return double(row.back()) <= alike * double(std::max(wanted.size(), got.size()));
}

void playSound(Clip& clip, const Source& sound) {
    if (!clip.picture)
        clip.source = sound;
    else if (sound.id == clip.source.id)
        clip.soundSource.reset();
    else
        clip.soundSource = sound;
}
Edits changesBetween(const Sequence& from, const Sequence& to) {
    Edits edits;
    for (size_t i = 0; i < to.clips.size(); ++i)
        if (to.clips[i] != from.clips.at(i))
            edits.emplace_back(Replace{to.clips[i]});
    return edits;
}
Tone toneOf(const Mix& mix) {
    return {mix.volume, mix.eq};
}
void moveMusic(Sequence& cut, const std::vector<std::pair<double, double>>& before, const std::vector<std::pair<double, double>>& after,
               std::map<Id, Retoned>& tones) {
    for (auto& clip : cut.clips) {
        if (clip.picture || cut.locked(clip) || clip.mix.volume.empty() || clip.mix.volume != underLines(before, cut.rate, clip.sound->range.size()))
            continue;
        auto& [was, now] = tones[clip.id];
        was = toneOf(clip.mix);
        clip.mix.volume = underLines(after, cut.rate, clip.sound->range.size());
        now = toneOf(clip.mix);
    }
}
Sequence restored(Sequence seq, const Narration& n, const std::map<Id, Source>& recordings) {
    for (auto& clip : seq.clips) {
        if (!clip.sound)
            continue;
        if (const auto original = n.originals.find(clip.audioSource().id); original != n.originals.end()) {
            const auto recording = recordings.find(original->second);
            if (recording == recordings.end())
                continue;
            playSound(clip, recording->second);
        }
        if (const auto tone = n.tones.find(clip.id); tone != n.tones.end()) {
            const auto& [was, now] = tone->second;
            if (clip.mix.volume == now.volume)
                clip.mix.volume = was.volume;
            if (clip.mix.eq == now.eq)
                clip.mix.eq = was.eq;
        }
    }
    return seq;
}
Sequence rejoined(Sequence seq, const std::map<Id, Id>& originals) {
    std::set<Id> joined;
    for (const auto& sound : seq.clips) {
        if (sound.picture || !originals.contains(sound.source.id))
            continue;
        Clip* best = nullptr;
        int longest = 0;
        for (auto& shot : seq.clips) {
            if (!shot.picture || shot.sound || shot.source.id != originals.at(sound.source.id) || shot.speed != sound.speed)
                continue;
            const int together = std::min(shot.picture->end(), sound.sound->end()) - std::max(shot.picture->at, sound.sound->at);
            if (together > longest) {
                longest = together;
                best = &shot;
            }
        }
        if (!best)
            continue;
        best->sound = sound.sound;
        best->soundSource = sound.source;
        best->mix = sound.mix;
        joined.insert(sound.id);
    }
    std::erase_if(seq.clips, [&](const Clip& c) { return joined.contains(c.id); });
    return seq;
}

namespace {
QJsonObject lineRecord(const Line& line) {
    return {{"source", QString::fromStdString(line.source)}, {"first", line.at.first}, {"end", line.at.end}, {"said", line.said},
            {"text", line.text}, {"wanted", line.wanted}, {"from", line.frames.first}, {"to", line.frames.end}, {"note", line.note}};
}
Line lineFrom(const QJsonObject& o) {
    return {o["source"].toString().toStdString(), {o["first"].toInteger(), o["end"].toInteger()}, o["said"].toString(), o["text"].toString(),
            o["wanted"].toBool(), {o["from"].toInt(), o["to"].toInt()}, o["note"].toString()};
}
QJsonObject toneRecord(const Tone& tone) {
    QJsonArray volume;
    for (const auto& key : tone.volume)
        volume.append(QJsonArray{key.frame, key.gain});
    return {{"volume", volume}, {"eq", QJsonArray{tone.eq[0], tone.eq[1], tone.eq[2]}}};
}
Tone toneFrom(const QJsonObject& o) {
    Tone tone;
    for (const auto key : o["volume"].toArray())
        tone.volume.push_back({key.toArray().at(0).toInt(), key.toArray().at(1).toDouble()});
    for (int i = 0; i < 3; ++i)
        tone.eq[size_t(i)] = o["eq"].toArray().at(i).toDouble();
    return tone;
}
} // namespace
std::string writeNarration(const Narration& n) {
    QJsonArray lines;
    for (const auto& line : n.lines)
        lines.append(lineRecord(line));
    QJsonObject originals;
    for (const auto& [sound, source] : n.originals)
        originals.insert(QString::fromStdString(sound), QString::fromStdString(source));
    QJsonObject tones;
    for (const auto& [clip, tone] : n.tones)
        tones.insert(QString::fromStdString(clip), QJsonObject{{"was", toneRecord(tone.was)}, {"now", toneRecord(tone.now)}});
    const QJsonObject all{{"route", n.route}, {"voice", n.voice}, {"speaker", lineRecord(n.speaker)}, {"cut", QString::fromStdString(n.cut)},
                          {"waiting", n.waiting}, {"lines", lines}, {"originals", originals}, {"tones", tones}};
    return QJsonDocument(all).toJson(QJsonDocument::Compact).toStdString();
}
Narration readNarration(const std::string& text) {
    const auto all = QJsonDocument::fromJson(QByteArray::fromStdString(text)).object();
    Narration n;
    n.route = all["route"].toString();
    n.voice = all["voice"].toString();
    n.speaker = lineFrom(all["speaker"].toObject());
    n.cut = all["cut"].toString().toStdString();
    n.waiting = all["waiting"].toBool();
    for (const auto value : all["lines"].toArray())
        n.lines.push_back(lineFrom(value.toObject()));
    const auto originals = all["originals"].toObject();
    for (auto it = originals.begin(); it != originals.end(); ++it)
        n.originals.emplace(it.key().toStdString(), it.value().toString().toStdString());
    const auto tones = all["tones"].toObject();
    for (auto it = tones.begin(); it != tones.end(); ++it)
        n.tones.emplace(it.key().toStdString(), Retoned{toneFrom(it.value().toObject()["was"].toObject()), toneFrom(it.value().toObject()["now"].toObject())});
    return n;
}
bool sameLine(const Line& a, const Line& b) {
    return a.source == b.source && a.at.first < b.at.end && b.at.first < a.at.end;
}
void keepChoices(std::vector<Line>& lines, const Narration& earlier) {
    for (auto& line : lines)
        for (const auto& old : earlier.lines)
            if (sameLine(line, old) && old.said == line.said) {
                line.text = old.text;
                line.wanted = old.wanted;
                line.note = old.note;
            }
}
void findAgain(std::vector<Line>& lines, const Sequence& seq, const Speech& speech) {
    const auto now = linesIn(seq, speech);
    for (auto& line : lines) {
        const auto found = std::ranges::find_if(now, [&](const Line& l) { return sameLine(l, line); });
        line.frames = found == now.end() ? Span{} : found->frames;
    }
}
} // namespace aureon::creative
