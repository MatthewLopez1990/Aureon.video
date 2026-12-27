#include "Checks.hpp"
#include "core/edit/Speech.hpp"
#include <algorithm>
#include <cmath>
using namespace aureon;

namespace {
const Source talk{"talk", Rate(), 480, true};
const Source score{"score", Rate(), 960, true, true};
Sequence interview() {
    return applyEdits(Sequence("cut"), Edits{Place{clipFrom("a", talk, {0, 240})},
                                             Place{clipFrom("b", talk, {240, 480}, 240)},
                                             Place{clipFrom("music", score, {0, 480}, 0, -1, 2)}});
}
Word word(double start, double end, const char* text) {
    return {Sample(start * sampleRate), Sample(end * sampleRate), text};
}
// Two sentences with a two-second pause between them. The second begins with a filler.
Speech transcript() {
    return {{"talk",
             {word(.5, 1, "Hello"), word(1, 1.5, "there."), word(3.5, 3.75, "Um,"),
              word(3.75, 4.25, "we"), word(4.25, 5, "begin.")}}};
}

void speed() {
    auto base = applyEdits(Sequence("s"), Edits{Place{clipFrom("a", talk, {48, 240})},
                                                Place{clipFrom("b", talk, {240, 480}, 192)}});
    auto fast = applyEdits(base, Edits{Retime{"a", 200}});
    const auto& a = fast.get("a");
    check(a.picture->range == Span{24, 120} && a.sound == a.picture && fast.get("b").lead().at == 96,
          "Double speed halves the clip and closes the gap");
    check(a.frameAt(24, Rate()) == 48 && a.frameAt(119, Rate()) == 238 && a.available(Rate()) == 240,
          "Fast clips skip source frames");
    auto slow = applyEdits(base, Edits{Retime{"b", 50}});
    const auto& b = slow.get("b");
    check(b.picture->range == Span{480, 960} && slow.length() == 672 && b.frameAt(481, Rate()) == 240 &&
              b.frameAt(959, Rate()) == 479,
          "Half speed repeats source frames up to the end");
    auto back = applyEdits(fast, Edits{Retime{"a", 100}});
    check(back.get("a") == base.get("a") && back.get("b") == base.get("b"), "Speed is reversible");
    auto halves = applyEdits(fast, Edits{Split{"a", 48, "a2"}});
    check(halves.get("a2").speed == 200 && halves.get("a2").frameAt(72, Rate()) == 144,
          "Both sides of a split keep the speed");
    rejects([&] { applyEdits(base, Edits{Retime{"a", 10}}); }, "speed");
    rejects([&] { applyEdits(base, Edits{Retime{"a", 50, false}}); }, "overlap");
    check(compile(applyEdits(Sequence("one"), Edits{Insert{"a", talk}, Retime{"a", 200}})).composite,
          "A changed speed never takes the direct source path");
    Look look;
    look.motion = {{0, .5, .5, 1, 1}, {191, .7, .5, 1, 1}};
    look.fadeIn = 180;
    auto keyed = applyEdits(base, Edits{AdjustLook{"a", look}, Retime{"a", 400}});
    check(keyed.get("a").look.motion.back().frame == 47 && keyed.get("a").look.fadeIn == 48,
          "Keyframes and fades still fit after a speed change");
    auto fit = Retime::fit(base.get("a"), 301, true);
    auto fitted = applyEdits(base, Edits{AdjustLook{"a", look}, fit});
    check(fitted.get("a").lead().range.size() == 301 &&
              fitted.get("a").sound == fitted.get("a").picture &&
              fitted.get("a").look.motion.back().frame < 301 && fitted.get("b").lead().at == 301,
          "Fit picture, sound and keys while moving the next edit by the actual duration delta");
    fit.ripple = false;
    rejects([&] { applyEdits(base, Edits{fit}); }, "overlap");
    auto shorter = applyEdits(base, Edits{Retime::fit(base.get("a"), 137, false)});
    check(shorter.get("b").lead().at == 192 && shorter.get("a").end() == 137,
          "A non-ripple fit leaves a gap and keeps the next clip in place");
    rejects([&] { Retime::fit(base.get("a"), 0, true); }, "duration");
    rejects([&] { Retime::fit(base.get("a"), 769, true); }, "25% to 400%");
    rejects([&] { applyEdits(base, Edits{Retime{"a", 200, true, 192}}); }, "source");
    auto splitClock = base;
    splitClock.clips[0].soundSource = Source{"extra", Rate(), 960, true, true};
    splitClock.clips[0].soundSpeed = 150;
    const auto linked = applyEdits(splitClock, Edits{Retime::fit(splitClock.get("a"), 259, true)});
    check(linked.get("a").sound->range.size() == 259 && linked.get("a").picture->range.size() == 259 &&
              linked.get("a").effectiveAudioSpeed() > linked.get("a").speed,
          "Already retimed recorder audio stays linked at the fitted length");
}

void dissolves() {
    auto base = applyEdits(Sequence("s"), Edits{Place{clipFrom("a", talk, {0, 96})},
                                                Place{clipFrom("b", talk, {240, 336}, 96)}});
    auto joined = applyEdits(base, Edits{Dissolve{"b", 12}});
    check(joined.get("b").dissolve == 12 && joined.length() == base.length() &&
              joined.before(joined.get("b")) == joined.find("a") && !joined.before(joined.get("a")),
          "A dissolve joins neighbours without moving them");
    auto split = applyEdits(joined, Edits{Split{"b", 144, "c"}});
    check(split.get("b").dissolve == 12 && split.get("c").dissolve == 0, "A split adds no new dissolve");
    auto trimmed = applyEdits(joined, Edits{Trim{"b", {246, 252}}});
    check(trimmed.get("b").dissolve == 6, "A dissolve never outlasts its clip");
    auto apart = applyEdits(joined, Edits{Trim{"a", {0, 48}, false}});
    check(!apart.before(apart.get("b")), "A gap leaves nothing to dissolve from");
    rejects([&] { applyEdits(base, Edits{Dissolve{"b", 97}}); }, "dissolve");
    rejects([&] { applyEdits(base, Edits{Dissolve{"b", -1}}); }, "dissolve");
}

void cutTime() {
    const auto base = interview();
    CutTime cut{{{24, 72}, {228, 252}}, "x", {"music"}};
    auto next = applyEdits(base, Edits{cut});
    check(next.length() == 480 - 72 && next.get("a").picture->range == Span{0, 24} &&
              next.at(0, 24)->picture->range == Span{72, 228} && next.at(0, 24)->sound->at == 24 &&
              next.at(0, 180)->picture->range == Span{252, 480},
          "Every linked track closes up around the removed time");
    check(next.get("music").sound->range == Span{0, 408} && next.get("music").sound->at == 0,
          "Music plays on and ends with the picture");
    auto whole = applyEdits(base, Edits{CutTime{{{0, 240}}, "x", {"music"}}});
    check(!whole.find("a") && whole.get("b").picture->at == 0, "A fully covered clip is removed");
    auto marked = applyEdits(base, Edits{Marker{12, true}, Marker{48, true}, Marker{300, true}});
    check(applyEdits(marked, Edits{CutTime{{{24, 72}}, "x", {"music"}}}).markers ==
              std::vector<int>{12, 24, 252},
          "Markers follow the cut");
    auto locked = applyEdits(base, Edits{Lock{Lane::Video, true}});
    rejects([&] { applyEdits(locked, Edits{cut}); }, "locked");
    for (auto spans : {std::vector<Span>{}, {{5, 5}}, {{-1, 4}}, {{10, 20}, {15, 30}}, {{470, 490}}})
        rejects([&] { applyEdits(base, Edits{CutTime{spans, "x", {}}}); }, "range");
    rejects([&] { applyEdits(base, Edits{CutTime{{{0, 480}}, "x", {}}}); }, "whole");
    auto again = applyEdits(next, Edits{CutTime{{{2, 4}}, "y", {"music"}}});
    check(again.length() == 406, "A second pass uses fresh clip names");
}

void words() {
    auto spoken = spokenWords(interview(), transcript());
    check(spoken.size() == 5 && spoken[0].frames == Span{12, 24} && spoken[0].clip == "a" &&
              spoken[4].text == "begin.",
          "Words land on the timeline");
    auto fast = applyEdits(interview(), Edits{Retime{"a", 200}});
    check(spokenWords(fast, transcript())[4].frames == Span{51, 60}, "Words follow a speed change");
    auto trimmed = applyEdits(interview(), Edits{Trim{"a", {30, 240}}});
    auto rest = spokenWords(trimmed, transcript());
    check(rest.size() == 4 && rest[0].text == "there." && rest[0].frames == Span{0, 6},
          "Trimmed words disappear, and one crossing the edge stays");
    auto silent = applyEdits(interview(), Edits{TrackMix{0, Track{false, true, false, 1, 0}}});
    check(spokenWords(silent, transcript()).empty(), "A muted track is not captioned");
    check(fillerWords(spoken) == std::vector<int>{2}, "Find an isolated filler");
    auto spans = wordSpans(spoken, {2}, interview().rate);
    check(spans == std::vector<Span>{{84, 90}}, "Cut a word at its own edges");
    check(wordSpans(spoken, {3, 4}, interview().rate) == std::vector<Span>{{90, 120}},
          "Adjacent words merge into one cut");
}

void captions() {
    auto spoken = spokenWords(interview(), transcript());
    auto cues = captionCues(spoken, Rate());
    check(cues.size() == 2 && cues[0].text() == "Hello there." && cues[0].frames.first == 12 &&
              cues[0].frames.end >= 36 && cues[1].text() == "Um, we begin.",
          "Sentences become separate captions");
    std::vector<Spoken> many;
    for (int i = 0; i < 60; ++i)
        many.push_back({"a", i, {i * 6, i * 6 + 6}, "running"});
    for (const auto& cue : captionCues(many, Rate())) {
        check(cue.text().size() <= 84 && cue.frames.size() <= 24 * 6, "Captions stay readable");
        check(cue.frames.size() > 0, "Captions are visible");
    }
    auto srt = subRip(cues, Rate());
    check(srt.starts_with("1\n00:00:00,500 --> 00:00:0") &&
              srt.find("\nHello there.\n\n2\n") != Id::npos,
          "SubRip file");
    check(webVtt(cues, Rate()).starts_with("WEBVTT\n\n00:00:00.500 --> "), "WebVTT file");
    auto parsed = parseSubtitles(srt);
    check(parsed.size() == 5 && parsed[0].text == "Hello" && parsed[0].start == sampleRate / 2 &&
              parsed[4].text == "begin." && parsed[4].end > parsed[4].start,
          "Read a subtitle file back into words");
    check(parseSubtitles(webVtt(cues, Rate())).size() == 5, "Read WebVTT");
    auto literal = cues;
    literal.resize(1);
    literal.front().words = {
        {"a", 0, {1, 25}, "A&B"}, {"a", 1, {25, 40}, "<one>"}, {"a", 2, {40, 48}, "&lt;"}};
    for (const auto& text : {webVtt(literal, Rate()), subRip(literal, Rate())}) {
        check(text.find("A&amp;B &lt;one&gt; &amp;lt;") != std::string::npos,
              "Literal words cannot turn into subtitle markup");
        const auto read = parseSubtitles(text);
        check(read.size() == 3 && read[0].text == "A&B" && read[1].text == "<one>" &&
                  read[2].text == "&lt;",
              "Decode entities exactly once after processing subtitle tags");
    }
    const auto marked =
        parseSubtitles("WEBVTT\n\n00:00:00.000 --> 00:00:01.000\n<b>AT&amp;T</b> &lt;x&gt;");
    check(marked.size() == 2 && marked.front().text == "AT&T" && marked.back().text == "<x>",
          "Keep tags separate from typed words");
    const auto math = parseSubtitles("00:00:00,000 --> 00:00:01,000\n2 < 3 and 4 > 1");
    check(math.size() == 7 && math.at(1).text == "<" && math.at(5).text == ">",
          "Plain comparisons remain readable");
    rejects([] { parseSubtitles("not a subtitle file"); }, "subtitle");
    auto styled =
        applyEdits(interview(), Edits{SetCaptions{{true, CaptionPlace::Bottom, 100, true, true}}});
    check(styled.captions.on, "Captions belong to the cut");
    rejects(
        [] {
            applyEdits(interview(), Edits{SetCaptions{{true, CaptionPlace::Top, 900, false, false}}});
        },
        "caption");
    auto one =
        applyEdits(Sequence("one"), Edits{Insert{"a", talk},
                                          SetCaptions{{true, CaptionPlace::Bottom, 100, false, false}}});
    check(compile(one).composite, "Captions are drawn into the picture");
}

void quiet() {
    // Half a second loud, one second quiet, half a second loud.
    std::vector<float> levels(200, .2f);
    std::fill(levels.begin() + 50, levels.begin() + 150, .0005f);
    auto spans = quietSpans(levels, Rate(), .5, .1);
    check(spans == std::vector<Span>{{15, 33}}, "A pause keeps a little air on both sides");
    check(quietSpans(levels, Rate(), 1.2, .1).empty(), "Short pauses stay");
    check(quietSpans(std::vector<float>(200, .0001f), Rate(), .5, .1).empty(),
          "An entirely silent track has no speech to tighten");
    check(intersect({{10, 40}}, {{0, 20}, {30, 100}}) == std::vector<Span>{{10, 20}, {30, 40}},
          "Limit pauses to spoken clips");
}

void importedWords() {
    auto cut = applyEdits(interview(), Edits{Retime{"b", 200}});
    const auto shown = spokenWords(cut, transcript());
    Transcript program;
    for (const auto& w : shown)
        program.push_back({cut.rate.sampleAt(w.frames.first), cut.rate.sampleAt(w.frames.end), w.text});
    const auto placed = placeWords(cut, program);
    check(placed.size() == 1 && placed.at("talk").size() == 5,
          "Subtitles belong to the footage they cover");
    const auto again = spokenWords(cut, placed);
    check(again.size() == shown.size() && again[4].frames == shown[4].frames &&
              again[0].frames == shown[0].frames,
          "Imported words land where the file put them, at any speed");
    const Source silent{"quiet", Rate(), 240, false};
    auto still = applyEdits(Sequence("s"), Edits{Place{clipFrom("q", silent, {24, 120})}});
    const auto over = placeWords(still, {word(1, 2, "Morning")});
    check(over.at("quiet")[0].start == 2 * sampleRate && spokenWords(still, over)[0].frames.first == 24,
          "Silent footage can carry subtitles");
    check(placeWords(still, {word(20, 21, "late")}).empty(), "Words after the end are left out");
}

void voices() {
    const auto known = voicesIn(interview(), transcript());
    check(known.clips == std::vector<Id>{"a"} && known.beds == std::vector<Id>{"music"} &&
              known.heard == std::vector<Span>{{0, 240}},
          "A clip that never speaks is not tightened");
    const auto unknown = voicesIn(interview(), {});
    check(unknown.clips == std::vector<Id>{"a", "b"} && unknown.beds == std::vector<Id>{"music"} &&
              unknown.heard == std::vector<Span>{{0, 480}},
          "Without a transcript, sound recorded with the picture counts as speech");
}

void framing() {
    auto tall = applyEdits(interview(), Edits{SetFrame{{9, 16, true}}});
    check(tall.frame == Frame{9, 16, true}, "The cut owns its shape");
    rejects([] { applyEdits(interview(), Edits{SetFrame{{9, 0, true}}}); }, "frame shape");
    rejects([] { applyEdits(interview(), Edits{SetFrame{{90, 1, true}}}); }, "frame shape");
    auto single = applyEdits(Sequence("one"), Edits{Insert{"a", talk}, SetFrame{{1, 1, true}}});
    check(compile(single).composite, "A new shape is composited");
    auto ducked = applyEdits(interview(), Edits{TrackMix{2, Track{false, false, false, 1, 0, .7}}});
    check(ducked.audio[2].duck == .7, "Music can duck");
    rejects([] { applyEdits(interview(), Edits{TrackMix{2, Track{false, false, false, 1, 0, 2}}}); },
            "volume");
}

// One word every half second, so a phrase is easy to place by eye.
std::vector<Spoken> said(std::initializer_list<const char*> list) {
    std::vector<Spoken> words;
    for (const char* text : list)
        words.push_back(
            {"a", int(words.size()), {int(words.size()) * 12, int(words.size()) * 12 + 12}, text});
    return words;
}
void search() {
    const auto spoken = said({"Good", "morning,", "every", "one.", "The", "morning", "after", "Let us"});
    const auto found = findPhrases(spoken, "Morning");
    check(found.size() == 2 && found[0].first == 1 && found[0].last == 1 && found[1].first == 5,
          "Search ignores capitals and punctuation");
    const auto phrase = findPhrases(spoken, "  good   MORNING every ");
    check(phrase.size() == 1 && phrase[0].first == 0 && phrase[0].last == 2,
          "A phrase is found across separate words");
    check(findPhrases(spoken, "ever").size() == 1 && findPhrases(spoken, "ever", true).empty(),
          "Part of a word is found while typing, and left out when whole words are asked for");
    const auto inside = findPhrases(spoken, "us", true);
    check(inside.size() == 1 && inside[0].first == 7 && inside[0].from == 4 && inside[0].to == 6,
          "Find a word inside a recognized phrase");
    check(findPhrases(spoken, "everyone").empty(), "Separate words are not run together");
    check(findPhrases(spoken, "").empty() && findPhrases(spoken, " ,. ").empty() &&
              findPhrases({}, "good").empty(),
          "Nothing to look for");
    check(findPhrases(said({"no", "no", "no"}), "no no").size() == 1, "Matches never overlap");
    const auto chinese = said({"\u4f60", "\u597d", "\u4e16\u754c"});
    const auto greeting = findPhrases(chinese, "\u4f60\u597d");
    check(greeting.size() == 1 && greeting[0].last == 1, "Chinese is searched without spaces");
}
void replacing() {
    const auto spoken = said({"Good", "(morning),", "every", "one.", "Let us", "go"});
    const auto with = [&](const char* query, const char* text) {
        return replacement(spoken, findPhrases(spoken, query, true).at(0), text);
    };
    check(with("morning", "evening") == "(evening),", "Punctuation around the word stays");
    check(with("good", "great") == "Great", "A sentence keeps its capital");
    check(with("good", "iPad") == "iPad", "A name keeps the spelling that was typed");
    check(with("us", "them") == "Let them", "Only the matching part of a phrase changes");
    check(with("every one", "everybody") == "everybody.", "Several words become one");
    check(with("morning", "").empty(), "An empty replacement leaves no stray punctuation");
}
void rewriting() {
    const auto seq = interview();
    const auto speech = transcript();
    const auto spoken = spokenWords(seq, speech);
    const auto& old = speech.at("talk");
    const auto write = [&](int first, int last, const char* text) {
        const auto next = rewriteWords(seq, speech, spoken, {{{first, last}, text}});
        return next.empty() ? Transcript{} : next.at("talk");
    };
    auto same = write(0, 1, "Hullo there.");
    check(same.size() == 5 && same[0] == word(.5, 1, "Hullo") && same[1] == old[1],
          "The same number of words keeps every time");
    auto added = write(0, 1, "Hello over there.");
    check(added.size() == 6 && added[0].start == old[0].start && added[1].text == "over" &&
              added[1].end == old[0].end && added[2] == old[1],
          "A missed word shares the time of the word before it");
    auto before = write(0, 1, "Oh Hello there.");
    check(before.size() == 6 && before[0].text == "Oh" && before[0].start == old[0].start &&
              before[1].end == old[0].end && before[2] == old[1],
          "A missed first word shares the time of the next one");
    auto fewer = write(2, 4, "We begin.");
    check(fewer.size() == 4 && fewer[2] == Word{old[2].start, old[3].end, "We"} && fewer[3] == old[4],
          "Words that did not change keep their exact time");
    check(write(2, 2, "").size() == 4 && write(2, 2, "")[2] == old[3], "Remove a word from the text");
    check(write(0, 1, "Hello  there.").empty() && rewriteWords(seq, speech, spoken, {}).empty(),
          "Unchanged text is not an edit");
    auto both = rewriteWords(seq, speech, spoken, {{{0, 0}, "Oh hello"}, {{4, 4}, "start."}}).at("talk");
    check(both.size() == 6 && both[1].text == "hello" && both[5] == word(4.25, 5, "start."),
          "Several places change together");
    // The same recording used twice says the same words, so one correction serves both.
    auto twice = applyEdits(Sequence("t"), Edits{Place{clipFrom("a", talk, {0, 48})},
                                                 Place{clipFrom("b", talk, {0, 48}, 48)}});
    const auto echoed = spokenWords(twice, speech);
    check(echoed.size() == 4, "Heard twice");
    auto once =
        rewriteWords(twice, speech, echoed, {{{0, 0}, "Oh hello"}, {{2, 2}, "Oh hello"}}).at("talk");
    check(once.size() == 6 && once[2] == old[1], "A repeated recording is corrected once");
    auto across = rewriteWords(twice, speech, echoed, {{{1, 2}, "here. Hi"}}).at("talk");
    check(across[0].text == "Hi" && across[1].text == "here." && across.size() == 5,
          "A phrase can cross from one clip to the next");
}
void tidying() {
    const auto starts = [](const std::vector<Phrase>& found) {
        std::vector<std::pair<int, int>> list;
        for (auto p : found)
            list.push_back({p.first, p.last});
        return list;
    };
    using List = std::vector<std::pair<int, int>>;
    check(starts(repeatedWords(said({"I", "was", "I", "was", "going", "the", "The", "way"}), Rate())) ==
              List{{0, 1}, {5, 5}},
          "Find a false start and a repeated word");
    check(repeatedWords(said({"No.", "No.", "Go", "on"}), Rate()).empty(),
          "Separate sentences are deliberate");
    auto slow = said({"the", "the"});
    slow[1].frames = {60, 72};
    check(repeatedWords(slow, Rate()).empty(), "A repeat after a pause is deliberate");
    auto doubled = said({"open", "open", "shop", "shop"});
    for (size_t i : {1, 3}) {
        doubled[i].clip = "recorder";
        doubled[i].frames = {doubled[i - 1].frames.first + 1, doubled[i - 1].frames.end + 1};
    }
    check(repeatedWords(doubled, Rate()).empty(), "One voice on two microphones is not a stutter");
    check(starts(repeatedWords(said({"the", "the", "the", "end"}), Rate())) == List{{0, 0}, {1, 1}},
          "Only the last of several repeats stays");
    check(outside({24, 60}, 100) == std::vector<Span>{{0, 24}, {60, 100}} &&
              outside({0, 60}, 100) == std::vector<Span>{{60, 100}} && outside({0, 100}, 100).empty(),
          "Everything around a phrase");
    auto talk = said({"Go", "on.", "We", "will", "wait", "there"});
    talk[5].frames = {120, 132};
    const auto at = [&](int i) {
        const auto s = sentenceAt(talk, i, Rate());
        return std::pair{s.first, s.last};
    };
    check(at(1) == std::pair{0, 1} && at(3) == std::pair{2, 4} && at(5) == std::pair{5, 5},
          "A sentence ends at its full stop or at a long pause");
}
void readable() {
    const std::string longLine = "We walked along the harbor until the lights came on again.";
    const auto two = twoLines(longLine);
    const auto at = two.find('\n');
    check(at != two.npos && at <= 42 && two.size() - at - 1 <= 42 && two.size() == longLine.size() &&
              std::ranges::count(two, '\n') == 1,
          "A long caption becomes two even lines");
    check(twoLines("Short.") == "Short." && twoLines(std::string(60, 'x')) == std::string(60, 'x'),
          "Leave a short caption or a single long word alone");
    std::string accents;
    for (int i = 0; i < 40; ++i)
        accents += "\u00e9";
    check(twoLines(accents + " a") == accents + " a", "Count letters, not bytes");
    const std::vector<Cue> cues{{{0, 48}, {{"a", 0, {0, 48}, longLine}}},
                                {{48, 60}, {{"a", 1, {48, 60}, "Hi."}}},
                                {{60, 132}, {{"a", 2, {60, 132}, "Easy to read."}}},
                                {{132, 252}, {{"a", 3, {132, 252}, std::string(50, 'w')}}}};
    const auto issues = captionIssues(cues, Rate());
    check(issues.size() == 3 && issues[0].cue == 0 && issues[0].kind == CaptionIssue::Fast &&
              std::abs(issues[0].value - 29) < .01 && issues[1].cue == 1 &&
              issues[1].kind == CaptionIssue::Brief && issues[2].kind == CaptionIssue::Wide &&
              issues[2].value == 50,
          "Point out captions that are hard to read");
    const auto file = subRip({cues[0]}, Rate(), true);
    check(file.ends_with(two + "\n\n") && parseSubtitles(file).size() == 11,
          "Two-line subtitles read back as the same words");
    check(webVtt({cues[0]}, Rate(), true).ends_with(two + "\n\n") &&
              subRip({cues[0]}, Rate()).ends_with(longLine + "\n\n"),
          "Line breaks are a choice");
    check(readingText(spokenWords(interview(), transcript()), Rate()) ==
              "[00:00:00] Hello there.\n\n[00:00:03] Um, we begin.\n",
          "A plain transcript has a time for each paragraph");
    std::vector<Spoken> talkative;
    for (int i = 0; i < 200; ++i)
        talkative.push_back({"a", i, {i * 6, i * 6 + 6}, i % 10 == 9 ? "stop." : "running"});
    const auto text = readingText(talkative, Rate());
    check(std::ranges::count(text, '[') > 1 && text.find("running\n") == text.npos,
          "Long speech is divided after a sentence");
    check(readingText({}, Rate()).empty(), "Nothing said");
}
} // namespace

int main() {
    return runTests([] {
        speed();
        dissolves();
        cutTime();
        words();
        captions();
        quiet();
        importedWords();
        voices();
        framing();
        search();
        replacing();
        rewriting();
        tidying();
        readable();
    });
}
