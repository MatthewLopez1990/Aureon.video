#include "Checks.hpp"
#include "creative/CutPlan.hpp"
#include "creative/EditRequest.hpp"
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtEndian>
#include <cmath>

using namespace aureon;
using namespace aureon::creative;
namespace {
media::PreviewPtr fixture(int frames, const std::function<QImage(int)>& image) {
    auto preview = std::make_shared<media::Preview>();
    preview->virtualFrames = frames;
    preview->renderFrame = image;
    return preview;
}
QImage steady(int f) {
    QImage image(100, 60, QImage::Format_RGB32);
    image.fill(QColor(95 + f % 32, 130, 160));
    return image;
}
void repeatedAngles() {
    // Eight takes split into three adjacent jump cuts each. No discarded
    // material between the edits can be assumed usable or sent to a model.
    Sequence seq("rushes");
    seq.rate = Rate(30);
    media::PreviewMap previews;
    int at = 0;
    for (int i = 0; i < 8; ++i) {
        const auto id = "camera" + std::to_string(i);
        Source source{id, seq.rate, 300, false};
        previews[id] = fixture(300, steady);
        for (auto range : {Span{3, 94}, Span{113, 183}, Span{214, 285}}) {
            seq.clips.push_back(clipFrom(std::to_string(at), source, range, at));
            at += range.size();
        }
    }
    auto material = inspectCut(seq, previews, {});
    CutList selections;
    for (int i = 0; i < 24; ++i)
        selections.push_back({i, material.shots[i].usable});
    auto result = finishCut(material, selections, Pace::Story, 0);
    check(result.size() == 8, "Collapse repetitive same-angle groups to one coherent select per take");
    for (int i = 0; i < 8; ++i)
        check(result[i].clip / 3 == i, "Keep the story in the requested order");
    auto tight = finishCut(material, selections, Pace::Highlights, 12);
    int length = 0;
    for (const auto& cut : tight) {
        length += cut.range.size();
        check(cut.range.size() >= 12 && cut.range.first >= 0 &&
                  cut.range.end <= material.shots[cut.clip].clip.picture->range.size(),
              "No flash frames or reading into discarded footage");
    }
    check(length == 360 && tight.front().clip / 3 == 0 && tight.back().clip / 3 == 7,
          "Reach the target duration without losing the opening or payoff");
    auto brief = finishCut(material, selections, Pace::Story, 2);
    check(brief.size() >= 2 && brief.front().clip / 3 == 0 && brief.back().clip / 3 == 7,
          "A short runtime reduces the number of shots before resorting to flashes");
    auto sheets = editSheets(material, {}, true, {});
    check(sheets.size() == 3 && !QImage::fromData(sheets.first()).isNull(),
          "Large plans use readable pages");
}
void actionCuts() {
    Sequence seq("fast");
    auto source = Source{"take", Rate(), 240, false};
    seq.clips.push_back(clipFrom("first", source, {0, 240}));
    auto preview = fixture(240, [](int f) {
        auto image = steady(f);
        image.fill(f < 85 ? Qt::red : f < 167 ? Qt::green : Qt::blue);
        return image;
    });
    auto material = inspectCut(seq, {{"take", preview}}, {});
    CutList thirds{{0, {0, 71}}, {0, {89, 150}}, {0, {170, 230}}};
    check(finishCut(material, thirds, Pace::Story, 0).size() == 3,
          "Respect scene changes in an imported movie");
    material.shots[0].singleTake = true;
    check(finishCut(material, thirds, Pace::Story, 0).size() == 1,
          "Fast movement is not a new angle in a known continuous take");
    CutList contiguous{{0, {0, 80}}, {0, {80, 140}}, {0, {140, 240}}};
    check(finishCut(material, contiguous, Pace::Story, 0).front().range == Span{0, 240},
          "Merge continuous selections without skipping frames");
}
void trimHandles() {
    Sequence seq("handles");
    auto source = Source{"move", Rate(), 240, false};
    seq.clips.push_back(clipFrom("first", source, {0, 240}));
    auto preview = fixture(240, [](int f) {
        auto image = steady(f);
        if (f < 32 || f >= 214)
            image.fill(Qt::black);
        return image;
    });
    auto material = inspectCut(seq, {{"move", preview}}, {});
    check(material.shots.front().usable == Span{32, 214},
          "Trim dark leaders and tails at real frame boundaries");
    auto result = finishCut(material, {{0, {0, 240}}, {0, {10, 80}}, {0, {135, 136}}}, Pace::Story, 0);
    check(result.size() == 1 && result.front().range == Span{32, 214},
          "No duplicated footage or single-frame flashes");
    auto shorter = finishCut(material, result, Pace::Story, 3);
    check(shorter.size() == 1 && shorter.front().range.size() == 72 &&
              shorter.front().range.first >= 32 && shorter.front().range.end <= 214,
          "A hard runtime never extends picks into a blank handle");
    media::Work cancelled;
    cancelled.cancel();
    rejects([&] { inspectCut(seq, {{"move", preview}}, cancelled); }, "ancel");
}
void validateReplies() {
    Sequence seq("simple");
    seq.clips.push_back(clipFrom("first", {"c", Rate(), 120, false}, {0, 120}));
    auto material = inspectCut(seq, {{"c", fixture(120, steady)}}, {});
    auto result = parseCut(
        R"({"cuts":[{"clip":1,"first":12,"length":75,"volume":90,"title":"Daybreak","logo":false}]})",
        material, false);
    check(result.size() == 1 && result.front().range == Span{12, 87}, "Resolve exact select offsets");
    auto polish = reviewCut(R"({"edits":[{"take":1,"head":5,"tail":7}]})", result);
    check(polish.front().range == Span{17, 80} && polish.front().volume == 90 &&
              polish.front().title == "Daybreak",
          "Review can only trim the approved selection");
    rejects([&] { reviewCut(R"({"edits":[{"take":1,"head":-1,"tail":0}]})", result); }, "head");
    rejects([&] { reviewCut(R"({"edits":[{"take":1,"head":30,"tail":45}]})", result); }, "tail");
    rejects(
        [&] {
            reviewCut(R"({"edits":[{"take":1,"head":0,"tail":0},{"take":1,"head":0,"tail":0}]})",
                      result);
        },
        "repeat");
    rejects(
        [&] {
            parseCut(
                R"({"cuts":[{"clip":1,"first":110,"length":30,"volume":90,"title":"","logo":false}]})",
                material, false);
        },
        "length");
    rejects(
        [&] {
            parseCut(R"({"cuts":[{"clip":1,"first":0,"length":30,"volume":90,"title":"","logo":true}]})",
                     material, false);
        },
        "graphic");
}
void quietEdges() {
    Sequence seq("linked");
    seq.clips.push_back(clipFrom("first", {"speech", Rate(), 200, true}, {10, 190}));
    auto preview = std::make_shared<media::Preview>();
    preview->virtualFrames = 200;
    preview->renderFrame = steady;
    preview->pcm = QByteArray(200 * 2000 * 4, char(32));
    for (int f : {42, 127})
        std::fill_n(preview->pcm.data() + (f * 2000 - 1000) * 4, 2000 * 4, 0);
    auto material = inspectCut(seq, {{"speech", preview}}, {});
    auto cut = finishCut(material, {{0, {30, 120}}}, Pace::Dialogue, 0);
    check(cut.size() == 1 && cut.front().range == Span{32, 117},
          "Align dialogue edits to nearby local pauses using the real source offset");
}
void wholeWords() {
    Sequence seq("interview");
    const Source person{"person", Rate(), 480, true};
    seq.clips.push_back(clipFrom("answer", person, {24, 264}));
    seq.clips.push_back(clipFrom("more", person, {300, 420}, 240));
    const auto second = [](double at) { return Sample(at * 48000); };
    // Heard at frames 24–48, 48–72 and 120–144 of the first clip, and 12–36 of the other.
    const Speech speech{{"person",
                         {{second(2), second(3), "Hold"},
                          {second(3), second(4), "on."},
                          {second(6), second(7), "Goodbye."},
                          {second(13), second(14), "Later."}}}};
    auto material = inspectCut(seq, {{"person", fixture(480, steady)}}, {});
    hear(material, seq, speech);
    check(material.shots[0].words.size() == 3 && material.shots[1].words.size() == 1 &&
              material.shots[1].words[0].frames == Span{12, 36},
          "Each clip knows only what it says");
    check(QJsonDocument(spokenRows(material, {}, 5000)).toJson(QJsonDocument::Compact) ==
              R"([[[24,72,"Hold on."],[120,144,"Goodbye."]],[[12,36,"Later."]]])",
          "Phrases use the same offsets as the cuts");
    check(QJsonDocument(spokenRows(material, {{0, {100, 200}}}, 5000)).toJson(QJsonDocument::Compact) ==
              R"([[[20,44,"Goodbye."]]])",
          "A select counts from its own first frame");
    const auto tight = spokenRows(material, {}, 48);
    check(QJsonDocument(tight).toJson(QJsonDocument::Compact).size() <= 48 && tight.size() == 2 &&
              tight[0].toArray().size() == 1 && tight[1].toArray().size() == 1,
          "A long conversation is shortened evenly, never past what a writer accepts");
    check(finishCut(material, {{0, {30, 138}}}, Pace::Story, 0).front().range == Span{24, 144},
          "An edit just inside a word keeps the whole word");
    check(finishCut(material, {{0, {66, 126}}}, Pace::Story, 0).front().range == Span{72, 120},
          "An edit that only catches the edge of a word leaves it out");
    const auto brief = finishCut(material, {{0, {30, 78}}}, Pace::Story, 2).front().range;
    check(brief.size() <= 48 && brief.first == 48, "Whole words never push a cut past its maximum");
    const auto pair =
        finishCut(material, {{0, {20, 58}}, {1, {40, 100}}, {0, {62, 118}}}, Pace::Story, 0);
    for (size_t i = 0; i < pair.size(); ++i)
        for (size_t j = i + 1; j < pair.size(); ++j)
            check(pair[i].clip != pair[j].clip || pair[i].range.end <= pair[j].range.first ||
                      pair[j].range.end <= pair[i].range.first,
                  "Saving a word never repeats footage");
}
void continuityAndSweetener() {
    Sequence seq("sweet");
    const Source s1{"s1", Rate(), 96, true}, s2{"s2", Rate(), 96, true};
    seq.clips.push_back(clipFrom("c1", s1, {0, 96}, 0));
    seq.clips.push_back(clipFrom("c2", s2, {0, 96}, 96));

    // Steady sine wave in s1; loud first half + soft tail drop-off in s2.
    auto makeTone = [](int frames, auto ampAt) {
        auto p = std::make_shared<media::Preview>();
        p->virtualFrames = frames;
        p->renderFrame = steady;
        const int total = frames * 2000;
        p->pcm.resize(total * 4);
        for (int i = 0; i < total; ++i) {
            const double a = ampAt(double(i) / 48000.0);
            const auto v = qint16(std::lround(a * 32767.0 * std::sin(2.0 * 3.1415926535 * 440.0 * i / 48000.0)));
            qToLittleEndian(v, p->pcm.data() + i * 4);
            qToLittleEndian(v, p->pcm.data() + i * 4 + 2);
        }
        return p;
    };
    auto p1 = makeTone(96, [](double) { return 0.25; });
    auto p2 = makeTone(96, [](double t) { return t < 2.0 ? 0.35 : 0.08; });
    p1->renderFrame = [](int) {
        QImage img(48, 32, QImage::Format_RGB32);
        img.fill(QColor(80, 90, 120));
        return img;
    };
    p2->renderFrame = [](int) {
        QImage img(48, 32, QImage::Format_RGB32);
        img.fill(QColor(190, 165, 130));
        return img;
    };
    media::PreviewMap sources{{"s1", p1}, {"s2", p2}};

    const auto audio = analyzeAudio(seq, sources, {});
    check(audio.size() == 2 && !audio[0].hasDropOff && audio[1].hasDropOff && audio[1].dropOffDb > 4.5,
          "analyzeAudio detects intra-clip soft tail drop-off");
    check(audio[0].harshEnd && audio[1].harshStart, "analyzeAudio detects abrupt unfaded cut edges");

    const auto visuals = analyzeVisuals(seq, sources, {});
    check(visuals.size() == 2 && visuals[1].luma > visuals[0].luma + 40.0,
          "analyzeVisuals measures clip brightness and warmth");
    const auto colorEdits = matchSequenceColor(seq, sources, {});
    check(colorEdits.size() == 2, "matchSequenceColor adjusts both V1 clips toward median");
    const auto matched = applyEdits(seq, colorEdits);
    check(matched.get("c1").look.exposure > 0 && matched.get("c2").look.exposure < 0 &&
              matched.get("c1").look.warmth > 0 && matched.get("c2").look.warmth < 0,
          "matchSequenceColor brings dark/cool and bright/warm clips closer");

    const auto schema = sweetenerSchema();
    const auto ops = schema["properties"].toObject()["steps"].toObject()["items"].toObject()["properties"]
                         .toObject()["op"].toObject()["enum"].toArray();
    check(ops.size() == editOperations().size(), "sweetenerSchema exposes every edit operation");
    const auto instr = sweetenerInstructions("Warm narrative");
    check(instr.contains("level_audio") && instr.contains("crossfade") &&
              instr.contains("match_color") && instr.contains("motion_key") &&
              instr.contains("graphics track (graphic)") && instr.contains("remove_graphic"),
          "sweetenerInstructions documents full polishing toolkit");
    check(Pace::Sweetener != Pace::Story, "Pace::Sweetener enum value exists");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    return runTests([] {
        repeatedAngles();
        actionCuts();
        trimHandles();
        validateReplies();
        quietEdges();
        wholeWords();
        continuityAndSweetener();
    });
}
