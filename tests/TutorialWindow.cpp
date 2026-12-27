#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Updates.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
#include <QTimer>
#include <memory>

using namespace ui_test;
using namespace aureon::desktop;
#ifdef Q_OS_MACOS
void verifyMacChrome(QQuickWindow* window);
void verifyMacMenu();
void verifyWindowMenu();
void pressMacConnections();
void chooseMacItem(const char* item);
#endif
namespace {
QRectF bounds(QQuickItem* item) {
    return item->mapRectToScene(item->boundingRect());
}
void spotlight(Screen ui, const char* name) {
    waitFor(
        [&] {
            auto* ring = ui.find("tourFocus");
            auto* target = ui.find(name);
            return ring && target && ring->property("targetName") == QString::fromUtf8(name) &&
                   bounds(ring).contains(bounds(target).center());
        },
        name);
    const auto card = bounds(ui.get("tourCard"));
    const QRectF screen(QPointF(), ui.window->size());
    check(screen.contains(card), "The tutorial stays on screen");
    check(!card.intersects(bounds(ui.get(name))), std::string("Keep live control clear: ") + name);
    check(!ui.get("tourDescription")->property("text").toString().isEmpty(), "Explain each step");
}
bool containsText(QQuickItem* item, const QString& value) {
    if (!item->isVisible())
        return false;
    if (item->property("text").toString() == value)
        return true;
    for (auto* child : item->childItems())
        if (containsText(child, value))
            return true;
    return false;
}
void hoverTip(Screen ui, const char* name) {
    auto* item = ui.get(name);
    const auto tip = item->property("hint").toString();
    check(!tip.isEmpty() && tip != item->property("text").toString(),
          std::string("Explain, don't repeat the control label: ") + name);
    QTest::mouseMove(ui.window, ui.point(name));
    check(QTest::qWaitFor([&] { return containsText(ui.window->contentItem(), tip); }, 3000),
          std::string("Visible tooltip on hover: ") + name);
    ui.capture("tooltip-" + QString::fromUtf8(name));
    QTest::mouseMove(ui.window, QPoint(1, 1));
}
void editing(Studio& app, Screen ui) {
    auto* window = ui.window;
    ui.click("homeTutorial");
    ui.capture("choose");
    ui.click("tourEdit");
    spotlight(ui, "trySample");
    ui.capture("sample");
    ui.click("trySample");
    waitFor([&] { return app.ready() && !app.busy(); }, "Open a sample from the spotlight");
    spotlight(ui, "playButton");
    ui.capture("play");
    ui.click("panelsButton");
    ui.click("viewerChoice");
    spotlight(ui, "panelsButton");
    ui.capture("hidden-viewer");
    check(ui.get("tourDescription")->property("text").toString().contains("hidden"),
          "The tour guides users back to a hidden control");
    ui.click("panelsButton");
    ui.click("viewerChoice");
    spotlight(ui, "playButton");
#ifdef Q_OS_MACOS
    if (QGuiApplication::platformName() == "cocoa") {
        auto* menu = window->findChild<QObject*>("systemWindowMenu");
        check(menu && menu->property("title") == "Window" && menu->property("count").toInt() > 8,
              "The main window owns its independent panel menu");
        verifyWindowMenu();
    }
#endif
    ui.click("playButton");
    spotlight(ui, "lanes");
    ui.click("playButton");
    ui.click("tourNext");
    spotlight(ui, "trimButton");
    ui.click("tourBack");
    spotlight(ui, "lanes");
    window->resize(1350, 820);
    QTest::qWait(240);
    spotlight(ui, "lanes");
    ui.capture("timeline");
    ui.click("tourNext");
    spotlight(ui, "trimButton");
    ui.click("trimButton");
    ui.get("trimFrames")->setProperty("text", "192");
    check(!ui.find("tourFocus"), "The trim dialog is fully interactive");
    ui.click("applyTrim");
    waitFor([&] { return app.duration() == 192 && !app.busy(); }, "Apply a real trim");
    spotlight(ui, "undoButton");
    ui.click("undoButton");
    waitFor([&] { return app.duration() == 240 && !app.busy(); }, "Undo is an ordinary edit");
    ui.click("tourNext");
    spotlight(ui, "panelsButton");
    ui.click("tourNext");
    spotlight(ui, "roomGraphics");
    ui.click("roomGraphics");
    spotlight(ui, "graphicPrompt");
    ui.get("graphicPrompt")->setProperty("text", "A title that says \"San Juan\"");
    ui.click("designGraphic");
    waitFor([&] { return !app.busy() && app.graphics()->items().size() == 1; }, "Offline, a template with the words");
    check(app.graphics()->items().first().toMap()["name"] == "San Juan" && ui.get("graphicBar0")->width() > 0,
          "Show it on its own track");
    ui.capture("graphics");
    app.selectClip(app.visibleParts(0, 1).first().toMap()["id"].toString());
    ui.click("tourNext");
    spotlight(ui, "roomSound");
    ui.click("roomSound");
    spotlight(ui, "exportButton");
    app.player()->seek(48);
    ui.click("volumeKey");
    waitFor([&] { return !app.busy() && !app.selectedPart()["volumeKeys"].toList().empty(); },
            "Add volume key from Sound");
    check(ui.get("audioEnvelope")->width() > 0, "Selected timeline waveform shows automation");
    auto* curve = ui.get("audioEnvelope");
    const auto from = curve->mapToScene({curve->width() * .2, curve->height() * .5}).toPoint();
    const auto to = from + QPoint(60, -10);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(window, to, 35);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
    waitFor(
        [&] {
            auto points = app.selectedPart()["volumeKeys"].toList();
            return !app.busy() && !points.empty() && points.first().toMap()["frame"].toInt() > 48 &&
                   points.first().toMap()["gain"].toDouble() > 1;
        },
        "Drag volume point in both dimensions");
    ui.capture("audio-automation");
    ui.click("exportButton");
    ui.click("cancelMovie");
    spotlight(ui, "exportButton");
    ui.click("tourSkip");
    check(!ui.find("tourFocus") && app.duration() == 240, "Skipping keeps the current edit");
    ui.click("helpButton");
    ui.click("tourChoice");
    ui.click("tourEdit");
    spotlight(ui, "playButton");
    QTest::keyClick(window, Qt::Key_Escape);
    waitFor([&] { return !ui.find("tourFocus"); }, "Dismiss via keyboard");
    ui.click("colorButton");
    ui.get("color-exposure");
    hoverTip(ui, "color-exposure");
    ui.capture("grade");
    ui.click("projectsButton");
    waitFor([&] { return !app.editing(); }, "Close sample");
}
void ai(Studio& app, Screen ui) {
    ui.window->resize(900, 610);
    waitFor([&] { return ui.point("homeTutorial").x() < ui.window->width() - 45; },
            "Compact layout positions the tutorial button");
    ui.click("homeTutorial");
    ui.click("tourAI");
    spotlight(ui, "newProject");
    ui.click("newProject");
    check(!ui.find("tourFocus"), "Do not cover a project form");
    ui.click("createProject");
    ui.click("skipSetup");
    spotlight(ui, "storyText");
    ui.capture("story");
    check(!ui.find("skipStory"), "Avoid competing project stages during a focused Story lesson");
    ui.window->resize(780, 564);
    QTest::qWait(175);
    spotlight(ui, "storyText");
    ui.capture("compact-story");
    auto* story = ui.get("storyText");
    auto* input = qvariant_cast<QQuickItem*>(story->property("input"));
    check(input && input->width() <= story->width() + 1, "Story text wraps before the microphone");
    ui.get("storyText")->setProperty("text", "A courier crosses the hill. A letter arrives.");
    auto* target = ui.get("projectAspectRatio");
    auto* pane = target->parentItem();
    while (pane && !pane->property("contentY").isValid())
        pane = pane->parentItem();
    check(pane &&
              pane->setProperty("contentY", pane->property("contentHeight").toDouble() - pane->height()),
          "Start the next lesson with the film plan scrolled down");
    ui.click("tourNext");
    spotlight(ui, "projectAspectRatio");
    check(bounds(pane).contains(bounds(target)), "Reveal the live aspect selector inside the scrolled panel");
    check(bounds(target).top() - bounds(pane).top() >= 20, "Leave room for the selector’s label");
    ui.capture("aspect-ratio");
    ui.click("tourNext");
    spotlight(ui, "planBudget");
    ui.window->resize(900, 610);
    QTest::qWait(175);
    ui.click("tourNext");
    spotlight(ui, "connectionsButton");
    ui.click("tourNext");
    spotlight(ui, "roomAssets");
    ui.click("roomAssets");
    spotlight(ui, "newAsset");
    ui.click("newAsset");
    check(!ui.find("tourFocus"), "Pause guidance while editing an asset");
    ui.click("cancelAsset");
    spotlight(ui, "newAsset");
    ui.click("tourNext");
    spotlight(ui, "goToShots");
    ui.click("goToShots");
    spotlight(ui, "planFromStory");
    ui.capture("shots");
    ui.click("planFromStory");
    ui.get("storySection");
    ui.click("closePassage");
    spotlight(ui, "planFromStory");
    ui.click("tourNext");
    spotlight(ui, "planVideoModel");
    ui.click("tourNext");
    spotlight(ui, "addShot");
    ui.click("tourNext");
    spotlight(ui, "roomEdit");
    ui.click("roomEdit");
    waitFor([&] { return ui.get("tourFocus")->property("targetName") == "exportButton"; },
            "Show the export control on the final step");
    ui.click("tourNext");
    check(ui.find("nextSound") && !ui.find("guideAction"),
          "After a tour, the film guide and short editing guide do not compete");
    auto* button = ui.window->findChild<QQuickItem*>("exportButton");
    check(button && button->isVisible() && !button->isEnabled(), "An empty timeline cannot export");
    check(button->property("hint").toString().contains("clip"),
          "Explain how to enable export when the timeline is empty");
    QTest::mouseMove(ui.window, bounds(button).center().toPoint());
    check(
        QTest::qWaitFor(
            [&] { return containsText(ui.window->contentItem(), button->property("hint").toString()); },
            1500),
        "Disabled commands still provide hover help");
    ui.capture("tooltip-export");
    ui.click("guideButton");
    check(ui.find("guideAction") && !ui.find("nextSound"),
          "The user can switch to the short editing guide");
    ui.click("detachGuide");
    auto* external = ui.get("dock-guide")->window();
    waitFor([&] { return external != ui.window && external->isVisible(); }, "Detached editing guide");
    ui.click("helpButton");
    ui.click("tourChoice");
    ui.click("tourEdit");
    spotlight(ui, "addClip");
    waitFor([&] { return !external->isVisible(); }, "Temporarily hide the detached guide during a tour");
    check(!ui.get("guideButton")->property("active").toBool(),
          "The guide toggle agrees with the hidden floating window");
    ui.click("guideButton");
    waitFor([&] { return external->isVisible(); }, "Resume the detached guide with one click");
    ui.click("dock-guide");
    ui.get("detachGuide");
    check(!ui.find("tourFocus") && app.film()->jobs().isEmpty() && app.film()->shots().isEmpty() &&
              !app.occupied() && !app.film()->online(),
          "Navigating the AI tutorial never creates or buys a generation");
}
void updateCheck(Screen ui) {
    auto calls = std::make_shared<int>(0);
    UpdateSteps steps;
    steps.lookup = [calls](Updates::Reply reply) {
        ++*calls;
        reply(R"({"tag_name":"v1.3.0","draft":false,"prerelease":false,"assets":[)"
              R"({"name":"Aureon.video-1.3.0-macOS-universal.dmg","size":9,"digest":"sha256:)" +
              QByteArray(64, 'a') + R"("}]})");
    };
    steps.get = [](const Release& next, const aureon::media::Work&) {
        return UpdateResult{UpdateResult::Ready, next.version};
    };
    auto* fake = new Updates(steps, ui.window);
    check(ui.window->setProperty("releaseChecker", QVariant::fromValue(static_cast<QObject*>(fake))),
          "Release checker injection is available for offline UI testing");
    check(!*calls, "No update request on launch");
