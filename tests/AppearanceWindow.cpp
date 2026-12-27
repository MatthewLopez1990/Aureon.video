#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QSettings>
#include <QTemporaryDir>
#include <cmath>

using namespace aureon::desktop;
using namespace ui_test;

namespace {
double luminance(const QColor& color) {
    const auto linear = [](double v) {
        return v < .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4);
    };
    return .2126 * linear(color.redF()) + .7152 * linear(color.greenF()) + .0722 * linear(color.blueF());
}
double contrast(const QColor& ink, const QColor& ground) {
    const auto a = luminance(ink), b = luminance(ground);
    return (std::max(a, b) + .05) / (std::min(a, b) + .05);
}
void loadSample(Studio& editor, Screen ui) {
    ui.window->resize(1440, 900);
    waitFor([&] { return ui.window->isExposed(); }, "Show the project picker");
    ui.click("trySample");
    waitFor([&] { return editor.ready() && !editor.busy(); }, "Open sample", making);
    editor.skipGuide();
    editor.player()->seek(50);
    waitFor([&] { return editor.player()->presented() == 50; }, "Present frame 50");
}
void showSettings(Screen ui) {
    ui.click("panelsButton");
    ui.click("appearanceChoice");
    ui.get("applyAppearance");
}
QColor selectedRoom(Screen ui) {
    return ui.get("roomEdit")->property("tint").value<QColor>();
}
QImage filmPixels(Screen ui) {
    QTest::mouseMove(ui.window, QPoint(4, 4));
    QTest::qWait(150);
    const auto grab = ui.window->grabWindow();
    const auto* frame = ui.get("videoFrame");
    const auto center = frame->mapToScene(frame->boundingRect().center()) * grab.devicePixelRatio();
    return grab.copy(QRect(center.toPoint() - QPoint(100, 70), QSize(200, 140)));
}
void appearance(Studio& editor, Screen ui) {
    const auto revision = editor.revision();
    check(ui.find("commandSearch"), "Find a tool is one click from the main editing toolbar");
    ui.click("commandSearch");
    ui.get("findTool");
    QTest::keyClick(ui.window, Qt::Key_Escape);
    waitFor([&] { return !ui.find("findTool"); }, "Close tool search");
    const auto initial = selectedRoom(ui);
    const auto picture = filmPixels(ui);
    check(!picture.isNull(), "Sample pixels");
    showSettings(ui);
    auto* prefs = ui.window->property("prefs").value<QObject*>();
    check(prefs, "Settings");
    const auto original = prefs->property("appearance");
    QList<QColor> colors;
    for (const auto name : {"Aureon", "Tide", "Dusk", "Graphite"}) {
        ui.click(qPrintable(QString("look-") + name));
        const auto accent = selectedRoom(ui);
        check(!colors.contains(accent), "Different palette, different active room");
        colors.append(accent);
        const auto* panel = ui.get("surface-viewer");
        auto ground = panel->property("color").value<QColor>();
        check(contrast(accent, ground) >= 4.5, "Readable timecode and selection on the active surface");
        check(contrast(ui.get("exportButton")->property("tint").value<QColor>(), accent) >= 4.5,
              "Readable primary actions");
    }
    check(prefs->property("appearance") == original, "Preview does not change saved preferences");
    ui.click("interfaceContrast");
    ui.click("interfaceStill");
    ui.capture("appearance");
    QTest::keyClick(ui.window, Qt::Key_Escape);
    waitFor([&] { return !ui.find("applyAppearance"); }, "Dismiss settings");
    check(selectedRoom(ui) == initial && !prefs->property("strongContrast").toBool(),
          "Escape discards the entire preview");
    showSettings(ui);
    ui.click("look-Dusk");
    ui.click("interfaceContrast");
    ui.click("interfaceStill");
    ui.click("applyAppearance");
    const auto updated = selectedRoom(ui);
    check(updated != initial && prefs->property("appearance") == "Dusk" &&
              prefs->property("strongContrast").toBool() && prefs->property("stillInterface").toBool(),
          "The chosen look and comfort options were saved");
    check(filmPixels(ui) == picture && editor.revision() == revision &&
              editor.player()->position() == 50,
          "Changing the interface leaves the monitor and the edit untouched");
    ui.capture("dusk");
    ui.click("detachViewer");
    waitFor([&] { return ui.find("dock-viewer"); }, "A detached monitor");
    check(ui.get("positionLabel")->property("color").value<QColor>() == updated,
          "Floating timecode matches");
    ui.click("dock-viewer");
    ui.window->resize(900, 610);
    QTest::qWait(120);
    showSettings(ui);
    auto* save = ui.get("applyAppearance");
    check(QRectF(QPointF(), ui.window->size()).contains(save->mapRectToScene(save->boundingRect())),
          "Compact sheet keeps the save button within reach");
    ui.capture("compact-appearance");
    ui.click("resetAppearance");
    check(selectedRoom(ui) == initial, "Restore default appearance");
    ui.click("cancelAppearance");
    check(selectedRoom(ui) == updated, "Cancel a reset");
}
void skimRecents(Studio& editor, Screen ui) {
    auto* w = ui.window;
    w->resize(1440, 900);
    waitFor([&] { return w->isExposed(); }, "Open recent projects");
    auto* card = ui.get("recent0");
    auto* still = ui.get("projectPoster0");
    waitFor([&] { return still->property("sourceSize").toSize().width() > 1; },
            "Project picture reopens from local cache");
    const auto first = still->property("source").toUrl();
    check(first.scheme() == "image", "Project browsing never loads an original or a remote image");
    const auto point = card->mapToScene({card->width() * .92, card->height() * .5}).toPoint();
    QTest::mouseMove(w, point);
    check(still->property("source").toUrl() == first, "Reduced motion keeps the first preview still");
    QTest::mouseMove(w, QPoint(4, 4));
    ui.click("homeHelp");
    ui.click("helpAppearance");
    ui.click("interfaceStill");
    ui.click("applyAppearance");
    QTest::mouseMove(w, point);
    waitFor(
        [&] {
            return still->property("source").toUrl() != first &&
                   still->property("status").toInt() == 1 &&
                   still->property("sourceSize").toSize().width() > 1;
        },
        "Hover skims later footage");
    check(!editor.editing() && !editor.busy(), "Browsing does not open the project");
    ui.capture("recent-preview");
    ui.click("toggleProjectPreviews");
    check(still->property("source").toUrl().isEmpty(), "Hide clears preview requests");
    ui.click("toggleProjectPreviews");
    editor.clearUnused();
    waitFor([&] { return !editor.busy(); }, "Clear local previews");
    check(editor.cacheBytes() == 0, "Clearing during a thumbnail read must leave no orphaned strip");
    waitFor([&] { return still->property("sourceSize").toSize().width() == 1; },
            "Clearing previews clears the project thumbnail without touching the media");
    ui.click("forget0");
    check(editor.recent().isEmpty(), "Forgetting a project also forgets its frame references");
}
void startEmpty(Studio& editor, Screen ui) {
    ui.window->resize(1440, 900);
    ui.click("newProject");
    ui.click("createProject");
    waitFor([&] { return editor.editing() && !editor.busy(); }, "Create project");
    ui.click("skipSetup");
    ui.click("roomEdit");
    ui.get("addClip");
    ui.capture("start");
    ui.click("createMotionFromEdit");
    ui.get("motionName");
    check(editor.film()->jobs().isEmpty() && !editor.occupied(), "Create opens an unsubmitted design");
    QTest::keyClick(ui.window, Qt::Key_Escape);
    waitFor([&] { return !ui.find("motionName") && ui.find("addClip"); }, "Return to the empty edit");
}
void practiceFilms(Studio& editor, Screen ui) {
    const auto* name = ui.get("practiceName");
    const auto* art = ui.get("practiceArt");
    waitFor([&] { return art->property("sourceSize").toSize().width() >= 1536; },
            "The poster fills a 1920-wide desktop at native resolution");
    QTest::mouseMove(ui.window, ui.point("exampleButton"));
    waitFor([&] { return name->property("text") == "Before the Rain"; },
            "Point at the example to preview it");
    ui.capture("practice-rain");
    QTest::mouseMove(ui.window, ui.point("trySample"));
    waitFor([&] { return name->property("text") == "Golden Hour"; }, "Return to the practice clip");
    check(!editor.editing() && editor.recent().isEmpty(), "Previewing a sample creates no project");
}
void browseByKeyboard(const QString& sample, const QString& output) {
    QTemporaryDir temp;
    const auto settings = temp.filePath("picker.ini");
    QVariantList rows;
    for (int i = 0; i < 8; ++i) {
        const auto name = QString("Interview %1").arg(i + 1);
        rows << QVariantMap{{"folder", QUrl::fromLocalFile(temp.filePath(name + ".aureon"))},
                            {"title", name},
                            {"detail", "24 fps"}};
    }
    QSettings(settings, QSettings::IniFormat).setValue("projects", rows);
    Studio editor({sample, temp.filePath("Movies"), temp.filePath("Cache"), settings});
    QQmlApplicationEngine engine;
    auto* window = openWindow(engine, editor);
    check(window, "Load saved project list");
    window->resize(900, 610);
    window->requestActivate();
    waitFor([&] { return window->isActive(); }, "Keyboard focus on project picker");
    Screen ui{window, output};
    ui.get("recent0")->forceActiveFocus(Qt::TabFocusReason);
    for (int i = 0; i < 32; ++i) {
        auto* focused = window->activeFocusItem();
        if (focused && focused->objectName() == "recent7")
            break;
        QTest::keyClick(window, Qt::Key_Tab);
        QTest::qWait(15);
    }
    waitFor(
        [&] {
            auto* last = ui.find("recent7");
            return last && last->hasActiveFocus() &&
                   QRectF(QPointF(), window->size())
                       .contains(last->mapRectToScene(last->boundingRect()));
        },
        "Tab scrolls the last project into view");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("Appearance");
    return runTests([&] {
        QTemporaryDir temp;
        const auto args = app.arguments();
        check(temp.isValid() && QDir().mkpath(args.at(2)), "Test directories");
        for (bool first : {true, false}) {
            Studio editor({args.at(1), temp.filePath("Films"), temp.filePath("Cache"),
                           temp.filePath("prefs.ini")});
            QQmlApplicationEngine engine;
            auto* window = openWindow(engine, editor);
            check(window, "Launch editor");
            Screen ui{window, args.at(2)};
            if (first) {
                loadSample(editor, ui);
                appearance(editor, ui);
            } else {
                auto* prefs = window->property("prefs").value<QObject*>();
                check(prefs && prefs->property("appearance") == "Dusk" &&
                          prefs->property("strongContrast").toBool(),
                      "Appearance reopens for the next project");
                skimRecents(editor, ui);
                practiceFilms(editor, ui);
                startEmpty(editor, ui);
            }
        }
        browseByKeyboard(args.at(1), args.at(2));
    });
}
