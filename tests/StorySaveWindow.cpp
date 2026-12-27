#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include "storage/Sqlite.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
using namespace aureon::desktop;
using namespace ui_test;
namespace {
void go(Screen ui, QString name) {
    check(QMetaObject::invokeMethod(ui.window, "go", Q_ARG(QVariant, name)), "Navigate rooms");
}
void exercise(Screen ui, Studio& editor) {
    waitFor([&] { return ui.window->isExposed(); }, "Window exposed");
    ui.click("newProject");
    ui.click("createProject");
    ui.click("skipSetup");
    auto* story = ui.get("storyText");
    const auto first = QString("A plane banks left."),
               latest = first + " This phrase is still being typed.";
    story->setProperty("text", first);
    editor.film()->storeScript(first);
    check(editor.busy(), "Simulate typing before an autosave has finished");
    story->setProperty("text", latest);
    go(ui, "Edit");
    waitFor([&] { return !editor.busy() && ui.window->property("room") == "Edit"; },
            "Move after saving all pending changes");
    check(editor.film()->script() == latest, "Do not lose text entered during a prior save");
    go(ui, "Story");
    check(ui.get("storyText")->property("text") == latest, "Revisit the current script");
    const auto db = editor.folder().toLocalFile() + "/project.sqlite";
    {
        aureon::sql::Database test(db, SQLITE_OPEN_READWRITE);
        test.exec("CREATE TRIGGER write_failure BEFORE UPDATE ON documents WHEN NEW.key='production' "
                  "BEGIN SELECT RAISE(ABORT,'simulated full disk'); END");
    }
    const auto newText = latest + " Keep this even on a full disk.";
    ui.get("storyText")->setProperty("text", newText);
    go(ui, "Assets");
    waitFor([&] { return !editor.error().isEmpty(); }, "Surface rejected save");
    check(ui.window->property("room") == "Story" && ui.get("storyText")->property("text") == newText &&
              editor.film()->script() == latest,
          "Stay on the unsaved text on failure");
    {
        aureon::sql::Database test(db, SQLITE_OPEN_READWRITE);
        test.exec("DROP TRIGGER write_failure");
    }
    ui.click("dismissError");
    go(ui, "Assets");
    waitFor([&] { return !editor.busy() && ui.window->property("room") == "Assets"; }, "Retry save");
    check(editor.film()->script() == newText, "Save the retained draft");
    go(ui, "Story");
    ui.click("detachScript");
    ui.click("draftOutline");
    ui.get("acceptSuggestion");
    const auto suggested = editor.film()->suggestion()["text"].toString();
    const auto amended = newText + " The plane disappears behind clouds.";
    story->setProperty("text", amended);
    ui.click("acceptSuggestion");
    waitFor([&] { return !editor.busy() && editor.film()->suggestion().isEmpty(); }, "Review ends");
    check(story->property("text") == amended && editor.film()->scripts().contains(suggested),
          "A reviewed draft cannot replace words typed later in a detached window");
    waitFor([&] { return !editor.busy() && editor.film()->script() == amended; },
            "The more recent words are autosaved, with the accepted suggestion in History");
    ui.click("dock-script");
    ui.click("draftOutline");
    ui.get("acceptSuggestion");
    const auto accepted = editor.film()->suggestion()["text"].toString();
    ui.click("acceptSuggestion");
    waitFor([&] { return !editor.busy() && editor.film()->script() == accepted; },
            "A reviewed suggestion normally updates an unchanged story");
    check(story->property("text") == accepted, "Untouched text receives the accepted version");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setApplicationName("AureonStorySave");
    return runTests([&] {
        QTemporaryDir temp;
        Studio studio(
            {{}, temp.filePath("Movies"), temp.filePath("cache"), temp.filePath("config.ini")});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Launch story save window");
        exercise({window, {}}, studio);
    });
}
