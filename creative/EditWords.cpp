// Reads common editing requests in English on this computer. A clause is only acted on when every
// word in it is understood. The rest is reported back, so nothing is ever guessed at.
#include "EditRequest.hpp"
#include "media/Codec.hpp"
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <optional>
#include <tuple>
#include <vector>

namespace aureon::creative {
namespace {
using media::ensure;
using Match = QRegularExpressionMatch;
QRegularExpression pattern(const QString& text) {
    return QRegularExpression(text, QRegularExpression::CaseInsensitiveOption |
                                        QRegularExpression::UseUnicodePropertiesOption);
}
Match find(const QString& text, const QString& wanted) {
    return pattern(wanted).match(text);
}
bool has(const QString& text, const QString& wanted) {
    return find(text, wanted).hasMatch();
}
bool onlyUses(const QString& text, const QSet<QString>& words) {
    static const auto word = pattern(R"([\p{L}'’&]+)");
    for (auto each = word.globalMatch(text); each.hasNext();)
        if (!words.contains(each.next().captured().toLower()))
            return false;
    return true;
}
QSet<QString> wordList(const char* text) {
    const auto list = QString::fromUtf8(text).split(' ', Qt::SkipEmptyParts);
    return {list.begin(), list.end()};
}
const QSet<QString>& vocabulary() {
    static const auto words = wordList(
        // Joining words
        "a an the of on in at to from for with without and by into over under while when during between "
        "before after behind through until as so please can could you would i i'd want need like let's "
        "also "
        "me my its it it's this that these there here is are be more less much lot bit little very than "
        "around no not "
        // Clips, time and places
        "clip clips shot shots film movie video cut timeline second seconds sec secs s minute minutes "
        "min "
        "mins m millisecond milliseconds ms frame frames start beginning front opening end ending tail "
        "head "
        "back top bottom center centre centered middle half first last final every each all everything "
        "whole entire selected current long length longer position place number spot x times percent "
        "gap "
        "gaps playhead "
        // Changes
        "remove delete cut trim take get rid lose drop strip erase chop shave clean off out away up "
        "down "
        "put move bring make set keep limit shorten tighten split razor blade marker mark add show hide "
        "turn play give use change have close "
        "speed slow slower slowly fast faster motion slowmo timelapse time lapse forward "
        "dissolve dissolves cross crossfade crossfades crossfading transition transitions blend fade "
        "fades "
        "fading black "
        // Speech and sound
        "pause pauses silence silences silent dead air speech filler fillers um ums uh uhs erm er "
        "hesitation "
        "hesitations word words phrase line duck lower quiet quieter softer louder dip reduce raise "
        "increase music song soundtrack voice voices talking speaking someone people sound audio volume "
        "mute level normalize balance limiter noise unlink link extend slide rise zoom "
        "match "
        // Picture
        "title titles text caption captions subtitle subtitles on vertical horizontal widescreen "
        "landscape "
        "portrait square cinemascope ultrawide phone tiktok reels reel shorts instagram youtube "
        "original "
        "shape size format white b&w monochrome greyscale grayscale bright brighter brighten light "
        "lighter "
        "lighten dark darker darken dimmer contrast punchier flatter warm warmer warmth cool cooler "
        "colder "
        "color colour colors colours colorful colourful saturated saturation vivid vibrant desaturated "
        "desaturate picture image look");
    return words;
}
QString plainNumbers(QString text) {
    const std::pair<const char*, const char*> spelled[]{
        {R"(\bhalf (?:a|of a|of one) (second|minute)\b)", "0.5 \\1"},
        {R"(\b(?:a )?half[- ](second|minute)\b)", "0.5 \\1"},
        {R"(\b(?:a )?quarter of a second\b)", "0.25 second"},
        {R"(\b(?:a couple of|a couple) (seconds)\b)", "2 \\1"},
        {R"(\ba few (seconds)\b)", "3 \\1"},
        {R"(\b(first|opening|last|final) (second|minute|frame)\b(?! (?:clip|shot)))", "\\1 1 \\2"},
        {R"(\b(?:a|an) (second|minute|frame)\b)", "1 \\1"},
        {R"(\b(?:at )?half (?:the )?speed\b)", "at 50% speed"},
        {R"(\b(?:at )?(?:double|twice)(?: the)? speed\b)", "at 200% speed"},
        {R"(\btwice as fast\b)", "at 200% speed"}};
    for (const auto& [wanted, plain] : spelled)
        text.replace(pattern(wanted), plain);
    const QStringList numbers{"one",   "two",   "three", "four", "five",   "six",
                              "seven", "eight", "nine",  "ten",  "eleven", "twelve"};
    for (qsizetype i = 0; i < numbers.size(); ++i)
        text.replace(pattern("\\b" + numbers[i] + "\\b"), QString::number(i + 1));
    const QStringList ordinals{"second",  "third",  "fourth", "fifth", "sixth",
                               "seventh", "eighth", "ninth",  "tenth"};
    for (qsizetype i = 0; i < ordinals.size(); ++i)
        text.replace(pattern("\\b" + ordinals[i] + " (clip|shot)\\b"), "\\1 " + QString::number(i + 2));
    text.replace(pattern(R"(\b(\d+)(?:st|nd|rd|th) (clip|shot)\b)"), "\\2 \\1");
    return text;
}
// "clips 1, 2 and 3", "clips 2 to 4" and "the last 2 clips" become "clips 1+2+3".
QString joinedClips(QString text, int pictures) {
    const auto range = [](int first, int last) {
        QStringList list;
        for (int n = first; n <= last; ++n)
            list << QString::number(n);
        return "clips " + list.join('+');
    };
    static const auto ends = pattern(R"(\b(?:the )?(first|last) (\d{1,2}) (?:clips|shots)\b)");
    for (auto m = ends.match(text); m.hasMatch(); m = ends.match(text)) {
        const int count = std::clamp(m.captured(2).toInt(), 1, std::max(1, pictures));
        const bool first = m.captured(1).toLower() == "first";
        text.replace(m.capturedStart(), m.capturedLength(),
                     first ? range(1, count) : range(pictures - count + 1, pictures));
    }
    static const auto through =
        pattern(R"(\b(?:clips|shots) (\d{1,3})\s*(?:to|through|until|-|–)\s*(\d{1,3})\b)");
    for (auto m = through.match(text); m.hasMatch(); m = through.match(text, m.capturedEnd())) {
        const int first = m.captured(1).toInt(), last = m.captured(2).toInt();
        if (first < last && last - first < 100)
            text.replace(m.capturedStart(), m.capturedLength(), range(first, last));
    }
    static const auto listed = pattern(
        R"(\b(?:clip|shot)s? (\d+(?:\+\d+)*)(?:\s*,\s*and\s+|\s*,\s*|\s+and\s+|\s*&\s*)(?:(?:clip|shot)s? )?(\d+)\b(?!\.\d|:\d|\s*(?:%|x\b|percent|times|s\b|sec|min|m\b|ms\b|frame)))");
    for (auto m = listed.match(text); m.hasMatch(); m = listed.match(text))
        text.replace(m.capturedStart(), m.capturedLength(),
                     "clips " + m.captured(1) + "+" + m.captured(2));
    return text;
}
const QString clockTime =
    R"((?:(\d+):(\d{1,2}(?:\.\d+)?)|(\d+(?:\.\d+)?)\s*(m(?:in(?:ute)?s?)?\b)?(?:s(?:ec(?:ond)?s?)?\b)?))";
double clockValue(const Match& m, int group) {
    if (!m.captured(group).isEmpty())
        return m.captured(group).toDouble() * 60 + m.captured(group + 1).toDouble();
    return m.captured(group + 2).toDouble() * (m.captured(group + 3).isEmpty() ? 1 : 60);
}
const QString removal =
    R"(\b(?:remove|delete|cut|trim|take|get rid of|lose|drop|strip|erase|chop|shave)\b)";
const QString severalClips = R"(\b(?:every|each|all|clips|shots)\b)";
// Pieces of the sentences that are only understood as a whole.
const QString who =
    R"((?:the )?(?:(?:clip|shot)s? #?\d+(?:\+\d+)*|(?:first|opening|last|final) (?:clip|shot)|(?:selected |current )?(?:clip|shot))|(?:every|each) (?:clip|shot)|all (?:of )?(?:the )?(?:clips|shots)|(?:this|that) (?:clip|shot)|it|this)";
const QString amount =
    R"(\d+(?:\.\d+)?[ -]*(?:s|secs?|seconds?|mins?|minutes?|ms|milliseconds?|frames?))";
const QString instant = R"(\d+(?::\d{1,2})?(?:\.\d+)?(?:\s*(?:s|secs?|seconds?|m|mins?|minutes?)\b)?)";
const QString quoteMark = QString::fromUtf8("«»");
double clock(const QString& text) {
    return clockValue(find(text, clockTime), 1);
}
QString part(const char* name, const QString& piece) {
    return QString("(?<%1>%2)").arg(name, piece);
}
Match sentence(const QString& text, const QString& wanted) {
    return find(text, "^(?:" + wanted + ")$");
}
// Every kind of change a clause mentions has to be among the steps read from it. Otherwise part of
// the request would be dropped without a word.
bool covers(const EditSteps& steps, const QString& text) {
    static const std::vector<std::pair<QRegularExpression, QSet<QString>>> topics = [] {
        std::vector<std::pair<QRegularExpression, QSet<QString>>> list;
        for (const auto& [words, ops] : std::initializer_list<std::pair<const char*, const char*>>{
                 {R"(\b(?:louder|quieter|softer|volume|mute)\b)", "volume duck"},
                 {R"(\b(?:faster|slow|slower|slowmo|speed|time[- ]?lapse)\b)", "speed"},
                 {R"(\b(?:dissolves?|transitions?|blend)\b|\bcross[- ]?fad)",
                  "dissolve audio_crossfade"},
                 {R"((?<!cross)(?<!cross[- ])\bfad(?:es?|ing)\b)", "fade_in fade_out"},
                 {R"(\b(?:captions?|subtitles?)\b)", "captions"},
                 {R"(\btitles?\b)", "title"},
                 {R"(\b(?:split|razor|blade)\b)", "split"},
                 {R"(\b(?:mark|marker)\b)", "marker"},
                 {R"(\bgaps?\b)", "close_gaps"},
                 {R"(\b(?:pauses?|silences?|dead air)\b)", "remove_pauses"},
                 {R"(\b(?:fillers?|ums?|uhs?|erm?|hesitations?)\b)", "remove_fillers"},
                 {R"(\blimiter\b)", "limiter"},
                 {R"(\bnoise\b)", "reduce_noise"},
                 {R"(\bunlink\b)", "unlink_audio"},
                 {R"(\bextend\b)", "extend_clip"},
                 {R"(\bzoom\b)", "motion_key"},
                 {R"(\bmatch\b)", "match_color"},
                 {R"(\b(?:level|normalize|balance)\b)", "level_audio volume"}})
            list.emplace_back(pattern(words), wordList(ops));
        return list;
    }();
    return std::ranges::all_of(topics, [&](const auto& topic) {
        return !topic.first.match(text).hasMatch() || std::ranges::any_of(steps, [&](const EditStep& s) {
            return topic.second.contains(s.op);
        });
    });
}

class Reader {
  public:
    explicit Reader(const EditCut& source) : cut(source), numbered(numberedClips(source.sequence)) {
        for (size_t i = 0; i < numbered.size(); ++i) {
            const auto& c = cut.sequence.get(numbered[i]);
            if (c.picture && c.picture->lane == 0)
                pictures = int(i) + 1;
            if (c.id == cut.selected)
                selected = int(i) + 1;
        }
    }
    EditSteps read(const QString& request);

