#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include <QDir>
#include <QQmlApplicationEngine>
#include <QSignalSpy>
#include <QTemporaryDir>
using namespace aureon::desktop;
using namespace ui_test;
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("Recovery");
    return runTests([&] {
        QTemporaryDir temp;
        Studio studio({app.arguments().at(1), temp.filePath("Movies"), temp.filePath("cache"),
                       temp.filePath("local.ini")});
        QQmlApplicationEngine engine;
        Screen ui{openWindow(engine, studio), app.arguments().at(2)};
        check(ui.window && QDir().mkpath(ui.output), "Recovery workspace");
        ui.window->resize(940, 640);
        waitFor([&] { return ui.window->isExposed(); }, "Exposed");
        ui.click("trySample");
        waitFor([&] { return studio.ready() && !studio.busy(); }, "Open the sample");
        ui.click("saveButton");
        waitFor([&] { return !studio.busy(); }, "Recovery copy saved");
        auto folder = studio.folder();
        QSignalSpy copied(&studio, &Studio::copyReady);
        ui.click("projectOptions");
        ui.click("collectProject");
        ui.get("makePortable");
        ui.capture("portable");
        ui.click("makePortable");
        waitFor([&] { return copied.size() == 1; }, "Portable copy saved");
        ui.click("finishCollect");
        ui.click("projectsButton");
        waitFor([&] { return !studio.editing(); }, "Closed");
        QFile damage(folder.toLocalFile() + "/project.sqlite");
        check(damage.open(QIODevice::WriteOnly) && damage.write("damage") == 6,
              "Staged damaged project");
        damage.close();
        ui.click("recent0");
        ui.get("recoverProject");
        ui.capture("recover");
        ui.click("recoverProject");
        waitFor([&] { return studio.ready() && !studio.busy(); }, "Recovered");
        check(studio.folder() != folder && studio.duration() == 240 && !studio.canRecover() &&
                  studio.error().isEmpty(),
              "Recovered as another copy");
    });
}
