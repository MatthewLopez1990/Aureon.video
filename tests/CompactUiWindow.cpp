#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>

using namespace ui_test;
using namespace aureon;
using namespace aureon::desktop;

namespace {
struct LocalVault final : providers::Vault {
    QByteArray value;
    void save(const QString&, const QByteArray& token) override { value = token; }
    void remove(const QString&) override { value.clear(); }
    QByteArray read(const QString&) override { return value; }
};

QRectF sceneBounds(QQuickItem* item) {
    return item->mapRectToScene(item->boundingRect());
}

QQuickItem* findTextItem(QQuickItem* item, const QString& value) {
    if (!item || !item->isVisible())
        return nullptr;
    if (item->property("text").toString() == value)
        return item;
    for (auto* child : item->childItems())
        if (auto* found = findTextItem(child, value))
            return found;
    return nullptr;
}

void verifySheetFitsAndCloses(Screen ui, const char* primaryButton, const QString& shotName) {
    auto* button = ui.get(primaryButton);
    auto* close = ui.get("sheetClose");
    const QRectF viewport(QPointF(0, 0), ui.window->size());
    const QRectF buttonRect = sceneBounds(button);
    const QRectF closeRect = sceneBounds(close);
    check(viewport.contains(buttonRect),
          std::string("Action button stays inside viewport: ") + primaryButton);
    check(viewport.contains(closeRect), "Sheet close button stays inside viewport");
    check(closeRect.right() > ui.window->width() * 0.5 && closeRect.top() < buttonRect.top(),
          "Sheet close button sits in the top-right header");
    ui.capture(shotName);
    ui.click("sheetClose");
}

void checkExport(Screen ui) {
    auto* w = ui.window;
    auto* button = w->findChild<QQuickItem*>("exportButton");
    check(button && button->isVisible(), "Export remains visible");
    const auto previousSize = w->size(), minimum = w->minimumSize();
    const auto inset = w->property("macTrafficLightWidth");
    const auto unified = w->property("macUnifiedTitlebar");
    w->setMinimumWidth(780);
    w->setProperty("macUnifiedTitlebar", true);
    w->setProperty("macTrafficLightWidth", 86.);
    for (int width : {900, 780, 895, 979, 981, 1049, 1050, 1060, 1089, 1090, 1111, 1180, 1250, 1280,
                      1320, 1391, 1440}) {
        w->resize(width, 680);
        QTest::qWait(55);
        const auto box = sceneBounds(button);
        const auto help = sceneBounds(ui.get("helpButton"));
        if (width == 780 || width == 900 || width == 1090)
            ui.capture(QString("export-%1-%2").arg(w->property("room").toString()).arg(width));
        const auto context =
            " at " + std::to_string(width) + " px (right " + std::to_string(box.right()) + ")";
        check(box.right() <= w->width() - 6 && box.right() >= w->width() - 18,
              "Export stays inset from the right edge" + context);
        check(box.width() >= button->implicitWidth() && help.right() <= box.left(),
              "The whole Export label fits beside Help" + context + " overlap " +
                  std::to_string(help.right() - box.left()));
        auto last = 86.;
        for (auto name : {"projectsButton", "projectOptions", "roomStory", "roomAssets", "roomShots",
                          "roomEdit", "roomGraphics", "roomSound", "connectionsButton", "openJobs",
                          "binButton", "undoButton", "redoButton", "saveButton", "colorButton",
                          "panelsButton", "guideButton", "helpButton", "exportButton"}) {
            auto* tool = w->findChild<QQuickItem*>(name);
            if (!tool || !tool->isVisible())
                continue;
            const auto r = sceneBounds(tool);
            check(r.left() >= last - .5 && r.width() >= 24,
                  std::string("Reachable header action ") + name + context);
            last = r.right();
        }
    }
    w->setProperty("macUnifiedTitlebar", unified);
    w->setProperty("macTrafficLightWidth", inset);
    w->setMinimumSize(minimum);
    w->resize(previousSize);
    QTest::qWait(100);
}
void exercise(Studio& studio, Screen ui) {
    auto* w = ui.window;
    // Typical 13-inch laptop usable window size.
    w->resize(1280, 720);
    waitFor([&] { return w->isExposed(); }, "Expose 13-inch window");

    ui.click("newProject");
    ui.click("createProject");
    waitFor([&] { return studio.editing() && !studio.busy(); }, "Create project");
    ui.click("skipSetup");

    auto& film = *studio.film();
    auto settle = [&] {
        waitFor([&] { return !studio.busy() && !film.working(); }, "Settle project state");
        check(studio.error().isEmpty(), studio.error().toStdString());
    };

    // Link mocked ChatGPT/Codex subscription so "Review writing request" opens with full instructions.
    film.setOnline(true);
    ui.click("connectionsButton");
    ui.click("step1");
    ui.click("plan-chatgpt");
    ui.click("linkPlan");
    waitFor([&] { return !studio.busy() && film.defaults()["writer"] == "chatgpt"; },
            "Link ChatGPT writer");
    ui.click("closeAccounts");

    // Populate 8 rich project assets like the user's Samson project so writing instructions are long.
    const QList<QStringList> assets = {
        {"Character", "Samson",
         "Powerfully built Israelite man with olive-brown skin, exceptionally long uncut dark hair, "
         "a thick beard, a sleeveless earth-toned linen tunic and weathered leather belt."},
        {"Character", "Philistine Warriors",
         "Ancient soldiers wearing distinctive feathered headdresses, bronze scale armor, "
         "patterned short tunics and leather sandals, carrying round shields and spears."},
        {"Character", "Israelites",
         "Ancient Hebrew villagers with olive complexions, dark hair, simple woven linen robes, "
         "muted earth-colored shawls and leather sandals."},
        {"Set", "Israelite Settlement",
         "Ancient hillside village with rough limestone houses, flat roofs, dusty paths, woven "
         "awnings and scattered olive trees beneath warm desert light."},
        {"Set", "Rocky Battlefield",
         "Dry Judean countryside with pale limestone outcrops, dusty ochre ground, sparse scrub "
         "and rolling hills beneath a bright sky."},
        {"Prop", "Samson's Ropes",
         "Thick, coarse, tan twisted-fiber ropes with tightly wrapped bindings and frayed ends."},
        {"Prop", "Donkey Jawbone",
         "Large curved, ivory-colored donkey mandible with a prominent row of broad teeth and a "
         "rough natural bone texture."},
        {"Style", "Biblical Historical Realism",
         "Cinematic historical realism with warm desert sunlight, earthy ochre and sandstone "
         "colors, richly textured ancient fabrics and natural human proportions."}};
    for (const auto& entry : assets) {
        film.addAsset(entry[0], entry[1], entry[2]);
        settle();
    }

    ui.click("roomStory");
    ui.get("storyText")
        ->setProperty(
            "text",
            "In ancient Israel, when the Philistines ruled over God's people, a child named Samson "
            "was born with a remarkable purpose. Chosen by God before his birth, Samson was blessed "
            "with extraordinary strength.\n\n"
            "Bound with new ropes by fearful villagers, he is delivered to a rocky Judean valley "
            "where Philistine warriors shout in triumph. The Spirit rushes upon him, the ropes "
            "snap like charred flax, and he turns the tide alone.");
    ui.click("roomShots");
    settle();

    // 1. Open "Plan from Story" on a 13-inch screen, verify close button works.
    ui.click("planFromStory");
    verifySheetFitsAndCloses(ui, "skipAssets", "planner-13in");
    waitFor([&] { return !ui.find("skipAssets"); }, "Planner closes via header X button");

    // 2. Trigger "Review writing request" with 8 assets on a 13-inch screen (exact user blocker).
    ui.click("planFromStory");
    ui.click("skipAssets");
    waitFor([&] { return !film.writingReview().isEmpty(); }, "Open Review writing request");
    verifySheetFitsAndCloses(ui, "sendWriting", "writing-review-13in");
    waitFor([&] { return film.writingReview().isEmpty() && !ui.find("sendWriting"); },
            "Closing Review writing request via X discards the pending writing review");

    // 3. Re-test "Review writing request" at compact 900x610 window size as well.
    w->resize(900, 610);
    QTest::qWait(150);
    ui.click("planFromStory");
    ui.click("planPassage");
    waitFor([&] { return !film.writingReview().isEmpty(); }, "Open Review writing request compact");
    verifySheetFitsAndCloses(ui, "sendWriting", "writing-review-compact");
    waitFor([&] { return film.writingReview().isEmpty(); }, "Discard compact writing review");

    // 4. Tall dialog ("Keyboard shortcuts") must fit inside 900x610 with reachable footer & X button.
    ui.click("helpButton");
    QTest::keyClick(w, Qt::Key_Escape);
    QMetaObject::invokeMethod(w->property("dialogs").value<QObject*>(), "shortcuts");
    verifySheetFitsAndCloses(ui, "closeShortcuts", "shortcuts-compact");
    waitFor([&] { return !ui.find("closeShortcuts"); }, "Close shortcuts via X");

    // 5. Workspace panels have easy close buttons.
    ui.click("close-shots");
    waitFor([&] { return !ui.find("surface-shots"); }, "Close Shot list panel with one click");
    ui.click("panelsButton");
    ui.click("shotsChoice");
    waitFor([&] { return ui.find("surface-shots") != nullptr; }, "Restore Shot list panel");

    checkExport(ui);
    ui.click("roomEdit");
    checkExport(ui);
    ui.click("colorButton");
    waitFor([&] { return ui.find("surface-color") != nullptr; }, "Open Color panel");
    ui.click("close-color");
    waitFor([&] { return !ui.find("surface-color"); }, "Close Color panel with its X button");

    // 6. Tooltips are compact, stay visible ~7.5 seconds to read, and auto-dismiss without lingering.
    w->resize(1280, 720);
    QTest::qWait(120);
    auto* exportBtn = w->findChild<QQuickItem*>("exportButton");
    check(exportBtn && exportBtn->isVisible(), "Export button visible");
    const QString tipText = exportBtn->property("hint").toString();
    check(!tipText.isEmpty(), "Export button has a hint");
    QTest::mouseMove(w, sceneBounds(exportBtn).center().toPoint());
    QQuickItem* tipItem = nullptr;
    check(QTest::qWaitFor(
              [&] {
                  tipItem = findTextItem(w->contentItem(), tipText);
                  return tipItem != nullptr;
              },
              1500),
          "Tooltip appears on hover");
    check(tipItem->width() <= 300, "Tooltip wraps to a compact width instead of spanning wide");
    // Stays visible long enough to read (7.5 s), then auto-dismisses even while parked on the button.
    check(!QTest::qWaitFor([&] { return findTextItem(w->contentItem(), tipText) == nullptr; }, 6000),
          "Tooltip stays visible on screen for at least 6 seconds");
    check(QTest::qWaitFor([&] { return findTextItem(w->contentItem(), tipText) == nullptr; }, 3500),
          "Tooltip automatically disappears after around 7-8 seconds");
    QTest::mouseMove(w, QPoint(4, 4));

    // Review a mixed model plan without making an API call.
    w->resize(900, 610);
    ui.click("roomShots");
    film.saveConnection("fal", "Mock", {}, "fake-key");
    settle();
    film.setBudget(2);
    film.planShots("A gull lands. A wave breaks.", "quick", "", 1, 2, 6);
    settle();
    ui.click("editBeat-0");
    ui.get("beatDirection")->setProperty("text", "A gull lands beside a boat.");
    ui.click("saveBeat");
    waitFor(
        [&] {
            return film.suggestion()["shots"].toList().first().toMap()["action"].toString().startsWith(
                "A gull lands beside a boat.");
        },
        "Edit shot direction before generating");
    ui.click("matchDraft");
    auto* send = ui.get("approveModels");
    check(sceneBounds(send).right() <= w->width() - 8 && sceneBounds(send).bottom() <= w->height() - 8,
          "Matched generation review is reachable in compact window");
    ui.capture("matched-models");
    ui.click("backToModels");
    check(film.jobs().isEmpty() && film.shots().isEmpty() && ui.find("matchDraft"),
          "Inspecting model choices never purchases or saves a take");
    ui.click("discardSuggestion");
    ui.click("roomEdit");
    studio.trySample();
    settle();
    ui.click("roomSound");
    ui.click("matchCut");
    check(sceneBounds(ui.get("makeMatchedCut")).bottom() < w->height(), "Reach split controls");
    ui.capture("match-sound");
    ui.click("cancelMatchedCut");
    ui.click("openScore");
    check(sceneBounds(ui.get("makeScore")).bottom() < w->height() && ui.get("scoreComposer")->property("count").toInt() == film.composers().size(),
          "A score can be asked for in a small window");
    ui.capture("make-score");
    ui.click("sheetClose");
    ui.click("roomEdit");
    ui.click("quickEditButton");
    auto* sendCut = ui.get("astraCut");
    const auto fits = [&] {
        return sceneBounds(sendCut).right() < w->width() && sceneBounds(sendCut).bottom() < w->height();
    };
    check(ui.get("fullEdit")->property("active").toBool() && fits(), "A full edit is offered first with an accessible footer");
    check(ui.get("oneScore")->property("checked") == (film.shots().size() > 0), "Generated shots are offered one score instead of many");
    ui.get("cutSeconds")->setProperty("text", "1801");
    check(!sendCut->isEnabled(), "Block unsupported runtime");
    ui.get("cutSeconds")->setProperty("text", "8");
    check(ui.get("cutDisclosure")->property("text").toString().contains("sound of up to 64"),
          "What leaves the computer is said before it is sent");
    ui.get("cutPace")->setProperty("currentIndex", 2);
    ui.capture("director-compact");
    check(sendCut->isEnabled(), "A valid maximum enables the reviewed request");
    ui.click("keepShots");
    check(!ui.find("cutPace") && sendCut->property("text").toString().contains("polish") && fits(),
          "Keeping the shots leaves out what cannot change");
    ui.capture("polish-compact");
    ui.click("sheetClose");
    check(!studio.busy() && studio.sequenceList().size() == 1,
          "Closing before sending preserves the cut");
    // Stress the largest labels with a simultaneous generation and export.
    auto* jobs = w->findChild<QQuickItem*>("openJobs");
    jobs->setVisible(true);
    jobs->setProperty("text", "100%");
    exportBtn->setProperty("text", "Cancel  100%");
    exportBtn->setProperty("glyph", "close");
    checkExport(ui);
}
} // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("CompactUiTests");
    return runTests([&] {
        QTemporaryDir temp;
        auto args = app.arguments();
        check(temp.isValid() && QDir().mkpath(args.at(2)), "Scratch directory");
        auto runtime = std::make_shared<providers::Runtime>();
        runtime->vault = std::make_shared<LocalVault>();
        runtime->clients = {temp.filePath("signins"), args.at(3), args.at(3), {}};
        QDir().mkpath(temp.filePath("signins/chatgpt"));
        QFile mode(temp.filePath("signins/chatgpt/mode"));
        check(mode.open(QIODevice::WriteOnly) && mode.write("project") == 7,
              "Create mock ChatGPT client");
        mode.close();
        Studio studio({args[1], temp.path() + "/Movies", temp.path() + "/cache",
                       temp.path() + "/local.ini", runtime});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load main window");
        exercise(studio, {window, args.at(2)});
    });
}
