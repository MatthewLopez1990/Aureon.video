#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>

using namespace ui_test;
using namespace aureon::desktop;

namespace {
QRectF sceneRect(QQuickItem* item) {
    // An empty text input's ink bounds cover just the caret. Measure the control's hit area.
    return item->mapRectToScene(QRectF(QPointF(), item->size()));
}

void collect(QQuickItem* root, const QString& name, QList<QQuickItem*>& out) {
    if (!root || !root->isVisible())
        return;
    if (root->objectName() == name)
        out.append(root);
    for (auto* child : root->childItems())
        collect(child, name, out);
}

// The bin as a filmmaker reads it: what is listed, in what order, and what each card offers.
struct BinDesk {
    Studio& studio;
    Screen ui;
    QQuickItem* bin() { return ui.get("projectBin"); }
    QStringList names() {
        QStringList list;
        for (const auto& row : bin()->property("filtered").toList())
            list << row.toMap()["name"].toString();
        return list;
    }
    QVariantMap file(const QString& name) {
        for (const auto& row : studio.library())
            if (row.toMap()["name"] == name)
                return row.toMap();
        check(false, "Missing source " + name.toStdString());
        return {};
    }
    int uses(const QString& name) {
        QSet<QString> clips;
        const auto id = file(name)["id"];
        for (const auto& part : studio.visibleParts(0, 1 << 30))
            if (part.toMap()["file"] == id)
                clips << part.toMap()["id"].toString();
        return int(clips.size());
    }
    void settle() {
        waitFor([&] { return !studio.busy() && !studio.film()->working(); }, "Job did not settle",
                making);
        check(studio.error().isEmpty(), studio.error().toStdString());
        QTest::qWait(60);
    }
    void search(const QString& text) {
        ui.get("filterBin")->setProperty("text", text);
        QTest::qWait(20);
    }
    void expect(QStringList wanted, const char* reason, bool ordered = false) {
        auto listed = names();
        if (!ordered) {
            wanted.sort();
            listed.sort();
        }
        check(listed == wanted, std::string(reason) + ": " + listed.join(", ").toStdString());
        check(ui.get("binFiles")->property("count").toInt() == wanted.size(),
              "The list shows every match");
    }
    QQuickItem* card(const QString& name) {
        auto* list = ui.get("binFiles");
        const auto at = names().indexOf(name);
        check(at >= 0, "Listed: " + name.toStdString());
        QMetaObject::invokeMethod(list, "positionViewAtIndex", Q_ARG(int, int(at)), Q_ARG(int, 4));
        QTest::qWait(40);
        QList<QQuickItem*> cards;
        collect(list, "binCard", cards);
        for (auto* item : cards)
            if (item->property("title").toString() == name)
                return item;
        check(false, "Card on screen: " + name.toStdString());
        return nullptr;
    }
    QQuickItem* part(const QString& name, const char* control) {
        QList<QQuickItem*> found;
        collect(card(name), control, found);
        check(!found.isEmpty(), std::string("Card control ") + control);
        return found.first();
    }
    bool offers(const QString& name, const char* control) {
        QList<QQuickItem*> found;
        collect(card(name), control, found);
        return !found.isEmpty();
    }
    void press(QQuickItem* item, Qt::KeyboardModifiers keys = {},
               Qt::MouseButton button = Qt::LeftButton) {
        const auto at = sceneRect(item).center().toPoint();
        check(sceneRect(ui.get("binFiles")).contains(at), "Reach a card inside the list");
        QTest::mouseClick(ui.window, button, keys, at);
        QTest::qWait(40);
    }
    void link(const QString& path) {
        studio.reviewImport(QUrl::fromLocalFile(path));
        waitFor([&] { return studio.importReady(); }, "Review an original", making);
        studio.acceptImport(false);
        settle();
        // Importing also places the file. Take it off again, so the project has unused footage.
        const auto name = path.section('/', -1);
        for (const auto& part : studio.visibleParts(0, 1 << 30))
            if (uses(name) && part.toMap()["file"] == file(name)["id"]) {
                studio.selectClip(part.toMap()["id"].toString());
                studio.removeSelected(false);
                settle();
            }
        check(!uses(name), "Footage waits in the bin");
    }
};

void filters(BinDesk& desk) {
    auto& ui = desk.ui;
    QStringList unused, usedSounds;
    for (const auto& row : desk.studio.library()) {
        const auto name = row.toMap()["name"].toString();
        if (!desk.uses(name))
            unused << name;
        else if (row.toMap()["audioOnly"].toBool())
            usedSounds << name;
    }
    check(!unused.isEmpty() && !usedSounds.isEmpty(), "The project has both kinds");
    ui.click("binFilter");
    check(
        ui.get("facet-use-unused")->property("text").toString().endsWith(QString::number(unused.size())),
        "A filter says how many files it leaves");
    ui.click("facet-use-unused");
    desk.expect(unused, "Show only what the cut does not use");
    check(!ui.find("facet-media-sound"), "A choice that would leave nothing cannot be picked");
    ui.click("facet-use-unused");
    ui.click("facet-use-used");
    ui.click("facet-media-sound");
    desk.expect(usedSounds, "Filters from two groups narrow together");
    ui.click("facet-media-silent");
    ui.capture("filters");
    check(desk.names().size() > usedSounds.size(), "Choices inside one group widen");
    QTest::keyClick(ui.window, Qt::Key_Escape);
    waitFor([&] { return !ui.find("facet-use-used"); }, "Escape closes the filters");
    ui.click("token-media-silent");
    check(desk.names() == usedSounds && ui.find("token-media-sound") && ui.find("token-use-used"),
          "Drop one filter, keep the rest");
    ui.click("clearBinFilters");
    check(desk.names().size() == desk.studio.library().size(), "Clear every filter at once");
}

void searching(BinDesk& desk) {
    desk.search("take");
    desk.expect({"Take 2.mov", "Take 10.mov"}, "Search by name");
    desk.search("take -10");
    desk.expect({"Take 2.mov"}, "A minus leaves files out");
    desk.search("mov 10");
    desk.expect({"Take 10.mov"}, "Every word counts, in any order");
    desk.search("name:take is:linked");
    desk.expect({"Take 2.mov", "Take 10.mov"}, "Search a field and a state");
    desk.search("take >1s <3s");
    desk.expect({}, "Search by length");
    desk.ui.click("binEmptyClear");
    check(desk.names().size() == desk.studio.library().size(), "An empty result offers the way back");
}

void sorting(BinDesk& desk) {
    auto& ui = desk.ui;
    const auto timeline = desk.names();
    desk.search("take");
    ui.click("binSort");
    ui.click("sort-name");
    desk.expect({"Take 2.mov", "Take 10.mov"}, "Numbers in names sort as numbers", true);
    ui.click("binSort");
    ui.click("sort-name");
    desk.expect({"Take 10.mov", "Take 2.mov"}, "The same order again turns it around", true);
    desk.search("");
    ui.click("binSort");
    ui.click("sort-length");
    double previous = 1e9;
    for (const auto& name : desk.names()) {
        const auto length = desk.file(name)["seconds"].toDouble();
        check(length <= previous, "Longest files first");
        previous = length;
    }
    ui.click("binSort");
    ui.click("sort-timeline");
    desk.expect(timeline, "Return to timeline order", true);
}

void organizing(BinDesk& desk) {
    auto& ui = desk.ui;
    desk.press(desk.part("Take 2.mov", "binArt"), Qt::ControlModifier);
    desk.press(desk.part("Take 10.mov", "binArt"), Qt::ControlModifier);
    check(ui.get("binSelection")->property("text").toString().startsWith("2 "), "Two files selected");
    ui.click("organizeSelection");
    ui.get("batchBin")->setProperty("text", "Balloons");
    ui.get("batchTags")->setProperty("text", "dawn, wide");
    ui.capture("organize");
    ui.click("applyOrganize");
    waitFor(
        [&] {
            return desk.file("Take 2.mov")["bin"] == "Balloons" &&
                   desk.file("Take 10.mov")["bin"] == "Balloons";
        },
        "Move both files to the bin", making);
    desk.settle();
    check(desk.file("Take 2.mov")["tags"] == "dawn, wide" &&
              desk.file("Take 10.mov")["tags"] == "dawn, wide",
          "Tag both files");
    ui.click("organizeSelection");
    ui.get("batchTags")->setProperty("text", "-wide, hero, dawn");
    ui.click("applyOrganize");
    waitFor([&] { return desk.file("Take 10.mov")["tags"] == "dawn, hero"; },
            "Change tags without doubling them", making);
    desk.settle();
    check(desk.file("Take 10.mov")["bin"] == "Balloons", "An empty bin box leaves the bin alone");
    ui.click("clearSelection");
    check(!ui.find("binSelection"), "Selection cleared");
    desk.press(desk.part("Take 2.mov", "binTag"));
    desk.expect({"Take 2.mov", "Take 10.mov"}, "A tag shows everything that shares it");
    ui.capture("tags");
    desk.search("");
}

void selecting(BinDesk& desk) {
    auto& ui = desk.ui;
    desk.search("take");
    const int before = desk.studio.clipCount();
    desk.press(desk.part("Take 2.mov", "binArt"), Qt::ControlModifier);
    desk.press(desk.part("Take 10.mov", "binArt"), Qt::ShiftModifier);
    check(ui.get("binSelection")->property("text").toString().startsWith("2 "),
          "Shift selects through to here");
    desk.press(desk.part("Take 10.mov", "binArt"), Qt::ControlModifier);
    check(ui.get("binSelection")->property("text").toString().startsWith("1 "),
          "Take one file out again");
    ui.click("selectShown");
    desk.search("take -10");
    check(ui.get("binSelection")->property("text").toString().startsWith("1 "),
          "A file the search hides is never acted on");
    desk.search("take");
    check(ui.get("binSelection")->property("text").toString().startsWith("2 "),
          "It is still selected after");
    const auto revision = desk.studio.revision();
    ui.click("placeSelection");
    waitFor([&] { return desk.studio.clipCount() == before + 2; }, "Place both files", making);
    desk.settle();
    check(desk.studio.revision() == revision + 1, "Place the selection as one edit");
    desk.studio.undo();
    desk.settle();
    check(desk.studio.clipCount() == before, "Undo the entire selection");
    desk.studio.redo();
    desk.settle();
    check(desk.uses("Take 2.mov") == 1 && desk.uses("Take 10.mov") == 1,
          "Each selected file is placed once");
    ui.click("clearSelection");
    desk.search("");
}

void visiting(BinDesk& desk) {
    auto& ui = desk.ui;
    auto& studio = desk.studio;
    const auto id = desk.file("Take 2.mov")["id"].toString();
    studio.place(id, "append");
    desk.settle();
    check(desk.uses("Take 2.mov") == 2, "One file used twice");
    studio.player()->seek(0);
    desk.press(desk.part("Take 2.mov", "binUses"));
    waitFor([&] { return studio.player()->position() > 0; }, "Go to the first use");
    const auto first = studio.player()->position();
    check(studio.selectedSourceId() == id, "The clip that uses it is selected");
    desk.press(desk.part("Take 2.mov", "binUses"));
    waitFor([&] { return studio.player()->position() > first; }, "Go to the next use");
    desk.press(desk.part("Take 2.mov", "binUses"));
    waitFor([&] { return studio.player()->position() == first; }, "Go around to the first again");
    desk.press(desk.part("Take 2.mov", "binArt"), {}, Qt::RightButton);
    ui.capture("menu");
    ui.click("selectUses");
    check(studio.selectedCount() == 2, "Select every use in the timeline");

    // Typing, the arrows and Return reach a file without the mouse.
    studio.player()->seek(0);
    desk.search("take");
    ui.click("filterBin");
    const auto listed = desk.names();
    QTest::keyClick(ui.window, Qt::Key_Down);
    QTest::keyClick(ui.window, Qt::Key_Down);
    QTest::keyClick(ui.window, Qt::Key_Return);
    waitFor(
        [&] {
            return studio.selectedSourceId() == desk.file(listed.at(1))["id"].toString() &&
                   studio.player()->position() > 0;
        },
        "Return shows the highlighted file in the timeline");
    QTest::keyClick(ui.window, Qt::Key_Escape);
    check(ui.get("filterBin")->property("text").toString().isEmpty(), "Escape clears the search");
}

void staying(BinDesk& desk) {
    auto& ui = desk.ui;
    auto& studio = desk.studio;
    auto* groups = ui.get("binGroups");
    ui.click("binGroups");
    QTest::keyClick(ui.window, Qt::Key_Down);
    QTest::keyClick(ui.window, Qt::Key_Return);
    waitFor([&] { return groups->property("currentText") == "Balloons"; }, "Choose a bin");
    desk.expect({"Take 2.mov", "Take 10.mov"}, "Show one bin");
    studio.place(desk.file("Take 10.mov")["id"].toString(), "append");
    desk.settle();
    check(groups->property("currentText") == "Balloons", "An edit keeps the chosen bin");
    desk.expect({"Take 2.mov", "Take 10.mov"}, "An edit keeps the filter");
    ui.click("clearBinFilters");
    auto* list = ui.get("binFiles");
    ui.click("binDensity");
    ui.capture("list");
    check(desk.card("Take 2.mov")->height() < 60, "The compact list shows more files");
    ui.click("binDensity");
    check(desk.card("Take 2.mov")->height() > 100, "Return to pictures");
    QMetaObject::invokeMethod(list, "positionViewAtIndex", Q_ARG(int, 2), Q_ARG(int, 0));
    QTest::qWait(40);
    const auto place = list->property("contentY").toDouble();
    studio.markAt(4);
    desk.settle();
    check(place > 0 && qAbs(list->property("contentY").toDouble() - place) < 1,
          "An edit keeps your place in the list");
}

void health(BinDesk& desk, const QString& lost) {
    auto& ui = desk.ui;
    check(!ui.find("binMissing"), "Nothing to repair yet");
    check(QFile::remove(lost), "Take an original away");
    QMetaObject::invokeMethod(qApp, "applicationStateChanged",
                              Q_ARG(Qt::ApplicationState, Qt::ApplicationActive));
    waitFor([&] { return ui.find("binMissing") != nullptr; },
            "Coming back to the app notices the missing file");
    desk.search("is:missing");
    desk.expect({"Take 10.mov"}, "Find what is missing");
    check(desk.offers("Take 10.mov", "binRepair"), "A missing file offers a repair");
    ui.capture("missing");
    desk.search("");
    ui.click("binMissing");
    desk.expect({"Take 10.mov"}, "The warning lists the missing files");
    desk.press(desk.part("Take 10.mov", "binRepair"));
    check(ui.get("mediaBin")->property("text") == "Balloons",
          "Repair opens the media library at that file");
    ui.click("sheetClose");
    ui.click("clearBinFilters");
    desk.search("is:duplicate");
    desk.expect({"Take 2.mov", "Take 10.mov"}, "Find doubled content");
    desk.search("");
}

void fitting(BinDesk& desk) {
    auto& ui = desk.ui;
    auto inside = [&](const char* when) {
        const auto frame = sceneRect(ui.get("projectBin"));
        const auto field = sceneRect(ui.get("filterBin"));
        check(field.width() >= 120 && field.height() >= 28, "Enough room to enter a bin search");
        for (auto* name :
             {"filterBin", "binFilter", "binSort", "binDensity", "binMissing", "binSelection",
              "selectShown", "placeSelection", "organizeSelection", "clearSelection"}) {
            const auto r = sceneRect(ui.get(name));
            check(r.width() >= 20 && frame.adjusted(-.5, -.5, .5, .5).contains(r),
                  std::string(name) + " fits the bin " + when + " " +
                      QString("card (%1,%2 %3×%4) bin (%5,%6 %7×%8)")
                          .arg(r.x())
                          .arg(r.y())
                          .arg(r.width())
                          .arg(r.height())
                          .arg(frame.x())
                          .arg(frame.y())
                          .arg(frame.width())
                          .arg(frame.height())
                          .toStdString());
        }
        check(ui.get("binFiles")->height() >= 90, std::string("Files stay visible ") + when);
    };
    desk.press(desk.part("Take 2.mov", "binArt"), Qt::ControlModifier);
    inside("at full size");
    ui.capture("workspace");
    ui.window->resize(900, 610);
    QTest::qWait(150);
    if (!ui.find("projectBin"))
        ui.click("binButton");
    QTest::qWait(350);
    inside("in a small window");
    ui.capture("compact");
}
} // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("SmartBinWindow");
    return runTests([&] {
        QTemporaryDir temp;
        const auto args = app.arguments();
        check(temp.isValid() && QDir().mkpath(args.at(2)) && QDir(temp.path()).mkdir("Card"),
              "Test area");
        Studio studio(
            {args.at(1), temp.path() + "/Projects", temp.path() + "/Cache", temp.path() + "/prefs.ini"});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load editor");
        window->resize(1440, 900);
        waitFor([&] { return window->isExposed(); }, "Editor shown");
        window->requestActivate();
        BinDesk desk{studio, {window, args.at(2)}};
        desk.ui.click("exampleButton");
        desk.settle();
        const auto card = temp.path() + "/Card/";
        for (const auto* name : {"Take 10.mov", "Take 2.mov"}) {
            check(QFile::copy(args.at(1), card + name), "Shoot a take");
            desk.link(card + name);
        }
        desk.ui.capture("start");
        filters(desk);
        searching(desk);
        sorting(desk);
        organizing(desk);
        selecting(desk);
        visiting(desk);
        staying(desk);
        health(desk, card + "Take 10.mov");
        fitting(desk);
        check(studio.error().isEmpty(), studio.error().toStdString());
    });
}
