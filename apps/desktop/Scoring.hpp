#pragma once
#include "Workspace.hpp"
#include "creative/Director.hpp"
#include "providers/Connections.hpp"
#include <set>

// Music for a cut, shared by the Sound room, Quick Edit and Match shots.
namespace aureon::desktop {
struct Composer {
    QString service = {}, binding = {}; // No service means this computer.
};
// The clip that plays a score written here, and its notes.
struct FilmScore {
    Clip clip;
    creative::Score notes;
};
std::optional<FilmScore> filmScore(const ProjectView&, const QString& folder, const media::Engine&);
// The same cut with the score's clip taken out.
Sequence withoutScore(Sequence, const std::optional<FilmScore>&);
// Everything a composer is given about one finished cut.
struct Scoring {
    creative::Commission film;
    QByteArray frames, heard, previous;
};
// Pictures are only drawn for a composer who can see them.
Scoring scoringOf(const Sequence&, const Speech&, const media::PreviewMap&, const creative::Book&, bool pictures, const media::Work&);
creative::Score compose(const Composer&, const Scoring&, const providers::Runtime&, const media::Work&);
// Plays the score, stores it in the project and lays it under `cut`, in place of an earlier one.
void layScore(const QString& folder, const media::Engine&, const Sequence& cut, const creative::Score&,
              const creative::Commission&, const Clip* earlier, Edits&, std::vector<MediaFile>& incoming, const media::Work&);
// Empty, unlocked audio tracks. One the editor named is theirs, so it comes after the rest.
std::vector<int> spareTracks(const Sequence&, const std::set<int>& busy);
void nameTrack(const Sequence&, int lane, const char* name, int color, Edits&);
// Words help every editor and composer. A cut can do without them, so nothing here ever stops one.
Speech listenTo(Workspace&, const QString& program, Speech known, const media::Work&);
// Shows this step as one part of a longer job.
media::Work stepOf(const media::Work&, int from, int to);
} // namespace aureon::desktop
