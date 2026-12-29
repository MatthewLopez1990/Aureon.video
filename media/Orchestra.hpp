#pragma once
#include "Engine.hpp"

// An orchestra inside the app, so music needs no service and no license. The players were recorded for
// VSCO 2: Community Edition by Versilian Studios; scripts/make-orchestra.py packs them.
namespace aureon::media {
struct Tone {
    double at = 0, length = 1; // Seconds. Struck strings ring on after it.
    double pitch = 60;         // MIDI note; 60 is middle C.
    double loud = .5;          // From 0 to 1.
};
struct Player {
    QString instrument;
    std::vector<Tone> tones;
    double level = 1, pan = 0; // Pan from -1 to 1.
};
struct InstrumentInfo {
    QString id, about;
    int low, high; // The pitches it plays well.
};
const std::vector<InstrumentInfo>& instruments();
// Interleaved 16-bit stereo at 48 kHz, exactly this long, in a concert hall. `room` runs from a dry
// studio at 0 to a cathedral at 1.
QByteArray perform(const std::vector<Player>&, double seconds, double room, const Work& = {});
} // namespace aureon::media
