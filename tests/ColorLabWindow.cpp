#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
#include <array>
#include <cmath>
#include <vector>

using namespace ui_test;
using namespace aureon::desktop;

namespace {
struct Lab {
    Studio& studio;
    Screen ui;

    void settle(const char* reason = "Finish the color change") {
        waitFor([&] { return !studio.busy(); }, reason);
        check(studio.error().isEmpty(), studio.error().toStdString());
    }
    double value(const char* name) const { return studio.selectedPart()[name].toDouble(); }
    bool near(const char* name, double wanted, double slack = .0006) const {
        return std::abs(value(name) - wanted) <= slack;
    }
    // Rows list a clip's picture before its sound.
    QString clipFrom(int frame) const {
        return studio.visibleParts(frame, frame + 1).first().toMap()["id"].toString();
    }
    // The picture on screen belongs to the playhead and to the last saved grade.
    void shown() {
        waitFor([&] { return !studio.busy() && studio.player()->presented() >= 0; }, "Show the frame");
        QTest::qWait(30);
    }
    void grade(QVariantMap changes) {
        auto next = studio.selectedPart();
        for (auto it = changes.cbegin(); it != changes.cend(); ++it)
            next[it.key()] = it.value();
        studio.setGrade(studio.selectedId(), next);
        settle();
        shown();
    }
    // Scroll the way a user would before clicking something further down the panel.
    void reveal(const char* name) {
        auto* item = ui.get(name);
        for (auto* up = item->parentItem(); up; up = up->parentItem()) {
            if (!up->inherits("QQuickFlickable"))
                continue;
            const auto top = item->mapToItem(up, {0, 0}).y();
            const auto bottom = item->mapToItem(up, {0, item->height()}).y();
            const auto at = up->property("contentY").toDouble();
            if (top < 0)
                up->setProperty("contentY", at + top);
            else if (bottom > up->height())
                up->setProperty("contentY", at + bottom - up->height());
            QTest::qWait(20);
            const auto box = item->mapRectToItem(up, item->boundingRect());
            check(box.top() >= -1 && box.bottom() <= up->height() + 1,
                  std::string("Scrolls into view: ") + name);
            return;
        }
    }
    void click(const char* name) {
        reveal(name);
        ui.click(name);
    }
    void changeWith(const char* name) {
        const auto before = studio.revision();
        click(name);
        settle();
        check(studio.revision() == before + 1, std::string("One undoable edit from ") + name);
        shown();
    }
    void undo() {
        studio.undo();
        settle("Undo color");
        shown();
    }
    void type(const char* name, const char* text) {
        auto* field = ui.get(name);
        field->forceActiveFocus();
        QTest::keySequence(field->window(), QKeySequence::SelectAll);
        for (const char* c = text; *c; ++c)
            QTest::keyClick(field->window(), *c);
    }
    std::array<double, 3> average() const {
        const auto image = studio.player()->picture();
        std::array<double, 3> sum{};
        int count = 0;
        for (int y = 0; y < image.height(); y += 5)
            for (int x = 0; x < image.width(); x += 5, ++count) {
                const auto p = image.pixel(x, y);
                sum[0] += qRed(p);
                sum[1] += qGreen(p);
                sum[2] += qBlue(p);
            }
        for (auto& channel : sum)
            channel /= std::max(1, count);
        return sum;
    }
    double warmth() const {
        const auto c = average();
        return c[0] - c[2];
    }
    double brightness() const {
        const auto c = average();
        return (c[0] + c[1] + c[2]) / 3;
    }
};

void preciseValues(Lab lab) {
    auto& [studio, ui] = lab;
    lab.click("value-exposure");
    lab.type("entry-exposure", "0.37");
    QTest::keyClick(ui.window, Qt::Key_Return);
    lab.settle();
    check(lab.near("exposure", .37), "A typed exposure is saved exactly");
    check(!ui.find("entry-exposure"), "Applying a typed value closes its box");
    lab.click("value-contrast");
    lab.type("entry-contrast", "9");
    QTest::keyClick(ui.window, Qt::Key_Return);
    lab.settle();
    check(lab.near("contrast", 3), "A typed value stays inside the control's range");
    const auto revision = studio.revision();
    lab.click("value-warmth");
    lab.type("entry-warmth", "-");
    QTest::keyClick(ui.window, Qt::Key_Return);
    QTest::qWait(50);
    check(studio.revision() == revision && ui.find("entry-warmth"), "Half a number is not an edit");
    QTest::keyClick(ui.window, Qt::Key_Escape);
    waitFor([&] { return !ui.find("entry-warmth"); }, "Escape closes the box");
    check(studio.revision() == revision, "Escape leaves the grade alone");
    lab.changeWith("neutral-contrast");
    check(lab.near("contrast", 1) && lab.near("exposure", .37), "Reset one control, keep the others");
    check(!ui.find("neutral-contrast"), "An unchanged control has nothing to reset");

    auto* exposure = ui.get("color-exposure");
    const auto coarse = exposure->property("stepSize").toDouble();
    const auto range = exposure->property("to").toDouble() - exposure->property("from").toDouble();
    lab.click("fineColor");
    check(std::abs(exposure->property("stepSize").toDouble() * 10 - coarse) < 1e-9,
          "Fine mode moves a tenth as far");
    check(exposure->property("to").toDouble() - exposure->property("from").toDouble() <= range / 9,
          "Fine mode spreads a small range over the whole slider");
    check(std::abs(exposure->property("value").toDouble() - .37) < 1e-6, "Fine mode keeps the value");
    exposure->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(ui.window, Qt::Key_Right);
    waitFor([&] { return !studio.busy() && lab.value("exposure") > .37; }, "Fine keyboard step");
    check(lab.near("exposure", .375, .0011), "One fine step is five thousandths of a stop");
    ui.capture("fine");
    lab.click("fineColor");
    lab.changeWith("resetGrade");
}

void beforeAndAfter(Lab lab) {
    auto& [studio, ui] = lab;
    lab.shown();
    const auto original = lab.brightness();
    lab.grade({{"exposure", -1.5}});
    const auto graded = lab.brightness();
    check(graded < original - 15, "The test grade is visibly darker");
    const auto revision = studio.revision();
    ui.click("compareGrade");
    waitFor([&] { return std::abs(lab.brightness() - original) < 2; }, "Before shows the original");
    ui.capture("before");
    check(studio.revision() == revision, "Comparing is not an edit");
    ui.click("compareGrade");
    waitFor([&] { return std::abs(lab.brightness() - graded) < 1; }, "After returns to the grade");
    ui.click("compareGrade");
    waitFor([&] { return std::abs(lab.brightness() - original) < 2; }, "Before again");
    ui.click("clipTab");
    waitFor([&] { return std::abs(lab.brightness() - graded) < 1; },
            "Leaving Color never strands the viewer on the original");
    ui.click("colorTab");
    ui.click("compareGrade");
    waitFor([&] { return std::abs(lab.brightness() - original) < 2; }, "Before a third time");
    lab.changeWith("applyWarm");
    check(!ui.get("compareGrade")->property("active").toBool() && lab.brightness() < original - 10,
          "An edit always shows its own result");
    lab.changeWith("resetGrade");
}

void looksAndStrength(Lab lab) {
    auto& [studio, ui] = lab;
    lab.click("looksColor");
    ui.capture("looks");
    lab.changeWith("starter-Golden hour");
    const auto warm = lab.value("warmth");
    check(warm > .1, "A starter look grades the clip");
    auto* strength = ui.get("color-strength");
    check(strength->property("value").toDouble() == 100, "A new look starts at full strength");
    const auto setStrength = [&](int percent) {
        lab.reveal("color-strength");
        strength->forceActiveFocus(Qt::TabFocusReason);
        const auto before = studio.revision();
        strength->setProperty("value", percent - 5);
        QTest::keyClick(ui.window, Qt::Key_Right);
        waitFor([&] { return !studio.busy() && studio.revision() != before; }, "Strength saved");
        lab.shown();
    };
    setStrength(50);
    check(lab.near("warmth", warm / 2) && strength->property("value").toDouble() == 50,
          "Half strength halves the grade");
    setStrength(5);
    setStrength(100);
    check(lab.near("warmth", warm), "Strength never wears the look away");
    lab.undo();
    check(strength->property("value").toDouble() == 5, "Undo moves the strength back too");
    lab.undo();
    lab.undo();
    check(strength->property("value").toDouble() == 100 && lab.near("warmth", warm),
          "Undo returns to the full look");

    lab.reveal("lookName");
    lab.type("lookName", "Dusk <b>");
    lab.click("saveLook");
    check(ui.find("look-Dusk <b>"), "A saved look is listed by name");
    check(ui.window->property("playKeys").toBool(), "Saving a look gives the editing keys back");
    lab.changeWith("resetGrade");
    check(lab.near("warmth", 0), "Reset");
    lab.changeWith("look-Dusk <b>");
    check(lab.near("warmth", warm), "A saved look brings back the grade");
    ui.capture("saved-look");
    lab.click("saveLook");
    check(ui.find("look-Look 1"), "An unnamed look gets a name");
    lab.click("forget-Look 1");
    waitFor([&] { return !ui.find("look-Look 1"); }, "Remove a saved look");
    lab.click("restoreLook");
    waitFor([&] { return ui.find("look-Look 1"); }, "Bring a removed look back");
    lab.click("forget-Look 1");
}

void versions(Lab lab) {
    auto& [studio, ui] = lab;
    lab.click("looksColor");
    lab.grade({{"warmth", .32}});
    const auto a = lab.value("warmth");
    auto revision = studio.revision();
    lab.click("versionB");
    QTest::qWait(50);
    check(studio.revision() == revision, "Version B starts as a copy, with nothing to save");
    lab.grade({{"warmth", -.4}});
    lab.changeWith("versionA");
    check(lab.near("warmth", a), "Version A kept its grade");
    lab.changeWith("versionB");
    check(lab.near("warmth", -.4), "Version B kept its grade");
    lab.undo();
    check(lab.near("warmth", a) && ui.get("versionA")->property("active").toBool(),
          "Undo across a switch shows the version it returned to");
    lab.changeWith("versionB");
    check(lab.near("warmth", -.4), "Undo did not overwrite the other version");
    lab.changeWith("versionA");
}

void sharing(Lab lab) {
    auto& [studio, ui] = lab;
    lab.click("looksColor");
    lab.grade({{"warmth", .32}});
    const auto first = studio.selectedId();
    const auto second = lab.clipFrom(120);
    check(second != first, "Two different clips");
    const auto warm = lab.value("warmth");
    lab.click("copyGrade");
    studio.player()->seek(120);
    studio.selectClip(second);
    lab.shown();
    check(lab.near("warmth", 0), "The second clip starts neutral");
    auto* strength = ui.window->findChild<QQuickItem*>("color-strength");
    check(strength && !strength->isEnabled() && strength->property("value").toDouble() == 100,
          "Strength belongs to each clip, and a neutral clip has none to set");
    lab.changeWith("pasteGrade");
    check(lab.near("warmth", warm), "Paste the copied grade on another clip");
    lab.grade({{"warmth", .11}, {"saturation", .5}});
    lab.changeWith("gradeAll");
    studio.selectClip(first);
    lab.settle();
    check(lab.near("warmth", .11) && lab.near("saturation", .5), "Every clip takes the grade at once");
    lab.undo();
    check(lab.near("warmth", warm), "One undo restores every clip");
}

void corrections(Lab lab) {
    auto& [studio, ui] = lab;
    lab.click("looksColor");
    studio.player()->seek(90);
    lab.grade({{"exposure", 0},
               {"contrast", 1},
               {"warmth", .7},
               {"saturation", 1},
               {"midtones", 0},
               {"shadows", 0},
               {"highlights", 0},
               {"blacks", 0},
               {"whites", 0},
               {"tint", 0}});
    const auto cast = std::abs(lab.warmth());
    check(cast > 20, "A strong cast to correct");
    lab.changeWith("autoBalance");
    check(std::abs(lab.warmth()) < cast / 3 && lab.near("exposure", 0) && lab.near("contrast", 1),
          "Balance removes the cast and leaves the light alone");
    lab.grade({{"exposure", -1.2}, {"contrast", .7}});
    const auto dull = lab.brightness();
    const auto warmth = lab.value("warmth");
    lab.changeWith("autoLevels");
    check(lab.value("contrast") > .7 && lab.brightness() > dull + 10 && lab.near("warmth", warmth),
          "Levels opens up a flat, dark frame and leaves its color alone");
    lab.changeWith("autoColor");
    ui.capture("auto");

    lab.grade({{"exposure", -.3}, {"contrast", .9}, {"warmth", .25}, {"tint", 0}});
    const auto wantedLight = lab.brightness();
    const auto wantedCast = lab.warmth();
    lab.click("holdReference");
    studio.player()->seek(100);
    studio.selectClip(lab.clipFrom(100));
    lab.grade({{"exposure", .6}, {"contrast", 1}, {"warmth", -.5}, {"saturation", 1}});
    const auto lightGap = std::abs(lab.brightness() - wantedLight);
    const auto castGap = std::abs(lab.warmth() - wantedCast);
    lab.changeWith("matchReference");
    const auto lightLeft = std::abs(lab.brightness() - wantedLight);
    const auto castLeft = std::abs(lab.warmth() - wantedCast);
    check(lightLeft < lightGap / 3 && castLeft < castGap / 3,
          "Match brings the second shot close to the held one: light " + std::to_string(lightGap) +
              " to " + std::to_string(lightLeft) + ", cast " + std::to_string(castGap) + " to " +
              std::to_string(castLeft));
    ui.capture("matched");
    studio.player()->seek(20);
    QTest::qWait(50);
    check(!ui.find("autoColor") && !ui.find("matchReference"),
          "Nothing measures a frame from a different clip");
    studio.player()->seek(100);
    lab.shown();
}

void scopes(Lab lab) {
    auto& [studio, ui] = lab;
    lab.click("showScopes");
    auto* area = ui.get("surface-scopes");
    ui.click("rgbScopes");
    ui.capture("scope-rgb");
    auto* graph = ui.get("scopeGraph");
    check(ui.get("blackReading")->property("text").toString().contains('%') &&
              ui.get("whiteReading")->property("text").toString().contains('%') &&
              !ui.get("castReading")->property("text").toString().isEmpty(),
          "Scopes put clipping and color cast into words");
    lab.grade({{"warmth", .9}, {"exposure", 0}});
    check(ui.get("castReading")->property("text").toString().startsWith("Warm"), "Reads a warm cast");
    const auto white = [&] {
        return ui.get("whiteReading")->property("text").toString().section(' ', 1).chopped(1).toDouble();
    };
    const auto before = white();
    lab.grade({{"exposure", 3}});
    check(white() > before + 10, "Blown highlights raise the white reading");
    lab.grade({{"warmth", 0}, {"exposure", 0}});
    for (const auto* mode : {"wave", "parade", "vector"}) {
        ui.click("scopeMore");
        QTest::qWait(80);
        ui.click((std::string("scope-") + mode).c_str());
        waitFor([&] { return area->isVisible() && graph->property("sampled").toString() == mode; },
                mode);
        const auto image = ui.window->grabWindow();
        ui.capture(QString("scope-") + mode);
        // A trace covers more of the graph than its grid lines do.
        const auto box = graph->mapRectToScene(graph->boundingRect()).toRect();
        const auto scale = double(image.width()) / ui.window->width();
        int lit = 0, all = 0;
        for (int y = box.top() + 4; y < box.bottom() - 4; y += 2)
            for (int x = box.left() + 4; x < box.right() - 4; x += 2, ++all)
                lit += qGray(image.pixel(int(x * scale), int(y * scale))) > 60;
        check(all && lit * 100 > all, std::string("Trace drawn for ") + mode);
    }
    ui.click("lumaScopes");
    QTest::qWait(150);
    const auto pixel = graph->mapToScene({graph->width() / 2, graph->height() - 3}).toPoint();
    const auto bars = ui.window->grabWindow().pixelColor(pixel);
    check(bars.green() > 150, "The histogram comes back after a sampled scope");
    lab.click("showScopes");
}

void fitsAt(Lab lab, QSize size, const QString& name) {
    auto& [studio, ui] = lab;
    ui.window->resize(size);
    QTest::qWait(250);
    auto* surface = ui.get("surface-color");
    const auto panel = surface->mapRectToScene(surface->boundingRect());
    const auto inside = [&](std::initializer_list<const char*> tools) {
        QRectF last;
        for (const auto* tool : tools) {
            auto* item = ui.get(tool);
            const auto box = item->mapRectToScene(item->boundingRect());
            check(box.left() >= panel.left() - .5 && box.right() <= panel.right() + .5 &&
                      box.bottom() <= panel.bottom() + .5,
                  std::string("Fits the color panel: ") + tool);
            check(item->width() + .5 >= item->implicitWidth(), std::string("Uncut label: ") + tool);
            check(last.isNull() || !last.intersects(box), std::string("No overlap at ") + tool);
            last = box;
        }
    };
    inside({"compareGrade", "showScopes"});
    inside({"basicColor", "advancedColor", "looksColor", "fineColor"});
    inside({"applyWarm", "autoColor", "resetGrade"});
    ui.click("looksColor");
    for (const auto* row : {"versionA", "versionB", "copyGrade", "pasteGrade", "gradeAll", "autoLevels",
                            "autoBalance", "holdReference", "matchReference", "saveLook"}) {
        lab.reveal(row);
        inside({row});
    }
    lab.reveal("versionB");
    ui.capture(name + "-looks");
    ui.click("advancedColor");
    lab.reveal("color-tint");
    ui.capture(name + "-advanced");
    ui.click("basicColor");
}

void fits(Lab lab) {
    lab.click("looksColor");
    lab.grade({{"exposure", .1},
               {"contrast", 1.1},
               {"warmth", .32},
               {"saturation", 1.1},
               {"midtones", .1},
               {"shadows", .2},
               {"highlights", .1},
               {"blacks", .1},
               {"whites", .1},
               {"tint", .1}});
    lab.click("copyGrade");
    lab.click("holdReference");
    fitsAt(lab, {1540, 950}, "desktop");
    fitsAt(lab, {900, 610}, "compact");
    // The narrowest the inspector can be dragged.
    auto* prefs = lab.ui.window->property("prefs").value<QObject*>();
    check(prefs, "Layout preferences");
    prefs->setProperty("inspectorWidth", 275);
    fitsAt(lab, {1540, 950}, "narrow");
    const auto width = lab.ui.get("surface-color")->width();
    check(width < 285, "Narrow inspector, not " + std::to_string(width));
    lab.click("showScopes");
    QTest::qWait(100);
    const auto close = lab.ui.get("close-scopes");
    const auto area = lab.ui.get("surface-scopes");
    check(close->mapToItem(area, {close->width(), 0}).x() <= area->width() + .5,
          "Every scope control fits a narrow inspector");
    lab.ui.capture("narrow-scopes");
    lab.ui.click("detachScopes");
    auto* separate = lab.ui.get("dock-scopes")->window();
    separate->resize(520, 380);
    waitFor([&] { return lab.ui.find("vectorScopes") != nullptr; },
            "A wide scope window names every scope");
    lab.ui.click("vectorScopes");
    waitFor([&] { return lab.ui.get("scopeGraph")->property("sampled") == "vector"; },
            "Sampled scopes work in their own window");
    Screen{separate, lab.ui.output}.capture("vector-window");
    lab.ui.click("dock-scopes");
}

void lockedTrack(Lab lab) {
    auto& [studio, ui] = lab;
    ui.click("looksColor");
    lab.grade({{"warmth", .32}});
    lab.click("copyGrade");
    lab.click("holdReference");
    studio.toggleTrack(false, 0, "lock");
    lab.settle();
    for (const auto* tool : {"resetGrade", "autoColor", "versionB", "pasteGrade", "gradeAll",
                             "matchReference", "color-strength", "starter-Golden hour"})
        check(!ui.find(tool), std::string("A locked track refuses ") + tool);
    check(ui.find("copyGrade") && ui.find("compareGrade"), "A locked grade can be viewed and copied");
    studio.toggleTrack(false, 0, "lock");
    lab.settle();
    ui.click("basicColor");
}
Lab open(QQmlApplicationEngine& engine, Studio& studio, const QString& output) {
    auto* window = openWindow(engine, studio);
    check(window, "Load editor");
    window->resize(1540, 950);
    waitFor([&] { return window->isExposed(); }, "Workspace");
    window->requestActivate();
    return {studio, {window, output}};
}

void keptLooks(Lab lab) {
    lab.click("looksColor");
    for (const auto* name : {"Dusk", "Dawn"}) {
        lab.grade({{"warmth", name[1] == 'u' ? .4 : -.4}});
        lab.reveal("lookName");
        lab.type("lookName", name);
        lab.click("saveLook");
    }
    lab.click("forget-Dawn");
    QQmlApplicationEngine again;
    auto next = open(again, lab.studio, lab.ui.output);
    if (!next.ui.find("looksColor"))
        next.ui.click("colorButton");
    next.click("looksColor");
    check(!next.ui.find("look-Dawn"), "A removed look stays removed");
    next.changeWith("resetGrade");
    next.changeWith("look-Dusk");
    check(next.near("warmth", .4), "A saved look works in the next session");
}

// Every part starts from its own copy of the sample, cut in two at four seconds.
const std::vector<std::pair<QString, void (*)(Lab)>> parts{
    {"values", preciseValues},   {"compare", beforeAndAfter},
    {"looks", looksAndStrength}, {"versions", versions},
    {"sharing", sharing},        {"corrections", corrections},
    {"scopes", scopes},          {"layout", fits},
    {"locked", lockedTrack},     {"kept", keptLooks}};

void run(void (*part)(Lab), const QString& sample, const QString& output) {
    QTemporaryDir temp;
    check(temp.isValid() && QDir().mkpath(output), "Test area");
    Studio studio(
        {sample, temp.path() + "/Projects", temp.path() + "/Cache", temp.path() + "/preferences.ini"});
    QQmlApplicationEngine engine;
    auto lab = open(engine, studio, output);
    lab.ui.click("trySample");
    waitFor([&] { return (studio.ready() && !studio.busy()) || !studio.error().isEmpty(); }, "Load clip",
            making);
    lab.settle();
    studio.splitAt(96);
    waitFor([&] { return !studio.busy() && studio.clipCount() == 2; }, "Two shots");
    studio.selectClip(lab.clipFrom(0));
    studio.player()->seek(48);
    lab.ui.click("colorButton");
    lab.ui.get("applyWarm");
    part(lab);
}
} // namespace

// Arguments: the sample, a folder for screenshots and optionally the one part to run.
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("ColorLab");
    return runTests([&] {
        const auto args = app.arguments();
        check(args.size() >= 3, "Pass the sample and a screenshot folder");
        int ran = 0;
        for (const auto& [name, part] : parts)
            if (args.size() < 4 || args.at(3) == name) {
                run(part, args.at(1), args.at(2));
                ++ran;
            }
        check(ran > 0, "Unknown part");
    });
}
