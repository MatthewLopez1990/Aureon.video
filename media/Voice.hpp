#pragma once
#include "Engine.hpp"

// Working with a voice and the place it was recorded in. All sound is interleaved 16-bit stereo at 48 kHz.
namespace aureon::media {
struct Moment {
    Sample first = 0, end = 0;
    Sample size() const { return end - first; }
    bool operator==(const Moment&) const = default;
};
// The middle pitch of a voice in Hz, or 0 when nobody speaks.
double pitchOf(const QByteArray& pcm);
// Tells a voice from everything around it, on this computer. Needs a Mac.
bool canLiftVoices();
QByteArray liftVoice(const QByteArray& pcm, const Work&);
// A line with the breaths and endings that run past it, but never outside `limit`. `voice` is what liftVoice found.
Moment wholeLine(const QByteArray& voice, Moment line, Moment limit);
// The same recording as if nobody had spoken in these moments. `voice` is what liftVoice found in it. Where
// the voice covered the place, its own steady sound goes on.
QByteArray withoutVoice(const QByteArray& pcm, const QByteArray& voice, const std::vector<Moment>& lines,
                        const Work& = {});
} // namespace aureon::media
