#pragma once
#include "core/project/ProjectView.hpp"
#include "media/Voice.hpp"
#include <optional>
#include <set>

// Taking the music out of every shot, so a film can have one score. Each recording gets a second sound without its
// music, and the shots play that. The recordings themselves never change.
namespace aureon::creative {
struct Listened {
    std::vector<media::Moment> parts; // On the sound's own clock.
    Id without = {};                  // The same sound without its music. Empty when no music was found.
    bool operator==(const Listened&) const = default;
};
struct Clearing {
    std::map<Id, Id> originals;    // The sound each cleared one was made from.
    std::map<Id, Listened> heard; // What was listened to for music.
    bool operator==(const Clearing&) const = default;
};
constexpr auto clearingKey = "clearing";
std::string writeClearing(const Clearing&);
Clearing readClearing(const std::string&);

// Follows a sound back to the recording a shot came with. `voices` says what each narrated sound was made from.
std::map<Id, Id> recordingsBehind(const Clearing&, const std::map<Id, Id>& voices);
// The clips that play without their own music now.
std::set<Id> clearedClips(const Sequence&, const Clearing&);
Sequence onlyClips(Sequence, const std::set<Id>& clips);
// The sounds of this cut that may have music in them: what came with its pictures or plays as a shot's own, where it
// can be heard and changed. Sound that was added on its own stays as it is, like a song or a voice-over. `made` leads
// from a narrated sound to the recording it came from.
std::vector<Id> soundsToClear(const Sequence&, const Clearing&, const std::map<Id, Id>& made, const Library&);
// How many shots keep their own sound because their track is locked.
int lockedShots(const Sequence&, const Clearing&, const std::map<Id, Id>& made, const Library&);
// The parts of a sound that still need listening to. A long recording is only cleared around what the cut uses.
std::vector<media::Moment> partsToClear(const Sequence&, const Id& source, Sample length, const std::vector<media::Moment>& heard = {});
std::vector<media::Moment> joined(std::vector<media::Moment>);
// The same cut, playing `now` instead of `was` wherever it may be changed, or in some clips only. Everything else about
// it stays.
Sequence withSounds(Sequence, const std::map<Id, Source>& nowForWas, const std::optional<std::set<Id>>& clips = {});
// The cut with the music of its own shots again.
Sequence withOwnMusic(Sequence, const Clearing&, const Library&);
} // namespace aureon::creative
