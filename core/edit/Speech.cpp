#include "Speech.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <sstream>
#include <stdexcept>

namespace aureon {
namespace {
constexpr size_t maxCaption = 84; // Two comfortable lines.
constexpr double maxCaptionSeconds = 6, captionPause = .8, captionLinger = .5;
constexpr double fastestReading = 20, briefestCaption = 5. / 6; // Letters a second, and seconds.
constexpr double paragraphPause = 1.5, repeatPause = 1;
constexpr size_t longParagraph = 500;
constexpr int longestRepeat = 4;

Span heard(const Word& word, const Clip& clip, Rate rate) {
    const int speed = clip.sound ? clip.effectiveAudioSpeed() : clip.speed;
    const auto retimed = [&](Sample s) { return s * 100 / speed; };
    const int first = rate.frameAt(retimed(word.start));
    const int last = rate.frameAt(std::max(retimed(word.start), retimed(word.end) - 1));
    return {first, last + 1};
}
// Words follow the sound. Footage with no sound of its own can still carry subtitles.
const Part* spoken(const Clip& clip, const Sequence& seq) {
    if (clip.sound)
        return clip.mix.gain > 0 && seq.audible(clip.sound->lane) ? &*clip.sound : nullptr;
    return !clip.source.hasAudio && clip.picture && seq.visible(clip.picture->lane) ? &*clip.picture
                                                                                    : nullptr;
}
bool endsSentence(const std::string& text) {
    static const std::string_view marks = ".?!";
    auto end = text.find_last_not_of("\"')]");
    return end != std::string::npos && marks.find(text[end]) != marks.npos;
}
std::string plain(const std::string& text) {
    std::string out;
    for (unsigned char c : text)
        if (c >= 128 || std::isalnum(c) || c == '\'')
            out += c < 128 ? char(std::tolower(c)) : char(c);
    return out;
}
std::vector<std::string> split(const std::string& text) {
    std::istringstream in(text);
    std::vector<std::string> parts;
    for (std::string part; in >> part;)
        parts.push_back(part);
    return parts;
}
bool continues(char byte) {
    return (static_cast<unsigned char>(byte) & 0xC0) == 0x80;
}
size_t letters(std::string_view text) {
    return size_t(std::ranges::count_if(text, [](char c) { return !continues(c); }));
}
std::string stamp(int frame, Rate rate, char decimal) {
    const auto ms =
        (Sample(frame) * 1000 * rate.denominator() + rate.numerator() / 2) / rate.numerator();
    char text[32];
    std::snprintf(text, sizeof text, "%02d:%02d:%02d%c%03d", int(ms / 3600000), int(ms / 60000 % 60),
                  int(ms / 1000 % 60), decimal, int(ms % 1000));
    return text;
}
std::vector<Span> merged(std::vector<Span> spans) {
    std::ranges::sort(spans, {}, &Span::first);
    std::vector<Span> result;
    for (auto s : spans)
        if (!result.empty() && s.first <= result.back().end)
            result.back().end = std::max(result.back().end, s.end);
        else
            result.push_back(s);
    return result;
}
} // namespace

const Id& wordSource(const Clip& clip) {
    return clip.sound ? clip.audioSource().id : clip.source.id;
}

std::string Cue::text() const {
    std::string line;
    for (const auto& word : words)
        line += (line.empty() ? "" : " ") + word.text;
    return line;
}

std::vector<Spoken> spokenWords(const Sequence& seq, const Speech& speech) {
    std::vector<Spoken> result;
    for (const auto& clip : seq.clips) {
        const auto found = speech.find(wordSource(clip));
        const auto* place = spoken(clip, seq);
        if (!place || found == speech.end())
            continue;
        const auto& part = *place;
        int index = -1;
        for (const auto& word : found->second) {
            ++index;
            const auto span = heard(word, clip, seq.rate);
            // A word cut in half belongs to whichever side holds its middle.
            const int middle = (span.first + span.end) / 2;
            if (middle < part.range.first || middle >= part.range.end)
                continue;
            const int first = std::max(span.first, part.range.first);
            const int end = std::min(span.end, part.range.end);
            const int shift = part.at - part.range.first;
            result.push_back({clip.id, index, {first + shift, end + shift}, word.text});
        }
    }
    std::ranges::stable_sort(result, {}, [](const Spoken& w) { return w.frames.first; });
    return result;
}

Speech placeWords(const Sequence& seq, const Transcript& program) {
    Speech result;
    for (const auto& word : program) {
        const int middle = seq.rate.frameAt((word.start + word.end) / 2);
        const Clip* under = nullptr;
        const Part* part = nullptr;
        // Dialogue recorded with a picture wins over a music bed playing beneath it.
        for (const auto& clip : seq.clips) {
            const auto* place = spoken(clip, seq);
            if (!place || !place->covers(middle))
                continue;
            if (!under || (clip.picture && !under->picture) ||
                (bool(clip.picture) == bool(under->picture) && place->lane < part->lane)) {
                under = &clip;
                part = place;
            }
        }
        if (!under)
            continue;
        const auto shift = seq.rate.sampleAt(part->range.first) - seq.rate.sampleAt(part->at);
        const int speed = under->sound ? under->effectiveAudioSpeed() : under->speed;
        const auto source = [&](Sample s) { return std::max<Sample>(0, (s + shift) * speed / 100); };
        result[wordSource(*under)].push_back(
            {source(word.start), std::max(source(word.start) + 1, source(word.end)), word.text});
    }
    for (auto& [id, words] : result)
        std::ranges::stable_sort(words, {}, &Word::start);
    return result;
}

std::vector<Id> unheardSources(const Sequence& seq, const Speech& speech) {
    std::vector<Id> result;
    for (const auto& clip : seq.clips)
        if (clip.sound) {
            const auto& sid = clip.audioSource().id;
            if (!speech.contains(sid) && std::ranges::find(result, sid) == result.end())
                result.push_back(sid);
        }
    return result;
}

Voices voicesIn(const Sequence& seq, const Speech& speech) {
    std::set<Id> speaking;
    for (const auto& word : spokenWords(seq, speech))
        speaking.insert(word.clip);
    Voices result;
    for (const auto& clip : seq.clips) {
        if (!clip.sound || !seq.audible(clip.sound->lane))
            continue;
        const bool known = speaking.contains(clip.id);
        if (known || (speaking.empty() && clip.picture)) {
            result.clips.push_back(clip.id);
            result.heard.push_back({clip.sound->at, clip.sound->end()});
        } else if (!clip.picture)
            result.beds.push_back(clip.id);
    }
    result.heard = merged(std::move(result.heard));
    return result;
}

std::vector<Cue> captionCues(const std::vector<Spoken>& words, Rate rate) {
    std::vector<Cue> cues;
    size_t length = 0;
    for (const auto& word : words) {
        bool fresh = cues.empty();
        if (!fresh) {
            const auto& cue = cues.back();
            const auto& last = cue.words.back();
            fresh = endsSentence(last.text) || length + 1 + word.text.size() > maxCaption ||
                    word.frames.first - last.frames.end > captionPause * rate.fps() ||
                    word.frames.end - cue.frames.first > maxCaptionSeconds * rate.fps();
        }
        if (fresh) {
            cues.push_back({word.frames, {}});
            length = 0;
        }
        auto& cue = cues.back();
        cue.words.push_back(word);
        cue.frames.end = std::max(cue.frames.end, word.frames.end);
        length += word.text.size() + 1;
    }
    const int linger = int(captionLinger * rate.fps());
    const int longest = int(maxCaptionSeconds * rate.fps());
    for (size_t i = 0; i < cues.size(); ++i) {
        auto& frames = cues[i].frames;
        frames.end = std::min(frames.end + linger, std::max(frames.end, frames.first + longest));
        if (i + 1 < cues.size())
            frames.end = std::max(frames.first + 1, std::min(frames.end, cues[i + 1].frames.first));
    }
    return cues;
}

std::vector<int> fillerWords(const std::vector<Spoken>& words) {
    static const std::set<std::string> fillers{"um",  "umm", "uh",  "uhh", "uhm",
                                               "erm", "er",  "hmm", "mm",  "mhm"};
    std::vector<int> found;
    for (size_t i = 0; i < words.size(); ++i)
        if (fillers.contains(plain(words[i].text)))
            found.push_back(int(i));
    return found;
}

std::vector<Span> wordSpans(const std::vector<Spoken>& words, const std::vector<int>& chosen, Rate) {
    std::vector<Span> spans;
    int previous = -2;
    for (int i : std::set<int>(chosen.begin(), chosen.end())) {
        const auto frames = words.at(size_t(i)).frames;
        if (i == previous + 1 && frames.first >= spans.back().first)
            spans.back().end = std::max(spans.back().end, frames.end);
        else
            spans.push_back(frames);
        previous = i;
    }
    return merged(std::move(spans));
}

std::vector<Span> quietSpans(const std::vector<float>& levels, Rate rate, double minSeconds,
                             double keep) {
    if (levels.empty())
        return {};
    // Judge silence against the loud parts of this recording, not a fixed level.
    auto sorted = levels;
    const auto loud = sorted.begin() + std::ptrdiff_t(sorted.size() * 9 / 10);
    std::nth_element(sorted.begin(), loud, sorted.end());
    if (*loud < .003f)
        return {};
    const float floor = std::clamp(*loud * .05f, .0018f, .0316f);
    std::vector<Span> spans;
    const auto add = [&](size_t from, size_t to) {
        const double start = double(from) / levelsPerSecond, end = double(to) / levelsPerSecond;
        if (end - start < minSeconds)
            return;
        const int first = int(std::ceil((start + keep) * rate.fps() - 1e-6));
        const int last = int(std::floor((end - keep) * rate.fps() + 1e-6));
        if (last > first)
            spans.push_back({first, last});
    };
    size_t start = 0;
    bool quiet = false;
    for (size_t i = 0; i <= levels.size(); ++i) {
        const bool now = i < levels.size() && levels[i] < floor;
        if (now && !quiet)
            start = i;
        if (!now && quiet)
            add(start, i);
        quiet = now;
    }
    return spans;
}

std::vector<Span> intersect(const std::vector<Span>& a, const std::vector<Span>& b) {
    std::vector<Span> result;
    for (auto x : merged(a))
        for (auto y : merged(b)) {
            const Span both{std::max(x.first, y.first), std::min(x.end, y.end)};
            if (both.end > both.first)
                result.push_back(both);
        }
    return result;
}

namespace {
// One written word, as it is searched. Some speech models return several as one spoken word.
struct Token {
    int word;
    size_t from, to; // Without the punctuation around it.
    std::string folded;
};
size_t nextLetter(std::string_view text, size_t at) {
    do
        ++at;
    while (at < text.size() && continues(text[at]));
    return at;
}
Token trimmed(int word, const std::string& text, size_t from, size_t to, const Fold& fold) {
    size_t first = to, last = from;
    for (size_t at = from; at < to;) {
        const auto next = nextLetter(text, at);
        if (!fold({text.data() + at, next - at}).empty()) {
            first = std::min(first, at);
            last = next;
        }
        at = next;
    }
    return last > first ? Token{word, first, last, fold({text.data() + first, last - first})}
                        : Token{word, from, from, {}};
}
std::vector<Token> tokens(const std::string& text, int word, const Fold& fold) {
    std::vector<Token> result;
    for (size_t at = text.find_first_not_of(' '); at < text.size();) {
        const auto end = std::min(text.find(' ', at), text.size());
        if (auto token = trimmed(word, text, at, end, fold); !token.folded.empty())
            result.push_back(std::move(token));
        at = text.find_first_not_of(' ', end);
    }
    return result;
}
// Chinese and Japanese are written without spaces, whatever the speech model puts between words.
bool unspaced(std::string_view text, size_t at) {
    while (at > 0 && continues(text[at]))
        --at;
    const auto lead = static_cast<unsigned char>(text[at]);
    return lead >= 0xE3 && lead <= 0xE9;
}
void append(std::string& line, const std::string& next) {
    if (!line.empty() && !(unspaced(line, line.size() - 1) && unspaced(next, 0)))
        line += ' ';
    line += next;
}
std::string joined(const std::vector<std::string>& parts, size_t from, size_t to) {
    std::string line;
    for (size_t i = from; i < to; ++i)
        line += (line.empty() ? "" : " ") + parts[i];
    return line;
}
bool isLower(const std::string& text) {
    return std::ranges::none_of(text, [](unsigned char c) { return std::isupper(c); });
}
} // namespace
std::string foldAscii(std::string_view text) {
    return plain(std::string(text));
}
std::vector<Match> findPhrases(const std::vector<Spoken>& words, const std::string& query,
                               bool wholeWords, const Fold& fold) {
    std::string wanted, line;
    for (const auto& token : tokens(query, 0, fold))
        append(wanted, token.folded);
    if (wanted.empty())
        return {};
    std::vector<Token> said;
    std::vector<size_t> starts, ends;
    for (size_t i = 0; i < words.size(); ++i)
        for (auto& token : tokens(words[i].text, int(i), fold)) {
            append(line, token.folded);
            ends.push_back(line.size());
            starts.push_back(line.size() - token.folded.size());
            said.push_back(std::move(token));
        }
    std::vector<Match> found;
    for (auto at = line.find(wanted); at != line.npos;) {
        const auto end = at + wanted.size();
        const auto first = size_t(std::ranges::upper_bound(starts, at) - starts.begin()) - 1;
        const auto last = size_t(std::ranges::lower_bound(ends, end) - ends.begin());
        const bool whole = starts[first] == at && ends[last] == end;
        if (whole || !wholeWords)
            found.push_back({{said[first].word, said[last].word}, said[first].from, said[last].to});
        at = line.find(wanted, whole || !wholeWords ? end : at + 1);
    }
    return found;
}
std::string replacement(const std::vector<Spoken>& words, const Match& match, std::string with,
                        const Fold& fold) {
    const auto& first = words.at(size_t(match.first)).text;
    const auto& last = words.at(size_t(match.last)).text;
    // Typed in small letters, the new word takes the capital of the one it replaces.
    if (!with.empty() && std::isupper(static_cast<unsigned char>(first[match.from])) && isLower(with))
        with[0] = char(std::toupper(static_cast<unsigned char>(with[0])));
    const auto text = first.substr(0, match.from) + with + last.substr(match.to);
    return fold(text).empty() ? std::string() : text;
}

namespace {
void addLine(Transcript& words, const std::string& text, Sample start, Sample end);

// Replacement words for places in each source transcript. No words means the place is removed.
using Places = std::map<Id, std::map<int, Transcript>>;
struct Heard {
    const Sequence& seq;
    const Speech& speech;
    const std::vector<Spoken>& words;
    const Spoken& at(int i) const { return words.at(size_t(i)); }
    const Id& source(int i) const { return wordSource(seq.get(at(i).clip)); }
    const Word& original(int i) const { return speech.at(source(i)).at(size_t(at(i).index)); }
};
// Narrow a rewrite to the words that really differ, so the others keep their exact time.
void narrow(const Heard& heard, Phrase& phrase, std::vector<std::string>& text) {
    const auto whole = phrase;
    size_t from = 0, to = text.size();
    const auto matches = [&](const std::vector<std::string>& old, size_t at) {
        return old.size() <= to - from && std::equal(old.begin(), old.end(), text.begin() + long(at));
    };
    for (; phrase.first <= phrase.last; ++phrase.first) {
        const auto old = split(heard.at(phrase.first).text);
        if (!matches(old, from))
            break;
        from += old.size();
    }
    for (; phrase.last >= phrase.first; --phrase.last) {
        const auto old = split(heard.at(phrase.last).text);
        if (!matches(old, to - std::min(to, old.size())))
            break;
        to -= old.size();
    }
    if (phrase.first > phrase.last && from < to) {
        // Only new words are left. They need the time of a word beside them.
        if (phrase.first > whole.first)
            from -= split(heard.at(--phrase.first).text).size();
        else
            to += split(heard.at(++phrase.last).text).size();
    }
    text = {text.begin() + long(from), text.begin() + long(to)};
}
void rewriteRun(const Heard& heard, Phrase run, const std::vector<std::string>& text, Places& places) {
    auto& place = places[heard.source(run.first)];
    const auto count = size_t(run.last - run.first + 1);
    for (int i = run.first; i <= run.last; ++i) {
        auto& words = place[heard.at(i).index];
        const auto& old = heard.original(i);
        if (text.size() == count)
            words = {{old.start, old.end, text[size_t(i - run.first)]}};
        else if (i == run.first && !text.empty())
            addLine(words, joined(text, 0, text.size()), old.start,
                    std::max(old.start + 1, heard.original(run.last).end));
    }
}
} // namespace
Speech rewriteWords(const Sequence& seq, const Speech& speech, const std::vector<Spoken>& words,
                    const std::vector<Rewrite>& changes) {
    const Heard heard{seq, speech, words};
    Places places;
    for (const auto& change : changes) {
        Phrase phrase = change;
        auto text = split(change.text);
        narrow(heard, phrase, text);
        // Footage used twice repeats its words. The first correction already covers the second.
        bool taken = false;
        for (int i = phrase.first; i <= phrase.last; ++i)
            taken |= places[heard.source(i)].contains(heard.at(i).index);
        if (taken)
            continue;
        const auto count = size_t(std::max(0, phrase.last - phrase.first + 1));
        for (int first = phrase.first; first <= phrase.last;) {
            int last = first;
            while (last < phrase.last && heard.at(last + 1).clip == heard.at(first).clip &&
                   heard.at(last + 1).index == heard.at(last).index + 1)
                ++last;
            const auto share = [&](int i) { return text.size() * size_t(i - phrase.first) / count; };
            rewriteRun(heard, {first, last},
                       {text.begin() + long(share(first)), text.begin() + long(share(last + 1))},
                       places);
            first = last + 1;
        }
    }
    Speech result;
    for (const auto& [id, edits] : places) {
        if (edits.empty())
            continue;
        const auto& old = speech.at(id);
        auto& next = result[id];
        for (size_t i = 0; i < old.size(); ++i)
            if (const auto edit = edits.find(int(i)); edit != edits.end())
                next.insert(next.end(), edit->second.begin(), edit->second.end());
            else
                next.push_back(old[i]);
    }
    return result;
}

std::vector<Phrase> repeatedWords(const std::vector<Spoken>& words, Rate rate) {
    std::vector<std::string> said;
    for (const auto& word : words)
        said.push_back(plain(word.text));
    const int count = int(said.size());
    const auto repeats = [&](int at, int length) {
        if (at + 2 * length > count)
            return false;
        const auto& last = words[size_t(at + length - 1)];
        if (words[size_t(at + length)].frames.first - last.frames.end > repeatPause * rate.fps())
            return false;
        // Two microphones hear the same word at the same time. A person says it again afterwards.
        for (int i = at + 1; i < at + 2 * length; ++i) {
            const auto before = words[size_t(i - 1)].frames;
            if (words[size_t(i)].frames.first < before.first + before.size() / 2)
                return false;
        }
        for (int i = at; i < at + length; ++i)
            if (said[size_t(i)].empty() || said[size_t(i)] != said[size_t(i + length)] ||
                endsSentence(words[size_t(i)].text))
                return false;
        return true;
    };
    std::vector<Phrase> found;
    for (int at = 0; at < count; ++at)
        for (int length = longestRepeat; length > 0; --length)
            if (repeats(at, length)) {
                found.push_back({at, at + length - 1});
                at += length - 1;
                break;
            }
    return found;
}
Phrase sentenceAt(const std::vector<Spoken>& words, int index, Rate rate) {
    const auto parts = [&](int before) {
        const auto& a = words[size_t(before)];
        const auto& b = words[size_t(before + 1)];
        return endsSentence(a.text) || b.frames.first - a.frames.end > captionPause * rate.fps();
    };
    Phrase sentence{index, index};
    while (sentence.first > 0 && !parts(sentence.first - 1))
        --sentence.first;
    while (sentence.last + 1 < int(words.size()) && !parts(sentence.last))
        ++sentence.last;
    return sentence;
}
std::vector<Span> outside(Span keep, int length) {
    std::vector<Span> spans;
    if (keep.first > 0)
        spans.push_back({0, keep.first});
    if (keep.end < length)
        spans.push_back({keep.end, length});
    return spans;
}

std::string twoLines(const std::string& caption) {
    const auto total = letters(caption);
    if (total <= comfortableLine)
        return caption;
    auto best = caption.npos;
    size_t shortest = total;
    for (auto at = caption.find(' '); at != caption.npos; at = caption.find(' ', at + 1)) {
        const auto before = letters({caption.data(), at});
        if (const auto longer = std::max(before, total - before - 1); longer < shortest) {
            shortest = longer;
            best = at;
        }
    }
    auto text = caption;
    if (best != text.npos)
        text[best] = '\n';
    return text;
}
std::vector<CaptionIssue> captionIssues(const std::vector<Cue>& cues, Rate rate) {
    std::vector<CaptionIssue> issues;
    for (size_t i = 0; i < cues.size(); ++i) {
        const auto text = twoLines(cues[i].text());
        size_t widest = 0;
        std::istringstream lines(text);
        for (std::string line; std::getline(lines, line);)
            widest = std::max(widest, letters(line));
        const double seconds = cues[i].frames.size() / rate.fps();
        const double pace = double(letters(text)) / seconds;
        if (pace > fastestReading)
            issues.push_back({int(i), CaptionIssue::Fast, pace});
        else if (seconds < briefestCaption)
            issues.push_back({int(i), CaptionIssue::Brief, seconds});
        else if (widest > comfortableLine)
            issues.push_back({int(i), CaptionIssue::Wide, double(widest)});
    }
    return issues;
}

namespace {
std::string captionText(const Cue& cue, bool breakLines) {
    const auto words = breakLines ? twoLines(cue.text()) : cue.text();
    std::string out;
    for (char c : words) {
        switch (c) {
        case '&':
            out += "&amp;";
            break;
        case '<':
            out += "&lt;";
            break;
        case '>':
            out += "&gt;";
            break;
        default:
            out += c;
        }
    }
    return out;
}
} // namespace
std::string subRip(const std::vector<Cue>& cues, Rate rate, bool breakLines) {
    std::string out;
    int number = 0;
    for (const auto& cue : cues)
        out += std::to_string(++number) + "\n" + stamp(cue.frames.first, rate, ',') + " --> " +
               stamp(cue.frames.end, rate, ',') + "\n" + captionText(cue, breakLines) + "\n\n";
    return out;
}
std::string webVtt(const std::vector<Cue>& cues, Rate rate, bool breakLines) {
    std::string out = "WEBVTT\n\n";
    for (const auto& cue : cues)
        out += stamp(cue.frames.first, rate, '.') + " --> " + stamp(cue.frames.end, rate, '.') + "\n" +
               captionText(cue, breakLines) + "\n\n";
    return out;
}
std::string readingText(const std::vector<Spoken>& words, Rate rate) {
    std::string out;
    size_t paragraph = 0;
    const Spoken* last = nullptr;
    for (const auto& word : words) {
        const bool fresh = !last ||
                           word.frames.first - last->frames.end >= paragraphPause * rate.fps() ||
                           (out.size() - paragraph > longParagraph && endsSentence(last->text));
        if (fresh) {
            out += last ? "\n\n" : "";
            paragraph = out.size();
            out += "[" + stamp(word.frames.first, rate, '.').substr(0, 8) + "]";
        }
        out += " " + word.text;
        last = &word;
    }
    return last ? out + "\n" : out;
}

namespace {
// Accepts 01:02:03,456 and 02:03.456. Returns -1 for anything else.
Sample parseStamp(std::string_view text) {
    double seconds = 0, unit = 0;
    int parts = 1, digits = 0;
    bool fraction = false;
    double scale = 1;
    for (char c : text) {
        if (c >= '0' && c <= '9') {
            if (++digits > 9)
                return -1;
            if (fraction)
                unit += (c - '0') * (scale /= 10);
            else
                unit = unit * 10 + (c - '0');
        } else if (c == ':' && digits && !fraction && parts < 3) {
            seconds = (seconds + unit) * 60;
            unit = 0;
            digits = 0;
            ++parts;
        } else if ((c == ',' || c == '.') && digits && !fraction)
            fraction = true;
        else
            return -1;
    }
    if (!digits || parts < 2)
        return -1;
    return Sample(std::llround((seconds + unit) * sampleRate));
}
bool parseTiming(const std::string& line, Sample& start, Sample& end) {
    std::istringstream in(line);
    std::string from, arrow, to;
    if (!(in >> from >> arrow >> to) || arrow != "-->")
        return false;
    start = parseStamp(from);
    end = parseStamp(to);
    return start >= 0 && end > start;
}
std::string withoutTags(std::string_view line) {
    std::string out;
    bool tagsPossible = true;
    while (!line.empty()) {
        if (tagsPossible && line.front() == '<' && line.size() > 1 && line[1] != ' ') {
            const auto close = line.find('>');
            if (close != line.npos) {
                line.remove_prefix(close + 1);
                continue;
            }
            tagsPossible = false;
        }
        if (line.starts_with("&lt;") || line.starts_with("&gt;")) {
            out += line[1] == 'l' ? '<' : '>';
            line.remove_prefix(4);
        } else if (line.starts_with("&amp;")) {
            out += '&';
            line.remove_prefix(5);
        } else {
            out += line.front();
            line.remove_prefix(1);
        }
    }
    return out;
}
// Subtitle files time whole lines. Share the time between words by their length.
void addLine(Transcript& words, const std::string& text, Sample start, Sample end) {
    auto parts = split(text);
    size_t letters = 0, done = 0;
    for (const auto& part : parts)
        letters += part.size() + 1;
    for (auto& part : parts) {
        const auto from = start + (end - start) * Sample(done) / Sample(letters);
        done += part.size() + 1;
        const auto to = start + (end - start) * Sample(done) / Sample(letters);
        words.push_back({from, std::max(from + 1, to), std::move(part)});
    }
}
} // namespace
Transcript parseSubtitles(std::string_view file) {
    Transcript words;
    std::istringstream in{std::string(file)};
    std::string line, text;
    Sample start = 0, end = 0;
    bool active = false;
    const auto finish = [&] {
        if (active)
            addLine(words, text, start, end);
        active = false;
        text.clear();
    };
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty())
            finish();
        else if (Sample from = 0, to = 0; parseTiming(line, from, to)) {
            finish();
            start = from;
            end = to;
            active = true;
        } else if (active)
            text += withoutTags(line) + " ";
    }
    finish();
    if (words.empty())
        throw std::invalid_argument("Choose an SRT or WebVTT subtitle file with timed text.");
    std::ranges::stable_sort(words, {}, &Word::start);
    return words;
}
} // namespace aureon
