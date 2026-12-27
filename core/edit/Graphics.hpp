#pragma once
#include "Sequence.hpp"

// Graphics live on their own tracks above the picture. Track 0 is the lowest.
namespace aureon {
// The lowest track, from the preferred one up, where nothing else is shown during this time.
// The top track takes what does not fit anywhere.
int freeGraphicTrack(const std::vector<GraphicLayer>&, Span, int preferred = 0, const Id& omit = {});
// Every graphic gets a name of its own.
void nameLayers(std::vector<GraphicLayer>&);
// Spread overlapping graphics over tracks without changing which one covers which.
void packLayers(std::vector<GraphicLayer>&);
// Lowest first.
std::vector<const GraphicLayer*> drawnLayers(const std::vector<GraphicLayer>&);
const GraphicLayer* findLayer(const std::vector<GraphicLayer>&, const Id&);
std::vector<GraphicLayer> splitLayer(std::vector<GraphicLayer>, const Id&, int frame, const Id& right);
// Where an animation is at a frame of the film, in frames. Halves of a split share one animation.
struct LayerClock {
    int at = 0, length = 0;
};
LayerClock layerClock(const GraphicLayer&, int position);
} // namespace aureon
