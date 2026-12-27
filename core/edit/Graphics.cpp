#include "Graphics.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>

namespace aureon {
namespace {
bool shared(const GraphicLayer& layer, Span span) {
    return layer.span.first < span.end && span.first < layer.span.end;
}
} // namespace
int freeGraphicTrack(const std::vector<GraphicLayer>& layers, Span span, int preferred, const Id& omit) {
    for (int track = std::clamp(preferred, 0, graphicTracks - 1); track < graphicTracks; ++track)
        if (std::ranges::none_of(layers, [&](const GraphicLayer& l) {
                return l.track == track && l.id != omit && shared(l, span);
            }))
            return track;
    return graphicTracks - 1;
}
void nameLayers(std::vector<GraphicLayer>& layers) {
    std::set<Id> taken;
    for (const auto& layer : layers)
        taken.insert(layer.id);
    int next = 1;
    for (auto& layer : layers)
        if (layer.id.empty()) {
            while (!taken.insert("g" + std::to_string(next)).second)
                ++next;
            layer.id = "g" + std::to_string(next);
        }
}
void packLayers(std::vector<GraphicLayer>& layers) {
    for (size_t i = 0; i < layers.size(); ++i) {
        int track = 0;
        for (size_t j = 0; j < i; ++j)
            if (shared(layers[j], layers[i].span))
                track = std::max(track, layers[j].track + 1);
        layers[i].track = std::min(track, graphicTracks - 1);
    }
}
std::vector<const GraphicLayer*> drawnLayers(const std::vector<GraphicLayer>& layers) {
    std::vector<const GraphicLayer*> order;
    for (const auto& layer : layers)
        order.push_back(&layer);
    std::ranges::stable_sort(order, {}, &GraphicLayer::track);
    return order;
}
const GraphicLayer* findLayer(const std::vector<GraphicLayer>& layers, const Id& id) {
    const auto it = std::ranges::find(layers, id, &GraphicLayer::id);
    return it == layers.end() ? nullptr : &*it;
}
std::vector<GraphicLayer> splitLayer(std::vector<GraphicLayer> layers, const Id& id, int frame,
                                     const Id& right) {
    const auto it = std::ranges::find(layers, id, &GraphicLayer::id);
    if (it == layers.end())
        throw std::invalid_argument("Select a graphic to split.");
    if (frame <= it->span.first || frame >= it->span.end)
        throw std::invalid_argument("Place the playhead inside the graphic to split it.");
    auto rest = *it;
    rest.id = right;
    rest.skip += frame - it->span.first;
    it->rest += it->span.end - frame;
    rest.span.first = it->span.end = frame;
    layers.insert(std::next(it), rest);
    return layers;
}
LayerClock layerClock(const GraphicLayer& layer, int position) {
    return {layer.skip + position - layer.span.first, layer.skip + layer.span.size() + layer.rest};
}
} // namespace aureon
