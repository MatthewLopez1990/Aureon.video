#include "Checks.hpp"
#include "core/edit/Graphics.hpp"
#include "storage/Graph.hpp"

using namespace aureon;
namespace {
GraphicLayer scene(Span span, int track = 0, Id id = {}) {
    GraphicLayer layer;
    layer.span = span;
    layer.kind = GraphicLayer::Scene;
    layer.content = "{}";
    layer.x = layer.y = .5;
    layer.width = 1;
    layer.track = track;
    layer.id = std::move(id);
    return layer;
}
Sequence cut() {
    Sequence seq("cut");
    seq.clips.push_back(clipFrom("a", {"film", Rate(24), 240, false}, {0, 240}, 0, 0, -1));
    return seq;
}
void tracks() {
    const auto seq = applyEdits(cut(), Edits{SetLayers{{scene({0, 48}), scene({24, 72}, 1)}}});
    check(!seq.layers[0].id.empty() && !seq.layers[1].id.empty() && seq.layers[0].id != seq.layers[1].id,
          "Every graphic can be named, so it can be picked and moved on its own");
    check(freeGraphicTrack(seq.layers, {48, 60}) == 0 && freeGraphicTrack(seq.layers, {24, 60}) == 2 &&
              freeGraphicTrack(seq.layers, {0, 24}, 1) == 1 &&
              freeGraphicTrack(seq.layers, {0, 48}, 0, seq.layers[0].id) == 0,
          "A graphic lands on the first track with room, from the wanted one up");
    auto low = seq.layers;
    std::swap(low[0], low[1]);
    check(drawnLayers(low)[0]->track == 0 && drawnLayers(low)[1]->track == 1, "Upper tracks cover lower ones");
    rejects([] { applyEdits(cut(), Edits{SetLayers{{scene({0, 9}, graphicTracks)}}}); }, "Only real tracks");
    rejects([] { applyEdits(cut(), Edits{SetLayers{{scene({0, 9}, 0, "x"), scene({9, 12}, 0, "x")}}}); },
            "One name per graphic");
    auto big = scene({0, 24});
    big.width = 2;
    applyEdits(cut(), Edits{SetLayers{{big}}});
}
void splitting() {
    const auto before = applyEdits(cut(), Edits{SetLayers{{scene({10, 50}, 0, "one")}}}).layers;
    const auto after = splitLayer(before, "one", 30, "two");
    check(after.size() == 2 && after[0].span == Span{10, 30} && after[1].span == Span{30, 50} &&
              after[1].id == "two",
          "Split where the playhead is");
    check(after[0].rest == 20 && after[1].skip == 20 && layerClock(after[0], 29).at == 19 &&
              layerClock(after[1], 30).at == 20 && layerClock(after[1], 30).length == 40,
          "Both halves keep playing the same animation");
    rejects([&] { splitLayer(before, "one", 10, "two"); }, "inside the graphic");
    rejects([&] { splitLayer(before, "gone", 30, "two"); }, "Select a graphic");
}
void saving() {
    const Library library{{"film", {{"film", Rate(24), 240, false}, "", "", "", Origin::Link, 640, 360, ""}}};
    const sql::Database db(":memory:", SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE);
    db.exec("CREATE TABLE graphs(state INTEGER PRIMARY KEY, data TEXT)");
    auto seq = cut();
    auto layer = scene({5, 40}, 2, "g7");
    layer.skip = 3;
    layer.rest = 4;
    seq.layers = {layer};
    sql::writeGraph(db, 1, seq);
    Sequence read("cut");
    check(sql::readGraph(db, 1, read, library) && read.layers == seq.layers,
          "A graphic comes back exactly as it was saved");
    // Films made before graphics had tracks.
    db.exec(R"(UPDATE graphs SET data=json_set(data,'$.rate[4][1]',json('[
        [0,30,0,"SGk=",0.5,0.8,0.45,0.1,16777215,0,0.2,0.8,0.08],
        [10,40,1,"",0.5,0.8,0.45,0.1,16777215,0,0.2,0.8,0.08],
        [50,60,1,"",0.5,0.8,0.45,0.1,16777215,0,0.2,0.8,0.08]]')))");
    Sequence before("cut");
    sql::readGraph(db, 1, before, library);
    check(before.layers.size() == 3 && before.layers[0].content == "Hi" && before.layers[0].track == 0 &&
              before.layers[1].track == 1 && before.layers[2].track == 0 && !before.layers[2].id.empty(),
          "Older graphics settle on tracks that keep their order");
}
} // namespace
int main() {
    return runTests([] {
        tracks();
        splitting();
        saving();
    });
}
