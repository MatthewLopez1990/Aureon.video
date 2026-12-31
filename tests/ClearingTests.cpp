#include "Checks.hpp"
#include "creative/Clearing.hpp"
#include "creative/Narrator.hpp"

using namespace aureon;
using namespace aureon::creative;
namespace {
const Source shore{"shore", Rate(24), 240, true}, lamp{"lamp", Rate(24), 240, true}, tune{"tune", Rate(24), 2400, true, true};
const Source calm{"calm shore", Rate(24), 240, true, true}, told{"told shore", Rate(24), 246, true, true};
MediaFile file(const Source& s) { return {s, "digest-" + s.id, s.id, s.id, Origin::Copy, 0, 0, {}}; }
Library library(std::initializer_list<Source> sources) {
    Library all;
    for (const auto& s : sources)
        all.emplace(s.id, file(s));
    return all;
}
// Two shots with their own sound, one of them again on a second track, and a song under both.
Sequence film() {
    return applyEdits(Sequence("film"), Edits{Place{clipFrom("a", shore, {0, 96}, 0, 0, 0)}, Place{clipFrom("b", lamp, {24, 120}, 96, 0, 0)},
                                              Place{clipFrom("again", shore, {0, 48}, 192, -1, 1)}, Place{clipFrom("song", tune, {0, 240}, 0, -1, 2)}});
}
void onlyTheShotsAreListenedTo() {
    const auto cut = film();
    const auto files = library({shore, lamp, tune, calm, told});
    check(soundsToClear(cut, {}, {}, files) == std::vector<Id>{"lamp", "shore"}, "Every recording once, and never a song that was added");
    auto locked = cut;
    locked.audio[0].locked = true;
    check(soundsToClear(locked, {}, {}, files) == std::vector<Id>{"shore"}, "A locked track stays as it is, but not the same sound elsewhere");
    check(!lockedShots(cut, {}, {}, files) && lockedShots(locked, {}, {}, files) == 2, "And the editor can say how many shots that is");
    playSound(locked.clips[0], told);
    playSound(locked.clips[1], calm);
    check(lockedShots(locked, {{{"calm shore", "shore"}}, {}}, {{"told shore", "shore"}}, files) == 1, "Narrated ones count, and those without music do not");
    auto muted = cut;
    muted.audio[0].muted = true;
    check(soundsToClear(muted, {}, {}, files) == std::vector<Id>{"shore"}, "What nobody hears can wait");
    auto narrated = cut;
    playSound(narrated.clips[0], told);
    check(soundsToClear(narrated, {}, {{"told shore", "shore"}}, files) == std::vector<Id>{"lamp", "shore", "told shore"}, "A narrated shot still has its music");
    auto over = cut;
    playSound(over.clips[3], told);
    check(soundsToClear(over, {}, {{"told shore", "tune"}}, files) == std::vector<Id>{"lamp", "shore"}, "A voice-over said again by the narrator is still a voice-over");
    auto longer = cut;
    playSound(longer.clips[0], tune);
    check(soundsToClear(longer, {}, {}, files) == std::vector<Id>{"lamp", "shore", "tune"}, "A shot can play a sound file as its own, such as one that was made longer");
    auto done = cut;
    playSound(done.clips[0], calm);
    const Clearing known{{{"calm shore", "shore"}}, {}};
    check(soundsToClear(done, known, recordingsBehind(known, {}), files) == std::vector<Id>{"lamp", "shore"}, "A cleared sound is never cleared again");
    check(clearedClips(cut, known).empty() && clearedClips(done, known) == std::set<Id>{"a"} && onlyClips(done, {"a"}).clips.size() == 1,
          "A film knows which shots play without their music");
}
void longRecordingsAreClearedWhereTheyAreUsed() {
    const auto cut = film();
    check(partsToClear(cut, "shore", 10 * sampleRate) == std::vector<media::Moment>{{0, 10 * sampleRate}}, "A short one is cleared once and for all");
    const Source day{"day", Rate(24), 24 * 3600, true};
    const auto edit = applyEdits(Sequence("long"), Edits{Place{clipFrom("a", day, {24 * 600, 24 * 610}, 0, 0, 0)}, Place{clipFrom("b", day, {24 * 612, 24 * 620}, 240, 0, 0)},
                                                         Place{clipFrom("c", day, {24 * 3590, 24 * 3600}, 432, 0, 0)}});
    const auto parts = partsToClear(edit, "day", Sample(3600) * sampleRate);
    check(parts.size() == 2 && parts[0].first < Sample(600) * sampleRate && parts[0].first > Sample(590) * sampleRate && parts[0].end > Sample(620) * sampleRate &&
              parts[1].end == Sample(3600) * sampleRate,
          "Neighbouring parts are one, with a little around them and never past the end");
    auto fast = edit;
    fast.clips[0].speed = 200;
    check(partsToClear(fast, "day", Sample(3600) * sampleRate).back().end > Sample(1215) * sampleRate, "At twice the speed it plays twice as much");
    check(partsToClear(edit, "day", Sample(3600) * sampleRate, parts).empty() && partsToClear(cut, "shore", 10 * sampleRate, {{0, 10 * sampleRate}}).empty(),
          "Nothing is listened to twice");
    auto longer = edit;
    longer.clips[0].picture->range.first -= 24;
    longer.clips[0].sound->range.first -= 24;
    check(partsToClear(longer, "day", Sample(3600) * sampleRate, parts).empty(), "A trim stays within what was heard around it");
    longer.clips[0].picture->range.first -= 24 * 60;
    longer.clips[0].sound->range.first -= 24 * 60;
    const auto more = partsToClear(longer, "day", Sample(3600) * sampleRate, parts);
    check(more.size() == 1 && more[0].first < Sample(540) * sampleRate && more[0].end >= Sample(620) * sampleRate, "Only the part with something new is heard, as a whole");
}
void musicLeavesAndReturns() {
    const auto cut = film();
    const auto clear = withSounds(cut, {{"shore", calm}});
    check(clear.clips[0].audioSource().id == "calm shore" && clear.clips[0].source.id == "shore" && clear.clips[2].source.id == "calm shore" && clear.clips[1] == cut.clips[1] &&
              clear.clips[3] == cut.clips[3],
          "Every shot of a recording plays its cleared sound, under the same picture");
    check(withSounds(cut, {{"shore", calm}}, std::set<Id>{"again"}).clips[0] == cut.clips[0], "Or in some shots only");
    auto moved = clear;
    moved.clips[0].mix.gain = .5;
    const Clearing known{{{"calm shore", "shore"}}, {}};
    auto back = withOwnMusic(moved, known, library({shore, lamp, tune, calm}));
    check(back.clips[0].mix.gain == .5 && !back.clips[0].soundSource, "What was changed since stays");
    back.clips[0].mix.gain = 1;
    check(back == cut, "The music of the shots comes back exactly");
    check(withOwnMusic(clear, known, library({calm})) == clear, "Without its recording a shot stays clear");
    auto locked = cut;
    locked.audio[0].locked = true;
    check(withSounds(locked, {{"shore", calm}}).clips[0] == cut.clips[0], "A locked track is not touched");
}
void narrationAndClearingGoTogether() {
    // The shot was narrated, and then its music was taken out.
    const Source both{"calm told shore", Rate(24), 246, true, true};
    const Clearing known{{{"calm told shore", "told shore"}, {"calm shore", "shore"}}, {}};
    const auto behind = recordingsBehind(known, {{"told shore", "shore"}});
    check(behind.at("calm told shore") == "shore" && behind.at("told shore") == "shore" && behind.at("calm shore") == "shore", "Every sound leads back to the recording of its shot");
    auto cut = film();
    playSound(cut.clips[0], both);
    check(withOwnMusic(cut, known, library({shore, told, both})).clips[0].audioSource().id == "told shore", "The narrator stays when the music returns");
}
void aNoteSurvives() {
    const Clearing known{{{"calm shore", "shore"}}, {{"lamp", {{{0, 480000}}, {}}}, {"shore", {{{0, 96000}, {192000, 480000}}, "calm shore"}}}};
    check(readClearing(writeClearing(known)) == known, "What was cleared is remembered with the project");
    check(readClearing({}) == Clearing{} && readClearing("broken") == Clearing{}, "A damaged note never keeps a film from opening");
}
} // namespace
int main() {
    return runTests([] {
        onlyTheShotsAreListenedTo();
        longRecordingsAreClearedWhereTheyAreUsed();
        musicLeavesAndReturns();
        narrationAndClearingGoTogether();
        aNoteSurvives();
    });
}
