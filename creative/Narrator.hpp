#pragma once
#include "core/edit/Speech.hpp"
#include "media/Voice.hpp"
#include <QString>

// One voice for every line of a film. Lines are found in the cut, said again by one narrator, and put back into
// the recordings they came from. The recordings themselves never change.
namespace aureon::creative {
struct Line {
    Id source;
    media::Moment at; // On the source's own clock, with a little room around the words.
    QString said, text; // What the recording says, and what the narrator will say.
    bool wanted = true;
    Span frames = {}; // Where the cut says it.
    QString note = {}; // What to check in the new reading.
    bool operator==(const Line&) const = default;
};
// Every line that can be heard, in the order the film says them.
std::vector<Line> linesIn(const Sequence&, const Speech&);

// Tells voices apart by pitch. Zero is the narrator, who speaks longest, and -1 is nobody in particular.
std::vector<int> voicesOf(const std::vector<double>& pitch, const std::vector<double>& seconds);
// Up to fifteen seconds of one voice, for a service to learn it from. The clearest line comes first.
QByteArray voiceSample(const std::vector<QByteArray>& lines);

// How a new line goes into the moment of the old one.
struct Fit {
    Sample at = 0;
    int speed = 100;
    bool over = false; // Too long, even said faster.
};
Fit fitLine(media::Moment line, media::Moment room, Sample length);
// The time a line may use: inside the part of its recording that the cut plays, clear of fades and of every line
// around it. `lines` holds the whole film. `previousEnd` is where the new line before it in this recording ends.
media::Moment roomFor(const Sequence&, const std::vector<Line>& lines, size_t index, Sample previousEnd);
// A new line without the quiet around it.
QByteArray trimmed(const QByteArray& pcm);
struct NewLine {
    media::Moment old;
    QByteArray pcm;
    Fit fit;
    double loudness = -20; // LUFS
    media::Moment at() const { return {fit.at, fit.at + pcm.size() / 4 * 100 / fit.speed}; }
};
// How loud the shot plays a line: its volume keys, without its own level.
double volumeOf(const Clip&, Rate, media::Moment line);
// The shot's mix with its volume held steady under the new lines. An edit turns a shot down to hide something
// behind the old line, so `place`, the recording without its voice, is turned down there instead.
Mix openedFor(const Clip&, Rate, const std::vector<NewLine>&, QByteArray& place);
// The recording with the new lines in it.
QByteArray revoiced(QByteArray place, const std::vector<NewLine>&, const media::Work& = {});

// The words of a line where they are said. `heard` is what a listener made of it.
Transcript wordsFor(const QString& text, media::Moment place, const Transcript& heard);
bool says(const QString& text, const Transcript& heard);

void playSound(Clip&, const Source&);
Edits changesBetween(const Sequence& from, const Sequence& to);
// The same cut with narrated sound that was separated from its shot joined to it again.
Sequence rejoined(Sequence, const std::map<Id, Id>& originals);

// What a new voice changes in the mix of a shot.
struct Tone {
    std::vector<VolumeKey> volume = {};
    std::array<double, 3> eq = {};
    bool operator==(const Tone&) const = default;
};
Tone toneOf(const Mix&);
struct Retoned {
    Tone was, now;
    bool operator==(const Retoned&) const = default;
};

// Music that made room under the old lines makes room under the new ones. Volume set by hand stays.
void moveMusic(Sequence&, const std::vector<std::pair<double, double>>& before, const std::vector<std::pair<double, double>>& after,
               std::map<Id, Retoned>&);

// Saved with the project, so lines that were paid for are never lost.
struct Narration {
    QString route, voice; // The digest of a voice sample, or the name of a ready-made voice.
    Line speaker;         // Whose voice the sample holds.
    Id cut;
    std::vector<Line> lines;
    bool waiting = false; // Not in the film yet.
    std::map<Id, Id> originals; // The recording each narrated sound was made from.
    std::map<Id, Retoned> tones; // By clip.
};
constexpr auto narrationKey = "narration";
std::string writeNarration(const Narration&);
Narration readNarration(const std::string&);
// The cut with its own voices again, mixed as it was then. What was changed since stays.
Sequence restored(Sequence, const Narration&, const std::map<Id, Source>& recordings);
bool sameLine(const Line&, const Line&);
// Text and ticks the editor changed stay with their lines when the list is made again.
void keepChoices(std::vector<Line>&, const Narration&);
// Where the cut says these lines now. It may have changed while they were recorded.
void findAgain(std::vector<Line>&, const Sequence&, const Speech&);
} // namespace aureon::creative
