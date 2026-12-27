#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include <QAccessible>
#include <QFileInfo>
#include <QQmlApplicationEngine>
#include <QSignalSpy>
#include <QTemporaryDir>
using namespace ui_test;
using namespace aureon::desktop;
namespace {
void named(QQuickItem* item) {
    auto* control = QAccessible::queryAccessibleInterface(item);
    check(control && !control->text(QAccessible::Name).trimmed().isEmpty(),
          "Control has an accessible name");
}
int tabTo(Screen ui, const char* name, int limit) {
    for (int i = 0; i <= limit; ++i) {
        auto* target = ui.find(name);
        if (target && target->hasActiveFocus()) {
            named(target);
            return i;
        }
        QTest::keyClick(ui.window, Qt::Key_Tab);
    }
    throw std::runtime_error(std::string("Cannot reach by keyboard: ") + name);
}
void firstSession(Studio& studio, Screen ui) {
    auto* w = ui.window;
    w->resize(940, 640);
    waitFor([&] { return w->isExposed(); }, "Open Projects");
    w->requestActivate();
    waitFor([&] { return w->isActive(); }, "Keyboard workspace active");
    const auto keys = tabTo(ui, "trySample", 9);
    qInfo() << "Tab presses to Try a sample" << keys;
    QTest::keyClick(w, Qt::Key_Space);
    waitFor([&] { return studio.ready() && !studio.busy(); }, "Playable sample");
    named(ui.get("playButton"));
    named(ui.get("guideAction"));
    QTest::keyClick(w, Qt::Key_T);
    waitFor([&] { return ui.find("trimSeconds") && ui.find("trimSeconds")->hasActiveFocus(); },
            "Trim seconds gets focus");
    named(ui.get("trimSeconds"));
    QTest::keyClick(w, Qt::Key_8);
    QTest::keyClick(w, Qt::Key_Return);
    waitFor([&] { return studio.duration() == 192 && !studio.busy(); }, "Keyboard trim");
    QTest::keyClick(w, Qt::Key_Z, Qt::ControlModifier);
    waitFor([&] { return studio.duration() == 240 && !studio.busy(); }, "Keyboard undo");
    QTest::keyClick(w, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
    waitFor([&] { return studio.duration() == 192 && !studio.busy(); }, "Keyboard redo");
    QSignalSpy rendered(&studio, &Studio::exportReady);
    QString firstFile;
    for (int i = 1; i <= 2; ++i) {
        QTest::keyClick(w, Qt::Key_E, Qt::ControlModifier);
        ui.get("startExport");
        check(ui.get("shareOption")->property("active").toBool(), "Default to the broadly playable MP4");
        check(tabTo(ui, "startExport", 1) <= 1, "Export action ready to activate");
        QTest::keyClick(w, Qt::Key_Space);
        check(QTest::qWaitFor([&] { return rendered.size() == i || !studio.error().isEmpty(); }, 30000),
              "Saved movie");
        check(studio.error().isEmpty(), studio.error().toStdString());
        const auto file = rendered.last().first().toUrl().toLocalFile();
        check(file.endsWith(".mp4") && QFileInfo(file).size() > 0 && file != firstFile,
              "A second export chooses a fresh name");
        if (i == 1)
            firstFile = file;
        else
            check(QFileInfo(firstFile).isFile(), "Original output remains intact");
        tabTo(ui, "doneExport", 2);
        QTest::keyClick(w, Qt::Key_Space);
        QTest::qWait(100);
    }
    QTest::keyClick(w, Qt::Key_W, Qt::ControlModifier | Qt::ShiftModifier);
    waitFor([&] { return !studio.editing(); }, "Return to projects");
    tabTo(ui, "recent0", 14);
    QTest::keyClick(w, Qt::Key_Space);
    waitFor([&] { return studio.ready() && studio.duration() == 192; }, "Reopen with keyboard");
    check(studio.lastExport().value("movie").toUrl() == rendered.last().first().toUrl(),
          "Can find the latest movie after reopening");
    QTest::keyClick(w, Qt::Key_M, Qt::ControlModifier | Qt::ShiftModifier);
    waitFor(
        [&] {
            auto* mixer = w->findChild<QWindow*>("floating-mixer");
            return mixer && mixer->isVisible();
        },
        "Find mixer by keyboard");
    QTest::keyClick(w, Qt::Key_0, Qt::ControlModifier | Qt::ShiftModifier);
    waitFor([&] { return !w->findChild<QWindow*>("floating-mixer")->isVisible(); },
            "Bring all panels back by keyboard");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("KeyboardOnly");
    return runTests([&] {
        QTemporaryDir temp;
        Studio studio({app.arguments().at(1), temp.filePath("Movies"), temp.filePath("Cache"),
                       temp.filePath("local.ini")});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Open first session");
        firstSession(studio, {window, {}});
    });
}
