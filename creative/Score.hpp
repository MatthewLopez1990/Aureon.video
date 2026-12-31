#pragma once
#include "core/edit/Sequence.hpp"
#include "media/Orchestra.hpp"
#include "providers/Subscriptions.hpp"
#include <QJsonObject>

// Original music for a finished cut. A composer first decides what the music is for in every part of the story. Then
// it is either written as notes for the built-in orchestra, or described for a service that plays it.
namespace aureon::creative {
struct FilmShot {
    double from = 0, to = 0; // Seconds in the film.
    QString shows, place, says = {};
};
struct Commission {
    double seconds = 0;
    std::vector<FilmShot> scenes;
    std::vector<std::pair<double, double>> lines = {}; // When someone speaks.
    QString direction, story;
};
struct ScoreNote {
    double beat = 0, length = 1; // Beats from the start of the section.
    int pitch = 60;
    double loud = .5;
    bool operator==(const ScoreNote&) const = default;
};
struct ScorePart {
    int player = 0;
    std::vector<ScoreNote> notes;
};
// A section starts on an exact moment of the film. Its bars fill the time until the next one, so a
// new idea always lands on the cut it was written for.
struct ScoreSection {
    QString name;
    double start = 0;
    int bars = 1, beats = 4;
    std::vector<ScorePart> parts;
    QString job = {}, mood = {}, key = {}; // What the music does for the story here, how it feels, and its key.
    int tempo = 0;                         // Beats a minute, for music that is not written out.
    QStringList styles = {}, avoid = {};   // Who plays and how, and what must not be heard.
    QString cue = {};                      // One thing that happens inside the section.
};
struct ScorePlayer {
    QString instrument;
    double level = 1, pan = 0;
};
// Who plays a score: the orchestra in the app, from notes, or a service, from a description.
enum class Performer { Orchestra, Service };
struct Score {
    QString title, about;
    double room = .5;
    std::vector<ScorePlayer> players;
    std::vector<ScoreSection> sections;
    Performer performer = Performer::Orchestra;
    QString theme = {};       // The idea that comes back, and what it stands for in the story.
    QStringList palette = {}; // The sound of the whole piece.
};
QJsonObject scoreSchema(Performer = Performer::Orchestra);
QString scoreInstructions(bool revising = false, Performer = Performer::Orchestra);
Score readScore(const QByteArray&, double seconds, Performer = Performer::Orchestra);
QByteArray writeScore(const Score&);
// The same film always gets the same music from this computer, until something else is asked for.
Score localScore(const Commission&, const QByteArray& previous = {});
// The same decisions without a composer, for a service to play.
Score localBrief(const Commission&);
// The score as Eleven Music takes it: one chunk for each section, as long as the film gives it.
constexpr double shortestPlayed = 3, longestPlayed = 600; // Seconds.
QJsonObject musicPlan(const Score&, double seconds);
// The notes stay inside the sound file, so a score can be revised wherever the file goes.
void saveScore(const QString& path, const QByteArray& pcm, const Score&);
QByteArray scoreNote(const Score&, double seconds);
std::optional<Score> readNote(const QByteArray&);
std::optional<Score> scoreIn(const QString& path);
std::vector<media::Player> partsFor(const Score&, double seconds);
double tempoOf(const Score&, size_t section, double seconds);
QByteArray playScore(const Score&, double seconds, const media::Work& = {});
// Make room under every line, and come back after it.
std::vector<VolumeKey> underLines(const std::vector<std::pair<double, double>>& lines, Rate, int frames, double under = .45);
QString describeFilm(const Commission&, int room);
// A previous score is revised in the direction given. Claude reads. Astra also sees one frame from every
// shot, and hears the film with the score it is asked to change.
providers::SdkRequest askForScore(const QString& service, const QString& binding, const Commission&,
                                  const QByteArray& previous = {}, const QByteArray& frames = {},
                                  const QByteArray& heardWav = {}, Performer = Performer::Orchestra);
} // namespace aureon::creative
