#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
using namespace ui_test;
using namespace aureon::desktop;
namespace {
void run(Studio& studio, Screen ui, const QString& original) {
    auto* w = ui.window;
    auto& film = *studio.film();
    auto settle = [&] {
        waitFor([&] { return !studio.busy() && !film.working(); }, "Job did not settle", making);
        check(studio.error().isEmpty(), studio.error().toStdString());
        QTest::qWait(140);
    };
    w->resize(1440, 900);
    waitFor([&] { return w->isExposed(); }, "Editor shown");
    ui.capture("projects");
    ui.click("exampleButton");
    settle();
    check(studio.duration() == 288, "Complete demo in one action");
    studio.player()->seek(128);
    ui.capture("demo");
    auto* preview = ui.get("binThumbnail");
    check(preview && !preview->property("crop").toBool() && preview->height() >= preview->width() * .55,
          "The bin shows the entire frame including faces near the top");
    const auto ordered = studio.library();
    check(ordered.at(0).toMap()["name"] == "Wide.mov" && ordered.at(1).toMap()["name"] == "Follow.mov" &&
              ordered.at(2).toMap()["name"] == "Strike.mov" &&
              ordered.at(3).toMap()["name"] == "Wind.wav",
          "Video and sound follow timeline order in the bin");
    auto* findFile = ui.get("filterBin");
    check(findFile->setProperty("text", "steps"), "Search inside the project");
    auto* files = ui.get("binFiles");
    waitFor([&] { return files->property("count").toInt() == 1; }, "Isolate a single recording");
    check(findFile->setProperty("text", ""), "Clear filter");
    waitFor([&] { return files->property("count").toInt() == 6; }, "All sources available after search");
    ui.click("roomAssets");
    for (auto name : {"art-Front", "art-Profile", "art-Back"}) {
        auto* view = ui.get(name);
        waitFor([&] { return view->property("status").toInt() == 1; },
                "Load the reference contact sheet");
    }
    ui.capture("assets");
    ui.click("editAsset");
    ui.get("assetName")->setProperty("text", "Noah at dawn");
    ui.click("createAsset");
    settle();
    check(film.assets().first().toMap()["alias"] == "Noah" &&
              film.assets().first().toMap()["name"] == "Noah at dawn",
          "Editing notes preserves the old mention");
    ui.click("studyProfile");
    settle();
    check(film.review().isEmpty() && film.views(film.assets().first().toMap()["id"].toString())
                                         .at(1)
                                         .toMap()["approved"]
                                         .toBool(),
          "One click regenerates and selects this angle");
    ui.click("roomShots");
    ui.capture("changed-shot");
    check(film.shots().first().toMap()["outdated"].toBool(), "Changed approval highlighted");
    ui.click("refreshShot");
    settle();
    check(!film.shots().first().toMap()["outdated"].toBool(), "Rebind by explicit choice");
    ui.click("shotHistory");
    ui.capture("shot-history");
    ui.click("restoreVersion1");
    settle();
    check(film.shots().first().toMap()["outdated"].toBool(),
          "Restoring a previous reference is explicit");
    ui.click("refreshShot");
    settle();
    ui.click("generateShot");
    check(film.review().isEmpty(), "One click requests the take");
    settle();
    check(film.takes().size() == 4 && studio.clipCount() == 6, "New take doesn't change assembly");
    auto* poster = ui.get("takePoster");
    waitFor([&] { return poster->property("status").toInt() == 1; }, "Show the local take preview");
    ui.capture("takes");
    ui.click("compareTakes");
    waitFor([&] { return film.comparing() && !film.left().isNull() && !film.right().isNull(); },
            "Comparison ready");
    ui.capture("compare");
    check(ui.find("compareA") && ui.find("compareB") && !ui.find("audioPrompt"),
          "Both pictures visible without audio-only notice");
    ui.click("closeComparison");
    ui.click("keepTake");
    settle();
    check(studio.clipCount() == 6 && studio.library().size() == 7, "Keep changes only the library");
    ui.click("insertTake");
    settle();
    check(studio.clipCount() == 7, "Explicit Insert");
    ui.click("undoButton");
    settle();
    check(studio.duration() == 288 && studio.clipCount() == 6, "One undo returns to the example");
    QTemporaryDir incoming;
    check(incoming.isValid() && QFile::copy(original, incoming.filePath("Take C.mov")),
          "Import fixture ready");
    ui.click("roomShots");
    auto* picker = w->findChild<QObject*>("takePicker");
    check(picker && picker->setProperty("currentFolder", QUrl::fromLocalFile(incoming.path())),
          "Open import picker");
    ui.click("importShot");
    waitFor([&] { return picker->property("visible").toBool(); }, "Take picker visible");
    QTest::qWait(180);
    auto* entry = ui.get("fileDialogDelegate0");
    QTest::mouseDClick(entry->window(), Qt::LeftButton, Qt::NoModifier,
                       entry->mapToScene(entry->boundingRect().center()).toPoint());
    waitFor([&] { return !studio.busy() && film.takes().size() == 5; }, "New imported take attached");
    check(studio.clipCount() == 6 && studio.library().size() == 7, "Review before Keep");
    ui.click("compareTakes");
    ui.click("against1");
    waitFor([&] { return film.pair() && !film.right().isNull(); }, "Choose either other take as B");
    ui.click("closeComparison");
    ui.click("keepTake");
    settle();
    check(!ui.find("replacePicture"), "Undoing an insert never picks another clip to replace");
    studio.selectClip(studio.visibleParts(0, 10).first().toMap()["id"].toString());
    ui.click("replacePicture");
    ui.get("checkReplacement");
    ui.capture("replace");
    ui.click("checkReplacement");
    ui.get("applyChange");
    ui.capture("replace-preview");
    ui.click("applyChange");
    settle();
    check(studio.selectedPart()["source"] == film.takes().first().toMap()["id"] &&
              studio.duration() == 288,
          "Replace only the desired shot");
    ui.click("undoButton");
    settle();
    w->resize(940, 640);
    ui.click("roomAssets");
    auto* picture = ui.get("art-Profile");
    waitFor([&] { return picture->property("status").toInt() == 1; },
            "Profile loaded after leaving and returning");
    ui.capture("assets-small");
    ui.click("roomShots");
    ui.capture("shots-small");
    check(studio.error().isEmpty(), studio.error().toStdString());
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("CreativeWorkflow");
    return runTests([&] {
        QTemporaryDir t;
        auto args = app.arguments();
        check(t.isValid() && QDir().mkpath(args.at(2)), "Test area");
        Studio studio(
            {args.at(1), t.path() + "/Projects", t.path() + "/Cache", t.path() + "/local.ini"});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load editor");
        run(studio, {window, args.at(2)}, args.at(1));
    });
}
