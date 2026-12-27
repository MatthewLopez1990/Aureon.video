#include "MotionCut.hpp"
#include "media/Codec.hpp"
#include <algorithm>

namespace aureon::creative {
namespace {
std::string cueName(const MotionBeat& beat) {
    auto title = beat.headline.simplified();
    if (title.isEmpty()) {
        title = beat.scene;
        if (!title.isEmpty())
            title[0] = title[0].toUpper();
    }
    return title.toStdString();
}
} // namespace

Edits motionCut(const Sequence& sequence, const Clip& take, const MotionRecipe& recipe) {
    media::ensure(take.picture && !take.sound && take.picture->lane == 0,
                  "Choose a silent Motion Studio take.");
    media::ensure(sequence.visible(0), "Show V1 before inserting the scenes.");
    const auto boundaries = motionBoundaries(recipe, take.source.frames);
    const auto rate = sequence.rateFor(take.source);
    const auto& part = *take.picture;
    Edits edits;
    int first = part.range.first;
    for (int i = 0; i < recipe.size() && first < part.range.end; ++i) {
        // Use the same source-frame mapping as playback. A fast retime or a trim may skip
        // an entire beat, so rounding each beat's duration independently would drift.
        int end = first;
        while (end < part.range.end && take.frameAt(end, rate) < boundaries[i + 1])
            ++end;
        if (first == end)
            continue;
        auto scene = take;
        if (!edits.empty())
            scene.id += "-scene-" + std::to_string(i + 1);
        const int at = part.at + first - part.range.first;
        scene.picture = Part{{first, end}, at, 0};
        scene.label = cueName(recipe[i]);
        edits.emplace_back(Place{scene});
        if (!std::ranges::binary_search(sequence.markers, at)) {
            edits.emplace_back(Marker{at, true});
            edits.emplace_back(NoteMarker{at, {scene.label, i + 1}});
        }
        first = end;
    }
    media::ensure(!edits.empty() && first == part.range.end, "Check the visible range of this take.");
    return edits;
}
} // namespace aureon::creative
