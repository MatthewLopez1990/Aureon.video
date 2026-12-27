#include "Checks.hpp"
#include "creative/Handoff.hpp"
#include "storage/Project.hpp"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QTemporaryDir>

using namespace aureon;
using creative::handoff;
namespace {
const Rate film(24), ntsc(30000, 1001);

MediaFile footage(const std::string& id, const std::string& name, Rate rate = film,
                  const std::string& timecode = {}, const std::string& average = {}) {
    const auto fps = std::to_string(rate.numerator()) + "/" + std::to_string(rate.denominator());
    const auto tag = timecode.empty() ? "" : R"(,"tags":{"timecode":")" + timecode + "\"}";
    return {{id, rate, 240, true},
            std::string(64, 'a'),
            name,
            "/Volumes/Private/" + name,
            Origin::Link,
            1920,
            1080,
            R"({"streams":[{"index":0,"codec_type":"video","codec_name":"h264","width":1920,)"
            R"("height":1080,"time_base":"1/24000","start_pts":0,"duration":"8","r_frame_rate":")" +
                fps + R"(","avg_frame_rate":")" + (average.empty() ? fps : average) + "\"" + tag +
                "}]}"};
}
ProjectView project(Sequence cut, const std::vector<MediaFile>& files) {
    ProjectView view{"project", "Harbour", std::move(cut), {}, false, false, false, {}, {}};
    for (const auto& file : files)
        view.library.emplace(file.source.id, file);
    view.sequences = {{view.sequence.id, "Main cut"}};
    return view;
}
Sequence empty(Rate rate = film) {
    Sequence cut("cut");
    cut.rate = rate;
    return cut;
}
Clip named(Clip clip, const std::string& label) {
    clip.label = label;
    return clip;
}
QStringList lines(const QByteArray& file) {
    return QString::fromUtf8(file).split("\r\n", Qt::SkipEmptyParts);
}
// The value under a heading, for a table without quoted commas.
QString cell(const QByteArray& file, int row, const QString& column) {
    auto all = lines(file);
    check(row < all.size(), "Missing row for " + column.toStdString());
    all[0].remove(QChar(0xfeff));
    const auto at = all[0].split(',').indexOf(column);
    check(at >= 0, "Missing cell " + column.toStdString());
    return all[row].split(',').at(at);
}
bool has(const QByteArray& file, const char* words) {
    return file.contains(words);
}

