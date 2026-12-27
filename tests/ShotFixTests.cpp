#include "Checks.hpp"
#include "creative/ShotFix.hpp"
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>

using namespace aureon;
using namespace aureon::creative;
using media::Glitch;
using media::GlitchKind;
namespace {
Clip shot(Source source, Span range, int at = 100, int speed = 100) {
    auto clip = clipFrom("shot", std::move(source), range, at);
    clip.speed = speed;
    return clip;
}
// Every frame on the timeline must show the same picture after the source is swapped.
void sameFrames(const Clip& clip, Rate project) {
    const auto footage = footageOf(clip, project);
    Source copy = clip.source;
    copy.id = "copy";
    copy.frames = footage.written.size();
    copy.hasAudio = false;
    const auto fixed = withPicture(clip, copy, footage);
    check(fixed.picture->range.size() == clip.picture->range.size() &&
              fixed.picture->at == clip.picture->at && fixed.id == clip.id,
          "A repaired clip stays where it was");
    for (int i = 0; i < clip.picture->range.size(); ++i) {
        const int before = clip.frameAt(clip.picture->range.first + i, project);
        const int after = fixed.frameAt(fixed.picture->range.first + i, project);
        check(footage.written.first + after == before, "Every frame shows the same moment");
        check(before >= footage.shown.first && before < footage.shown.end, "Shown frames are known");
    }
    if (clip.sound)
        check(fixed.sound == clip.sound && fixed.audioSource() == clip.audioSource() &&
                  fixed.effectiveAudioSpeed() == clip.effectiveAudioSpeed(),
              "The sound is untouched");
    auto seq = applyEdits(Sequence("cut"), Edits{Place{clip}});
    seq = applyEdits(seq, Edits{Replace{fixed}});
    check(seq.get("shot") == fixed, "The timeline accepts the repaired clip");
}
void mapping() {
    const Rate film(24), video(30000, 1001), ntsc(24000, 1001);
    sameFrames(shot({"a", film, 168, true}, {10, 130}), film);
    sameFrames(shot({"a", film, 200000, true}, {90000, 90120}), film);
    sameFrames(shot({"a", video, 90000, true}, {40001, 40100}), film);
    sameFrames(shot({"a", ntsc, 90000, false}, {40001, 40100}), video);
    sameFrames(shot({"a", film, 90000, true}, {20001, 20100}, 7, 150), film);
    sameFrames(shot({"a", video, 90000, true}, {90001, 90100}, 7, 33), film);
    const auto longer = footageOf(shot({"a", film, 200000, true}, {90000, 90120}), film);
    check(longer.written.size() < 1500 && longer.shown.first == 90000 && longer.shown.end == 90120 &&
              longer.written.first < 90000 && longer.written.end > 90120,
          "A long recording is not copied whole");
    const auto clip = shot({"a", film, 400, true}, {10, 130}, 50, 200);
    check(timelineFrame(clip, film, 20) == 50 && timelineFrame(clip, film, 60) == 70 &&
              timelineFrame(clip, film, 9999) == clip.end() - 1,
          "Point to a source frame on the timeline");
    // Sound that was already detached keeps its own source and speed.
    auto split = shot({"a", film, 400, true}, {10, 130}, 50, 200);
    split.soundSource = Source{"voice", film, 900, true, true};
    split.soundSpeed = 100;
    sameFrames(split, film);
}
// A shot split to slow one part down is still one shot. A new picture covers all of it.
void remaking() {
    const Rate film(24);
    const Source fox{"fox", film, 232, true};
    auto slow = clipFrom("slow", fox, {184, 248}, 15), after = clipFrom("after", fox, {125, 179}, 79);
    slow.speed = 50;
    slow.label = "Out of the Den";
    slow.look = {.exposure = .2, .fadeIn = 12};
    slow.look.graphic.title = "The Curious Fox";
    after.look = {.exposure = .2, .fadeOut = 6};
    after.look.motion = {{0, .5, .5, 1.2, 1}, {20, .6, .5, 1.4, 1}};
    after.mix.gain = 2;
    auto jump = clipFrom("jump", fox, {20, 60}, 133), other = clipFrom("other", {"b", film, 90, true}, {0, 60}, 173);
    auto seq = applyEdits(Sequence("cut"), Edits{Place{slow}, Place{after}, Place{jump}, Place{other}});
    for (const auto* id : {"slow", "after"}) {
        const auto shot = wholeShot(seq, id);
        check(shot.size() == 2 && shot[0].id == "slow" && shot[1].id == "after",
              "Pieces that continue the same footage are one shot, a jump cut is not");
    }
    check(wholeShot(seq, "jump").size() == 1 && wholeShot(seq, "other").size() == 1, "Other cuts stand alone");
    const Source take{"take", film, 120, true};
    const auto done = applyEdits(seq, remakeShot(seq, "after", take));
    const auto& made = done.get("slow");
    check(made.source == take && made.speed == 100 && made.picture->range == Span{0, 118} &&
              made.picture->at == 15 && made.label == "Out of the Den" && made.look.exposure == .2 &&
              made.look.graphic.title == "The Curious Fox" && made.look.fadeIn == 12 && made.look.fadeOut == 6,
          "One new picture fills the place of both pieces and keeps their look");
    check(motionAt(made.look, 0).scale == 1 && motionAt(made.look, 63).scale == 1 &&
              motionAt(made.look, 64).scale == 1.2 && motionAt(made.look, 84).scale == 1.4,
          "Keyframes stay at the same moments");
    const auto& voice = done.get("after");
    check(made.sound == slow.sound && made.audioSource() == fox && made.effectiveAudioSpeed() == 50 &&
              !voice.picture && voice.sound == after.sound && voice.source == fox && voice.mix == after.mix,
          "The sound of both pieces plays on");
    check(done.get("jump") == jump && done.get("other") == other && done.length() == seq.length(),
          "Nothing else moves");
    // A silent piece leaves nothing behind, and a slightly short take is slowed to fit.
    auto quiet = applyEdits(seq, Edits{SeparateAudio{"after", "voice"}});
    const auto fitted = applyEdits(quiet, remakeShot(quiet, "slow", {"take", film, 112, true}));
    check(!fitted.find("after") && fitted.find("voice") && fitted.get("slow").speed == 94 &&
              fitted.get("slow").picture->range.size() == 118,
          "Fill the whole place");
    rejects([&] { remakeShot(seq, "slow", {"take", film, 90, true}); }, "shorter than this shot");
}
void closeUps() {
    using media::StripFrame;
    const auto frame = [](int seed, int from, int to) {
        StripFrame out(media::stripWidth * media::stripHeight * 3, char(90));
        const auto dot = [&](int x, int y, int value) {
            for (int c = 0; c < 3; ++c)
                out[(y * media::stripWidth + x) * 3 + c] = char(value);
        };
        for (int y = 20; y < 32; ++y)
            for (int x = from; x < to; ++x)
                dot(x, y, 220);
        for (int i = 0; i < 90; ++i) // Snow.
            dot((seed * 37 + i * 53) % media::stripWidth, (seed * 11 + i * 29) % media::stripHeight, 250);
        return out;
    };
    QList<media::Strip> small, wide;
    for (int moment = 0; moment < 6; ++moment) {
        media::Strip near, all;
        for (int i = 0; i < 5; ++i) {
            near << frame(moment * 9 + i, 12 + moment, 22 + moment);
            all << frame(moment * 9 + i, moment * 15, moment * 15 + 20);
        }
        small << near;
        wide << all;
    }
    const auto area = media::movingArea(small);
    check(area.width() < .5 && area.width() >= .25 && area.width() == area.height() &&
              area.contains(QPointF(12. / 96, 20. / 54)) && area.contains(QPointF(26. / 96, 31. / 54)) &&
              QRectF(0, 0, 1, 1).contains(area),
          "Look closer at a small subject and ignore falling snow");
    check(media::movingArea(wide) == QRectF(0, 0, 1, 1) && media::movingArea({}) == QRectF(0, 0, 1, 1) &&
              media::movingArea({small[0], small[0]}) == QRectF(0, 0, 1, 1),
          "Show the whole picture when most of it moves, or nothing does");
}
// Whatever else describes the shot, the filmmaker's own words lead what a model is asked for.
void orders() {
    const QString wanted = "Show the empty den first, then the fox looks out";
    const QString story = "A fox steps out of its den as snow falls.";
    const auto edit = shotOrder({wanted, {}, ShotOrder::Edit}, 3500);
    check(edit.startsWith(wanted) && edit.contains("Keep everything else"),
          "A picture change leads with the request and protects the rest");
    const auto advised = shotOrder({wanted, "Remove the fox until second two.", ShotOrder::Edit}, 3500);
    check(advised.startsWith(wanted) && advised.contains("until second two"),
          "Written instructions add to the request and never replace it");
    const auto same = shotOrder({wanted, story, ShotOrder::SameOpening}, 3500);
    check(same.startsWith(wanted) && same.contains(story) && same.indexOf(wanted) < same.indexOf(story),
          "A new take leads with the request, then the shot");
    check(!same.contains("reference picture"), "A start frame is not described as a reference");
    const auto fresh = shotOrder({wanted, story, ShotOrder::NewOpening}, 3500);
    check(fresh.startsWith(wanted) && fresh.contains("reference picture"),
          "A new opening uses the old frame only for its look");
    check(shotOrder({{}, story, ShotOrder::SameOpening}, 3500) == story &&
              shotOrder({wanted, {}, ShotOrder::SameOpening}, 3500).startsWith(wanted),
          "Either one alone is enough");
    const auto tight = shotOrder({wanted, QString("snow ").repeated(400), ShotOrder::SameOpening}, 1000);
    check(tight.size() <= 1000 && tight.startsWith(wanted) && tight.contains("snow"),
          "A short model limit shortens the shot, never the request");
    check(describedBy(same) == wanted + "\n\n" + story && describedBy(fresh) == wanted + "\n\n" + story &&
              describedBy(edit) == wanted && describedBy(story) == story,
          "What was sent reads back as a description, without the rules for the model");
    // New footage before a shot is played backward, so the order must run from the shot to its opening.
    const auto lead = leadInOrder("Only the dark den in the snow.", true);
    check(lead.startsWith("Begin exactly on this picture") && lead.contains("goes smoothly back") &&
              lead.contains("out of sight completely") &&
              lead.endsWith("Only the dark den in the snow."),
          "An opening is described backward and ends on what is seen first");
    check(!leadInOrder("A quiet road.", false).contains("out of sight") &&
              !leadInOrder(" ", false).contains("settle on this"),
          "Empty the scene only when asked");
    check(describedBy(lead).isEmpty(), "A backward description is never reused as the story of a take");
    rejects([&] { shotOrder({QString(1200, 'x'), story, ShotOrder::Edit}, 1000); }, "1000 characters");
    rejects([&] { shotOrder({" ", " ", ShotOrder::Edit}, 1000); }, "Describe");
    check(changesOpening("The fox pokes out his head too early in the beginning of the frame") &&
              changesOpening("I want an empty hole first") && !changesOpening("Make the fox bigger") &&
              !changesOpening("Start snow falling harder on the trees behind it"),
          "Notice a request about how the shot opens");
}
QByteArray reply(QJsonObject changes = {}) {
    QJsonObject advice{{"method", "smooth"},
                       {"remove", QJsonArray{QJsonObject{{"first", 30}, {"count", 4}}}},
                       {"from", 0},
                       {"to", 0},
                       {"prompt", ""},
                       {"opening", "same"},
                       {"note", "The fox steps back at frame 30."}};
    for (auto it = changes.begin(); it != changes.end(); ++it)
        advice[it.key()] = it.value();
    return QJsonDocument(advice).toJson(QJsonDocument::Compact);
}
void advice() {
    const ShotQuestion question{"The fox steps back for a moment", 120, 40, 24,
                                {{GlitchKind::StepBack, 30, 4}}};
    const auto material = QJsonDocument::fromJson(shotMaterial(question).toUtf8()).object();
    check(material["request"] == question.request && material["frames"] == 120 &&
              material["suspects"].toArray().size() == 1,
          "Send the request with what the local scan found");
    const auto smooth = parseAdvice(reply(), question);
    check(smooth.way == ShotAdvice::Way::Smooth && smooth.remove.size() == 1 &&
              smooth.remove[0].first == 30 && smooth.remove[0].count == 4 && !smooth.note.isEmpty(),
          "Read which frames to remove");
    const auto edit = parseAdvice(
        reply({{"method", "edit"}, {"remove", QJsonArray{}}, {"from", 20}, {"to", 90},
               {"prompt", "Keep the fox walking forward."}}),
        question);
    check(edit.way == ShotAdvice::Way::Edit && edit.range == Span{20, 90} &&
              edit.prompt == "Keep the fox walking forward.",
          "Read a picture edit");
    const auto again = parseAdvice(
        reply({{"method", "remake"}, {"remove", QJsonArray{}}, {"prompt", "A fox steps out of its den."}}),
        question);
    check(again.way == ShotAdvice::Way::Remake && again.prompt == "A fox steps out of its den." &&
              !again.newOpening,
          "Read that the whole shot must be made again");
    check(parseAdvice(reply({{"method", "remake"}, {"remove", QJsonArray{}}, {"opening", "new"},
                             {"prompt", "An empty den, then a fox looks out."}}),
                      question)
              .newOpening,
          "Read that the first frame itself is wrong");
    auto known = question;
    known.request.clear();
    known.description = "A fox leaves its den.";
    known.speeds = {50, 100};
    known.repaired = true;
    const auto context = QJsonDocument::fromJson(shotMaterial(known).toUtf8()).object();
    check(context["description"] == known.description && context["speeds"].toArray().size() == 2 &&
              context["alreadySmoothed"].toBool() && !context["request"].toString().isEmpty(),
          "Send what the shot was meant to show and what was tried, even without a request");
    check(parseAdvice(reply({{"method", "leave"}, {"remove", QJsonArray{}}}), question).way ==
              ShotAdvice::Way::Leave,
          "Nothing to change is a valid answer");
    const auto refused = [&](QJsonObject changes) {
        rejects([&] { parseAdvice(reply(std::move(changes)), question); }, "Try again");
    };
    refused({{"method", "run"}});
    refused({{"remove", QJsonArray{}}});
    refused({{"remove", QJsonArray{QJsonObject{{"first", 0}, {"count", 4}}}}});
    refused({{"remove", QJsonArray{QJsonObject{{"first", 118}, {"count", 4}}}}});
    refused({{"remove", QJsonArray{QJsonObject{{"first", 30}, {"count", 80}}}}});
    refused({{"remove", QJsonArray{QJsonObject{{"first", 30}, {"count", 4}},
                                   QJsonObject{{"first", 32}, {"count", 4}}}}});
    refused({{"method", "edit"}, {"from", 90}, {"to", 20}, {"prompt", "x"}});
    refused({{"method", "edit"}, {"from", 0}, {"to", 90}, {"prompt", ""}});
    refused({{"method", "remake"}, {"prompt", " "}});
    refused({{"extra", 1}});
    refused({{"method", "remake"}, {"prompt", "x"}, {"opening", "other"}});
    rejects([&] { parseAdvice("not json", question); }, "Try again");

    const auto few = framesToShow(question, 300);
    check(few.size() == 120 && few.first() == 0 && few.last() == 119, "Show every frame of a short shot");
    ShotQuestion longer{"Fix it", 2400, 1200, 24, {{GlitchKind::StepBack, 600, 4}}};
    const auto many = framesToShow(longer, 300);
    check(many.size() <= 300 && many.first() == 0 && many.last() == 2399 &&
              std::ranges::is_sorted(many) &&
              std::ranges::adjacent_find(many) == many.end(),
          "Sample a long shot in order");
    for (int i = 592; i < 612; ++i)
        check(many.contains(i), "Show every frame near what looks wrong");
    for (int i = 1194; i < 1206; ++i)
        check(many.contains(i), "Show every frame near the playhead");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    return runTests([] {
        mapping();
        remaking();
        closeUps();
        orders();
        advice();
    });
}
