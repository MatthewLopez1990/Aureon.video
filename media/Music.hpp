#pragma once
#include "Sound.hpp"

// Taking the music out of a recording and leaving the place it was made in. All sound is interleaved 16-bit
// stereo at 48 kHz.
namespace aureon::media {
// Tells music from everything around it, on this computer. Needs a Mac.
bool canLiftMusic();
QByteArray liftMusic(const QByteArray& pcm, const Work&);
// The same recording as if nobody had played in it. `music` is what liftMusic found, and that always holds some of
// the place too: water and wind sound like held notes to it. So only its notes are taken out, and the place goes on
// underneath them. A recording with no music in it comes back exactly as it was.
QByteArray withoutMusic(const QByteArray& pcm, const QByteArray& music, const Work& = {});
// The best split this computer can make. Both stems together are the recording again.
Stems splitMusic(const QByteArray& pcm, const Work&);
} // namespace aureon::media
