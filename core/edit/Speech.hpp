#pragma once
#include "Sequence.hpp"
#include <functional>
#include <map>
#include <string_view>

namespace aureon {
// What was said, on the source's own clock. Captions and transcript edits are always derived
// from these words and the current cut, so they can never drift out of sync with an edit.
struct Word {
    Sample start = 0, end = 0;
    std::string text;
    bool operator==(const Word&) const = default;
};
using Transcript = std::vector<Word>;
using Speech = std::map<Id, Transcript>;

// A word that can be heard in the cut, in timeline frames.
struct Spoken {
    Id clip;
    int index = 0; // Position in the source transcript.
    Span frames;
    std::string text;
    bool operator==(const Spoken&) const = default;
};
struct Cue {
    Span frames;
    std::vector<Spoken> words;
    std::string text() const;
};
std::vector<Spoken> spokenWords(const Sequence&, const Speech&);
// The recording whose transcript a clip speaks from.
const Id& wordSource(const Clip&);
// The inverse, for subtitles made elsewhere. Words that cover no footage are left out.
Speech placeWords(const Sequence&, const Transcript& program);
// Sources that can be heard in this cut but have no transcript yet.
std::vector<Id> unheardSources(const Sequence&, const Speech&);
// Which clips talk, when they can be heard, and which sound should play on under them.
struct Voices {
    std::vector<Id> clips, beds;
    std::vector<Span> heard;
};
Voices voicesIn(const Sequence&, const Speech&);
std::vector<Cue> captionCues(const std::vector<Spoken>&, Rate);
std::vector<int> fillerWords(const std::vector<Spoken>&);
// Program time covered by the chosen words. Neighbouring words become one cut.
std::vector<Span> wordSpans(const std::vector<Spoken>&, const std::vector<int>& chosen, Rate);

// Levels are RMS readings from 0 to 1, a hundred per second.
constexpr int levelsPerSecond = 100;
std::vector<Span> quietSpans(const std::vector<float>& levels, Rate, double minSeconds, double keep);
std::vector<Span> intersect(const std::vector<Span>&, const std::vector<Span>&);

// Neighbouring words by their place in the cut. The last one is included.
struct Phrase {
    int first = 0, last = 0;
};
// A phrase that was searched for. Bytes `from` in its first word up to `to` in its last word hold it,
// without the punctuation around it.
struct Match : Phrase {
    size_t from = 0, to = 0;
};
// Reduces text to what a search compares. Punctuation alone becomes empty.
using Fold = std::function<std::string(std::string_view)>;
std::string foldAscii(std::string_view);
std::vector<Match> findPhrases(const std::vector<Spoken>&, const std::string& query,
                               bool wholeWords = false, const Fold& = foldAscii);
// The text of the matched words once the match itself says something else.
std::string replacement(const std::vector<Spoken>&, const Match&, std::string with,
                        const Fold& = foldAscii);
struct Rewrite : Phrase {
    std::string text;
};
// The transcripts that change. Words that stay the same keep their exact time.
Speech rewriteWords(const Sequence&, const Speech&, const std::vector<Spoken>&,
                    const std::vector<Rewrite>&);
// False starts and doubled words, each without the repeat that should stay.
std::vector<Phrase> repeatedWords(const std::vector<Spoken>&, Rate);
Phrase sentenceAt(const std::vector<Spoken>&, int index, Rate);
// Program time before and after the part to keep.
std::vector<Span> outside(Span keep, int length);

constexpr int comfortableLine = 42;
std::string twoLines(const std::string& caption);
struct CaptionIssue {
    enum Kind { Fast, Brief, Wide };
    int cue;
    Kind kind;
    double value; // Letters a second, seconds on screen, or letters in the longest line.
};
std::vector<CaptionIssue> captionIssues(const std::vector<Cue>&, Rate);

std::string subRip(const std::vector<Cue>&, Rate, bool breakLines = false);
std::string webVtt(const std::vector<Cue>&, Rate, bool breakLines = false);
// Paragraphs to read or share, each with the time it starts.
std::string readingText(const std::vector<Spoken>&, Rate);
Transcript parseSubtitles(std::string_view file);
} // namespace aureon