#ifdef Q_OS_MACOS
    if (QGuiApplication::platformName() == "cocoa")
        chooseMacItem("Check for Updates…");
    else
#endif
    {
        ui.click("homeHelp");
        ui.click("checkForUpdates");
    }
    waitFor([&] { return ui.find("restartToUpdate") != nullptr; }, "The new version gets itself");
    check(*calls == 1 && ui.get("updateMessage")->property("text").toString().contains("1.3.0 is ready") &&
              ui.get("automaticUpdates")->property("checked").toBool() && !ui.find("openRelease"),
          "Nothing to download or drag, only a restart when it suits");
    ui.capture("update-found");
    ui.click("automaticUpdates");
    check(!fake->automatic(), "Automatic updates can be turned off");
    ui.click("automaticUpdates");
    check(fake->automatic() && !fake->restarting(), "and on again");
    ui.click("dismissUpdate");
}
void shortcuts(Screen ui) {
    auto* window = ui.window;
    QTest::keyClick(window, Qt::Key_G, Qt::ControlModifier | Qt::ShiftModifier);
    ui.get("tourAI");
    QTest::keyClick(window, Qt::Key_Escape);
    waitFor([&] { return !ui.find("tourAI"); }, "Escape dismisses chooser");
    QTest::keyClick(window, Qt::Key_Comma, Qt::ControlModifier);
    ui.get("enableOnline");
    ui.click("closeAccounts");
    QTest::keyClick(window, Qt::Key_Slash, Qt::ControlModifier);
    ui.get("closeShortcuts");
    ui.capture("shortcuts");
    ui.click("closeShortcuts");
}
void exercise(Studio& app, Screen ui) {
    auto* window = ui.window;
    window->resize(900, 610);
    waitFor([&] { return window->isExposed(); }, "Expose project picker");
#ifdef Q_OS_MACOS
    if (QGuiApplication::platformName() == "cocoa") {
        window->requestActivate();
        QTest::qWait(125);
        verifyMacChrome(window);
        verifyMacMenu();
        chooseMacItem("About Aureon.video");
        check(ui.get("installedVersion")->property("text").toString().contains("1.2.3"),
              "About reports the running app version");
        ui.capture("about");
        ui.click("closeAbout");
        pressMacConnections();
        ui.get("enableOnline");
        ui.capture("connections");
        ui.click("service-fal");
        ui.click("showServiceModels");
        const auto providerNames = ui.get("serviceModels")->property("text").toString();
        check(providerNames.contains("Kling") && providerNames.contains("LTX"),
              "Entire provider list opens");
        ui.capture("provider-list");
        ui.click("closeAccounts");
        check(!app.film()->online() && !app.film()->accounts().size(),
              "No network on opening Connections");
    }
#endif
    updateCheck(ui);
    if (QGuiApplication::platformName() == "offscreen")
        shortcuts(ui);
    editing(app, ui);
    ai(app, ui);
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication application(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    application.setApplicationVersion("1.2.3");
    application.setOrganizationName("AureonTest");
    application.setApplicationName("TourCheck");
    return runTests([&] {
        QTemporaryDir dir;
        auto args = application.arguments();
        check(dir.isValid() && QDir().mkpath(args.at(2)), "Private tutorial test directory");
        Studio app({args[1], dir.filePath("Movies"), dir.filePath("cache"), dir.filePath("state.ini")});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, app);
        check(window, "Open tutorial window");
        QTimer::singleShot(100, window, [&] {
            application.exit(runTests([&] { exercise(app, {window, args.at(2)}); }));
        });
        check(application.exec() == 0, "Interactive walkthrough");
    });
}
