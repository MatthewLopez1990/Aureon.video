#include "ShotFixture.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include <QGuiApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace aureon;
using namespace aureon::desktop;
using shot_test::glitched;
namespace {
bool settle(Studio& app) {
    return QTest::qWaitFor([&] { return !app.busy() && !app.film()->working(); }, 60000);
}
void wait(Studio& app) {
    check(settle(app), "The operation finishes");
    check(app.error().isEmpty(), app.error().toStdString());
}
QVariantMap inspect(Studio& app, const QString& clip) {
    QSignalSpy report(&app, &Studio::shotInspected);
    app.inspectShot(clip);
    check(report.wait(60000), "The shot is checked in the background");
    check(!app.busy(), "Checking a shot never blocks editing");
    return report.first().first().toMap();
}
void smoothing(const QString& sample) {
    QTemporaryDir dir;
    Studio app({sample, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini")});
    app.createProject("Fox", app.home());
    wait(app);
    app.reviewImport(QUrl::fromLocalFile(glitched(sample, dir.path())));
    wait(app);
    app.acceptImport(true);
    wait(app);
    const auto clip = app.selectedId();
    // Trim into the shot, so frame numbers on the timeline and in the file differ.
    app.trimRange(12, 116, true, app.revision());
    wait(app);
    const auto before = app.selectedPart();
    const auto found = inspect(app, clip)["glitches"].toList();
    check(found.size() == 1 && found[0].toMap()["kind"] == "back" && found[0].toMap()["at"] == 48 &&
              found[0].toMap()["count"] == 4,
          "Point to the step back on the timeline");
    app.smoothShot(clip, found);
    wait(app);
    const auto after = app.selectedPart();
    check(app.duration() == 104 && app.selectedId() == clip && app.selectedSourceId() !=
              before["source"].toString() && !after["sound"].isNull() &&
              app.preview()->frame(0).size() == QSize(1280, 720),
          "The repaired shot keeps its place and length");
    check(std::ranges::any_of(app.library(), [](const QVariant& row) {
              return row.toMap()["name"] == "fox - smoothed.mov";
          }), "The bin names the repair after its shot");
    check(inspect(app, clip)["glitches"].toList().isEmpty(), "The step back is gone");
    app.undo();
    wait(app);
    check(inspect(app, clip)["glitches"].toList().size() == 1, "Undo brings the original back");
    app.redo();
    wait(app);
    app.smoothShot(clip, {QVariantMap{{"kind", "back"}, {"first", 0}, {"count", 3}}});
    check(settle(app) && app.error().contains("outside this shot") && app.duration() == 104,
          "A repair that does not fit leaves the cut alone");
    app.clearError();
}
void changing(const QString& sample, const QString& client) {
    QTemporaryDir dir;
    shot_test::Service service(dir.path(), client);
    const auto& orders = service.orders;
    const auto& uploads = service.uploads;
    Studio app({sample, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini"), service.runtime});
    auto& film = *app.film();
    app.createProject("Fox", app.home());
    wait(app);
    app.reviewImport(QUrl::fromLocalFile(glitched(sample, dir.path())));
    wait(app);
    app.acceptImport(true);
    wait(app);
    const auto clip = app.selectedId();
    check(film.editModels().isEmpty(), "No model before an account is connected");
    film.askAboutShot(clip, "The fox steps back", {});
    check(app.error().contains("Connections") && !app.busy(), "Ask only a connected ChatGPT");
    app.clearError();
    film.setOnline(true);
    film.connectPlan("chatgpt");
    wait(app);

    // The connected subscription looks at the frames and picks the free repair.
    QSignalSpy advised(&film, &Film::shotAdvised);
    film.askAboutShot(clip, "Evening snow: the fox steps back and forward", inspect(app, clip)["glitches"].toList());
    wait(app);
    check(advised.size() == 1, "ChatGPT answers");
    auto advice = advised.last().first().toMap();
    check(advice["method"] == "smooth" && advice["glitches"].toList().first().toMap()["at"] == 60 &&
              advice["note"].toString().contains("frame 60") && orders == 0,
          "Advice never orders a paid edit");
    app.smoothShot(clip, advice["glitches"].toList());
    wait(app);
    check(inspect(app, clip)["glitches"].toList().isEmpty(), "Its repair works");
    film.askAboutShot(clip, "Evening snow: change the picture", {});
    wait(app);
    advice = advised.last().first().toMap();
    check(advice["method"] == "edit" && advice["from"] == 10 && advice["to"] == 90 &&
              advice["prompt"].toString().startsWith("Evening snow falls"),
          "Suggest a range and a prompt for a picture change");

    film.saveConnection("fal", "Studio", {}, "test-key");
    wait(app);
    check(film.editModels().size() == 3, "Offer editing models");
    const auto brief = film.estimateShotEdit(clip, 30, 40, "fal.kling4-edit");
    check(brief["seconds"] == 3 && brief["price"] == "$0.564" && brief["budgetBlocked"].toBool(),
          "A short range is padded to the shortest edit and priced before anything is sent");
    check(film.estimateShotEdit(clip, 0, 120, "fal.kling4-edit")["price"] == "$0.94",
          "Quote the whole shot");
    film.setBudget(5);
    film.planShotEdit(clip, 24, 96, "fal.kling4-edit", "Make it snow.");
    wait(app);
    check(film.review()["videoEdit"].toBool() && film.review()["price"] == "$0.564" && orders == 0,
          "Nothing is sent before the price is approved");
    QSignalSpy ready(&film, &Film::shotEditReady);
    check(film.clipWork().isEmpty(), "Nothing is being made yet");
    service.hold = true;
    film.approveReview();
    // The shot on the timeline shows that its new version is being made, from the first moment.
    check(QTest::qWaitFor([&] { return !film.clipWork().isEmpty(); }, 5000), "The shot is marked at once");
    check(QTest::qWaitFor([&] {
              const auto row = film.clipWork().value(0).toMap();
              return row["stage"] == "making" && row["text"].toString().startsWith("Making");
          }, 10000), "Say what is happening while the provider works");
    auto working = film.clipWork().first().toMap();
    check(working["clipId"] == clip && working["kind"] == "edit" && working["from"] == 24 &&
              working["to"] == 96 && working["started"].toLongLong() > 0 &&
              !working["jobId"].toString().isEmpty(),
          "Mark the part that changes and when it started");
    service.hold = false;
    wait(app);
    check(orders == 1 && uploads == 1 && ready.size() == 1, "One order for one edit");
    const auto info = ready.first().first().toMap();
    working = film.clipWork().value(0).toMap();
    check(film.clipWork().size() == 1 && working["stage"] == "ready" && working["takeId"] == info["takeId"],
          "The finished version waits on its shot");
    check(info["clipId"] == clip && film.shotEdits(clip).size() == 1 && app.duration() == 120,
          "The new version waits for a decision");
    const auto isRed = [&](int frame) {
        const auto part = app.selectedPart();
        const auto color = app.preview()->frame(frame).pixelColor(900, 100);
        return color.red() > 200 && color.green() < 70;
    };
    app.applyShotEdit(info["takeId"].toString());
    wait(app);
    check(app.duration() == 120 && !isRed(20) && isRed(60) && !isRed(100), "Only the chosen range changed");
    check(film.shotEdits(clip).isEmpty() && film.clipWork().isEmpty(),
          "A version made from older footage is not offered again");
    app.applyShotEdit(info["takeId"].toString());
    check(app.error().contains("changed since") && !app.busy(), "Never lay an edit over other footage");
    app.clearError();
    app.undo();
    wait(app);
    // After a restart the finished edit still knows its shot.
    const auto project = app.folder();
    app.closeProject();
    wait(app);
    app.openProject(project);
    wait(app);
    check(film.shotEdits(clip).size() == 1, "Find the new version after reopening");
    app.applyShotEdit(film.shotEdits(clip).first().toMap()["takeId"].toString());
    wait(app);
    check(isRed(60) && orders == 1, "Use it without buying it again");
    app.undo();
    wait(app);
    const auto done = film.clipWork().value(0).toMap()["jobId"].toString();
    film.dismissWork(done);
    check(!done.isEmpty() && film.clipWork().isEmpty() && film.shotEdits(clip).size() == 1,
          "Put the mark away and keep the version");
    // A failed order says so on the shot instead of vanishing.
    service.refuse = true;
    film.planShotEdit(clip, 24, 96, "fal.kling4-edit", "Make it snow.");
    wait(app);
    film.approveReview();
    check(settle(app), "The refused order ends");
    app.clearError();
    const auto failed = film.clipWork().value(0).toMap();
    check(failed["stage"] == "failed" && !failed["issue"].toString().isEmpty(), "Say that it failed and why");
    film.dismissWork(failed["jobId"].toString());
    check(film.clipWork().isEmpty(), "A seen failure can be put away");
}
// A step back that no repair can hide: the shot is made again from its first frame.
void remaking(const QString& sample, const QString& client) {
    QTemporaryDir dir;
    shot_test::Service service(dir.path(), client);
    Studio app({sample, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini"), service.runtime});
    auto& film = *app.film();
    app.createProject("Fox", app.home());
    wait(app);
    app.reviewImport(QUrl::fromLocalFile(glitched(sample, dir.path())));
    wait(app);
    app.acceptImport(true);
    wait(app);
    film.setOnline(true);
    film.connectPlan("chatgpt");
    wait(app);
    const auto clip = app.selectedId();
    // Split the shot, the way one part is slowed down. It is still one shot.
    app.splitClipAt(clip, 50);
    wait(app);
    app.selectClip(clip);
    QSignalSpy advised(&film, &Film::shotAdvised);
    film.askAboutShot(clip, "Evening snow: it still steps back, make it again", {});
    wait(app);
    const auto advice = advised.last().first().toMap();
    check(advice["method"] == "remake" && advice["prompt"].toString().startsWith("Evening snow falls"),
          "ChatGPT can tell that a shot needs a new take");
    check(film.remakeModels().isEmpty(), "No model before an account is connected");
    film.saveConnection("fal", "Studio", {}, "test-key");
    wait(app);
    const auto model = film.preferredRemake(clip);
    check(!film.remakeModels().isEmpty() && !model.isEmpty(), "Offer models that start from a picture");
    const auto quote = film.estimateRemake(clip, "fal.kling4-start");
    check(quote["seconds"] == 5 && quote["price"] == "$1.175" && quote["budgetBlocked"].toBool(),
          "Price the whole shot, both pieces of it");
    film.setBudget(5);
    film.planRemake(clip, "fal.kling4-start", "Keep the box moving right.", advice["prompt"].toString());
    wait(app);
    check(film.review()["price"] == "$1.175" && service.remakes == 0, "Nothing is sent before approval");
    check(film.review()["prompt"].toString().startsWith("Keep the box moving right."),
          "What was typed leads what the model is asked for");
    film.discardReview();
    // When the opening itself is wrong, the old first frame only guides the look.
    const auto fresh = film.preferredRemake(clip, true);
    check(!fresh.isEmpty() && providers::route(fresh).referenceMode ==
                                   providers::ReferenceMode::References,
          "Offer a model that can open the shot another way");
    film.planRemake(clip, fresh, "Start on an empty street.", advice["prompt"].toString());
    wait(app);
    check(film.review()["prompt"].toString().startsWith("Start on an empty street.") &&
              film.review()["references"].toList().size() == 1,
          "A new opening keeps the picture as a reference");
    film.discardReview();
    film.planRemake(clip, "fal.kling4-start", "Keep the box moving right.", advice["prompt"].toString());
    wait(app);
    QSignalSpy ready(&film, &Film::shotEditReady);
    service.hold = true;
    film.approveReview();
    check(QTest::qWaitFor([&] { return film.clipWork().size() == 2; }, 10000),
          "Every piece of the shot shows that it is being made again");
    service.hold = false;
    wait(app);
    check(service.remakes == 1 && ready.size() == 1 && ready.first().first().toMap()["remake"].toBool(),
          "One order for one new take");
    const auto project = app.folder();
    app.closeProject();
    wait(app);
    app.openProject(project);
    wait(app);
    app.selectClip(clip);
    const auto versions = film.shotEdits(clip);
    check(versions.size() == 1 && app.duration() == 120, "It waits for a decision, even after reopening");
    const auto cut = app.revision();
    app.applyShotEdit(versions.first().toMap()["takeId"].toString());
    wait(app);
    const auto isRed = [&](int frame) {
        app.player()->seek(frame);
        const auto part = app.selectedPart();
        const auto color = app.preview()->frame(frame).pixelColor(900, 100);
        return part["frames"].toInt() == 120 && color.red() > 200 && color.green() < 70;
    };
    check(app.duration() == 120 && app.selectedId() == clip && isRed(0) && isRed(60) && isRed(119),
          "One new picture runs through both pieces");
    check(!app.selectedPart()["sound"].isNull() && app.revision() != cut, "The original sound plays on");
    app.undo();
    wait(app);
    check(app.selectedPart()["frames"].toInt() == 50, "One Undo brings both pieces back");
}
// Before the edit: a shot is made by the chosen model, and a finished take can be tweaked.
void tweaking(const QString& sample, const QString& client) {
    QTemporaryDir dir;
    shot_test::Service service(dir.path(), client);
    Studio app({sample, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini"), service.runtime});
    auto& film = *app.film();
    app.createProject("Fox", app.home());
    wait(app);
    film.setOnline(true);
    film.connectPlan("chatgpt");
    wait(app);
    film.saveConnection("fal", "Studio", {}, "test-key");
    wait(app);
    film.setBudget(20);
    film.prefer("motion", "fal.kling4");
    QImage face(640, 640, QImage::Format_RGB32);
    face.fill(QColor("#c0642a"));
    check(face.save(dir.filePath("fox.png")), "Prepare a reference");
    film.addAsset("Character", "Red Fox", "A copper fox");
    wait(app);
    const auto fox = film.assets().first().toMap()["id"].toString();
    film.importView(fox, "Front", QUrl::fromLocalFile(dir.filePath("fox.png")));
    wait(app);
    for (const auto& view : film.views(fox))
        if (const auto row = view.toMap(); !row["approved"].toBool() && !row["id"].toString().isEmpty())
            film.approveView(row["id"].toString());
    wait(app);

    const QString words = "Evening snow. @RedFox.front looks out of its den.";
    check(film.shotIssueFor("fal.kling4", words, 6).isEmpty() &&
              film.resolve(words, "fal.kling4")["sent"].toList().isEmpty() &&
              film.resolve(words, "fal.kling4")["refs"].toList().size() == 1 &&
              !film.resolve(words, "fal.kling4")["direction"].toString().contains("@"),
          "A model that works from words can make this shot without its picture");
    check(!film.shotIssueFor("fal.kling4-start", "Evening snow.", 6).isEmpty() &&
              film.modelAdvice("fal.kling4-start", "Evening snow.", 6)["blocking"].toBool(),
          "A model that needs a picture still asks for one");
    const auto fit = film.modelAdvice("fal.kling4", words, 6);
    check(fit["id"] == "fal.kling4-reference" && fit["reason"].toString().contains("Kling 4"),
          "Suggest the version of the same model that takes pictures, and say why");
    check(film.shotIssueFor(fit["id"].toString(), words, 6).isEmpty(), "It can make this shot");
    check(film.modelAdvice("fal.kling4", "Evening snow.", 6).isEmpty(),
          "Say nothing when the model fits");
    check(film.modelAdvice("fal.muse2", words, 6)["id"] == "fal.wan-reference",
          "Without a sibling, take the cheapest one of the same account that fits");
    check(film.defaults()["motion"] == "fal.kling4", "Advice never changes the chosen model");
    film.setTextPlan(true);
    film.setTextPlan(false);
    check(film.defaults()["motion"] == "fal.kling4",
          "Planning with or without pictures keeps the model");
    film.createShotVideo({}, "Den", words, 6, fit["id"].toString());
    wait(app);
    check(service.films.size() == 1 && service.films[0].first.endsWith("/reference-to-video") &&
              service.films[0].second["image_urls"].toArray().size() == 1,
          "The shot is made with its reference");
    const auto takes = [&] { return film.takes(); };
    const auto shot = film.shots().first().toMap();
    check(takes().size() == 1, "One take to review");
    const auto first = takes().first().toMap()["id"].toString();

    // Change the take itself.
    check(!film.tweakModels(first, "edit").isEmpty() && !film.tweakModels(first, "look").isEmpty() &&
              !film.tweakModels(first, "fresh").isEmpty(),
          "Three ways to tweak a take");
    const auto edit = film.preferredTweak(first, "edit");
    const auto price = film.estimateTweak(first, "edit", edit);
    check(price["seconds"] == 6 && price["issue"].toString().isEmpty() && price["price"].toString().startsWith("$"),
          "Know the price before asking for it");
    film.tweakTake(first, "edit", "Give the fox four legs, not five.", {}, edit);
    wait(app);
    check(service.films.size() == 2 && service.films[1].first.endsWith("/edit") &&
              service.films[1].second["prompt"].toString().startsWith("Give the fox four legs, not five.") &&
              !service.films[1].second["video_url"].toString().isEmpty(),
          "The take and the request go to a model that edits video");
    check(takes().size() == 2 && takes().first().toMap()["shot"] == shot["id"] &&
              !takes().first().toMap()["late"].toBool() && film.shots().size() == 1,
          "The result is a new take of the same shot");

    // Make another take that keeps the look but opens differently.
    const auto story = film.takeStory(first);
    check(story.contains("looks out of its den") && !story.contains("Image 1"), "Start from what the take shows");
    const auto look = film.preferredTweak(first, "look");
    film.tweakTake(first, "look", "Show the empty den first.", story, look);
    wait(app);
    check(service.films.size() == 3 && service.films[2].first.endsWith("/reference-to-video") &&
              service.films[2].second["prompt"].toString().startsWith("Show the empty den first.") &&
              service.films[2].second["prompt"].toString().contains("looks out of its den") &&
              takes().size() == 3 && film.shots().size() == 1,
          "A new take of the same shot, led by the request");
    film.tweakTake(first, "fresh", "Show the empty den first.", story, film.preferredTweak(first, "fresh"));
    wait(app);
    check(service.films.size() == 4 && takes().size() == 4 &&
              service.films[3].second["prompt"].toString().startsWith("Show the empty den first."),
          "Or a take from words and the shot's own references");

    const auto project = app.folder();
    app.closeProject();
    wait(app);
    app.openProject(project);
    wait(app);
    check(takes().size() == 4 && film.takeStory(takes().value(2).toMap()["id"].toString()).contains("four legs") &&
              film.takeStory(takes().value(2).toMap()["id"].toString()).contains("looks out of its den"),
          "Tweaked takes survive a restart and still know what they show");
    // ChatGPT can watch the take and write the instructions.
    QSignalSpy advised(&film, &Film::takeAdvised);
    film.askAboutTake(first, "Evening snow: change the picture");
    wait(app);
    check(advised.size() == 1 && advised.first().first().toMap()["takeId"] == first &&
              advised.first().first().toMap()["method"] == "edit" && service.films.size() == 4,
          "Advice about a take, with nothing ordered");
    film.tweakTake(first, "edit", " ", {}, edit);
    check(settle(app) && app.error().contains("Describe"), "Ask for words first");
    app.clearError();
    // The chosen model makes the shot from its words. The picture stays on the saved shot.
    film.createShotVideo({}, "Den again", words, 6, "fal.kling4");
    wait(app);
    check(service.films.size() == 5 && service.films[4].first.endsWith("/text-to-video") &&
              !service.films[4].second.contains("image_urls") &&
              !service.films[4].second["prompt"].toString().contains("@") &&
              film.shots().last().toMap()["refs"].toList().size() == 1 &&
              film.defaults()["motion"] == "fal.kling4",
          "The chosen model is used even when a shot has pictures");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    const auto sample = app.arguments().at(1), client = app.arguments().at(2);
    const auto part = app.arguments().value(3);
    return runTests([&] {
        if (part == "smooth")
            smoothing(sample);
        else if (part == "remake")
            remaking(sample, client);
        else if (part == "tweak")
            tweaking(sample, client);
        else
            changing(sample, client);
    });
}
