#include "Checks.hpp"
#include "core/edit/Sequence.hpp"
using namespace aureon;

namespace {
void clockTests() {
    check(Rate(48, 2) == Rate(24, 1), "Rates reduce to a rational");
    check(Rate().sampleAt(192) == 384000, "Sample boundary after 192 frames");
    check(Rate().timecode(191) == "00:00:07:23", "Frame number is zero based");
    check(Rate().timecode(86400) == "01:00:00:00", "Hours do not wrap at a minute");
    const Rate ntsc(30000, 1001);
    check(ntsc.sampleAt(102) - ntsc.sampleAt(1) == 161761, "Map absolute boundaries first");
    check(ntsc.sampleAt(30000) == 48048000, "No accumulating fractional frame error");
    for (int position = 1; position <= 108000; ++position) {
        const auto boundary = ntsc.sampleAt(position);
        check(ntsc.frameAt(boundary) == position, "Round trip at a sample boundary");
        check(ntsc.frameAt(boundary - 1) == position - 1, "Hold frame until next sample boundary");
    }
    rejects([] { Rate(0, 1); }, "rate");
    rejects([] { Rate(1, 0); }, "rate");
    rejects([] { Rate(120001, 1); }, "rate");
    rejects([] { Rate().sampleAt(-1); }, "frame");
}

void linkedEdit() {
    const Source source{"original", Rate(), 240, true};
    const Sequence empty("sequence");
    const auto added = applyEdits(empty, Edits{Insert{"clip", source}});
    check(empty.clips.empty() && added.revision == 1 && added.clips.at(0).lead().range == Span{0, 240},
          "Non-destructive import");
    const auto shortened = applyEdits(added, Edits{Trim{"clip", {0, 192}}});
    const Plan pinned = compile(shortened);
    check(pinned.revision == 2 && pinned.frames.size() == 192 && pinned.audioEnd() == 384000,
          "Pinned cut");
    auto offset = applyEdits(shortened, Edits{Trim{"clip", {25, 192}}});
    check(compile(offset).audioStart() == 50000, "Audio follows left trim");
    check(compile(offset).audioSize() == 334000, "Audio follows both edges");
    check(pinned.frames == Span{0, 192}, "New edits leave in-flight plans unchanged");
    auto removed = applyEdits(offset, Edits{Remove{"clip"}});
    check(removed.clips.empty() && removed.revision == 4, "Only the timeline loses its reference");
    rejects([&] { compile(removed); }, "clip");
    auto relinked = applyEdits(offset, Edits{Relink{"clip", Source{"new-link", Rate(), 240, true}}});
    check(relinked.clips.at(0).source.id == "new-link" &&
              relinked.clips.at(0).lead().range == offset.clips.at(0).lead().range,
          "Relink retains edit");
    rejects([&] { applyEdits(offset, Edits{Relink{"clip", Source{"other", Rate(), 199, true}}}); },
            "format");
}

void expandedTracks() {
    const Source source{"film", Rate(), 240, true};
    const auto wide =
        applyEdits(Sequence("cut"), Edits{Place{clipFrom("a", source, {0, 96}, 0, 11, 23)}});
    check(wide.at(11, 0) && wide.get("a").sound->lane == 23, "Place picture on V12 and sound on A24");
    check(wide.visible(11) && wide.audible(23), "New tracks are live by default");
}

void trackManagement() {
    Sequence empty("layout");
    check(empty.trackCount(Lane::Video) == 1 && empty.trackCount(Lane::Audio) == 1, "Starter tracks");
    auto setup = applyEdits(empty, Edits{AddTrack{Lane::Video}, AddTrack{Lane::Audio},
                                         LabelTrack{Lane::Video, 1, "B-roll", 2},
                                         LabelTrack{Lane::Audio, 1, "Dialogue", 3}});
    check(setup.trackCount(Lane::Video) == 2 && setup.trackCount(Lane::Audio) == 2 &&
              setup.length() == 0 && setup.video[1].name == "B-roll" && setup.audio[1].color == 3,
          "Empty tracks persist without placeholder clips");
    const Source rush{"rush", Rate(30000, 1001), 300, true};
    const auto placed = applyEdits(setup, Edits{Place{clipFrom("first", rush, {0, 300}, 0, 1, 1)}});
    check(placed.rate == rush.rate && placed.length() == 300,
          "An empty named track must not force 24 fps");
    const auto cleared = applyEdits(placed, Edits{Remove{"first"}});
    const Source replacement{"other", Rate(25), 250, true};
    const auto later = applyEdits(cleared, Edits{Place{clipFrom("next", replacement, {0, 240})}});
    check(later.rate == rush.rate, "Retain the established clock when rebuilding an emptied cut");
    auto film =
        applyEdits(setup, Edits{Insert{"one", Source{"take", Rate(25), 100, true}}, Move{"one", 0, 1, 1},
                                TrackMix{1, Track{false, false, true, .75}}});
    check(film.audio[1].name == "Dialogue" && film.audio[1].solo && film.rate == Rate(25),
          "Changing a mix or importing preserves track layout and source rate");
    auto shifted = applyEdits(film, Edits{ShiftTrack{Lane::Video, 1, 0}, ShiftTrack{Lane::Audio, 1, 0}});
    check(shifted.at(0, 0) && shifted.get("one").sound->lane == 0 && shifted.video[0].name == "B-roll" &&
              shifted.audio[0].gain == .75 && shifted.audio[0].name == "Dialogue" &&
              shifted.trackCount(Lane::Video) == 2 && shifted.trackCount(Lane::Audio) == 2,
          "Reordering moves media and settings as one unit and keeps empty tracks");
    const auto tight = applyEdits(film, Edits{RemoveTrack{Lane::Audio, 0}});
    check(tight.get("one").sound->lane == 0 && tight.audio[0].name == "Dialogue" &&
              tight.trackCount(Lane::Audio) == 1 && tight.get("one").picture->lane == 1,
          "Closing an empty middle lane does not move linked pictures");
    rejects([&] { applyEdits(film, Edits{RemoveTrack{Lane::Audio, 1}}); }, "empty");
    rejects([&] { applyEdits(empty, Edits{RemoveTrack{Lane::Video, 0}}); }, "one");
    rejects([&] { applyEdits(film, Edits{Lock{Lane::Audio, true, 1}, RemoveTrack{Lane::Audio, 0}}); },
            "locked");
    rejects([&] { applyEdits(film, Edits{Lock{Lane::Video, true, 1}, ShiftTrack{Lane::Video, 0, 1}}); },
            "locked");
    rejects([&] { applyEdits(film, Edits{ShiftTrack{Lane::Video, 0, 16}}); }, "track");
    rejects([&] { applyEdits(film, Edits{LabelTrack{Lane::Audio, -1, "bad", 1}}); }, "track");
    rejects([&] { applyEdits(film, Edits{LabelTrack{Lane::Video, 1, "a\nb", 1}}); }, "track");
    rejects([&] { applyEdits(film, Edits{LabelTrack{Lane::Audio, 0, "FX", 9}}); }, "track");
    auto stack = applyEdits(empty, Edits{Place{clipFrom("wide", rush, {0, 100})},
                                         Place{clipFrom("portrait", replacement, {0, 80}, 0, 1, -1)}});
    auto swapped = applyEdits(stack, Edits{ShiftTrack{Lane::Video, 1, 0}});
    check(swapped.canvasSource() == "rush" && swapped.get("wide").picture->lane == 1,
          "Swapping pictures keeps the delivery canvas");
    auto without = applyEdits(swapped, Edits{Remove{"wide"}});
    check(without.canvasSource() == "other",
          "A removed canvas source never leaves a dangling reference");
    auto full = empty;
    for (auto lane : {Lane::Video, Lane::Audio}) {
        const int capacity = lane == Lane::Video ? videoTracks : audioTracks;
        for (int count = 1; count < capacity; ++count)
            full = applyEdits(full, Edits{AddTrack{lane}});
        check(full.trackCount(lane) == capacity, "Every added lane is available");
        rejects([&] { applyEdits(full, Edits{AddTrack{lane}}); }, "limit");
    }
}

void notesAndMarkers() {
    const auto seq =
        applyEdits(Sequence("chapters"), Edits{Insert{"c", Source{"film", Rate(), 240, true}}});
    const auto notes =
        applyEdits(seq, Edits{AddMarkers{{55, 12, 55, 88}}, NoteMarker{55, {"Lantern", 4}},
                              NoteMarker{88, {"End", 6}}});
    check(notes.markers == std::vector<int>{12, 55, 88} && notes.markerNotes.at(55).name == "Lantern",
          "Merge sound marks and chapter titles in one step");
    const auto again = applyEdits(notes, Edits{AddMarkers{{55, 57}}});
    check(again.markerNotes == notes.markerNotes && again.markers.size() == 4,
          "New beats keep existing notes");
    const auto shorten = applyEdits(again, Edits{CutTime{{{20, 42}}, "take"}});
    check(shorten.markerNotes.at(33).name == "Lantern" && shorten.markerNotes.at(66).color == 6,
          "Transcript removal moves labels with markers");
    auto removed = applyEdits(shorten, Edits{Marker{33, false}});
    check(!removed.markerNotes.contains(33) && removed.markerNotes.contains(66),
          "Removing cue clears just its label");
    auto clear = applyEdits(removed, Edits{NoteMarker{66, {}}});
    check(clear.markerNotes.empty() && clear.markers == removed.markers,
          "Clear the label without losing its cue");
    rejects([&] { applyEdits(seq, Edits{AddMarkers{{241}}}); }, "inside");
    rejects([&] { applyEdits(notes, Edits{NoteMarker{17, {"Missing", 3}}}); }, "marker");
    rejects([&] { applyEdits(notes, Edits{NoteMarker{12, {"A\nB", 2}}}); }, "marker");
    rejects([&] { applyEdits(notes, Edits{NoteMarker{12, {"Title", 7}}}); }, "marker");
}

void validation() {
    const Insert shot{"clip", Source{"asset", Rate(), 240, true}};
    const auto sequence = applyEdits(Sequence("s"), Edits{shot});
    const Trim trim{"clip", {0, 192}};
    rejects([&] { validateBase(sequence, "s", 0); }, "revision");
    rejects([&] { validateBase(sequence, "other", 1); }, "sequence");
    rejects([&] { applyEdits(sequence, Edits{}); }, "empty");
    rejects([&] { applyEdits(sequence, Edits{shot}); }, "occupied");
    rejects([&] { applyEdits(sequence, Edits{Trim{"wrong", {0, 4}}}); }, "selected");
    for (auto span : {Span{0, 241}, Span{0, 0}, Span{-1, 200}, Span{192, 2}})
        rejects([&] { applyEdits(sequence, Edits{Trim{"clip", span}}); }, "bounds");
    for (auto track : {Lane::Video, Lane::Audio}) {
        rejects([&] { applyEdits(sequence, Edits{Lock{track, true}, trim}); }, "locked");
        check(!sequence.video[0].locked && !sequence.audio[0].locked,
              "Reject whole group on lock conflict");
        auto changed = applyEdits(sequence, Edits{Lock{track, true}, Lock{track, false}, trim});
        check(changed.revision == 2 && changed.clips.at(0).lead().range.size() == 192,
              "One revision per group");
    }
    rejects([&] { applyEdits(sequence, Edits{Trim{"clip", {0, 240}}}); }, "unchanged");
    rejects([&] { applyEdits(Sequence("s"), Edits{Insert{"a", Source{"", Rate(), 0, true}}}); },
            "source");
    auto silent = applyEdits(
        Sequence("s"), Edits{Lock{Lane::Audio, true}, Insert{"clip", Source{"s", Rate(), 5, false}}});
    check(!compile(silent).source.hasAudio, "No invented source audio");
}
} // namespace

int main() {
    return runTests([] {
        clockTests();
        linkedEdit();
        validation();
        expandedTracks();
        trackManagement();
        notesAndMarkers();
    });
}
