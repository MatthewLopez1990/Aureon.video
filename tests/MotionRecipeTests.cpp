#include "Checks.hpp"
#include "creative/LocalProvider.hpp"
#include "creative/MotionCut.hpp"
#include "creative/MotionRecipe.hpp"
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

using namespace aureon;
using namespace aureon::creative;
namespace {
void plans() {
    const auto film =
        directMotion("Slow sunrise over the mountains “OPEN” → stormy ocean then neon city \"NIGHT\"");
    check(film.size() == 3 && film[0].scene == "ridge" && film[1].scene == "ocean" &&
              film[2].scene == "city" && film[0].headline == "OPEN" && film[2].headline == "NIGHT",
          "Direction, quoted copy and sequence are editable beats");
    check(film[0].energy < film[1].energy, "Slow and energetic directions differ");
    check(readMotion(motionJson(film)) == film, "A recipe round trips exactly");
    const auto schema = motionSchema();
    check(schema["properties"].toObject().contains("beats") &&
              !schema["additionalProperties"].toBool(true),
          "Writers are confined to a beat list");
    auto uneven = film;
    uneven[0].weight = 1;
    uneven[1].weight = 8;
    uneven[2].weight = 1;
    auto boundaries = motionBoundaries(uneven, 24);
    check(boundaries.size() == 4 && boundaries.front() == 0 && boundaries.back() == 24 &&
              boundaries[1] > 0 && boundaries[2] > boundaries[1] + 10 && boundaries[2] < 24,
          "Weighted pacing owns every frame without empty beats");
    check(directMotion("galaxy")[0].scene == "orbit" &&
              directMotion("Northern lights")[0].scene == "aurora" &&
              directMotion("Silk ribbons")[0].scene == "ribbon",
          "Local art direction recognizes scene vocabulary");
    const auto calm = directMotion("Breakfast by a cleft in the rock");
    check(calm[0].energy == 100 && calm[0].layout == "center",
          "Only complete direction words control the design");
    const auto cues =
        directMotion("Reverse city, lower third, wipe #FCAF77 #0044A0 “NOW THEN” “Ocean Drive” "
                     "then loop orbit with left title and hard cut → ribbon dip to black");
    check(cues.size() == 3 && cues.at(0).scene == "city" && cues.at(0).curve == "reverse" &&
              cues.at(0).layout == "lower" && cues.at(0).join == "wipe" &&
              cues.at(0).accent == "#fcaf77" && cues.at(0).sky == "#0044a0" &&
              cues.at(0).headline == "NOW THEN" && cues.at(0).detail == "Ocean Drive" &&
              cues.at(1).curve == "return" && cues.at(1).layout == "left" && cues.at(1).join == "cut" &&
              cues.at(2).join == "dip",
          "Quoted scene names and the word then in a title do not change the camera directions");
    check(directMotion("").size() == 1 && directMotion("").front().scene == "ridge",
          "A new design always has an editable initial beat");
    rejects([] { directMotion("ridge → ocean → orbit → aurora → city → ribbon → ocean"); }, "six");
    const auto bound = motionSchema(2)["properties"]
                           .toObject()["beats"]
                           .toObject()["items"]
                           .toObject()["properties"]
                           .toObject()["picture"]
                           .toObject();
    check(bound["maximum"] == 2, "Writers can name only attached pictures");
    const auto album = directMotion("Photo sequence", 3);
    check(album.size() == 3 && album[2].picture == 3, "Approved images become separately timed beats");
    rejects([&] { readMotion(motionJson(album), 2); }, "picture");
    rejects([] { readMotion("{}"); }, "beat");
    rejects([] { readMotion("{\"beats\":[]}"); }, "beat");
    rejects([] { readMotion(QByteArray(40000, 'a')); }, "large");
    auto broken = QJsonDocument::fromJson(motionJson(film)).object();
    auto batch = broken["beats"].toArray();
    for (const auto& change : QList<QPair<QString, QJsonValue>>{{"scene", "invalid"},
                                                                {"accent", "red"},
                                                                {"sky", "#abc"},
                                                                {"weight", -1},
                                                                {"weight", 1.5},
                                                                {"energy", 201},
                                                                {"join", "http"},
                                                                {"headline", QString(1000, 'x')},
                                                                {"curve", "no"},
                                                                {"layout", "image"},
                                                                {"exec", "unsafe"}}) {
        auto row = batch.first().toObject();
        row[change.first] = change.second;
        rejects([&] { readMotion(QJsonDocument(QJsonObject{{"beats", QJsonArray{row}}}).toJson()); },
                "beat");
    }
    rejects(
        [&] { readMotion(QJsonDocument(QJsonObject{{"beats", batch}, {"extra", "hidden"}}).toJson()); },
        "beat");
    while (batch.size() <= 6)
        batch.append(batch.first());
    rejects([&] { readMotion(QJsonDocument(QJsonObject{{"beats", batch}}).toJson()); }, "beat");
}
void splitMotion() {
    const auto recipe = directMotion("Ridge → ocean “AT SEA” → neon city");
    const Source base{"base", Rate(30), 30, true}, source{"motion", Rate(), 72, false};
    const auto seq = applyEdits(
        Sequence("base"), Edits{Insert{"open", base}, Marker{30, true}, NoteMarker{30, {"Hold", 5}}});
    const auto whole = shapedClip("part", source, {}, seq.rate, seq.length(), 0, -1);
    const auto split = applyEdits(seq, motionCut(seq, whole, recipe));
    check(split.clips.size() == 4 && split.length() == 120 && split.get("open") == seq.get("open") &&
              split.at(0, 30)->id == "part",
          "An appended motion take leaves existing events in place");
    check(split.at(0, 60)->label == "AT SEA" && split.at(0, 90)->label == "City" &&
              split.markers == std::vector<int>{30, 60, 90} &&
              split.markerNotes.at(30) == MarkerNote{"Hold", 5} &&
              split.markerNotes.at(60).name == "AT SEA",
          "Cue labels follow the 30 fps project clock and preserve an existing cue");
    Shape shape;
    shape.part = {13, 63};
    shape.exposure = .3;
    shape.speed = 150;
    const auto shaped = shapedClip("shaped", source, shape, seq.rate, seq.length(), 0, -1);
    const auto timed = applyEdits(seq, motionCut(seq, shaped, recipe));
    check(timed.length() == shaped.end(), "Unpacking a shaped take preserves the running time");
    for (int t = seq.length(); t < shaped.end(); ++t) {
        const auto* part = timed.at(0, t);
        const auto position = [](const Clip& c, int frame) {
            return c.picture->range.first + frame - c.picture->at;
        };
        const int frame = shaped.frameAt(position(shaped, t), seq.rate);
        check(part && part->frameAt(position(*part, t), seq.rate) == frame &&
                  part->look == shaped.look &&
                  part->label == (frame < 24   ? "Ridge"
                                  : frame < 48 ? "AT SEA"
                                               : "City"),
              "Every displayed source frame, label and look survives speed changes and trimming");
    }
    const auto locked = applyEdits(seq, Edits{Lock{Lane::Video, true}});
    rejects([&] { applyEdits(locked, motionCut(locked, whole, recipe)); }, "locked");
    const auto hidden = applyEdits(seq, Edits{TrackMix{0, Track{false, true}, Lane::Video}});
    rejects([&] { motionCut(hidden, whole, recipe); }, "Show V1");
    const auto withSound = shapedClip("linked", base, {}, seq.rate, seq.length());
    rejects([&] { motionCut(seq, withSound, recipe); }, "silent");
    shape.part = {54, 67};
    const auto last = shapedClip("last", source, shape, seq.rate, seq.length(), 0, -1);
    const auto finalOnly = applyEdits(seq, motionCut(seq, last, recipe));
    check(finalOnly.clips.size() == 2 && finalOnly.get("last").label == "City" &&
              finalOnly.get("last").picture == last.picture && finalOnly.markers == seq.markers,
          "Completely trimmed beats produce no empty events and no phantom cues");
}
void frames() {
    const QSize size(480, 270);
    const auto plan = directMotion("Night city → golden ocean");
    const auto first = motionFrame(plan, {}, 0, 120, 4, size);
    check(first.size() == size && !first.isNull(), "Recipe draws real frames");
    check(motionFrame(plan, {}, 119, 120, 4, size) != first &&
              motionFrame(plan, {}, 0, 120, 4, size) == first,
          "Scrubbing and rendering are deterministic");
    auto labeled = plan;
    labeled[0].headline = "The harbour";
    labeled[0].detail = "Dawn";
    check(motionFrame(labeled, {}, 30, 120, 4, size) != motionFrame(plan, {}, 30, 120, 4, size),
          "Typography renders in the scene");
    auto title = directMotion("Hold still over ocean “TITLE”");
    check(motionFrame(title, {}, 12, 720, 1, size) == motionFrame(title, {}, 360, 720, 1, size),
          "A long hold reveals its full title within half a second");
    const QSize small(240, 135);
    const auto loop = directMotion("Loop ribbons");
    const auto reverse = directMotion("Reverse ribbons");
    const auto forward = directMotion("Ribbons");
    check(motionFrame(loop, {}, 0, 49, 2, small) == motionFrame(loop, {}, 48, 49, 2, small) &&
              motionFrame(loop, {}, 24, 49, 2, small) == motionFrame(forward, {}, 48, 49, 2, small) &&
              motionFrame(reverse, {}, 0, 49, 2, small) == motionFrame(forward, {}, 48, 49, 2, small) &&
              motionFrame(reverse, {}, 48, 49, 2, small) == motionFrame(forward, {}, 0, 49, 2, small),
          "A returning camera closes the loop and reverse swaps the two end frames");
    auto photo = directMotion("Orbit", 1);
    QImage red(260, 360, QImage::Format_RGB32);
    red.fill(Qt::red);
    check(motionFrame(photo, {red}, 24, 48, 7, size).pixelColor(240, 135).red() > 230,
          "Approved visual reaches the shot");
    rejects([&] { motionFrame(photo, {}, 5, 48, 7, size); }, "missing");
    QImage clear(100, 100, QImage::Format_ARGB32);
    clear.fill(Qt::transparent);
    check(motionFrame(photo, {clear}, 15, 48, 7, size) ==
              motionFrame(directMotion("Orbit"), {}, 15, 48, 7, size),
          "Transparent reference areas reveal the scene with no box or plate");
    for (const auto& join : {"dissolve", "wipe", "dip"}) {
        auto cut = plan;
        cut[1].join = "cut";
        auto transition = cut;
        transition[1].join = join;
        check(motionFrame(transition, {}, 61, 120, 9, size) != motionFrame(cut, {}, 61, 120, 9, size),
              "Transition bridges beats");
    }
    rejects([&] { motionFrame(plan, {}, 120, 120, 1, size); }, "frame");
}
void produce() {
    QTemporaryDir temp;
    auto project = Project::create(temp.filePath("Motion.aureon"), "Motion");
    media::Engine engine(temp.filePath("cache"));
    Book book;
    book.setAspectRatio("9:16");
    const auto shot = book.saveShot({}, "City", "Sunrise over the city", 1);
    auto request = providers::motion(book.shot(shot), "local.canvas", 8, book.aspectRatio);
    check(!providers::route(request.route).remote() && providers::quote(request) == 0 &&
              providers::explain(request).isEmpty(),
          "Motion video works in free-only mode");
    auto seal = providers::digest(request);
    request.model = QString::fromUtf8(motionJson(directMotion("Aurora “NORTHERN”")));
    check(providers::digest(request) != seal, "Changing the recipe invalidates approval");
    providers::Jobs ledger;
    const auto id = ledger.approve(request, providers::digest(request), 0);
    ledger.begin(id);
    ledger.running(id);
    auto job = ledger.at(id);
    auto result = localResult({project->folder(), job}, engine, {});
    check(result.take && !result.take->sound && !result.take->sample && result.take->frames == 24,
          "Real local take is ready for the ordinary review and edit workflow");
    const auto movie = takePath(project->folder(), result.take->digest, result.take->suffix);
    const auto info = engine.inspect(movie);
    check(info.width == 720 && info.height == 1280 && !info.hasAudio,
          "Vertical H.264 take at project shape");
    auto again = materialize(project->folder(), *result.take, engine, {});
    check(again.preview->frame(1) != again.preview->frame(21), "Encoded take moves");
    job.request.model = "{}";
    rejects([&] { localResult({project->folder(), job}, engine, {}); }, "Review");
    check(!providers::explain(job.request).isEmpty(), "Malformed recipe never enters the queue");
    media::Work cancelled;
    cancelled.cancel();
    rejects([&] { localResult({project->folder(), ledger.at(id)}, engine, cancelled); }, "cancel");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    return runTests([] {
        plans();
        splitMotion();
        frames();
        produce();
    });
}