  private:
    using Step = std::optional<EditStep>;
    // A sentence that was recognized as a whole. Empty when it is still unclear which clip, or
    // how much, it means. Nothing at all when it is some other sentence.
    using Whole = std::optional<EditSteps>;
    Whole whole(const QString& text, const QString& quoted) const;
    Whole pairs(const QString& text) const;
    Whole lengths(const QString& text) const;
    Whole room(const QString& text) const;
    Whole markers(const QString& text, const QString& quoted) const;
    Whole spokenEdits(const QString& text, const QString& quoted) const;
    Whole captionStyle(const QString& text) const;
    Whole finish(const QString& text) const;
    std::optional<QList<int>> clipsIn(const QString& reference) const;
    int oneClip(const QString& reference) const;
    EditSteps forEach(const QString& reference, EditStep step) const;
    EditSteps about(const QString& text, const QString& quoted, int clip) const;
    int mentioned(const QString& text) const;
    EditSteps clause(const QString& text, const QString& quoted) const;
    EditSteps single(const QString& text, const QString& quoted) const;
    EditSteps cleanup(const QString& text, const QString& quoted) const;
    EditSteps look(const QString& text) const;
    EditSteps fades(const QString& text) const;
    Step structure(const QString& text, const QString& quoted) const;
    Step title(const QString& text, const QString& quoted) const;
    Step moment(const QString& text) const;
    Step dissolve(const QString& text) const;
    Step pace(const QString& text) const;
    Step sound(const QString& text) const;
    Step trim(const QString& text) const;
    Step move(const QString& text) const;
    Step remove(const QString& text) const;

    std::optional<int> named(const QString& text) const;
    // The clip a request is about when it does not say.
    int usual(const QString& text) const { return named(text).value_or(selected); }
    std::optional<double> length(const QString& text) const;
    double fps() const { return cut.sequence.rate.fps(); }

