#pragma once
#include <QByteArray>
#include <QList>
#include <array>

namespace aureon::media {
// Consecutive frames shrunk to a small RGB picture, enough to compare how a subject moves.
constexpr int stripWidth = 96, stripHeight = 54;
using StripFrame = QByteArray;
using Strip = QList<StripFrame>;

struct ChannelMatch {
    double gain = 1, offset = 0;
};
// How a continuation joins the footage before it.
struct Seam {
    int skip = 0;                      // Leading frames that show a moment already seen.
    std::array<ChannelMatch, 3> color; // Red, green and blue corrections for the continuation.
};
Seam motionSeam(const Strip& tail, const Strip& continuation);

enum class GlitchKind { StepBack, Repeat, Flash };
struct Glitch {
    GlitchKind kind;
    int first, count; // The frames that break the motion.
};
QList<Glitch> findGlitches(const Strip& frames);
} // namespace aureon::media
