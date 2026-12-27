#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include "creative/MotionRecipe.hpp"
#include <QJsonDocument>
#include <QQmlApplicationEngine>
#include <QSignalSpy>
#include <QTemporaryDir>

using namespace ui_test;
using namespace aureon::desktop;
using namespace aureon::creative;
namespace {
void finish(Studio& app) {
    waitFor([&] { return !app.busy() && !app.film()->working(); }, "Motion job finished", making);
    check(app.error().isEmpty(), app.error().toStdString());
    QTest::qWait(80);
}
void writers(Studio& app, const QString& profiles) {
    auto& film = *app.film();
    const QString brief = "Evening snow over the city.";
    auto local = film.motionPlan(brief);
    check(local["beats"].toList().first().toMap()["scene"] == "city", "Draft offline first");
    QSignalSpy painted(&film, &Film::motionPreviewReady);
    const auto draft = QString::fromUtf8(motionJson(directMotion("City")));
    for (int cursor = 0; cursor < 24; ++cursor)
        film.requestMotionFrame(draft, cursor, 1, 8);
    check(painted.isEmpty(), "A scrub never blocks waiting for a rendered frame");
    waitFor([&] { return !painted.isEmpty() && painted.last().first().toInt() == 23; },
            "Newest frame delivered after a scrub", making);
    check(painted.size() <= 2 && !painted.last()[1].value<QImage>().isNull(),
          "Skip superseded preview work");
    painted.clear();
    film.requestMotionFrame(draft, 5, 1, 8);
    film.closeMotion();
    film.requestMotionFrame(draft, 16, 1, 8);
    waitFor([&] { return !painted.isEmpty(); }, "Replacement preview", making);
    check(painted.first().first().toInt() == 16, "Closed drafts cannot paint over the next one");
    painted.clear();
    film.requestMotionFrame(draft, 5, 1, 8);
    const auto sky = QString::fromUtf8(motionJson(directMotion("Orbit")));
    film.requestMotionFrame(sky, 5, 1, 8);
    waitFor([&] { return !painted.isEmpty(); }, "Updated scene", making);
    const auto shown = painted.first()[1].value<QImage>();
    check(!shown.isNull() && shown == motionFrame(directMotion("Orbit"), {}, 5, 24, 8, shown.size()),
          "An earlier scene cannot be used as a start frame while the next one is drawing");
    const auto disabled = film.motionWriterReview("chatgpt", brief, 4, "");
    check(!disabled["issue"].toString().isEmpty() && !app.busy(), "Connected writer is opt-in");
    film.setOnline(true);
    for (const auto& id : {"chatgpt", "claude"}) {
        film.connectPlan(id);
        finish(app);
    }
    auto review = film.motionWriterReview("chatgpt", brief, 4, "");
    check(!app.busy() && review["material"].toString().contains(brief) &&
              !review["token"].toString().isEmpty() && !QFileInfo::exists(profiles + "/chatgpt/turn"),
          "Review exact text before using a subscription");
    QSignalSpy proposed(&film, &Film::motionProposed);
    film.approveMotionWriter("not-the-reviewed-token");
    check(!app.error().isEmpty() && !app.busy(), "Invalid review cannot send a request");
    app.clearError();
    review = film.motionWriterReview("chatgpt", brief, 4, "");
    film.approveMotionWriter(review["token"].toString());
    finish(app);
    check(proposed.count() == 1 && proposed.first()[0].toList().first().toMap()["scene"] == "orbit",
          "Codex drafts structured motion");
    auto json = QString::fromUtf8(
        QJsonDocument(QJsonObject{{"beats", QJsonArray::fromVariantList(proposed.first()[0].toList())}})
            .toJson());
    auto claude = film.motionWriterReview("claude", brief, 4, json);
    check(claude["material"].toString().contains("orbit") &&
              !claude["material"].toString().contains("/Users/"),
          "Refinement sends the reviewed design and brief only");
    film.approveMotionWriter(claude["token"].toString());
    finish(app);
    check(proposed.count() == 2 && proposed.last()[0].toList().first().toMap()["scene"] == "aurora" &&
              film.shots().empty() && film.jobs().empty(),
          "Claude can revise without ordering a take");
    const auto stale = film.motionWriterReview("claude", brief, 4, json);
    film.setOnline(false);
    film.approveMotionWriter(stale["token"].toString());
    check(!app.error().isEmpty() && !app.busy(), "Offline switch stops a reviewed request");
    app.clearError();
    film.closeMotion();
}
void exercise(Studio& app, Screen ui) {
    auto& film = *app.film();
    auto* window = ui.window;
    window->resize(1380, 900);
    waitFor([&] { return window->isExposed(); }, "Aureon");
    QMetaObject::invokeMethod(window, "go", Q_ARG(QVariant, "Shots"));
    ui.click("openMotionStudio");
    auto* prompt = ui.get("motionBrief");
    ui.click("motionDrafts");
    ui.click("firstLightExample");
    auto* example = ui.window->findChild<QObject*>("motionStudio");
    check(example && example->property("seed") == 7 &&
              ui.get("motionSeconds")->property("text") == "12" && ui.find("motionBeat6") &&
              ui.get("motionHeadline")->property("text") == "FIRST LIGHT",
          "The editable local example includes six beats, its timing and its seed");
    ui.click("motionDrafts");
    ui.click("nightShiftExample");
    check(example->property("seed") == 19 && ui.get("motionSeconds")->property("text") == "8" &&
              ui.get("motionHeadline")->property("text") == "02:17" && !ui.find("motionBeat4") &&
              film.aspectRatio() == "16:9",
          "The portrait study opens without changing the project frame shape");
    ui.click("motionBeat3");
    check(ui.get("motionHeadline")->property("text") == "NIGHT SHIFT",
          "The title of the closing beat stays editable");
    QTest::keyClick(window, Qt::Key_Escape);
    QTest::qWait(80);
    check(film.motionHistory().empty(), "Inspecting the example does not add a draft");
    ui.click("openMotionStudio");
    ui.click("motionBeat3");
    auto* dialog = ui.window->findChild<QObject*>("motionStudio");
    check(dialog, "Design sheet");
    ui.get("motionSeconds")->setProperty("text", "30");
    QTest::qWait(45);
    check(dialog->property("beatIndex") == 2 && dialog->property("cursor").toInt() >= 480,
          "Retiming keeps the active beat in the viewer");
    ui.get("motionHeadline")->setProperty("text", "Unrendered");
    QMetaObject::invokeMethod(ui.get("motionHeadline"), "textEdited");
    QTest::keyClick(window, Qt::Key_Escape);
    QTest::qWait(80);
    finish(app);
    check(!film.motionHistory().empty() && film.takes().empty(), "Esc preserves an unrendered design");
    const auto unrendered = film.motionHistory().front().toMap()["id"].toString();
    ui.click("openMotionStudio");
    ui.click("motionDrafts");
    ui.click("resumeMotion0");
    ui.click("motionBeat3");
    check(ui.get("motionHeadline")->property("text") == "Unrendered" &&
              ui.get("motionSeconds")->property("text") == "30",
          "Resume beats and timing through the UI");
    ui.get("motionHeadline")->setProperty("text", "Keep this version too");
    QMetaObject::invokeMethod(ui.get("motionHeadline"), "textEdited");
    ui.click("motionDrafts");
    ui.click("resumeMotion0");
    finish(app);
    check(film.motionHistory().size() == 2, "Reopening a design saves the one being edited");
    ui.click("motionBeat3");
    check(ui.get("motionHeadline")->property("text") == "Unrendered",
          "Loading another design returns to the requested version");
    ui.click("motionDrafts");
    ui.click("resumeMotion0");
    ui.click("motionBeat3");
    check(ui.get("motionHeadline")->property("text") == "Keep this version too",
          "Changed text is still available in Drafts");
    prompt = ui.get("motionBrief");
    prompt->setProperty("text", "Soft mountains “Evening” → neon city");
    ui.click("motionDraft");
    ui.get("motionSeconds")->setProperty("text", "2");
    ui.click("motionBeat2");
    ui.get("motionHeadline")->setProperty("text", "Nightfall");
    QMetaObject::invokeMethod(ui.get("motionHeadline"), "textEdited");
    ui.click("motionDuplicate");
    ui.get("motionBeat3");
    ui.click("motionDelete");
    check(!ui.find("motionBeat3"), "Remove the duplicate without affecting prior beats");
    waitFor([&] { return !ui.get("motionPreview")->property("frame").value<QImage>().isNull(); },
            "Motion preview delivered", making);
    ui.click("motionScene-ocean");
    ui.click("motionScene-city");
    auto* time = ui.get("motionSeconds");
    check(time->height() - time->property("topPadding").toReal() -
                  time->property("bottomPadding").toReal() >=
              time->property("contentHeight").toReal(),
          "Short duration fields fit full-height text");
    waitFor([&] { return ui.get("motionScene-city")->property("checked").toBool(); },
            "Switch scene from thumbnail");
    auto* sheet = ui.window->findChild<QObject*>("motionStudio");
    waitFor([&] { return sheet && sheet->property("paintedFrame") == sheet->property("cursor"); },
            "Finished motion preview", making);
    const auto picture = ui.get("motionPreview")->property("frame").value<QImage>();
    const auto shown = readMotion(sheet->property("json").toString().toUtf8());
    check(shown[1].scene == "city" &&
              picture == motionFrame(shown, {}, sheet->property("cursor").toInt(), 48,
                                     sheet->property("seed").toInt(), picture.size()),
          "Rapidly switching scenes never shows the prior scene at the same frame");
    ui.capture("motion-studio");
    check(!picture.isNull(), "The preview is a rendered frame");
    ui.click("motionPlay");
    waitFor([&] { return ui.get("motionPreview")->property("frame").value<QImage>() != picture; },
            "Playback advances");
    ui.click("motionPlay");
    ui.click("motionRender");
    finish(app);
    check(film.shots().size() == 1 && film.takes().size() == 1 && !app.occupied() &&
              film.jobs().size() == 1,
          "Render produces a take, leaving the edit alone");
    const auto take = film.takes().first().toMap();
    const auto takeId = take["id"].toString();
    check(take["route"] == "local.canvas" && take["frames"] == 48 && !take["sample"].toBool(),
          "Motion Studio take in the normal library");
    const auto insertionBase = app.revision();
    ui.click("insertMotionScenes");
    finish(app);
    check(app.clipCount() == 2 && app.duration() == 48 && app.revision() == insertionBase + 1 &&
              app.markers().size() == 2 && app.markerDetails().last().toMap()["name"] == "Nightfall",
          "Insert the two authored beats as named clips and cues in one step");
    app.undo();
    finish(app);
    check(!app.occupied() && app.markers().isEmpty() && film.takes().size() == 1,
          "Undo removes the scene edits while retaining the generated video");
    QMetaObject::invokeMethod(window, "go", Q_ARG(QVariant, "Shots"));
    const auto draft = film.motionPlan("", takeId);
    check(draft["beats"].toList().size() == 2 &&
              draft["beats"].toList()[1].toMap()["headline"] == "Nightfall",
          "Recover the editable design from its take");
    window->resize(990, 680);
    QTest::qWait(100);
    ui.click("openMotionStudio");
    ui.capture("motion-compact");
    ui.click("motionToVideo");
    ui.click("motionSaveFrame");
    finish(app);
    check(film.shots().size() == 2 && film.assets().size() == 1 && film.jobs().size() == 1 &&
              film.shots().last().toMap()["refs"].toList().size() == 1,
          "A chosen frame starts a new shot without sending it");
    check(film.motionHistory().size() >= 3 && film.motionHistory().first().toMap()["draft"].toBool(),
          "Saving a starting frame also saves its motion design");
    const auto next = film.shots().last().toMap();
    check(film.motionPlan(next["prompt"].toString())["pictures"].toList().size() == 1,
          "The exported frame is available as a local approved image");
    const auto intro = QString::fromUtf8(motionJson(directMotion("Aurora “Keep me”")));
    const auto changed = film.updateMotionPictures(next["prompt"].toString(), intro);
    check(changed["beats"].toList().first().toMap()["headline"] == "Keep me" &&
              changed["pictures"].toList().size() == 1,
          "Changing pictures preserves authored titles");
    const auto source = changed["pictures"].toList().first().toMap()["image"].toUrl().toLocalFile();
    film.closeMotion();
    check(QFile::rename(source, source + ".aside"), "Move this test's reference offline");
    const auto missing = film.motionPlan(next["prompt"].toString());
    check(!missing.contains("issue") && !missing["beats"].toList().isEmpty(),
          "An unavailable file cannot prevent opening the editable design");
    QSignalSpy failures(&film, &Film::motionPreviewFailed);
    film.requestMotionFrame(intro, 1, 2, 7);
    waitFor([&] { return !failures.empty(); }, "Report missing references from preview worker");
    check(QFile::rename(source + ".aside", source), "Reconnect the reference");
    QSignalSpy restored(&film, &Film::motionPreviewReady);
    film.requestMotionFrame(intro, 1, 2, 7);
    waitFor([&] { return !restored.empty(); }, "Retry preview after reconnecting the file");
    check(!restored.first()[1].value<QImage>().isNull(), "A missing reference is not cached");
    film.closeMotion();
    window->resize(1280, 860);
    QTest::qWait(100);
    ui.click("openMotionStudio");
    ui.click("motionDrafts");
    ui.click("firstLightExample");
    const auto storyboard = readMotion(sheet->property("json").toString().toUtf8());
    ui.click("motionToVideo");
    ui.click("motionUseAll");
    ui.click("motionCleanFrames");
    ui.get("motionShotSeconds")->setProperty("text", "4");
    ui.click("motionStartBeat2");
    waitFor([&] { return sheet->property("paintedFrame") == 72; }, "Inspect the second midpoint");
    ui.capture("motion-board");
    ui.click("motionSaveFrame");
    finish(app);
    const auto shots = film.shots();
    check(shots.size() == 8 && film.assets().size() == 7 && film.jobs().size() == 1 && !app.occupied(),
          "Six start frames create draft shots locally without a model order");
    auto clean = storyboard;
    for (auto& beat : clean) {
        beat.headline.clear();
        beat.detail.clear();
    }
    const auto marks = motionBoundaries(clean, 288);
    QSet<QString> references;
    for (int i = 0; i < clean.size(); ++i) {
        const auto shot = shots.at(i + 2).toMap();
        const auto refs = shot["refs"].toList();
        check(shot["seconds"] == 4 && shot["scene"] == "First Light" && refs.size() == 1 &&
                  shot["name"].toString().contains(clean[i].scene, Qt::CaseInsensitive),
              "Each beat has a named shot, a scene group and a single approved image");
        const auto ref = refs.first().toMap();
        references.insert(ref["id"].toString());
        if (i != 0 && i != 5)
            continue;
        const auto at = (marks[i] + marks[i + 1]) / 2;
        const auto expected = motionFrame(clean, {}, at, 288, 7, {1280, 720});
        const QImage saved(ref["image"].toUrl().toLocalFile());
        check(!saved.isNull() && saved.convertToFormat(expected.format()) == expected,
              "Leave titles out of image-to-video inputs without changing the design");
    }
    check(references.size() == 6 && !storyboard.front().headline.isEmpty() &&
              film.recoverMotion(film.motionHistory().first().toMap()["id"].toString())["beats"]
                      .toList()
                      .first()
                      .toMap()["headline"] == "FIRST LIGHT",
          "Each frame is independent and the saved design retains the original lettering");
    film.insert(takeId, "append");
    finish(app);
    check(app.ready() && app.duration() == 48, "The generated take fits the editor");
    const auto dest = QUrl::fromLocalFile(ui.output + "/motion-test.mp4");
    QTemporaryDir movies;
    const auto delivery = QUrl::fromLocalFile(movies.filePath("motion-test.mp4"));
    app.exportMovie(delivery);
    waitFor([&] { return !app.exporting(); }, "Export the motion film", making);
    check(QFileInfo(delivery.toLocalFile()).size() > 1000 && app.error().isEmpty(), "Real MP4 delivery");
    QFile::copy(delivery.toLocalFile(), dest.toLocalFile());
    const auto project = app.folder();
    app.closeProject();
    finish(app);
    check(!ui.find("doneExport"), "The previous project's export receipt closes with it");
    app.openProject(project);
    finish(app);
    const auto resumed = film.recoverMotion(unrendered);
    check(resumed["seconds"] == 30 &&
              resumed["beats"].toList().last().toMap()["headline"] == "Unrendered",
          "Draft history reopens with the film");
    film.storeShot(take["shot"].toString(), "New name", "A different shot", 3);
    finish(app);
    check(film.takes().first().toMap()["late"].toBool() &&
              film.motionPlan("", takeId)["beats"] == draft["beats"] && app.duration() == 48,
          "Saved shot and scene plan reopen together");
    QMetaObject::invokeMethod(window, "go", Q_ARG(QVariant, "Shots"));
    const auto longPrompt = QStringLiteral("Ridge → orbit → ocean → city → aurora → ribbon → ocean");
    film.storeShot({}, "Seven directions", longPrompt, 7);
    finish(app);
    ui.click("openMotionStudio");
    check(ui.find("motionBrief") && ui.get("motionBrief")->property("text") == longPrompt &&
              !ui.find("motionRender"),
          "A long direction can be edited without truncation or rendering a substitute design");
    ui.click("motionDrafts");
    ui.click("newMotionDesign");
    check(ui.get("motionBrief")->property("text").toString().isEmpty() &&
              film.shots().last().toMap()["prompt"] == longPrompt && film.jobs().size() == 1,
          "A fresh motion design leaves the original shot untouched");
    QTest::keyClick(window, Qt::Key_Escape);
    finish(app);
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication gui(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    gui.setOrganizationName("AureonTest");
    gui.setApplicationName("MotionDesk");
    return runTests([&] {
        QTemporaryDir temp;
        const auto args = gui.arguments();
        check(temp.isValid() && QDir().mkpath(args.at(2)), "Test area");
        auto runtime = std::make_shared<aureon::providers::Runtime>();
        const auto root = temp.filePath("signins");
        runtime->clients = {root, args.at(3), args.at(3), {}};
        runtime->wire = [](const aureon::providers::Packet&,
                           const aureon::media::Work&) -> aureon::providers::Reply {
            throw std::runtime_error("Unexpected network request");
        };
        Studio studio({args.at(1), temp.filePath("Projects"), temp.filePath("Cache"),
                       temp.filePath("prefs.ini"), runtime});
        studio.createProject("Motion", studio.home());
        finish(studio);
        writers(studio, root);
        QQmlApplicationEngine engine;
        auto* w = openWindow(engine, studio);
        check(w, "Launch editor");
        exercise(studio, {w, args.at(2)});
    });
}