    const EditCut& cut;
    const std::vector<Id> numbered;
    int pictures = 0, selected = 0;
};
std::optional<int> Reader::named(const QString& text) const {
    if (const auto m = find(
            text,
            R"(\b(?:clip|shot)s? ?#?(\d+)\b(?!\.?\d*[ -]*(?:s|secs?|seconds?|m|mins?|minutes?|frames?|x|times|%|percent)\b))");
        m.hasMatch())
        return m.captured(1).toInt();
    if (has(text, R"(\b(?:first|opening) (?:clip|shot)\b)"))
        return 1;
    if (has(text, R"(\b(?:last|final) (?:clip|shot)\b)")) {
        if (pictures > 0 || numbered.empty())
            return pictures;
        const auto last = std::ranges::max_element(
            numbered, {}, [&](const Id& id) { return cut.sequence.get(id).lead().at; });
        return int(last - numbered.begin()) + 1;
    }
    if (has(text,
            R"(\b(?:every|each|all|everything|whole|entire|clips|shots)\b|\bthe (?:film|video|movie|cut)\b)"))
        return 0;
    if (selected && has(text, R"(\b(?:it|this|that|selected|here)\b|\bthe (?:clip|shot)\b)"))
        return selected;
    return {};
}
std::optional<double> Reader::length(const QString& text) const {
    const auto m = find(
        text, R"((\d+(?:\.\d+)?)[ -]*(s|secs?|seconds?|m|mins?|minutes?|ms|milliseconds?|frames?)\b)");
    if (!m.hasMatch())
        return {};
    const auto unit = m.captured(2).toLower();
    const auto amount = m.captured(1).toDouble();
    return unit.startsWith("ms") || unit.startsWith("mil") ? amount / 1000
           : unit.startsWith('f')                          ? amount / fps()
           : unit.startsWith('m')                          ? amount * 60
                                                           : amount;
}
// "to 40%" is a level. "40% louder" or "down by 40%" is a change from 100.
std::optional<double> percentage(const QString& text, bool less) {
    const auto m = find(text, R"((?:\b(to|at) )?(\d+(?:\.\d+)?) ?(?:%|percent\b)( speed\b| volume\b)?)");
    if (!m.hasMatch())
        return {};
    const double value = m.captured(2).toDouble();
    const bool change =
        m.captured(1).isEmpty() && m.captured(3).isEmpty() &&
        has(text,
            R"(\b(?:by|louder|quieter|softer|slower|faster|up|down|lower|raise|reduce|increase|slow)\b)");
    return !change ? value : less ? 100 - value : 100 + value;
}
std::optional<QList<int>> Reader::clipsIn(const QString& reference) const {
    if (const auto m = find(reference, R"(\d+(?:\+\d+)*)"); m.hasMatch()) {
        QList<int> list;
        for (const auto& one : m.captured().split('+'))
            list << one.toInt();
        return list;
    }
    if (has(reference, R"(\b(?:first|opening)\b)"))
        return QList<int>{1};
    if (has(reference, R"(\b(?:last|final)\b)"))
        return QList<int>{pictures};
    if (has(reference, R"(\b(?:every|each|all)\b)"))
        return QList<int>{0};
    return selected ? std::optional(QList<int>{selected}) : std::nullopt;
}
int Reader::oneClip(const QString& reference) const {
    const auto list = clipsIn(reference);
    return list && list->size() == 1 && list->first() <= int(numbered.size()) ? list->first() : 0;
}
EditSteps Reader::forEach(const QString& reference, EditStep step) const {
    EditSteps steps;
    for (int clip : clipsIn(reference).value_or(QList<int>{})) {
        step.clip = clip;
        steps << step;
    }
    return steps;
}
// Requests about two clips.
Reader::Whole Reader::pairs(const QString& text) const {
    const auto a = part("a", who), b = part("b", who);
    const QString look = "(?:look|colou?rs?|grade|grading|colou?r (?:grade|grading|settings))",
                  sound = "(?:sound|audio) settings";
    if (const auto m = sentence(text, "(?:swap|switch|exchange) " + a + "(?: (?:with|for) " + b + ")?");
        m.hasMatch()) {
        const auto list = clipsIn(m.captured("a"));
        if (m.captured("b").isEmpty())
            return list && list->size() == 2 ? EditSteps{{"swap", list->at(0), double(list->at(1))}}
                                             : EditSteps{};
        const int first = oneClip(m.captured("a")), second = oneClip(m.captured("b"));
        return first && second && first != second ? EditSteps{{"swap", first, double(second)}}
                                                  : EditSteps{};
    }
    if (const auto m = sentence(text, "(?:put|lay|place|overlay) " + a +
                                          " (?:over|on top of|above) (?:the start of )?" + b);
        m.hasMatch()) {
        const int top = oneClip(m.captured("a")), under = oneClip(m.captured("b"));
        return top && under && top != under ? EditSteps{{"overlay", top, double(under)}} : EditSteps{};
    }
    // In each of these, a is changed to be like b.
    const auto copies = [&](const QString& kind, const QString& verb) {
        for (const auto& wanted :
             {"make " + a + " " + verb + " like " + b,
              "(?:copy|apply|use) the " + kind + " (?:of|from) " + b + " (?:to|on|for) " + a,
              "match the " + kind + " of " + a + " (?:to|with) " + b,
              "give " + a + " the (?:same )?" + kind + " (?:of|as|from) " + b})
            if (const auto m = sentence(text, wanted); m.hasMatch())
                return m;
        return Match();
    };
    for (const auto& [op, kind, verb] : {std::tuple(QString("copy_look"), look, QString("look")),
                                         std::tuple(QString("copy_sound"), sound, QString("sound"))})
        if (const auto m = copies(kind, verb); m.hasMatch()) {
            const int from = oneClip(m.captured("b"));
            auto steps = from ? forEach(m.captured("a"), {op, 0, double(from)}) : EditSteps{};
            steps.removeIf([&](const EditStep& s) { return s.clip == from; });
            return steps;
        }
    return {};
}
// Requests about how long clips last.
Reader::Whole Reader::lengths(const QString& text) const {
    const auto a = part("a", who), n = part("n", amount);
    const QString several = "(?:every|each|all|all the|any|the) (?:clips?|shots?)";
    for (const auto& wanted :
         {"(?:limit|cap) " + a + " (?:to|at) (?:at most |no more than |a maximum of )?" + n +
              "(?: each)?",
          "(?:make|keep) " + a + " (?:under|below|at most|no longer than|no more than|shorter than) " +
              n + "(?: long| each)?"})
        if (const auto m = sentence(text, wanted); m.hasMatch())
            return forEach(m.captured("a"), {"limit_length", 0, *length(m.captured("n"))});
    if (const auto m = sentence(text, "(?:trim|shorten|cut) " + several + " (?:longer than|over) " + n +
                                          "(?: down)? to " + part("to", amount));
        m.hasMatch()) {
        const double longest = *length(m.captured("n"));
        return longest == *length(m.captured("to")) ? EditSteps{{"limit_length", 0, longest}}
                                                    : EditSteps{};
    }
    if (const auto m =
            sentence(text, "(?:remove|delete|drop|lose|cut|get rid of) " + several +
                               "(?: that (?:is|are))? (?:shorter than|less than|under|below) " + n +
                               "(?: long)?");
        m.hasMatch())
        return EditSteps{{"drop_short", 0, *length(m.captured("n"))}};
    for (const auto& wanted :
         {"(?:speed up|slow down|speed|slow|retime) " + a +
              "(?: up| down)? (?:to (?:fit|fill|last)|so (?:that )?it (?:lasts|fits|fills))"
              "(?: in| into| exactly)? " +
              n,
          "fit " + a + " (?:in|into|to) " + n +
              " by (?:changing (?:its|the) speed|speeding it up|slowing it down)"})
        if (const auto m = sentence(text, wanted); m.hasMatch()) {
            const int clip = oneClip(m.captured("a"));
            if (!clip)
                return EditSteps{};
            const double wantedLength = *length(m.captured("n"));
            const double now = cut.sequence.get(numbered[size_t(clip) - 1]).lead().range.size() / fps();
            // “Slow it down to fit” a shorter time contradicts itself.
            const bool faster = has(text, R"(\bspeed(?:ing)?\b.*\bup\b)"),
                       slower = has(text, R"(\bslow)");
            return (faster && wantedLength >= now) || (slower && wantedLength <= now)
                       ? EditSteps{}
                       : EditSteps{{"fit_speed", clip, wantedLength}};
        }
    if (const auto m =
            sentence(text, "duplicate " + a + "(?: (?<times>\\d+) times)?|make (?:a|1) copy of " +
                               part("c", who));
        m.hasMatch()) {
        const int clip = oneClip(m.captured("a") + m.captured("c"));
        return clip ? EditSteps{{"duplicate", clip, std::max(1., m.captured("times").toDouble())}}
                    : EditSteps{};
    }
    return {};
}
// Making room, and keeping one stretch of the film.
Reader::Whole Reader::room(const QString& text) const {
    const auto n = part("n", amount);
    if (const auto m = sentence(
            text,
            "(?:add|insert|leave|put) (?:an? )?(?:" + n +
                " (?:gap|pause|black|of black)|(?:gap|pause) of " + part("n2", amount) +
                ") (?:(?<side>before|after) " + part("a", who) +
                R"(|between (?:the )?(?:clips|shots) (?<x>\d+)\+(?<y>\d+)|(?<start>at the (?:start|beginning))))");
        m.hasMatch()) {
        int clip = m.captured("start").isEmpty() ? 0 : 1;
        if (!m.captured("side").isEmpty()) {
            clip = oneClip(m.captured("a"));
            if (clip && m.captured("side").toLower() == "after")
                ++clip;
        } else if (const int next = m.captured("y").toInt(); next && next == m.captured("x").toInt() + 1)
            clip = next;
        return clip && clip <= pictures
                   ? EditSteps{{"insert_gap", clip, *length(m.captured("n") + m.captured("n2"))}}
                   : EditSteps{};
    }
    const QString film = "(?: of the (?:film|movie|video|timeline))?";
    if (const auto m = sentence(text, "keep only (?:the (?:part|stretch|section) )?(?:from |between )?" +
                                          part("x", instant) + "\\s*(?:to|until|through|and|-|–)\\s*" +
                                          part("y", instant) + film);
        m.hasMatch()) {
        const double from = clock(m.captured("x")), to = clock(m.captured("y"));
        return from < to ? EditSteps{{"keep_time", 0, 0, from, to}} : EditSteps{};
    }
    if (const auto m = sentence(text, "keep only the (?<edge>first|last) " + n + film); m.hasMatch()) {
        const double total = cut.sequence.length() / fps(), kept = *length(m.captured("n"));
        return m.captured("edge").toLower() == "first"
                   ? EditSteps{{"keep_time", 0, 0, 0, kept}}
                   : EditSteps{{"keep_time", 0, 0, std::max(0., total - kept), total}};
    }
    return {};
}
Reader::Whole Reader::markers(const QString& text, const QString& quoted) const {
    const QString every = "(?:every |each |all |all the |all of the )",
                  clear = "(?:remove|delete|clear|erase) ";
    if (sentence(text, "(?:mark|(?:add|put|place) (?:a )?markers? (?:at|on)) " + every + "cuts?")
            .hasMatch())
        return EditSteps{{"mark_cuts"}};
    if (const auto m = sentence(text, clear + "the marker at " + part("x", instant)); m.hasMatch())
        return EditSteps{{"clear_markers", 0, 0, clock(m.captured("x")), 0, "at"}};
    if (sentence(text, clear + "(?:" + every + "|the )?markers|" + clear + "every marker").hasMatch())
        return EditSteps{{"clear_markers"}};
    // One marker of several could be any of them.
    if (sentence(text, clear + "(?:the |this |that )?marker").hasMatch())
        return cut.sequence.markers.size() == 1 ? EditSteps{{"clear_markers"}} : EditSteps{};
    if (sentence(text, "(?:split|cut|razor|blade)(?: the (?:film|video|movie|timeline))? at (?:" +
                           every + "|the )?markers?")
            .hasMatch())
        return EditSteps{{"split_markers"}};
    const QString said =
        "(?:where|when|whenever|everywhere|every time|each time) (?:(?:they|she|he|someone|"
        "anyone|we|i) (?:says?|said)|you hear) " +
        quoteMark;
    if (!quoted.isEmpty() &&
        sentence(text, "(?:mark|(?:add|put) (?:a )?markers?) " + said +
                           "|mark (?:the |every )?(?:words?|phrase|line) " + quoteMark)
            .hasMatch())
        return EditSteps{{"mark_words", 0, 0, 0, 0, quoted}};
    return {};
}
// Changes to what is said, without naming a clip or a time.
Reader::Whole Reader::spokenEdits(const QString& text, const QString& quoted) const {
    if (!quoted.isEmpty() &&
        sentence(text, "(?:mute|silence) (?:(?:the )?(?:words?|phrase|line) )?" + quoteMark).hasMatch())
        return EditSteps{{"mute_words", 0, 0, 0, 0, quoted}};
    if (sentence(text,
                 removal +
                     "(?: out)? (?:all |the |all the |any )?(?:repeated words?|stutters?|stuttering)")
            .hasMatch())
        return EditSteps{{"remove_repeats"}};
    const QString in = "(?: (?:in|on|of) " + part("a", who) + ")?";
    if (const auto m = sentence(
            text, "make (?:the |every |all the )?(?:voices?|speech|dialogue)" + in +
                      " (?:clearer|easier to understand)|clarify (?:the )?(?:voices?|speech|dialogue)"
                      "(?: (?:in|on|of) " +
                      part("b", who) + ")?");
        m.hasMatch()) {
        const auto clip = m.captured("a") + m.captured("b");
        return clip.isEmpty() ? EditSteps{{"clear_voice"}} : forEach(clip, {"clear_voice"});
    }
    return {};
}
Reader::Whole Reader::captionStyle(const QString& text) const {
    const QString captions = "the (?:captions|subtitles)";
    const auto style = [](const char* what, double value) {
        return EditSteps{{"caption_style", 0, value, 0, 0, what}};
    };
    if (const auto m =
            sentence(text, "make " + captions +
                               R"( (?:(?<share>\d+) ?(?:%|percent) )?(?:(?<up>bigger|larger)|smaller))");
        m.hasMatch()) {
        const double step = m.captured("share").isEmpty() ? 25 : m.captured("share").toDouble();
        const double size = cut.sequence.captions.size + (m.captured("up").isEmpty() ? -step : step);
        return style("size", std::clamp(size, 50., 200.));
    }
    if (const auto m =
            sentence(text, "(?:make|set) (?:" + captions +
                               "|the (?:caption|subtitle) size) to (?<size>\\d+) ?(?:%|percent)");
        m.hasMatch())
        return style("size", m.captured("size").toDouble());
    if (const auto m = sentence(text, "(?:(?<on>add|put|show|turn on)|remove|delete|hide|take away|turn "
                                      "off) (?:a |the )(?:box|background) (?:behind|around|from) " +
                                          captions);
        m.hasMatch())
        return style("box", m.captured("on").isEmpty() ? 0 : 1);
    if (const auto m = sentence(
            text, "(?:highlight|(?<off>stop highlighting)) (?:the |each |every )?(?:spoken "
                  "words?|words? being spoken|words? as (?:it is|they are) (?:said|spoken))(?: in " +
                      captions + ")?");
        m.hasMatch())
        return style("highlight", m.captured("off").isEmpty() ? 1 : 0);
    return {};
}
Reader::Whole Reader::finish(const QString& text) const {
    const QString jumps = "hide (?:the |all the |all |any )?jump ?cuts?";
    if (sentence(text,
                 jumps +
                     "(?: with (?:punch[- ]ins?|zooms?|a (?:punch[- ]in|zoom)))?|(?:punch|zoom) in to " +
                     jumps)
            .hasMatch())
        return EditSteps{{"hide_jump_cuts", 0, 112}};
    const QString last = "the (?:(?:last|final) (?:picture|clip|shot)|picture)";
    if (sentence(
            text,
            "(?:end|stop) the (?:sound|audio) (?:with|at the end of) " + last +
                "|(?:remove|delete|trim|cut) the (?:extra )?(?:sound|audio) (?:after|past|beyond) " +
                last)
            .hasMatch())
        return EditSteps{{"end_sound"}};
    const auto motion = sentence(
        text,
        "(?:slowly )?(?:zoom (?<out>out) (?:on|of|from)|pan (?<way>left|right) (?:on|over|across)) " +
            part("a", who) + "(?: slowly)?");
    if (motion.hasMatch())
        return forEach(
            motion.captured("a"),
            {"motion_key", 0, 0, 0, 0,
             motion.captured("out").isEmpty() ? "pan_" + motion.captured("way").toLower() : "zoom_out"});
    return {};
}
Reader::Whole Reader::whole(const QString& text, const QString& quoted) const {
    static const auto polite = pattern(
        R"(^(?:(?:please|also|now|just|can you|could you|would you|i want (?:you )?to|i'd like (?:you )?to|let's)\s+)+|\s+please$)");
    auto plain = text.simplified();
    plain.remove(polite);
    if (auto found = pairs(plain))
        return found;
    if (auto found = lengths(plain))
        return found;
    if (auto found = room(plain))
        return found;
    if (auto found = markers(plain, quoted))
        return found;
    if (auto found = spokenEdits(plain, quoted))
        return found;
    if (auto found = captionStyle(plain))
        return found;
    return finish(plain);
}
// Pauses, hesitations and quoted words can share one request.
EditSteps Reader::cleanup(const QString& text, const QString& quoted) const {
    EditSteps steps;
    if (!has(text, removal) && !has(text, R"(\b(?:tighten|shorten|close|clean)\b)"))
        return steps;
    // Pauses can be found by how long they are, not by how short.
    if (has(text, R"(\b(?:under|less than)\b)"))
        return steps;
    if (has(text, R"(\b(?:pauses?|silences?|dead air)\b)"))
        steps << EditStep{"remove_pauses", 0, length(text).value_or(.6)};
    if (has(text, R"(\b(?:fillers?|ums?|uhs?|erm?|hesitations?)\b)"))
        steps << EditStep{"remove_fillers"};
    if (!quoted.isEmpty() && !has(text, R"(\b(?:titles?|text|captions?|subtitles?)\b)"))
        steps << EditStep{"remove_words", 0, 0, 0, 0, quoted};
    return steps;
}
Reader::Step Reader::trim(const QString& text) const {
    const bool shorten = has(text, R"(\b(?:shorten|tighten)\b)"), takes = has(text, removal);
    const auto clip = named(text);
    const bool one = clip.value_or(selected) > 0;
    const bool target = one || has(text, severalClips);
    // Without its number, a clip cannot be mistaken for a time.
    auto rest = text;
    rest.remove(pattern(R"(\b(?:clip|shot)s? \d+\b(?!\s*(?:s|sec|min)))"));
    if (const auto m =
            find(rest, R"(^\s*(?:please )?)" + removal +
                           R"((?: out)?(?: the (?:film|movie|video|part))? (?:from |between )?)" +
                           clockTime + R"(\s*(?:to|until|through|and|-|–)\s*)" + clockTime);
        m.hasMatch() && !clip.value_or(0))
        return EditStep{"cut_time", 0, 0, clockValue(m, 1), clockValue(m, 5)};
    const auto amount = length(rest);
    // “Clips longer than 5 seconds” says which clips, not how much to take.
    if (!amount || has(rest, R"(\bthan\b)") ||
        has(rest, R"(\b(?:after|before|around|over|under|between|until|at)\b|\d.*\bto \d)"))
        return {};
    const bool start =
        has(rest, R"(\b(?:first|start|beginning|front|head|opening)\b(?! (?:clip|shot)))");
    const bool end = has(rest, R"(\b(?:last|end|ending|tail|back|final)\b(?! (?:clip|shot)))");
    const bool resizes = has(rest, R"(\bto \d)");
    // A length keeps the start of a clip, so keeping its end is another request.
    if (has(text, R"(\bkeep\b)") && end)
        return {};
    if (has(text, R"(\b(?:make|set|keep|limit)\b)") || ((takes || shorten) && resizes))
        return target ? Step(EditStep{"set_length", clip.value_or(selected), *amount}) : Step();
    if (!takes && !shorten)
        return {};
    const bool film = !clip || (!*clip && !has(text, severalClips));
    if (start && end)
        return {};
    if (film && (start || end) && !(shorten && selected)) {
        const double total = cut.sequence.length() / fps();
        return start ? EditStep{"cut_time", 0, 0, 0, *amount}
                     : EditStep{"cut_time", 0, 0, std::max(0., total - *amount), total};
    }
    return target ? Step(EditStep{start ? "trim_start" : "trim_end", clip.value_or(selected), *amount})
                  : Step();
}
Reader::Step Reader::move(const QString& text) const {
    if (!has(text, R"(\b(?:move|put|bring|place)\b)"))
        return {};
    const auto where = find(text, R"(\b(?:before|after|behind|to|at)\b|\b(?:first|last)\s*$)");
    if (!where.hasMatch())
        return {};
    const auto place = text.mid(where.capturedStart());
    const int clip = named(text.left(where.capturedStart())).value_or(0);
    if (!clip)
        return {};
    if (const auto m = find(place, R"(^(before|after|behind) (?:clip|shot) (\d+)\b)"); m.hasMatch()) {
        const int other = m.captured(2).toInt();
        const bool before = m.captured(1).toLower() == "before";
        return EditStep{"move", clip, double(other + (before ? 0 : 1) - (clip < other ? 1 : 0))};
    }
    if (const auto m = find(place, R"(\b(?:position|place|number|spot) (\d+)\b)"); m.hasMatch())
        return EditStep{"move", clip, m.captured(1).toDouble()};
    if (has(place, R"(\b(?:start|beginning|front|top)\b|^first)"))
        return EditStep{"move", clip, 1};
    if (has(place, R"(\b(?:end|back)\b|^last)"))
        return EditStep{"move", clip, double(pictures)};
    return {};
}
// Deleting is read from the fewest words of all.
Reader::Step Reader::remove(const QString& text) const {
    static const auto plain = wordList(
        "please can could you i want need to remove delete drop erase lose get rid of take cut out the "
        "this that it selected first last final opening clip clips shot shots number from film movie "
        "video timeline");
    const int clip = named(text).value_or(0);
    const bool deletes = has(
        text,
        R"(\b(?:remove|delete|drop|erase|lose|get rid of)\b|\b(?:take|cut)\b.* out\b|\b(?:take|cut) out\b)");
    return clip > 0 && deletes && onlyUses(text, plain) ? Step(EditStep{"delete", clip}) : Step();
}
Reader::Step Reader::pace(const QString& text) const {
    const bool slower = has(text, R"(\b(?:slow|slower|slowmo)\b)");
    const bool faster = has(text, R"(\b(?:speed(?: \w+)*? up|faster|fast[- ]forward|time[- ]?lapse)\b)");
    if ((!slower && !faster && !has(text, R"(\bspeed\b)")) || length(text))
        return {};
    double rate = slower ? 50 : 200;
    if (const auto times = find(text, R"((\d+(?:\.\d+)?) ?(?:x|times)\b)"); times.hasMatch()) {
        const double factor = times.captured(1).toDouble();
        rate = slower && factor > 1 ? 100 / factor : factor * 100;
    } else if (const auto share = percentage(text, slower))
        rate = *share;
    else if (!slower && !faster)
        return {};
    return EditStep{"speed", usual(text), std::round(rate)};
}
Reader::Step Reader::dissolve(const QString& text) const {
    if (!has(
            text,
            R"(\bdissolves?\b|\bcross[- ]?(?:fad(?:es?|ing)|dissolves?)\b|\btransitions?\b|\bblend\b)") ||
        has(text, R"(\b(?:at|after|before) \d)"))
        return {};
    const bool off = has(text, removal) || has(text, R"(\b(?:no|without)\b)");
    const auto clip = find(text, R"(\b(?:clip|shot) (\d+)\b)");
    const auto pair = find(text, R"(\bbetween (?:the )?clips (\d+)\+(\d+)\b(?!\+))");
    if (pair.hasMatch() && pair.captured(2).toInt() != pair.captured(1).toInt() + 1)
        return {};
    const int target = pair.hasMatch() ? pair.captured(2).toInt() : clip.captured(1).toInt();
    const bool audioOnly = has(text, R"(\b(?:audio|sound)\b)") && !has(text, R"(\b(?:video|picture)\b)");
    return EditStep{audioOnly ? "audio_crossfade" : "dissolve", target,
                    off ? 0 : length(text).value_or(.5)};
}
EditSteps Reader::fades(const QString& text) const {
    if (!has(text, R"(\bfad(?:es?|ing)\b)") || has(text, R"(\b(?:at|after|before|from|until) \d)") ||
        has(text, R"(\b(?:sound|audio|title|titles|text)\b)") || has(text, removal))
        return {};
    const bool out = has(text, R"(\b(?:out|away|to black|down)\b)");
    const bool in = has(text, R"(\b(?:in|from black|up)\b)") || !out;
    const auto clip = find(text, R"(\b(?:clip|shot) (\d+)\b)");
    const bool one = has(text, R"(\b(?:it|this|(?:the|that) (?:clip|shot))\b)");
    const int target = clip.hasMatch() ? clip.captured(1).toInt()
                       : has(text, R"(\b(?:first|last|final) (?:clip|shot)\b)") ? named(text).value_or(0)
                       : one                                                    ? selected
                                                                                : 0;
    const double seconds = length(text).value_or(1);
    EditSteps steps;
    if (in)
        steps << EditStep{"fade_in", target, seconds};
    if (out)
        steps << EditStep{"fade_out", target, seconds};
    return steps;
}
Reader::Step Reader::sound(const QString& text) const {
    const bool music = has(text, R"(\b(?:music|song|soundtrack)\b)");
    if (has(text, R"(\bduck\b)") ||
        (music &&
         has(text,
             R"(\b(?:lower|quiet|dip|reduce|turn down)\b.*\b(?:under|while|when|during|behind)\b)")))
        return EditStep{"duck", 0, percentage(text, false).value_or(70)};
    if (length(text) || has(text, R"(\b(?:pauses?|silences?)\b)"))
        return {};
    const bool sound = has(text, R"(\b(?:sound|audio)\b)");
    if (has(text, R"(\bmute\b)") ||
        (sound && has(text, R"(\b(?:remove|delete|strip|drop|get rid of|no|without)\b)")))
        return EditStep{"volume", usual(text), 0};
    if (!has(text, R"(\b(?:volume|louder|quieter|softer)\b)"))
        return {};
    const bool lower = has(text, R"(\b(?:quieter|softer|lower|down|reduce)\b)");
    const bool raise = has(text, R"(\b(?:louder|raise|up|increase)\b)");
    const auto share = percentage(text, lower);
    if (!share && !lower && !raise)
        return {};
    return EditStep{"volume", usual(text), share.value_or(lower ? 60 : 150)};
}
Reader::Step Reader::moment(const QString& text) const {
    const bool splits = has(text, R"(\b(?:split|razor|blade)\b)");
    if (!splits && !has(text, R"(\b(?:marker|mark)\b)"))
        return {};
    // At the playhead there is one place to mark or split, not one in every clip.
    if (has(text, severalClips))
        return {};
    const int clip = named(text).value_or(0);
    const bool explicitly = clip > 0 && !has(text, R"(\bhere\b|\bplayhead\b)");
    ensure(clip <= int(numbered.size()), QString("There is no clip %1.").arg(clip));
    const auto range = clip ? cut.sequence.get(numbered[size_t(clip) - 1]).lead() : Part{};
    const double from = explicitly ? range.at / fps() : 0;
    double at = cut.playhead / fps();
    if (const auto m = find(text, R"(\b(?:at|mark) )" + clockTime); m.hasMatch())
        at = from + clockValue(m, 1);
    else if (explicitly && has(text, R"(\b(?:half|middle)\b)"))
        at = from + range.range.size() / 2 / fps();
    if (explicitly && (at * fps() <= range.at || at * fps() >= range.end()))
        return {};
    return EditStep{splits ? "split" : "marker", 0, 0, at};
}
Reader::Step Reader::title(const QString& text, const QString& quoted) const {
    if (!has(text, R"(\btitles?\b|\b(?:add|show|put)\b.*\btext\b)") || length(text))
        return {};
    const bool off = has(text, removal);
    if (quoted.isEmpty() && !off)
        return {};
    const bool centered = has(text, R"(\b(?:center|centre|middle|centered)\b)");
    return EditStep{"title", std::max(1, usual(text)), centered ? 1. : 0., 0,
                    0,       off ? QString() : quoted};
}
Reader::Step Reader::structure(const QString& text, const QString& quoted) const {
    if (has(text, R"(\b(?:close|remove|delete)\b.*\bgaps?\b)"))
        return EditStep{"close_gaps"};
    if (has(text, R"(\b(?:level|normalize)\b)") && !has(text, R"(\b(?:music|volume)\b)"))
        return EditStep{"level_audio", named(text).value_or(0), -16};
    if (has(text, R"(\bmatch\b.*\bcolou?r\b|\bcolou?r\b.*\bmatch\b)") && !named(text).value_or(0))
        return EditStep{"match_color", 0, 0};
    if (has(text, R"(\blimiter\b)"))
        return EditStep{"limiter", 0, has(text, R"(\b(?:off|disable|no|without)\b)") ? 0. : 1.};
    if (has(text, R"(\breduce noise\b)"))
        return EditStep{"reduce_noise", usual(text), 1.};
    if (has(text, R"(\bunlink\b)"))
        return EditStep{"unlink_audio", usual(text), 0};
    if (has(text, R"(\bextend\b)"))
        if (const auto amt = length(text))
            return EditStep{"extend_clip", usual(text), *amt};
    if (has(text, R"(\bzoom in\b)") && !has(text, R"(\btitles?\b)"))
        return EditStep{"motion_key", usual(text), 0, 0, 0, "zoom_in"};
    if (has(text, R"(\btitles?\b|\btext\b)"))
        return title(text, quoted);
    if (has(text, R"(\b(?:split|razor|blade|marker|mark)\b)"))
        return moment(text);
    if (const auto step = dissolve(text))
        return step;
    if (has(text, R"(\b(?:captions?|subtitles?|dissolves?|transitions?|fad(?:es?|ing)|gaps?)\b)"))
        return {};
    for (const auto read :
         {&Reader::pace, &Reader::sound, &Reader::trim, &Reader::move, &Reader::remove})
        if (const auto step = (this->*read)(text))
            return step;
    return {};
}
EditSteps Reader::look(const QString& text) const {
    EditSteps steps;
    if (has(text, R"(\b(?:captions?|subtitles?)\b)")) {
        const bool off = has(text, R"(\b(?:off|hide|no|without)\b)") || has(text, removal);
        steps << EditStep{"captions",
                          0,
                          0,
                          0,
                          0,
                          off                                                                  ? "off"
                          : has(text, R"(\b(?:at|on|to) (?:the )?top\b)")                      ? "top"
                          : has(text, R"(\b(?:in|to|at) (?:the )?(?:center|centre|middle)\b)") ? "center"
                          : has(text, R"(\b(?:at|on|to) (?:the )?bottom\b)")                   ? "bottom"
                                                                                               : "on"};
    }
    const std::pair<const char*, const char*> shapes[]{
        {R"(\b9 ?[:x] ?16\b|\bvertical\b|\btik ?tok\b|\breels?\b|\bshorts\b|\bphone\b)", "9:16"},
        {R"(\b16 ?[:x] ?9\b|\bwidescreen\b|\blandscape\b|\bhorizontal\b|\byoutube\b)", "16:9"},
        {R"(\b1 ?: ?1\b|\bsquare\b)", "1:1"},
        {R"(\b4 ?[:x] ?5\b|\bportrait\b)", "4:5"},
        {R"(\b21 ?[:x] ?9\b|\bcinemascope\b|\bultra ?wide\b)", "21:9"},
        {R"(\boriginal (?:frame|shape|size|format)\b)", "original"}};
    for (const auto& [wanted, shape] : shapes)
        if (has(text, wanted)) {
            steps << EditStep{"shape", 0, 0, 0, 0, shape};
            break;
        }
    const int clip = usual(text);
    if (has(text, R"(\b(?:black[- ]and[- ]white|b ?& ?w|monochrome|gr[ae]yscale)\b)"))
        steps << EditStep{"saturation", clip, -1};
    const auto share = find(text, R"((\d+) ?(?:%|percent\b))");
    const double strength = has(text, R"(\b(?:much|a lot|very)\b)") ? 2 : 1;
    const auto shift = [&](const char* more, const char* less, const char* op, double usually) {
        const bool up = has(text, more);
        if (!up && !has(text, less))
            return;
        const double amount = share.hasMatch() ? share.captured(1).toDouble() / 100 : usually * strength;
        steps << EditStep{op, clip, up ? amount : -amount};
    };
    shift(R"(\b(?:brighter|brighten|lighter|lighten)\b)", R"(\b(?:darker|darken|dimmer)\b)", "exposure",
          .25);
    shift(R"(\b(?:more contrast|punchier)\b)", R"(\b(?:less contrast|flatter)\b)", "contrast", .2);
    shift(R"(\b(?:warmer|warm up|more warmth)\b)", R"(\b(?:cooler|colder|cool down|less warmth)\b)",
          "warmth", .2);
    if (std::ranges::any_of(steps, [](const EditStep& s) { return s.op == "saturation"; }))
        return steps;
    shift(R"(\b(?:more colou?r(?:ful)?|more saturat(?:ed|ion)|vivid|vibrant)\b)",
          R"(\b(?:less colou?r(?:ful)?|less saturat(?:ed|ion)|desaturated?)\b)", "saturation", .3);
    return steps;
}
EditSteps Reader::single(const QString& text, const QString& quoted) const {
    auto steps = cleanup(text, quoted);
    const bool cleans =
        has(text, R"(\b(?:pauses?|silences?|dead air|fillers?|ums?|uhs?|erm?|hesitations?)\b)");
    if (steps.isEmpty() && cleans)
        return {};
    if (steps.isEmpty())
        steps = fades(text);
    if (steps.isEmpty())
        if (const auto step = structure(text, quoted))
            steps << *step;
    if (steps.size() == 1 && steps.first().op == "speed")
        if (const auto step = sound(text)) {
            // One number cannot say how fast and how loud.
            if (has(text, R"(\d ?(?:%|percent\b|x\b|times\b))"))
                return {};
            steps << *step;
        }
    if (steps.isEmpty() && length(text))
        return {};
    steps << look(text);
    // Some changes belong to the whole film, so asking for them on one clip is a different request.
    static const auto wholeFilm =
        wordList("captions shape duck close_gaps remove_pauses remove_fillers remove_words");
    if (has(text, R"(\b(?:clip|shot)\b)") && !has(text, severalClips) &&
        std::ranges::any_of(steps, [](const EditStep& s) { return wholeFilm.contains(s.op); }))
        return {};
    // Aureon does not know which clips are music, so only ducking can be asked for by name.
    const bool byName = has(text, R"(\b(?:music|song|soundtrack|voices?|talking|speaking)\b)");
    if (byName &&
        std::ranges::any_of(steps, [](const EditStep& s) { return !s.clip && s.op != "duck"; }))
        return {};
    if (byName && !has(text, R"(\bclips? \d)") &&
        !std::ranges::any_of(steps, [](const EditStep& s) { return s.op == "duck"; }))
        return {};
    if (!quoted.isEmpty() &&
        std::ranges::none_of(steps, [&](const EditStep& s) { return s.text == quoted; }))
        return {};
    return covers(steps, text) ? steps : EditSteps{};
}
// The one clip a clause names. Zero when it names none, -1 when it names several.
int Reader::mentioned(const QString& text) const {
    static const auto name = pattern(
        R"(\b(?:clip|shot)s? \d+(?:\+\d+)*\b(?!\s*(?:s|sec|min))|\b(?:first|opening|last|final) (?:clip|shot)\b)");
    int only = 0;
    for (auto each = name.globalMatch(text); each.hasNext();) {
        const int clip = oneClip(each.next().captured());
        if (!clip || (only && only != clip))
            return -1;
        only = clip;
    }
    return only;
}
// Reads a clause that follows one about `clip`, where “it” is that clip and not the selected one.
EditSteps Reader::about(const QString& text, const QString& quoted, int clip) const {
    static const auto it = pattern(R"(\bit\b)");
    const auto word = it.match(text);
    // In “slow clip 3 down so it lasts 4 seconds” the clause says itself which clip it is.
    if (!clip || !word.hasMatch() || mentioned(text.left(word.capturedStart())))
        return clause(text, quoted);
    if (clip > 0) {
        auto meant = text;
        if (const auto steps = clause(meant.replace(it, QString("clip %1").arg(clip)), quoted);
            !steps.isEmpty())
            return steps;
    }
    // “Make it vertical” can only be about the film.
    static const auto film = wordList("shape captions caption_style");
    const auto steps = clause(text, quoted);
    return std::ranges::all_of(steps, [](const EditStep& s) { return film.contains(s.op); })
               ? steps
               : EditSteps{};
}
EditSteps Reader::clause(const QString& marked, const QString& quoted) const {
    if (auto found = whole(marked, quoted))
        return *found;
    auto text = marked;
    text.remove(quoteMark);
    if (!onlyUses(text, vocabulary()) || has(text, R"(\bnot\b|\bthan (?!\d))"))
        return {};
    static const auto several = pattern(R"(\bclips (\d+(?:\+\d+)+))");
    const auto list = several.match(text);
    const auto after = list.hasMatch() ? text.mid(list.capturedEnd()) : text;
    static const auto number = pattern(R"(\b(?:clip|shot)s? \d+\b(?!\s*(?:s|sec|min)))");
    qsizetype mentions = list.hasMatch() ? 1 : 0;
    for (auto each = number.globalMatch(after); each.hasNext(); each.next())
        ++mentions;
    if (has(text, R"(\b(?:move|put|bring|place)\b)") && !list.hasMatch() && mentions <= 2)
        return single(text, quoted);
    if (mentions > 1)
        return {};
    if (!list.hasMatch() || has(text, R"(\bbetween\b)"))
        return single(text, quoted);
    EditSteps steps;
    for (const auto& one : list.captured(1).split('+')) {
        auto alone = text;
        const auto found =
            single(alone.replace(list.capturedStart(), list.capturedLength(), "clip " + one), quoted);
        // The film has one order, so a group cannot be moved one by one.
        if (found.isEmpty() || std::ranges::any_of(found, [](const auto& s) { return s.op == "move"; }))
            return {};
        for (const auto& step : found)
            if (!steps.contains(step))
                steps << step;
    }
    return steps;
}
EditSteps Reader::read(const QString& request) {
    auto text = request.trimmed();
    ensure(!text.isEmpty(), "Describe the change you want.");
    // Quoted words are kept aside, so nothing inside them is taken for an instruction.
    QStringList quotes;
    static const QRegularExpression quotation(R"([“"]([^”"]+)[”"])");
    for (auto m = quotation.match(text); m.hasMatch(); m = quotation.match(text)) {
        text.replace(m.capturedStart(), m.capturedLength(), QString("\x01%1\x02").arg(quotes.size()));
        quotes << m.captured(1).trimmed();
    }
    text = joinedClips(plainNumbers(text), pictures);
    static const auto joint = pattern(
        R"((?:[.;!?]+(?=\s|$)|\n+|,?\s+(?:and )?then\s+|,\s+(?:and\s+)?|\s+and\s+)(?=\s*(?:please |also )?(?:remove|delete|cut|trim|make|add|fade|move|put|speed|slow|mute|turn|set|lower|raise|split|close|dissolve|cross|show|hide|shorten|tighten|brighten|darken|play|duck|give|keep|mark|level|normalize|unlink|extend|zoom|swap|switch|copy|match|duplicate|overlay|lay|limit|fit|insert|clear|highlight|punch|paint|replace|change|reduce|increase|clips? \d|(?:the )?(?:first|last) clip)\b)|[.;!?]+(?:\s+|$)|\n+)");
    static const QRegularExpression kept("\x01(\\d+)\x02");
    EditSteps steps;
    int clip = 0; // The clip the clause before was about.
    for (const auto& piece : text.split(joint, Qt::SkipEmptyParts)) {
        auto words = piece.trimmed();
        if (words.isEmpty())
            continue;
        QStringList said;
        for (auto each = kept.globalMatch(words); each.hasNext();)
            said << quotes.value(each.next().captured(1).toInt());
        const auto quoted = said.value(0);
        auto marked = words;
        // Two quotes in one clause could mean anything, so neither is acted on.
        const auto found =
            said.size() > 1 ? EditSteps{} : about(marked.replace(kept, quoteMark), quoted, clip);
        if (const int next = mentioned(marked))
            clip = next;
        if (found.isEmpty()) {
            for (const auto& quote : said)
                words.replace(words.indexOf(kept), kept.match(words).capturedLength(),
                              "“" + quote + "”");
            steps << EditStep{"unsupported", 0, 0, 0, 0, words};
        }
        steps << found;
    }
    ensure(std::ranges::any_of(steps, [](const EditStep& s) { return s.op != "unsupported"; }),
           "That request needs an assistant. Choose one below, or try words such as “remove the pauses” "
           "or “trim 1 second from the end of clip 2”.");
    return steps;
}
} // namespace
EditSteps readRequest(const QString& request, const EditCut& cut) {
    return Reader(cut).read(request);
}
} // namespace aureon::creative