ProjectView dissolving() {
    const auto a = footage("a", "Ashore Wide.mov", film, "01:00:00:00"), b = footage("b", "boat.mov");
    return project(
        applyEdits(empty(), Edits{Place{clipFrom("one", a.source, {24, 72}, 24)},
                                  Place{clipFrom("two", b.source, {12, 60}, 72)}, Dissolve{"two", 12}}),
        {a, b});
}
void conform() {
    const auto edl = handoff(dissolving(), "edl");
    const auto rows = lines(edl);
    check(rows.size() > 8, "Every event is written");
    check(rows[0] == "TITLE: Harbour - Main cut" && rows[1] == "FCM: NON-DROP FRAME", "EDL header");
    check(rows[2] == "001  BL       V     C        00:00:00:00 00:00:01:00 01:00:00:00 01:00:01:00",
          "Black before the first shot is an event");
    check(rows[3] == "002  ASHOREWI V     C        01:00:01:00 01:00:02:18 01:00:01:00 01:00:02:18",
          "Source times include the timecode in the file, and the shot stops where the dissolve starts");
    check(rows[4] == "* FROM CLIP NAME: Ashore Wide.mov", "The file name travels");
    check(rows[5] == "003  ASHOREWI V     C        01:00:02:18 01:00:02:18 01:00:02:18 01:00:02:18" &&
              rows[6] == "003  BOAT     V     D    012 00:00:00:06 00:00:02:12 01:00:02:18 01:00:05:00",
          "A dissolve centered on the cut starts early on both sides");
    check(rows[7] == "* FROM CLIP NAME: Ashore Wide.mov" && rows[8] == "* TO CLIP NAME: boat.mov",
          "Both sides of a dissolve are named");
    check(has(edl, "* NOT INCLUDED: 2 sound events"), "The file says what stayed behind");
    check(!has(edl, "/Volumes") && !has(edl, "HOLDS"), "No private path and no false warning");
}
void conformLimits() {
    const auto a = footage("a", "a.mov");
    auto cut = applyEdits(empty(), Edits{Place{clipFrom("one", a.source, {0, 48})}});
    const auto refuse = [](const ProjectView& view, const char* reason) {
        rejects([&] { handoff(view, "edl"); }, reason);
    };
    refuse(project(applyEdits(cut, Edits{Retime{"one", 50}}), {a}), "speed");
    const auto fast = footage("fast", "fast.mov", Rate(60));
    refuse(project(applyEdits(cut, Edits{Place{clipFrom("x", fast.source, {0, 48}, 48)}}), {a, fast}),
           "frame rate");
    refuse(
        project(applyEdits(empty(Rate(60)), Edits{Place{clipFrom("x", fast.source, {0, 48})}}), {fast}),
        "60");
    const auto phone = footage("p", "phone.mov", film, {}, "2399/100");
    refuse(project(applyEdits(empty(), Edits{Place{clipFrom("x", phone.source, {0, 48})}}), {phone}),
           "variable");
    const auto drop = footage("d", "drop.mov", ntsc, "01:00:00;00");
    refuse(project(applyEdits(empty(ntsc), Edits{Place{clipFrom("x", drop.source, {0, 48})}}), {drop}),
           "drop-frame");
    const auto odd = footage("o", "odd.mov", film, "01:00:00:24");
    refuse(project(applyEdits(empty(), Edits{Place{clipFrom("x", odd.source, {0, 48})}}), {odd}),
           "timecode");
    auto unreadable = a;
    unreadable.streamInfo = "{}";
    refuse(project(cut, {unreadable}), "details");
    refuse(project(cut, {}), "details");
    refuse(project(applyEdits(empty(), Edits{Place{clipFrom("x", a.source, {0, 48}, 0, 1)}}), {a}),
           "V1");
    Track hidden;
    hidden.muted = true;
    refuse(project(applyEdits(cut, Edits{TrackMix{0, hidden, Lane::Video}}), {a}), "hidden");
    Edits many;
    for (int i = 0; i < 1000; ++i)
        many.push_back(Place{clipFrom("c" + std::to_string(i), a.source, {0, 2}, i * 2, 0, -1)});
    refuse(project(applyEdits(empty(), many), {a}), "999");
    many.pop_back();
    check(has(handoff(project(applyEdits(empty(), many), {a}), "edl"), "\r\n999  A        V     C"),
          "The longest list a CMX3600 file can hold");
}
void conformDetails() {
    // Timecode past midnight starts again at zero. 23.976 counts 24 frames to the second.
    const Rate slow(24000, 1001);
    const auto late = footage("l", "../late.mov\r\n004  EVIL", slow, "23:59:59:00");
    auto cut = applyEdits(empty(slow), Edits{Place{clipFrom("x", late.source, {0, 48})}});
    auto edl = handoff(project(cut, {late}), "edl");
    check(has(edl, "23:59:59:00 00:00:01:00 01:00:00:00 01:00:02:00"), "Midnight");
    check(has(edl, "* FROM CLIP NAME: late.mov 004 EVIL\r\n") && !has(edl, "\n004"),
          "A name cannot add a line or a folder");

    // Two files whose names start alike stay apart, and a dissolve past the footage is flagged.
    auto a = footage("a", "Interview 1.mov"), b = footage("b", "Interview 2.mov"),
         c = footage("c", "雨.mov");
    b.origin = Origin::Copy;
    b.locator = "Media/" + std::string(64, 'b') + ".mov";
    cut =
        applyEdits(empty(), Edits{Place{clipFrom("1", a.source, {192, 240}, 0)},
                                  Place{named(clipFrom("2", b.source, {0, 48}, 48), "Answer")},
                                  Place{clipFrom("3", c.source, {0, 48}, 96, 0, -1)},
                                  Place{clipFrom("4", c.source, {0, 48}, 0, 1, -1)}, Dissolve{"2", 12}});
    edl = handoff(project(cut, {a, b, c}), "edl");
    check(has(edl, "INTERVIE V") && has(edl, "INTERVI2 V") && has(edl, "REEL     V"), "Reel names");
    check(has(edl, "HOLDS THE LAST FRAME"), "The outgoing shot has nothing left for the dissolve");
    check(has(edl, "* COMMENT: Answer") && has(edl, ("* PROJECT FILE: " + b.locator).c_str()),
          "Label and stored file");
    check(has(edl, "1 picture clip above V1"), "Upper tracks are counted");

    // A dissolve that takes the whole first shot leaves no event of its own behind.
    cut = applyEdits(empty(), Edits{Place{clipFrom("1", a.source, {0, 6}, 0)},
                                    Place{clipFrom("2", b.source, {20, 60}, 6)}, Dissolve{"2", 12}});
    const auto rows = lines(handoff(project(cut, {a, b}), "edl"));
    check(rows.size() > 3 &&
              rows[2] ==
                  "001  INTERVIE V     C        00:00:00:00 00:00:00:00 01:00:00:00 01:00:00:00" &&
              rows[3] == "001  INTERVI2 V     D    012 00:00:00:14 00:00:02:12 01:00:00:00 01:00:01:22",
          "The first event is the dissolve");
}
void clipList() {
    auto a = footage("a", "=cmd.mov"), b = footage("b", "b.mov", ntsc);
    auto cut =
        applyEdits(empty(), Edits{Place{named(clipFrom("one", a.source, {24, 72}, 24), "=SUM(1)")},
                                  Place{clipFrom("two", b.source, {48, 96}, 72)}, Dissolve{"two", 12}});
    Mix mix;
    mix.gain = .5;
    mix.pan = -.25;
    mix.fadeIn = 6;
    Track quiet;
    quiet.muted = true;
    cut = applyEdits(cut, Edits{AdjustSound{"one", mix}, TrackMix{0, quiet}});
    auto csv = handoff(project(cut, {a, b}), "clips");
    check(csv.startsWith("\xef\xbb\xbf"
                         "Event,"),
          "Spreadsheets read the text as UTF-8");
    check(lines(csv).size() == 5, "Every picture and sound event");
    check(cell(csv, 1, "Kind") == "Picture" && cell(csv, 2, "Kind") == "Sound" &&
              cell(csv, 1, "Track") == "V1" && cell(csv, 2, "Track") == "A1",
          "Picture first, then its sound");
    check(cell(csv, 1, "Live") == "Yes" && cell(csv, 2, "Live") == "No", "A muted track is marked");
    check(cell(csv, 1, "Clip") == "'=SUM(1)" && cell(csv, 1, "File") == "'=cmd.mov",
          "A name cannot become a formula");
    check(cell(csv, 1, "Starts") == "00:00:01:00" && cell(csv, 1, "Ends") == "00:00:03:00" &&
              cell(csv, 1, "Start seconds") == "1.000" && cell(csv, 1, "Frames") == "48",
          "Program time");
    check(cell(csv, 2, "Level dB") == "-6.0" && cell(csv, 2, "Pan") == "-0.25" &&
              cell(csv, 2, "Fade in") == "6",
          "Sound settings stay numbers");
    // 48 frames at 24 fps is two seconds: 59.94 frames of 29.97 footage.
    check(cell(csv, 3, "Source in frame") == "59" && cell(csv, 3, "Source out frame") == "119" &&
              cell(csv, 3, "Source fps") == "29.97" && cell(csv, 3, "Source in seconds") == "1.969",
          "Source frames count on the file's own clock");
    check(cell(csv, 3, "Transition") == "Dissolve 12 frames; 6 before the cut", "Transition");
    check(cell(csv, 4, "Source in seconds") == "2.000" && cell(csv, 4, "Source in frame").isEmpty(),
          "Sound has time, not frames");

    cut = applyEdits(cut, Edits{Retime{"two", 200}});
    csv = handoff(project(cut, {a, b}), "clips");
    check(cell(csv, 3, "Speed %") == "200" && cell(csv, 4, "Source in seconds") == "2.000" &&
              cell(csv, 4, "Frames") == "24" && cell(csv, 4, "Source out seconds") == "4.000",
          "Retimed clips point at the footage they use");
    mix.gain = 0;
    cut = applyEdits(cut, Edits{AdjustSound{"one", mix}});
    check(cell(handoff(project(cut, {a, b}), "clips"), 2, "Level dB") == "-inf", "Silence");

    a.name = "one, \"two\".mov";
    csv = handoff(project(cut, {a, b}), "clips");
    check(has(csv, "\"one, \"\"two\"\".mov\""), "Commas and quotes are quoted");
}
void cues() {
    const auto a = footage("a", "a.mov"), b = footage("b", "b.mov");
    auto cut =
        applyEdits(empty(), Edits{Place{named(clipFrom("one", a.source, {0, 48}), "Low")},
                                  Place{named(clipFrom("two", b.source, {0, 24}, 0, 1, -1), "High")},
                                  Marker{0, true}, Marker{30, true}, Marker{48, true}});
    const auto csv = handoff(project(cut, {a, b}), "markers");
    check(lines(csv).size() == 4 && cell(csv, 2, "Cue") == "2" &&
              cell(csv, 2, "Timecode") == "00:00:01:06" && cell(csv, 2, "Seconds") == "1.250" &&
              cell(csv, 2, "Frame") == "30",
          "Cue times");
    check(cell(csv, 1, "Picture") == "High" && cell(csv, 1, "Track") == "V2" &&
              cell(csv, 2, "Picture") == "Low" && cell(csv, 3, "Picture").isEmpty(),
          "Each cue names the picture on top");
    const auto labelled = applyEdits(cut, Edits{NoteMarker{30, {"Check <light>", 4}}});
    const auto sheet = handoff(project(labelled, {a, b}), "markers");
    check(cell(sheet, 2, "Name") == "Check <light>" && cell(sheet, 2, "Color") == "Violet",
          "Marker titles and labels reach the cue sheet");
    check(has(handoff(project(labelled, {a, b}), "review"), "Check &lt;light&gt;"),
          "Escape marker text on the review page");
    cut.markers.clear();
    rejects([&] { handoff(project(cut, {a, b}), "markers"); }, "marker");
}
void chapters() {
    auto a = footage("a", "a.mov");
    a.source.frames = 24 * 1200;
    const auto cut =
        applyEdits(empty(), Edits{Place{named(clipFrom("one", a.source, {0, 480}), "The\nharbour")},
                                  Place{clipFrom("two", a.source, {0, 24 * 700}, 480)},
                                  Marker{240, true}, Marker{490, true}, Marker{24 * 720, true}});
    check(handoff(project(cut, {a}), "chapters") == "0:00 The harbour\n0:10 Chapter 2\n0:20 Chapter 3\n",
          "Chapters start at zero, use each label once and leave out a marker at the end");
    const auto namedCut = applyEdits(
        cut, Edits{Marker{0, true}, NoteMarker{0, {"Start here", 2}}, NoteMarker{240, {"Arrival", 1}}});
    check(handoff(project(namedCut, {a}), "chapters").startsWith("0:00 Start here\n0:10 Arrival\n"),
          "Chapter titles override the clip name, including a marker at zero");
    const auto refuse = [&](std::vector<int> markers, const char* reason) {
        auto next = cut;
        next.markers = std::move(markers);
        rejects([&] { handoff(project(next, {a}), "chapters"); }, reason);
    };
    refuse({}, "three");
    refuse({480}, "three");
    refuse({0, 480}, "three");
    refuse({239, 480}, "0:09");
    refuse({240, 24 * 720 - 216}, "11:51");
    auto edge = cut;
    edge.markers = {240, 24 * 720 - 240};
    check(has(handoff(project(edge, {a}), "chapters"), "\n11:50 "), "Ten seconds is enough at the end");

    // 30 seconds of 29.97 footage end just after frame 899.
    auto n = footage("n", "n.mov", ntsc);
    n.source.frames = 30 * 1300;
    auto timed = applyEdits(empty(ntsc), Edits{Place{clipFrom("one", n.source, {0, 30 * 1300})}});
    timed.markers = {899, 900 * 2};
    check(handoff(project(timed, {n}), "chapters") == "0:00 Chapter 1\n0:29 Chapter 2\n1:00 Chapter 3\n",
          "Real time, not frame counting");
    timed = applyEdits(timed, Edits{Place{clipFrom("2", n.source, {0, 30 * 800}, 30 * 1300)}});
    check(timed.length() == 30 * 2100, "A cut of 35 minutes");
}
void mediaList() {
    auto a = footage("a", "a.mov", film, "10:00:00:00"), b = footage("b", "/Users/me/b.mov");
    b.origin = Origin::Copy;
    b.locator = "Media/" + std::string(64, 'a') + ".mov";
    MediaFile song{{"s", Rate(), 48, true, true},
                   std::string(64, 'c'),
                   "song.wav",
                   "/Users/me/song.wav",
                   Origin::Link,
                   0,
                   0,
                   "{}"};
    auto cut = applyEdits(empty(), Edits{Place{clipFrom("one", a.source, {0, 48}, 0, 0, -1)},
                                         Place{clipFrom("two", song.source, {0, 48})}});
    const auto csv = handoff(project(cut, {a, b, song}), "media");
    check(lines(csv).size() == 4 && !has(csv, "/Users") && !has(csv, "/Volumes"), "Every file, no path");
    check(cell(csv, 1, "Used") == "Yes" && cell(csv, 1, "Start timecode") == "10:00:00:00" &&
              cell(csv, 1, "Stored as") == "Linked original" && cell(csv, 1, "Project file").isEmpty(),
          "A linked original");
    check(cell(csv, 2, "File") == "b.mov" && cell(csv, 2, "Used") == "No" &&
              cell(csv, 2, "Project file") == QString::fromStdString(b.locator),
          "A copy names its place in the project");
    check(cell(csv, 3, "Kind") == "Sound" && cell(csv, 3, "Frames").isEmpty() &&
              cell(csv, 3, "Seconds") == "2.000",
          "A sound file has a length and no frames");
}
void review() {
    auto view = dissolving();
    view.name = "<script>alert(1)</script>";
    view.library.at("b").name = "b\" onload=\"x&.mov";
    view.sequence.markers = {30};
    GraphicLayer title;
    title.id = "title";
    title.span = {0, 24};
    title.content = "Harbour <b>lights</b>";
    view.sequence.layers = {title};
    const auto html = handoff(view, "review");
    check(html.startsWith("<!doctype html>") && html.trimmed().endsWith("</html>"), "A whole page");
    check(!has(html, "<script") && !has(html, "onload=\"") && !has(html, "<b>lights"),
          "Names are escaped");
    check(has(html, "&lt;script&gt;alert(1)") && has(html, "Harbour &lt;b&gt;lights"),
          "and still readable");
    check(has(html, "default-src 'none'") && !has(html, "http:") && !has(html, "https:") &&
              !has(html, "src=") && !has(html, "/Volumes"),
          "The page loads nothing and names no private folder");
    check(has(html, "00:00:01:06") && has(html, "Ashore Wide.mov") && has(html, "00:00:05:00") &&
              has(html, "24 fps"),
          "Cues, files, length and rate");
    check(has(html, "left:20.0000%;width:40.0000%"), "The map is to scale");
    check(handoff(view, "review") == html, "The same cut makes the same file");
    view.sequence.markers.clear();
    check(!has(handoff(view, "review"), "<h2>Markers"), "Empty parts are left out");
}
// A timeline as another program reads it.
struct Interchange {
    explicit Interchange(const ProjectView& view) : bytes(handoff(view, "otio")) {
        root = QJsonDocument::fromJson(bytes).object();
        check(root["OTIO_SCHEMA"] == "Timeline.1" && stack()["OTIO_SCHEMA"] == "Stack.1", "A timeline");
    }
    QJsonObject stack() const { return root["tracks"].toObject(); }
    QJsonObject track(const QString& lane) const {
        for (const auto& value : stack()["children"].toArray())
            if (own(value.toObject())["track"] == lane)
                return value.toObject();
        check(false, "Missing track " + lane.toStdString());
        return {};
    }
    QJsonObject item(const QString& lane, int index) const {
        return track(lane)["children"].toArray().at(index).toObject();
    }
    // The kinds on a track, in order.
    QString shape(const QString& lane) const {
        QStringList kinds;
        for (const auto& value : track(lane)["children"].toArray())
            kinds << value.toObject()["OTIO_SCHEMA"].toString().section('.', 0, 0);
        return kinds.join(' ');
    }
    static QJsonObject own(const QJsonObject& object) {
        return object["metadata"].toObject()["aureon"].toObject();
    }
    static QJsonObject media(const QJsonObject& clip) {
        return clip["media_references"]
            .toObject()[clip["active_media_reference_key"].toString()]
            .toObject();
    }
    bool warns(const QString& words) const {
        for (const auto& value : own(root)["warnings"].toArray())
            if (value.toString().contains(words))
                return true;
        return false;
    }
    QByteArray bytes;
    QJsonObject root;
};
bool at(const QJsonValue& value, double time, Rate rate = film) {
    const auto object = value.toObject();
    return object["OTIO_SCHEMA"] == "RationalTime.1" &&
           std::abs(object["value"].toDouble() - time) < 1e-6 && object["rate"].toDouble() == rate.fps();
}
bool covers(const QJsonValue& value, double first, double size, Rate rate = film) {
    const auto object = value.toObject();
    return object["OTIO_SCHEMA"] == "TimeRange.1" && at(object["start_time"], first, rate) &&
           at(object["duration"], size, rate);
}
bool joins(const QJsonObject& value, int before, int after) {
    return value["OTIO_SCHEMA"] == "Transition.1" && value["transition_type"] == "SMPTE_Dissolve" &&
           at(value["in_offset"], before) && at(value["out_offset"], after);
}
void interchange() {
    auto view = dissolving();
    view.sequence.markers = {0, 30, 40};
    view.sequence.markerNotes[40] = {"Music\nin", 3};
    view.sequence.video[0].name = "Main\nstory";
    const Interchange file(view);
    check(file.root["name"] == "Harbour - Main cut" && at(file.root["global_start_time"], 0),
          "The name, and a program that starts at zero");
    check(file.stack()["children"].toArray().size() == 2, "Picture and sound are separate tracks");
    const auto picture = file.stack()["children"].toArray().at(0).toObject();
    check(picture["OTIO_SCHEMA"] == "Track.1" && picture["kind"] == "Video" &&
              picture["name"] == "Main story" && picture["enabled"] == true,
          "Picture comes first and keeps its name on one line");
    check(file.track("A1")["kind"] == "Audio" && file.track("A1")["name"] == "A1", "Unnamed tracks");
    for (const auto* lane : {"V1", "A1"}) {
        check(file.shape(lane) == "Gap Clip Transition Clip", "Black, then two shots with a dissolve");
        check(covers(file.item(lane, 0)["source_range"], 0, 24), "The gap has a length");
        check(covers(file.item(lane, 1)["source_range"], 86424, 48),
              "A trim counts from the timecode in the file");
        check(joins(file.item(lane, 2), 6, 6), "Transition offsets on both sides of the cut");
        check(covers(file.item(lane, 3)["source_range"], 12, 48),
              "Trims stop at the cut, not the dissolve");
    }
    const auto shot = file.item("V1", 1), media = Interchange::media(shot);
    check(shot["OTIO_SCHEMA"] == "Clip.2" && shot["name"] == "Ashore Wide", "A clip by its label");
    check(media["OTIO_SCHEMA"] == "ExternalReference.1" && media["name"] == "Ashore Wide.mov" &&
              media["target_url"] == "Ashore%20Wide.mov" && covers(media["available_range"], 86400, 240),
          "A linked file by name, its length and its first timecode");
    check(Interchange::own(shot)["link"] == Interchange::own(file.item("A1", 1))["link"] &&
              Interchange::own(shot)["link"] == "one",
          "Picture and its sound share a link");
    const auto markers = file.stack()["markers"].toArray();
    check(markers.size() == 3 && markers[1].toObject()["OTIO_SCHEMA"] == "Marker.2" &&
              markers[1].toObject()["name"] == "Marker 2" &&
              covers(markers[1].toObject()["marked_range"], 30, 0),
          "Markers sit on the program clock");
    check(markers[1].toObject()["color"] == "YELLOW" && markers[2].toObject()["name"] == "Music in" &&
              markers[2].toObject()["color"] == "PINK",
          "A marker keeps its own name and color");
    check(!has(file.bytes, "/Volumes") && !has(file.bytes, "Private"), "No private path");
    check(Interchange::own(file.root)["warnings"].toArray().isEmpty(), "Nothing was left out");
    check(handoff(view, "otio") == file.bytes, "The same cut makes the same file");
}
void interchangeTiming() {
    // 29.97 footage from 01:00:00;00 in a 23.976 cut, with the sound trimmed on its own.
    const Rate slow(24000, 1001);
    const auto a = footage("a", "a.mov", ntsc, "01:00:00;00"), b = footage("b", "b.mov", slow);
    auto cut = applyEdits(empty(slow), Edits{Place{clipFrom("one", a.source, {24, 72})},
                                             Place{clipFrom("two", b.source, {24, 72}, 48)}});
    cut.rate = slow; // A new cut follows its first file.
    cut.clips[1].speed = 150;
    cut.clips[1].soundSpeed = 50;
    cut.clips[1].sound = Part{{10, 40}, 60, 1};
    const Interchange file(project(cut, {a, b}));
    check(at(file.root["global_start_time"], 0, slow) &&
              Interchange::own(file.root)["frame_rate"] == "24000/1001",
          "The exact rate of the cut");
    const auto one = file.item("V1", 0), two = file.item("V1", 1), sound = file.item("A2", 1);
    check(covers(Interchange::media(one)["available_range"], 107892, 240, ntsc),
          "Drop-frame timecode is counted in real frames");
    check(covers(one["source_range"], 107892 * .8 + 24, 48, slow), "Trims keep the cut’s whole frames");
    const auto warp = two["effects"].toArray().at(0).toObject();
    check(one["effects"].toArray().isEmpty() && warp["OTIO_SCHEMA"] == "LinearTimeWarp.1" &&
              warp["effect_name"] == "LinearTimeWarp" && warp["time_scalar"].toDouble() == 1.5,
          "A speed change");
    check(covers(two["source_range"], 36, 48, slow),
          "A retimed clip starts at its place in the file and lasts as long as in the cut");
    check(file.shape("A2") == "Gap Clip" && covers(file.item("A2", 0)["source_range"], 0, 60, slow) &&
              covers(sound["source_range"], 5, 30, slow) &&
              sound["effects"].toArray().at(0).toObject()["time_scalar"].toDouble() == .5,
          "Sound has its own place, trim and speed");

    // Drop-frame counting skips two labels a minute, except each tenth.
    const auto start = [&](const std::string& code, Rate rate) {
        const auto f = footage("f", "f.mov", rate, code);
        const Interchange one(
            project(applyEdits(empty(rate), Edits{Place{clipFrom("x", f.source, {0, 48})}}), {f}));
        return Interchange::media(one.item("V1", 0))["available_range"]
            .toObject()["start_time"]
            .toObject()["value"]
            .toDouble();
    };
    check(start("00:01:00;02", ntsc) == 1800 && start("00:10:00;00", ntsc) == 17982 &&
              start("00:01:00;04", Rate(60000, 1001)) == 3600 && start("00:01:00:02", ntsc) == 1802 &&
              start("00:01:00;02", film) == 1442 && start("00:01:00;02", slow) == 1442 &&
              start("00:01:00;02", Rate(30)) == 1802,
          "Drop-frame and non-drop starts");
}
void interchangeFades() {
    const auto a = footage("a", "a.mov");
    auto cut = applyEdits(empty(), Edits{Place{clipFrom("one", a.source, {24, 72})},
                                         Place{clipFrom("two", a.source, {100, 148}, 72)},
                                         Place{clipFrom("three", a.source, {24, 72}, 120)}});
    for (auto& clip : cut.clips) {
        clip.look.fadeIn = clip.mix.fadeIn = 10;
        clip.look.fadeOut = clip.mix.fadeOut = 8;
    }
    const Interchange file(project(cut, {a}));
    for (const auto* lane : {"V1", "A1"}) {
        check(file.shape(lane) == "Transition Clip Transition Gap Transition Clip Clip Transition",
              "A fade that meets empty track is a transition");
        check(joins(file.item(lane, 0), 0, 10) && joins(file.item(lane, 2), 8, 0) &&
                  joins(file.item(lane, 4), 0, 10) && joins(file.item(lane, 7), 8, 0),
              "It stays inside its own clip");
        const auto two = Interchange::own(file.item(lane, 5));
        check(two["fade_in"].toInt() == 10 && two["fade_out"].toInt() == 8, "Fades in frames");
    }
    check(file.warns("2 picture clips: a fade") && file.warns("2 sound clips: a fade"),
          "A fade that meets another clip is reported");

    // A fade and a dissolve cannot share frames.
    cut = applyEdits(empty(),
                     Edits{Place{clipFrom("one", a.source, {24, 44})},
                           Place{clipFrom("two", a.source, {100, 148}, 20)}, Dissolve{"two", 20}});
    cut.clips[0].look.fadeIn = 10;
    check(Interchange(project(cut, {a})).shape("V1") == "Transition Clip Transition Clip",
          "They just fit");
    cut.clips[0].look.fadeIn = 11;
    const Interchange tight(project(cut, {a}));
    check(tight.shape("V1") == "Clip Transition Clip" && tight.warns("1 picture clip: a fade"),
          "The dissolve wins");
    cut.clips[0].look.fadeIn = 0;
    cut.clips[1].look.fadeOut = 38;
    check(Interchange(project(cut, {a})).shape("V1") == "Clip Transition Clip Transition",
          "They just fit");
    cut.clips[1].look.fadeOut = 39;
    check(Interchange(project(cut, {a})).shape("V1") == "Clip Transition Clip", "The dissolve wins");
}
void interchangeJoins() {
    // Whole files have no spare sound to overlap, and the outgoing picture has no more frames.
    const auto a = footage("a", "a.mov"), b = footage("b", "b.mov");
    auto cut = applyEdits(empty(), Edits{Place{clipFrom("one", a.source, {0, 240})},
                                         Place{clipFrom("two", b.source, {0, 240}, 240)}});
    cut.clips[1].mix.crossfade = 12;
    const Interchange butt(project(cut, {a, b}));
    check(butt.shape("A1") == "Clip Clip" && butt.warns("fades out and in"),
          "Two fades at a cut are not called a crossfade");
    check(Interchange::own(butt.item("A1", 1))["crossfade"].toInt() == 12, "The length is kept");
    cut.clips[1].mix.crossfade = 0;
    cut.clips[1].dissolve = 12;
    const Interchange held(project(cut, {a, b}));
    check(joins(held.item("V1", 1), 0, 12) && held.warns("holds the last frame"),
          "A dissolve past the footage is reported");

    // The dissolve pulls sound across tracks. No single track can hold that crossfade.
    cut = dissolving().sequence;
    cut.clips[1].sound->lane = 1;
    const Interchange apart(project(cut, {a, b}));
    check(apart.shape("V1") == "Gap Clip Transition Clip" && apart.shape("A1") == "Gap Clip" &&
              apart.shape("A2") == "Gap Clip" && apart.warns("two tracks"),
          "A crossfade between tracks is reported");
    cut = applyEdits(cut, Edits{Place{clipFrom("bed", a.source, {0, 24}, 48, -1, 1)}});
    const Interchange beside(project(cut, {a, b}));
    check(beside.shape("A2") == "Gap Clip Clip" && beside.warns("two tracks"),
          "Another sound that ends at the cut is not faded instead");
}
void interchangeMedia() {
    auto a = footage("a", "take.mov"), b = footage("b", "TAKE.mov"), c = footage("c", "雨 #1.mov"),
         d = footage("d", "phone.mov", film, {}, "2399/100"),
         e = footage("e", "odd.mov", film, "99:00:00:00"), f = footage("f", "old.mov"),
         g = footage("g", "gone.mov");
    c.origin = Origin::Copy;
    c.locator = "Media/" + std::string(64, 'c') + ".mov";
    f.streamInfo = "{}";
    Edits edits;
    int start = 0;
    for (const auto* file : {&a, &b, &c, &d, &e, &f, &g})
        edits.push_back(Place{clipFrom(file->source.id, file->source, {0, 24}, 24 * start++)});
    const Interchange file(project(applyEdits(empty(), edits), {a, b, c, d, e, f}));
    const auto media = [&](int index) { return Interchange::media(file.item("V1", index)); };
    check(media(0)["OTIO_SCHEMA"] == "MissingReference.1" && media(0)["name"] == "take.mov" &&
              !media(0).contains("target_url") && file.warns("2 files: another file has the same name"),
          "Two files with one name are never mixed up");
    check(media(2)["target_url"] == QString::fromStdString(c.locator) && media(2)["name"] == "雨 #1.mov",
          "A copy by its place in the project");
    const auto facts = Interchange::own(media(2));
    check(facts["sha256"] == QString::fromStdString(c.digest) && facts["stored_as"] == "Project copy" &&
              facts["width"].toInt() == 1920 && facts["frame_rate"] == "24/1",
          "Enough to find the right file");
    check(file.warns("1 file: the frame rate varies") && file.warns("1 file: the start timecode") &&
              file.warns("1 file: its stored details"),
          "Files to check");
    check(covers(media(4)["available_range"], 0, 240), "An unreadable timecode starts at zero");
    check(media(6)["OTIO_SCHEMA"] == "MissingReference.1" && media(6)["name"] == "Missing file" &&
              covers(media(6)["available_range"], 0, 240) && file.warns("1 file: missing"),
          "A missing file still has a length");
}
void interchangeLimits() {
    const auto a = footage("a", "a.mov");
    auto cut = applyEdits(empty(), Edits{Place{named(clipFrom("one", a.source, {0, 48}), "=SUM(1)")}});
    cut.clips[0].look.exposure = 1;
    cut.clips[0].mix.gain = .5;
    cut.clips[0].mix.pan = -.25;
    cut.video[1].name = "Titles";
    cut.video[1].muted = true;
    cut.audio[0].gain = .8;
    cut.audio[0].muted = true;
    GraphicLayer title;
    title.id = "title";
    title.span = {0, 24};
    cut.layers = {title};
    cut.captions.on = cut.limiter = true;
    cut.frame.width = 9;
    cut.frame.height = 16;
    const Interchange file(project(cut, {a}));
    check(file.item("V1", 0)["name"] == "=SUM(1)", "Names are data here");
    check(file.track("V2")["children"].toArray().isEmpty() && file.track("V2")["enabled"] == false &&
              file.track("V1")["enabled"] == true && file.track("A1")["enabled"] == false,
          "Empty tracks stay, and tracks that are off say so");
    const auto sound = Interchange::own(file.item("A1", 0));
    check(sound["gain"].toDouble() == .5 && sound["pan"].toDouble() == -.25 &&
              Interchange::own(file.track("A1"))["gain"].toDouble() == .8,
          "Levels are listed");
    for (const auto* words : {"1 picture clip: color", "1 sound clip: level", "1 sound track: level",
                              "2 tracks: off", "1 graphic", "Captions", "frame shape", "limiter"})
        check(file.warns(words), words);
    cut.audio[0] = {};
    cut.audio[0].solo = true;
    cut.audio[2].name = "Music";
    const Interchange solo(project(cut, {a}));
    check(solo.track("A1")["enabled"] == true && solo.track("A3")["enabled"] == false,
          "Solo turns the other tracks off");
}
void saved() {
    // The same through a real project on disk, closed and opened again.
    QTemporaryDir temp;
    const auto a = footage("a", "a.mov");
    QString folder;
    {
        auto created = Project::create(temp.path() + "/Saved.aureon", "Saved");
        created->dispatch(created->read().command(Edits{Insert{"one", a.source}}, a));
        created->dispatch(created->read().command(Edits{Marker{24, true}}));
        folder = created->folder();
    }
    const auto view = Project::open(folder)->read();
    check(has(handoff(view, "edl"), "00:00:00:00 00:00:10:00 01:00:00:00 01:00:10:00"), "EDL");
    check(cell(handoff(view, "markers"), 1, "Timecode") == "00:00:01:00", "Markers");
    check(has(handoff(view, "review"), "Saved"), "Review");
    check(Interchange(view).shape("V1") == "Clip", "Timeline");
}
void refusals() {
    const auto a = footage("a", "a.mov");
    for (const auto* format : {"edl", "clips", "markers", "chapters", "media", "review", "otio"})
        rejects([&] { handoff(project(empty(), {a}), format); }, "Add a clip");
    rejects([&] { handoff(dissolving(), "xml"); }, "format");
}
// One cut with everything a timeline can hold, for other readers to check.
ProjectView crowded() {
    const Rate slow(24000, 1001);
    const auto a = footage("a", "Wide #1.mov", ntsc, "01:00:00;00"),
               b = footage("b", "Close 雨.mov", slow), c = footage("c", "close 雨.mov", slow);
    auto cut = applyEdits(
        empty(slow), Edits{Place{clipFrom("one", a.source, {24, 72}, 12)},
                           Place{clipFrom("two", b.source, {48, 96}, 60)}, Dissolve{"two", 11},
                           Place{clipFrom("three", c.source, {10, 58}, 120, 2, 3)}, Marker{33, true}});
    cut.markerNotes[33] = {"Check \"eyeline\"", 5};
    cut.clips[0].look.fadeIn = cut.clips[0].mix.fadeIn = 8;
    cut.rate = slow; // A new cut follows its first file.
    cut.clips[1].speed = 150;
    cut.clips[1].soundSpeed = 50;
    cut.clips[1].sound = Part{{10, 40}, 70, 1};
    cut.clips[2].look.fadeOut = 9;
    cut.clips[2].mix.gain = .5;
    cut.video[1].name = "Titles";
    cut.audio[1].name = "Dialogue \"clean\"";
    cut.audio[3].muted = true;
    return project(cut, {a, b, c});
}
void samples(const QString& folder) {
    auto view = dissolving();
    view.sequence.markers = {0, 30, 96};
    view.sequence.clips[0].label = "Harbour, \"dawn\"";
    GraphicLayer title;
    title.id = "title";
    title.span = {0, 24};
    title.content = "Harbour <lights>";
    view.sequence.layers = {title};
    const auto save = [&](const QString& name, const ProjectView& cut, const QString& format) {
        QFile file(folder + "/" + name);
        const auto bytes = handoff(cut, format);
        check(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "Write a sample");
    };
    for (const auto* name :
         {"edl.edl", "clips.csv", "markers.csv", "media.csv", "review.html", "otio.otio"})
        save(name, view, QString(name).section('.', 0, 0));
    save("crowded.otio", crowded(), "otio");
}
} // namespace
int main(int argc, char** argv) {
    // Each part runs on its own, so one run shows every problem.
    int failed = 0;
    for (auto* part : {conform, conformLimits, conformDetails, clipList, cues, chapters, mediaList,
                       review, interchange, interchangeTiming, interchangeFades, interchangeJoins,
                       interchangeMedia, interchangeLimits, saved, refusals})
        failed += runTests(part);
    // An optional folder receives one of each file, to open in other programs.
    if (argc > 1)
        failed += runTests([&] { samples(QString::fromLocal8Bit(argv[1])); });
    return failed;
}
