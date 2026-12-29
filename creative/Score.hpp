#pragma once
#include "core/edit/Sequence.hpp"
#include "media/Orchestra.hpp"
#include "providers/Subscriptions.hpp"
#include <QJsonObject>

// Original music for a finished cut, written as notes and played by the built-in orchestra.
namespace aureon::creative {
struct Scene {
    double from = 0, to = 0; // Seconds in the film.
    QString shows, place;
};
struct Commission {
    double seconds = 0;
    std::vector<Scene> scenes;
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
};
struct ScorePlayer {
    QString instrument;
    double level = 1, pan = 0;
};
struct Score {
    QString title, about;
    double room = .5;
    std::vector<ScorePlayer> players;
    std::vector<ScoreSection> sections;
};
QJsonObject scoreSchema();
QString scoreInstructions(bool revising = false);
Score readScore(const QByteArray&, double seconds);
QByteArray writeScore(const Score&);
// The same film always gets the same music from this computer, until something else is asked for.
Score localScore(const Commission&, const QByteArray& previous = {});
// The notes stay inside the sound file, so a score can be revised wherever the file goes.
void saveScore(const QString& path, const QByteArray& pcm, const Score&);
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
                                  const QByteArray& heardWav = {});
} // namespace aureon::creative
