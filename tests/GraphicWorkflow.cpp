#include "ShotFixture.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/GraphicDesk.hpp"
#include "apps/desktop/Studio.hpp"
#include "storage/Project.hpp"
#include <QGuiApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <functional>

using namespace aureon;
using namespace aureon::desktop;
namespace {
void wait(Studio& app) {
    qApp->processEvents(); // Changes made during a save start right after it.
    check(QTest::qWaitFor([&] { return !app.busy() && app.graphics()->designing().isEmpty(); }, 20000),
          "The operation finishes");
    check(app.error().isEmpty(), app.error().toStdString());
}
QVariantMap item(const Studio& app, int index = -1) {
    const auto items = app.graphics()->items();
    check(!items.isEmpty(), "There is a graphic on the track");
    return items.at(index < 0 ? items.size() - 1 : index).toMap();
}
bool lies(const QVariantMap& row, int start, int end, int track) {
    return row["start"] == start && row["end"] == end && row["track"] == track;
}
QVariantMap part(const Studio& app, const QString& id) {
    for (const auto& p : app.graphics()->selected()["parts"].toList())
        if (p.toMap()["id"] == id)
            return p.toMap();
    throw std::runtime_error("The graphic has part " + id.toStdString());
}
void start(Studio& app, const QString& sample) {
    app.createProject("Fox", app.home());
    wait(app);
    app.reviewImport(QUrl::fromLocalFile(sample));
    wait(app);
    app.acceptImport(true);
    wait(app);
}
void arranging(const QString& sample) {
    QTemporaryDir dir;
    Studio app({sample, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini")});
    auto& desk = *app.graphics();
    start(app, sample);
    const auto clean = app.player()->position();
    check(clean == 0 && desk.items().isEmpty() && desk.trackCount() == 0, "A new cut has no graphics");

    app.player()->seek(48);
    desk.add("title", {"NORTH", "A short film"}, "mint");
    wait(app);
    const auto title = item(app);
    const auto id = title["id"].toString();
    const int length = title["end"].toInt() - title["start"].toInt();
    check(title["start"] == 48 && title["track"] == 0 && length > 48 && desk.selectedId() == id && !app.selected() &&
              title["name"].toString().contains("NORTH", Qt::CaseInsensitive),
          "A graphic lands at the playhead on its own track, selected instead of the clip");
    check(app.selectedPart()["graphicTitle"].toString().isEmpty() && app.clipCount() == 1 && app.duration() == 240,
          "The clip below is untouched");
    check(app.player()->position() > 60 && app.player()->position() < title["end"].toInt(),
          "The playhead moves to where the graphic can be seen");

    desk.place(id, 100, 100 + length, 0);
    wait(app);
    check(lies(item(app), 100, 100 + length, 0), "Move it anywhere");
    desk.place(id, 235, 235 + length, 0);
    wait(app);
    check(lies(item(app), 240 - length, 240, 0), "It stays inside the film at its full length");
    desk.place(id, 20, 80, 0);
    wait(app);
    check(lies(item(app), 20, 80, 0), "Pull its edges");
    desk.duplicate(id);
    wait(app);
    check(desk.items().size() == 2 && lies(item(app), 80, 140, 0) && desk.selectedId() != id, "A copy follows the original");
    desk.place(desk.selectedId(), 30, 90, 0);
    wait(app);
    check(lies(item(app), 30, 90, 1) && desk.trackCount() == 2, "Graphics at the same time stack on another track");
    desk.remove(desk.selectedId());
    wait(app);
    check(desk.items().size() == 1 && desk.selectedId().isEmpty(), "Delete one graphic");
    desk.split(id, 50);
    wait(app);
    check(desk.items().size() == 2 && item(app, 0)["cutEnd"].toBool() && item(app, 1)["cutStart"].toBool() &&
              lies(item(app, 1), 50, 80, 0),
          "Cut a graphic in two");
    app.undo();
    wait(app);
    check(desk.items().size() == 1 && lies(item(app), 20, 80, 0), "Undo works on graphics");

    // Changing what is inside. Edits made in a row all arrive.
    desk.select(id);
    desk.editPart(id, "t1", {{"text", "SOUTH"}, {"in", QVariantMap{{"style", "pop"}}}});
    desk.editPart(id, "t1", {{"size", .2}});
    desk.position(id, .4, .6, .8);
    desk.recolor(id, {"", "", "#ff0000"});
    wait(app);
    wait(app);
    const auto words = part(app, "t1");
    check(words["text"] == "SOUTH" && words["size"].toDouble() == .2 && words["in"].toMap()["style"] == "pop" &&
              words["in"].toMap()["by"].isValid() && words["keys"].isValid(),
          "Change words, size and movement of one part");
    check(desk.selected()["x"].toDouble() == .4 && desk.selected()["scale"].toDouble() == .8 &&
              desk.selected()["palette"].toStringList().value(2) == "#ff0000",
          "Move, scale and recolor the whole graphic");
    const auto parts = desk.selected()["parts"].toList().size();
    desk.addPart(id, "ring");
    wait(app);
    const auto ring = desk.selected()["parts"].toList().last().toMap()["id"].toString();
    check(desk.selected()["parts"].toList().size() == parts + 1 && part(app, ring)["shape"] == "ring", "Add a shape");
    app.player()->seek(32);
    desk.addKey(id, ring, "angle", 45);
    wait(app);
    app.player()->seek(44);
    desk.addKey(id, ring, "angle", 90);
    desk.addKey(id, ring, "angle", 180);
    wait(app);
    wait(app);
    const auto keys = part(app, ring)["keys"].toList();
    check(keys.size() == 2 && keys[0].toMap()["at"].toDouble() == .5 && keys[1].toMap()["value"].toDouble() == 180,
          "Keyframes at the playhead, one per moment");
    desk.raisePart(id, ring, -99);
    wait(app);
    check(desk.selected()["parts"].toList().first().toMap()["id"] == ring, "Send a part behind the others");
    desk.removePart(id, ring);
    wait(app);
    check(desk.selected()["parts"].toList().size() == parts, "Remove a part");
    const auto box = desk.box(id);
    check(box["width"].toDouble() > .1 && box["width"].toDouble() < 1 && box["x"].toDouble() > 0, "Know where it is in the frame");
    check(desk.snap(22, 4, {}) == 20 && desk.snap(22, 4, id) != 20, "Edges of graphics attract, except its own");

    app.selectClip(app.visibleParts(0, 1).first().toMap()["id"].toString());
    check(app.selected() && desk.selectedId().isEmpty(), "Picking a clip lets go of the graphic");

    QImage mark(1200, 600, QImage::Format_ARGB32);
    mark.fill(Qt::cyan);
    const auto logo = dir.filePath("mark.png");
    check(mark.save(logo), "Local logo");
    app.player()->seek(0);
    desk.addPicture(QUrl::fromLocalFile(logo));
    wait(app);
    check(QFile::remove(logo) && item(app)["name"] == "mark" && desk.selected()["parts"].toList().size() == 1,
          "A picture becomes a graphic");
    desk.addPicture(QUrl::fromLocalFile(dir.filePath("missing.png")));
    check(!app.error().isEmpty(), "Explain a picture that cannot be read");
    app.clearError();

    // Without a connection, a wish still becomes a graphic.
    app.player()->seek(150);
    desk.design("A lower third that says \"Ada Fox\"");
    wait(app);
    check(item(app)["name"].toString().contains("Ada Fox") && !desk.note().isEmpty() && !desk.canDesign(),
          "Offline, the closest template with the quoted words");

    const auto folder = app.folder();
    const auto saved = desk.items();
    app.closeProject();
    wait(app);
    check(desk.items().isEmpty(), "A closed film has no graphics");
    app.openProject(folder);
    wait(app);
    check(desk.items() == saved, "Graphics survive reopening");
    const auto before = app.selectedPart()["graphicTitle"];
    check(before.toString().isEmpty() && !desk.clipTitles(), "Nothing is stored inside clips");
}
bool near(double a, double b, double by = .002) {
    return std::abs(a - b) < by;
}
QRectF area(const Studio& app, const QString& id, const QString& part = {}) {
    const auto box = app.graphics()->box(id, part);
    return {box["x"].toDouble(), box["y"].toDouble(), box["width"].toDouble(), box["height"].toDouble()};
}
// Exact places, for one layer or the whole graphic.
void placing(const QString& sample) {
    QTemporaryDir dir;
    Studio app({sample, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini")});
    auto& desk = *app.graphics();
    start(app, sample);
    app.player()->seek(24);
    desk.add("glass");
    wait(app);
    const auto id = desk.selectedId();
    const auto original = desk.selected();
    const auto done = [&] {
        wait(app), wait(app);
    }; // The second of two quick changes waits for the first.

    const std::pair<const char*, std::function<bool(QRectF)>> edges[] = {
        {"left", [](QRectF b) { return near(b.left(), .05); }},
        {"right", [](QRectF b) { return near(b.right(), .95); }},
        {"center", [](QRectF b) { return near(b.center().x(), .5); }},
        {"top", [](QRectF b) { return near(b.top(), .05); }},
        {"bottom", [](QRectF b) { return near(b.bottom(), .95); }},
        {"middle", [](QRectF b) { return near(b.center().y(), .5); }}};
    desk.position(id, .5, .5, .6);
    done();
    for (const auto& [edge, holds] : edges)
        for (const QString part : {"", "dot"}) {
            const auto before = area(app, id, part);
            desk.align(id, part, edge);
            done();
            const auto after = area(app, id, part);
            check(holds(after) && near(after.width(), before.width()) &&
                      near(after.height(), before.height()),
                  std::string("Against the title-safe ") + edge + " of the frame, " +
                      part.toStdString());
        }
    check(!near(area(app, id, "t1").center().x(), .5), "Aligning one layer leaves the others");
    desk.align(id, "t1", "center", "plate");
    desk.align(id, "t1", "middle", "plate");
    done();
    check(near(area(app, id, "t1").center().x(), area(app, id, "plate").center().x()) &&
              near(area(app, id, "t1").center().y(), area(app, id, "plate").center().y()),
          "Center words on another layer");
    desk.align(id, "t1", "left", "plate");
    done();
    check(near(area(app, id, "t1").left(), area(app, id, "plate").left()),
          "No margin against another layer");
    const auto kept = desk.selected();
    desk.align(id, "t1", "sideways");
    done();
    check(desk.selected() == kept, "An unknown edge changes nothing");

    desk.editPart(id, "t1",
                  {{"mask", "plate"}, {"box", "@2"}, {"pad", .6}, {"fill2", "@3"}, {"slant", 45}});
    done();
    const auto plated = part(app, "t1");
    check(plated["mask"] == "plate" && plated["box"] == "@2" && plated["fill2"] == "@3" &&
              plated["slant"].toDouble() == 45,
          "Show words only inside another layer, on a plate of their own");
    desk.editPart(id, "t1", {{"mask", ""}, {"box", ""}, {"fill2", ""}});
    done();
    check(part(app, "t1")["mask"].toString().isEmpty() && part(app, "t1")["box"].toString().isEmpty(),
          "And everywhere again");

    desk.placeAt(id, "dot", .2, .3);
    done();
    check(near(area(app, id, "dot").left(), .2) && near(area(app, id, "dot").top(), .3),
          "Put a layer at exact numbers");
    desk.placeAt(id, {}, .1, .15);
    done();
    check(near(area(app, id).left(), .1) && near(area(app, id).top(), .15),
          "Put the whole graphic at exact numbers");

    // A layer that moves keeps its path.
    app.player()->seek(30);
    desk.adjust(id, "dot", "x", .4);
    done();
    check(part(app, "dot")["keys"].toList().isEmpty() && part(app, "dot")["x"].toDouble() == .4,
          "A plain setting changes without keyframes");
    desk.addKey(id, "dot", "x", .2);
    app.player()->seek(50);
    desk.adjust(id, "dot", "x", .6);
    done();
    const auto span = [&] {
        const auto keys = part(app, "dot")["keys"].toList();
        return keys.size() == 2
                   ? keys[1].toMap()["value"].toDouble() - keys[0].toMap()["value"].toDouble()
                   : 0;
    };
    check(near(span(), .4), "A setting that moves gets another keyframe");
    desk.align(id, "dot", "right");
    done();
    check(near(area(app, id, "dot").right(), .95) && near(span(), .4), "The whole path moves along");

    const auto left = area(app, id), dot = area(app, id, "dot"), words = area(app, id, "t1");
    desk.mirror(id, {});
    done();
    check(near(area(app, id).right(), 1 - left.left()) &&
              near(area(app, id, "dot").center().x(), 1 - dot.center().x()) &&
              near(area(app, id, "t1").right(), 1 - words.left()) &&
              part(app, "t1")["align"] == "right" && near(span(), -.4) &&
              part(app, "t1")["text"] == "Maya Torres",
          "The other side of the frame, with words that still read forwards");
    desk.mirror(id, {});
    done();
    check(near(area(app, id, "dot").left(), dot.left()) &&
              near(area(app, id, "t1").left(), words.left()) && part(app, "t1")["align"] == "left",
          "Twice brings it back");
    desk.mirror(id, "dot");
    done();
    check(near(area(app, id, "dot").center().x(), 1 - dot.center().x()) &&
              near(area(app, id, "t1").left(), words.left()),
          "One layer alone");

    // A drawing has no text to keep readable, so its outline turns around too.
    desk.add("callout");
    wait(app);
    const auto callout = desk.selectedId();
    const auto line = part(app, "lead")["path"].toString();
    desk.mirror(callout, {});
    done();
    check(part(app, "lead")["path"].toString() == "M 1 1 L 0.7 0 L 0 0",
          "A drawn line points the other way");
    desk.mirror(callout, {});
    done();
    check(part(app, "lead")["path"].toString() == line, "And back");
    app.undo();
    wait(app);
    check(part(app, "lead")["path"].toString() != line, "Each tool is one step to undo");
}
void timing(const QString& sample) {
    QTemporaryDir dir;
    Studio app({sample, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini")});
    auto& desk = *app.graphics();
    start(app, sample);
    app.player()->seek(24);
    desk.add("title");
    wait(app);
    const auto id = desk.selectedId();
    const auto motion = [&](const char* name, const char* side = "in") {
        return part(app, name)[side].toMap();
    };

    // Movement
    check(desk.motions().size() >= 8, "Several ways to move");
    for (const auto& row : desk.motions()) {
        const auto preset = row.toMap();
        desk.animate(id, {}, preset["id"].toString());
        wait(app);
        check(!preset["name"].toString().isEmpty() && !preset["hint"].toString().isEmpty() &&
                  motion("t2")["at"].toDouble() == .9,
              "The order in which parts arrive stays: " + preset["id"].toString().toStdString());
    }
    desk.animate(id, {}, "type");
    wait(app);
    check(motion("t1")["style"] == "type" && motion("t1")["by"] == "letter" &&
              motion("line")["style"] != "type",
          "Words are typed and shapes get a movement that suits them");
    desk.animate(id, "t2", "pop");
    wait(app);
    check(motion("t2")["style"] == "pop" && motion("t1")["style"] == "type", "Animate one layer");
    const auto before = desk.selected();
    desk.animate(id, {}, "nonsense");
    qApp->processEvents();
    check(QTest::qWaitFor([&] { return !app.busy(); }) && !app.error().isEmpty() &&
              desk.selected() == before,
          "Only known movements");
    app.clearError();

    desk.cascade(id, .4);
    wait(app);
    check(motion("t1")["at"].toDouble() == 0 && motion("line")["at"].toDouble() == .4 &&
              motion("t2")["at"].toDouble() == .8,
          "Layers arrive one after another");
    desk.retime(id, {}, .5);
    wait(app);
    check(motion("t2")["at"].toDouble() == .4 && motion("t2")["length"].toDouble() == .25,
          "Everything twice as fast");
    desk.retime(id, "t2", 2);
    wait(app);
    check(motion("t2")["length"].toDouble() == .5 && motion("line")["at"].toDouble() == .2,
          "One layer slower");
    app.player()->seek(48);
    desk.addKey(id, "line", "opacity", .5);
    wait(app);
    desk.retime(id, "line", .5);
    wait(app);
    check(part(app, "line")["keys"].toList().first().toMap()["at"].toDouble() == .5,
          "Keyframes keep up");
    desk.cascade(id, 0);
    wait(app);
    check(motion("t2")["at"].toDouble() == 0, "Or all together");

    // One layer's style on another
    desk.wear(id, "line", "look");
    check(desk.held().isEmpty(), "Nothing is copied yet");
    desk.editPart(
        id, "t1",
        {{"glow", .7}, {"fill", "@3"}, {"font", "mono"}, {"loop", QVariantMap{{"style", "pulse"}}}});
    wait(app);
    desk.hold(id, "t1");
    check(desk.held() == "Title", "Know what was copied");
    desk.wear(id, "t2", "look");
    wait(app);
    const auto dressed = part(app, "t2");
    check(dressed["glow"].toDouble() == .7 && dressed["fill"] == "@3" && dressed["font"] == "mono" &&
              dressed["text"] == "A film by Sarah Lane" && near(dressed["y"].toDouble(), .65) &&
              dressed["in"].toMap()["style"] == "pop",
          "The look, without words, place or movement");
    desk.wear(id, "line", "look");
    desk.wear(id, "line", "motion");
    wait(app);
    wait(app);
    const auto ruled = part(app, "line");
    check(ruled["fill"] == "@3" && ruled["font"] != "mono" &&
              ruled["loop"].toMap()["style"] == "pulse" && ruled["in"].toMap()["style"] == "type",
          "Shapes take paint and movement, not type");
    desk.add("name");
    wait(app);
    desk.wear(desk.selectedId(), "t1", "look");
    wait(app);
    check(part(app, "t1")["glow"].toDouble() == .7, "Into another graphic");

    // Moments
    desk.select(id);
    desk.place(id, 100, 130, 0);
    wait(app);
    desk.fit(id, "clip");
    wait(app);
    check(lies(item(app, 0), 0, 240, item(app, 0)["track"].toInt()), "As long as the clip below");
    app.player()->seek(120);
    app.selectClip(app.visibleParts(0, 1).first().toMap()["id"].toString());
    app.splitAt(120);
    wait(app);
    check(app.clipCount() == 2, "Two shots");
    desk.place(id, 130, 150, 0);
    wait(app);
    desk.fit(id, "clip");
    wait(app);
    check(item(app, 0)["start"] == 120 && item(app, 0)["end"] == 240, "Only the shot it is on");
    desk.fit(id, "film");
    wait(app);
    check(item(app, 0)["start"] == 0 && item(app, 0)["end"] == 240, "Or the whole film");
    desk.split(id, 100);
    wait(app);
    check(desk.selected()["skip"] == 100, "The second half knows where its animation is");
}
void finding(const QString& sample) {
    QTemporaryDir dir;
    const auto prefs = dir.filePath("prefs.ini");
    {
        Studio app({sample, dir.filePath("movies"), dir.filePath("cache"), prefs});
        auto& desk = *app.graphics();
        const auto all = desk.templates().size();
        check(desk.findTemplates("", "All").size() == all &&
                  desk.findTemplates("  ", "Data").size() == 4,
              "Every template, or one group");
        check(desk.findTemplates("neon", "All").first() == "neon" &&
                  desk.findTemplates("NEON si", "All") == QStringList{"neon"},
              "By name, while typing");
        const auto lower = desk.findTemplates("lower third", "All");
        check(lower.contains("name") && lower.contains("glass") && !lower.contains("title"),
              "By what it is for");
        check(desk.findTemplates("lower third", "Data") == QStringList{"news"}, "Inside a group");
        check(desk.findTemplates("frosted plate", "All").first() == "glass" &&
                  desk.findTemplates("matrix", "All").contains("decoder"),
              "By other words for it");
        check(desk.findTemplates("zebra", "All").isEmpty(), "Say when nothing fits");
        for (const auto& row : desk.templates())
            check(desk.findTemplates(row.toMap()["name"].toString(), "All").first() ==
                      row.toMap()["id"].toString(),
                  "The template with that name is first");

        QSignalSpy told(&desk, &GraphicDesk::libraryChanged);
        check(desk.findTemplates("", "Favorites").isEmpty() &&
                  desk.findTemplates("", "Recent").isEmpty(),
              "A new library");
        desk.favorite("news", true);
        desk.favorite("neon", true);
        desk.favorite("neon", true);
        desk.favorite("unknown", true);
        check(desk.favorites() == QStringList({"news", "neon"}) && told.size() == 2 &&
                  desk.findTemplates("", "Favorites") == QStringList({"neon", "news"}) &&
                  desk.findTemplates("live", "Favorites") == QStringList{"news"},
              "Keep favorites and search in them");
        desk.favorite("news", false);
        start(app, sample);
        for (const auto* id : {"quote", "bars", "quote"})
            desk.add(id), wait(app);
        check(desk.findTemplates("", "Recent") == QStringList({"quote", "bars"}),
              "The last one used is first");
    }
    Studio app({sample, dir.filePath("movies"), dir.filePath("cache"), prefs});
    check(app.graphics()->favorites() == QStringList{"neon"} &&
              app.graphics()->findTemplates("", "Recent").size() == 2,
          "Remember them next time");
}
// Films made before the graphics track kept titles inside clips.
void lifting(const QString& sample) {
    QTemporaryDir dir;
    Studio app({sample, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini")});
    auto& desk = *app.graphics();
    start(app, sample);
    const auto folder = app.folder();
    app.closeProject();
    wait(app);
    {
        auto old = Project::open(folder.toLocalFile());
        const auto view = old->read();
        auto look = view.sequence.clips.front().look;
        look.graphic.title = "Old Harbor";
        old->dispatch(view.command(Edits{AdjustLook{view.sequence.clips.front().id, look}}));
    }
    app.openProject(folder);
    wait(app);
    check(desk.clipTitles() && desk.items().isEmpty(), "An older title still belongs to its clip");
    desk.moveTitles();
    wait(app);
    check(!desk.clipTitles() && desk.items().size() == 1 && item(app)["name"] == "Old Harbor" &&
              lies(item(app), 0, 240, 0),
          "One click moves it to the track");
    app.undo();
    wait(app);
    check(desk.clipTitles() && desk.items().isEmpty(), "Undo puts it back");
}
void designing(const QString& sample, const QString& client) {
    QTemporaryDir dir;
    shot_test::Service service(dir.path(), client);
    Studio app({sample, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini"), service.runtime});
    auto& desk = *app.graphics();
    start(app, sample);
    desk.redesign("none", "Evening snow");
    check(!app.error().isEmpty(), "Pick a graphic before changing it");
    app.clearError();
    app.film()->setOnline(true);
    app.film()->connectPlan("chatgpt");
    wait(app);
    check(desk.canDesign(), "ChatGPT designs once it is connected");

    app.player()->seek(24);
    desk.design("Evening snow, elegant");
    check(!app.busy() && desk.designing()["from"] == 24 && desk.designing()["to"].toInt() > 24 &&
              !desk.designing()["phase"].toString().isEmpty(),
          "The track shows where a graphic is being made while the edit goes on");
    app.markAt(100);
    wait(app);
    wait(app);
    check(app.markers().size() == 1 && lies(item(app), 24, 96, 0) && item(app)["name"] == "Evening Snow" &&
              part(app, "e1")["y"].toDouble() == .8 && desk.note().contains("pines"),
          "The designer looks at its work and corrects it before it lands");
    const auto id = desk.selectedId();
    desk.position(id, .5, .4, 1);
    wait(app);
    desk.redesign(id, "Evening snow in red");
    check(desk.designing()["id"] == id, "Show which graphic is changing");
    wait(app);
    wait(app);
    check(desk.items().size() == 1 && lies(item(app), 24, 96, 0) && desk.selectedId() == id &&
              desk.selected()["palette"].toStringList().value(2) == "#ff2030" && desk.selected()["y"].toDouble() == .4,
          "A change keeps the graphic's place");

    QSignalSpy set(&desk, &GraphicDesk::designed);
    desk.designFilm("Evening snow for the whole film");
    check(desk.designing()["whole"].toBool(), "A set covers the film");
    wait(app);
    wait(app);
    check(desk.items().size() == 3 && set.size() == 1 && lies(item(app, 1), 12, 84, 1) && item(app)["start"] == 144,
          "Every graphic of the set is its own item on the track");
    app.undo();
    wait(app);
    check(desk.items().size() == 1, "One undo takes the set back");

    desk.design("Evening snow again");
    desk.stopDesign();
    check(QTest::qWaitFor([&] { return desk.designing().isEmpty(); }, 20000) && desk.items().size() == 1 &&
              app.error().isEmpty(),
          "Stopping leaves the track alone");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication qt(argc, argv);
    try {
        const auto args = qt.arguments();
        check(args.size() == 4, "graphic_workflow_tests <sample> <client> <part>");
        if (args[3] == "arrange")
            arranging(args[1]), lifting(args[1]), placing(args[1]), timing(args[1]), finding(args[1]);
        else
            designing(args[1], args[2]);
        std::puts("GRAPHICS_OK");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
