#pragma once
#include "Tape.hpp"
#include "Workspace.hpp"
#include "creative/Director.hpp"
#include "providers/Connections.hpp"
#include <future>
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
    creative::Performer performer = creative::Performer::Orchestra;
};
// Pictures are only drawn for a composer who can see them.
Scoring scoringOf(const Sequence&, const Speech&, const media::PreviewMap&, const creative::Book&, bool pictures, const media::Work&);
creative::Score compose(const Composer&, const Scoring&, const providers::Runtime&, const media::Work&);
// Stores a score that was played in the project and lays it under `cut`, in place of an earlier one. It makes room
// under `lines`, when someone speaks. Nobody speaks in it, so the words it comes with are none.
Speech layScore(const QString& folder, const media::Engine&, const Sequence& cut, const creative::Score&, const QByteArray& pcm,
              const std::vector<std::pair<double, double>>& lines, const Clip* earlier, Edits&, std::vector<MediaFile>& incoming, const media::Work&);
// Empty, unlocked audio tracks. One the editor named is theirs, so it comes after the rest.
std::vector<int> spareTracks(const Sequence&, const std::set<int>& busy);
void nameTrack(const Sequence&, int lane, const char* name, int color, Edits&);
// Words help every editor and composer. A cut can do without them, so nothing here ever stops one.
Speech listenTo(Workspace&, const QString& program, Speech known, const media::Work&);
// Shows this step as one part of a longer job.
media::Work stepOf(const media::Work&, int from, int to);
// Does two things at once. Each stops when the other fails, and both when the editor cancels.
template <class Beside, class Main> auto together(const media::Work& work, Beside beside, Main main) {
    const auto stop = std::make_shared<std::atomic_bool>(false);
    auto other = std::async(std::launch::async, [&] { return beside(media::Work{stop, work.progress}); });
    try {
        auto result = main(media::Work{work.cancelled, {}});
        while (other.wait_for(std::chrono::milliseconds(50)) != std::future_status::ready)
            work.check();
        return std::pair{other.get(), std::move(result)};
    } catch (...) {
        stop->store(true);
        throw;
    }
}
} // namespace aureon::desktop
