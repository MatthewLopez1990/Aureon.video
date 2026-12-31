#pragma once
#include <memory>
#include <vector>

// The trained model behind liftMusic, DBS-TIGER. scripts/make-music-ear.py builds it.
namespace aureon::media {
struct MusicEar {
    static constexpr int rate = 44100, window = 2048, stride = 512, length = 6 * rate;
    static constexpr int bins = window / 2 + 1, frames = 1 + length / stride;
    using Page = std::vector<float>; // Real, then imaginary, then bin by bin, each through time.
    virtual ~MusicEar() = default;
    // Six seconds of one channel, and the music in them.
    virtual void hear(const Page& sound, Page& music) = 0;
};
bool musicEarInstalled();
std::unique_ptr<MusicEar> openMusicEar();
} // namespace aureon::media
