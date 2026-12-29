#pragma once
#include "Sequence.hpp"

namespace aureon {
// How a shot arrives. A dip closes a chapter: the last shot fades out and the next fades up.
enum class Join { Cut, Dissolve, Dip };
// A shot's own sound, cut apart from its picture. Without this, every sound starts and stops exactly
// at a picture cut, and separate recordings never feel like one film.
struct ShotSound {
    bool on = true;
    Span room;              // The stretch of the recording that may be heard.
    int lead = 0, tail = 0; // Frames heard before the picture arrives, and after it has left.
    bool slip = false;      // Nothing visible is in sync, so it may slide to reach a lead or a tail.
    double gain = 1;
    std::vector<Span> speech = {}; // Never cut into and never faded.
    std::vector<Span> keep = {};   // An impact or another moment heard at full level.
    std::vector<Span> hush = {};   // Clicks and pops, ducked out.
    int ramp = 2;                  // Frames a hush takes to come and go.
};
// One shot in the order it plays. Ranges count frames of its clip, like the clip's own parts.
struct Beat {
    Clip clip;
    Span picture;
    Join join = Join::Cut;
    int joinFrames = 0;
    int pause = 0; // Black frames held before it.
    ShotSound sound = {};
};
// A sound heard again somewhere else, placed from the start of a beat's picture.
struct Echo {
    Clip clip;
    Span range;
    int beat = 0, offset = 0;
    double gain = 1;
    int fadeIn = 0, fadeOut = 0;
};
struct Montage {
    std::vector<Beat> beats;
    std::vector<Echo> echoes = {};
    int fadeUp = 0, fadeDown = 0;
};
// Pictures run on V1. Sounds alternate between A1 and A2 so neighbours can overlap, and echoes play
// above them. A join that has no spare frames trims its shots to make room.
// Clips come back in the order of the beats, with the echoes last.
std::vector<Clip> layMontage(const Montage&, Rate);
// Frames from a picture to the sound recorded with it, when the two were slid apart.
int soundDrift(const Clip&);
} // namespace aureon
