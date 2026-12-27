#include "Checks.hpp"
#include "creative/GraphicDesign.hpp"
#include "creative/GraphicLayers.hpp"
#include "creative/GraphicTemplates.hpp"
#include "media/Composition.hpp"
#include "media/Graphics.hpp"
#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <functional>

using namespace aureon;
using namespace aureon::media;
using namespace aureon::creative;
namespace {
const QSize wide(640, 360);
QImage drawn(const Scene& scene, double at, double length = 4, QColor behind = Qt::black, QSize size = wide) {
    QImage image(size, QImage::Format_RGB32);
    image.fill(behind);
    QPainter painter(&image);
    paintScene(painter, size, scene, at, length);
    painter.end();
    return image;
}
// How many pixels differ from the empty frame, and where they are.
struct Seen {
    int count = 0;
    QRect area;
};
Seen seen(const QImage& image, QRgb empty = qRgb(0, 0, 0)) {
    Seen result;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
            if (const auto p = image.pixel(x, y); std::abs(qRed(p) - qRed(empty)) + std::abs(qGreen(p) - qGreen(empty)) +
                                                      std::abs(qBlue(p) - qBlue(empty)) > 24) {
                ++result.count;
                result.area |= QRect(x, y, 1, 1);
            }
    return result;
}
Scene one(const char* element) {
    return readScene(QByteArray(R"({"palette":["#000000","#ffffff","#ff0000"],"elements":[)") + element + "]}");
}
void reading() {
    const auto scene = one(R"({"shape":"Rect","x":9,"opacity":-3,"fill":"@2","font":"","in":{"style":"nonsense","length":1},"keys":[{"prop":"x","at":1,"value":0.4},{"prop":"soul","at":1,"value":1}]})");
    const auto& e = scene.elements.first();
    check(e.shape == "rect" && e.x == 3 && e.opacity == 0 && e.in.style == "none" && e.keys.size() == 1 && !e.id.isEmpty(),
          "Impossible values become the nearest thing that can be drawn");
    check(sceneInk(scene, "@2") == QColor(Qt::red) && sceneInk(scene, "@9") == QColor(Qt::white), "Palette colors");
    rejects([] { readScene("[]"); }, "no parts");
    rejects([] { readScene(R"({"elements":[]})"); }, "no parts");
    rejects([] { readScene(R"({"elements":["hello"]})"); }, "cannot be drawn");
    for (const auto& t : graphicTemplates())
        check(readScene(writeScene(t.scene)) == t.scene, "Saving changes nothing: " + t.id.toStdString());
}
void moving() {
    const auto box = one(R"({"shape":"rect","x":0.25,"w":0.2,"h":0.2,"fill":"@2","in":{"style":"fade","at":1,"length":1},"out":{"style":"fade","length":1}})");
    check(seen(drawn(box, .9)).count == 0 && seen(drawn(box, 2.5)).count > 8000 && seen(drawn(box, 4)).count == 0,
          "A part arrives and leaves on its own clock");
    check(seen(drawn(box, 7, 10)).count > 8000 && seen(drawn(box, 10, 10)).count == 0,
          "A longer graphic keeps its exit at its end");
    check(seen(drawn(box, .5, 1)).count > 0 && seen(drawn(box, 1, 1)).count == 0,
          "A graphic too short for its animation plays it faster");
    const auto keys = one(R"({"shape":"rect","w":0.1,"h":0.1,"keys":[{"prop":"x","at":1,"value":0.2},{"prop":"x","at":-1,"value":0.8,"ease":"linear"}]})");
    const auto center = [&](double at) { return seen(drawn(keys, at)).area.center().x(); };
    check(std::abs(center(0) - 128) < 3 && std::abs(center(2) - 320) < 3 && std::abs(center(4) - 512) < 3,
          "Keyframes move a part, counted from either end");
    const auto spin = one(R"({"shape":"line","w":0.3,"loop":{"style":"spin","period":4,"amount":1}})");
    check(seen(drawn(spin, 0)).area.height() < 10 && seen(drawn(spin, 1)).area.height() > 150, "Loops keep moving");
}
void typing() {
    const auto words = one(R"({"text":"HELLO THERE","size":0.2,"in":{"style":"type","by":"letter","length":0,"stagger":0.1}})");
    int before = -1;
    for (const double at : {.05, .35, .65, 1.2}) {
        const int now = seen(drawn(words, at)).count;
        check(now > before, "Letters arrive one after another");
        before = now;
    }
    const auto count = one(R"({"text":"{n} km","from":0,"to":1500,"counting":2,"size":0.2})");
    check(drawn(count, 0) != drawn(count, 1) && drawn(count, 2.1) == drawn(count, 3), "Numbers count up and stop");
    const auto lengthy = one(R"({"text":"An unreasonably long sentence that has to fit inside a small box","size":0.3,"w":0.4,"h":0.3})");
    const auto area = seen(drawn(lengthy, 1)).area;
    check(area.width() <= 262 && area.height() <= 116, "Type shrinks to fit its box");
    const auto bounds = elementBounds(lengthy, lengthy.elements.first(), wide);
    check(bounds.width() * 640 >= area.width() - 4 && bounds.width() <= .41, "The box on screen fits the words");
}
void light() {
    const auto glow = one(R"({"shape":"ellipse","w":0.2,"fill":"@2","glow":1})"), flat = one(R"({"shape":"ellipse","w":0.2,"fill":"@2"})");
    check(seen(drawn(glow, 1)).area.width() > seen(drawn(flat, 1)).area.width() + 12, "Glow spills over the edge");
    QImage stripes(wide, QImage::Format_RGB32);
    for (int y = 0; y < 360; ++y)
        for (int x = 0; x < 640; ++x)
            stripes.setPixel(x, y, (x / 4) % 2 ? qRgb(255, 255, 255) : qRgb(0, 0, 0));
    const auto glass = one(R"({"shape":"rect","w":0.5,"h":0.5,"fill":"none","glass":1})");
    auto over = stripes;
    QPainter painter(&over);
    paintScene(painter, wide, glass, 1, 4);
    painter.end();
    const int middle = qRed(over.pixel(320, 180));
    check(middle > 80 && middle < 180 && over.pixel(20, 20) == stripes.pixel(20, 20), "Glass blurs what is behind it");
    const auto masked = readScene(R"({"elements":[{"id":"hole","shape":"ellipse","w":0.2,"opacity":0},{"shape":"rect","w":1,"h":1,"mask":"hole"}]})");
    const auto area = seen(drawn(masked, 1)).area;
    check(std::abs(area.width() - 72) < 4 && std::abs(area.height() - 72) < 4, "One part can cut out another");
}
void placing() {
    GraphicLayer layer;
    layer.span = {10, 58};
    layer.kind = GraphicLayer::Scene;
    layer.content = R"({"elements":[{"shape":"rect","w":0.5,"h":0.5,"in":{"style":"fade","length":0.5},"out":{"style":"fade","length":0.5}}]})";
    layer.x = .25;
    layer.y = .5;
    layer.width = .5;
    const auto show = [&](const GraphicLayer& l, int frame) {
        QImage image(wide, QImage::Format_RGB32);
        image.fill(Qt::black);
        QPainter painter(&image);
        drawLayer(painter, wide, l, frame, 24);
        return image;
    };
    const auto area = seen(show(layer, 34)).area;
    check(std::abs(area.center().x() - 160) < 2 && std::abs(area.width() - 160) < 3 && std::abs(area.height() - 90) < 3,
          "Move and scale a graphic as a whole");
    check(seen(show(layer, 9)).count == 0 && seen(show(layer, 58)).count == 0, "Only during its own time");
    auto right = layer;
    right.span = {34, 58};
    right.skip = 24;
    for (int frame : {34, 40, 55})
        check(show(right, frame) == show(layer, frame), "The second half of a split plays on");
}
void filling() {
    check(graphicTemplates().size() >= 16, "A real choice of graphics");
    for (const auto& t : graphicTemplates()) {
        check(sceneLength(t.scene) <= t.seconds, "Everything fits its usual length: " + t.id.toStdString());
        for (const QSize size : {QSize(640, 360), QSize(360, 640)}) {
            const auto scene = filledTemplate(t.id, {"Ben & Åsa", "Two", "Three"}, "coral", size.height() > size.width());
            check(seen(drawn(scene, t.seconds * .55, t.seconds, Qt::darkGray, size), qRgb(128, 128, 128)).count > 60,
                  "Something shows: " + t.id.toStdString());
            const auto bounds = sceneBounds(scene, size);
            // Light may spill over the edge. Words may not.
            check(t.group == "Mood" || (bounds.left() > -.06 && bounds.right() < 1.06 && bounds.top() > -.12 && bounds.bottom() < 1.12),
                  "It stays in the frame: " + t.id.toStdString());
        }
    }
    const auto named = filledTemplate("name", {"Ben Ode"});
    check(std::ranges::none_of(named.elements, [](const Element& e) { return e.id == "t2"; }),
          "No made-up role under a name");
    check(templateFor("add a lower third for Maya") == "name" && templateFor("something for a big finish") == "title" &&
              templateFor("Bar chart of sales") == "bars",
          "Plain words find a graphic");
}
// Films made before the graphics track kept titles inside clips.
void lifting() {
    QImage mark(64, 32, QImage::Format_ARGB32);
    mark.fill(Qt::green);
    QBuffer png;
    png.open(QIODevice::WriteOnly);
    mark.save(&png, "PNG");
    Sequence seq("cut");
    const Source film{"film", Rate(24), 480, false};
    for (int i = 0; i < 3; ++i) {
        auto clip = clipFrom("c" + std::to_string(i), film, {i * 48, i * 48 + 48}, i * 48, 0, -1);
        clip.look.exposure = .2;
        if (i < 2)
            clip.look.graphic = {"Dawn", png.data().toStdString(), false, 2, 12, 1, 100};
        seq.clips.push_back(clip);
    }
    check(hasClipGraphics(seq), "Find the older titles");
    const auto after = applyEdits(seq, liftGraphics(seq, 16 / 9.));
    check(!hasClipGraphics(after) && after.clips[0].look.exposure == .2 && after.layers.size() == 1 &&
              after.layers[0].span == Span{0, 96} && graphicTitle(after.layers[0]) == "Dawn",
          "One title over both pieces of its shot, now on the track");
    const auto black = [](const Clip&, int) {
        QImage image(wide, QImage::Format_RGB32);
        image.fill(Qt::black);
        return image;
    };
    const auto before = seen(Compositor(seq, wide).frame(24, black)).area, now = seen(Compositor(after, wide).frame(24, black)).area;
    check((before | now).width() - (before & now).width() < 40 && (before | now).height() - (before & now).height() < 24,
          "It looks like it did");
    GraphicLayer old;
    old.span = {0, 48};
    old.content = "Harbor";
    old.edge = 8;
    old.id = "g1";
    old.track = 2;
    const auto modern = asScene(old, 24, 16 / 9.);
    check(modern.kind == GraphicLayer::Scene && modern.id == "g1" && modern.track == 2 && modern.span == old.span &&
              sceneFrom(old, 24, 16 / 9.).elements.first().text == "Harbor",
          "Older text can be edited like a new graphic");
}
const char* reply = R"({"note":"A warm title.","graphics":[{"name":"Dawn","start":2,"seconds":5,"palette":["#101010","#ffffff","#ffaa00"],"elements":[
  {"id":"plate","name":"Plate","shape":"rect","text":"","font":"sans","weight":400,"size":0.1,"x":0.5,"y":0.5,"w":0.6,"angle":0,"opacity":1,"align":"center","fill":"@0",
   "in":{"style":"wipe","by":"all","at":0,"length":0.6,"stagger":0,"ease":"expo"},"out":{"style":"fade","by":"all","at":0,"length":0.3,"stagger":0,"ease":"out"},
   "loop":{"style":"none","amount":0,"period":2},"keys":[],"more":[{"field":"h","value":"0.3"},{"field":"glass","value":"0.8"},{"field":"shell","value":"rm"}]},
  {"id":"words","name":"Words","shape":"text","text":"Dawn","font":"serif","weight":700,"size":0.15,"x":0.5,"y":0.5,"w":0.5,"angle":0,"opacity":1,"align":"center","fill":"@1",
   "in":{"style":"reveal","by":"letter","at":0.3,"length":0.5,"stagger":0.05,"ease":"expo"},"out":{"style":"fade","by":"all","at":0,"length":0.3,"stagger":0,"ease":"out"},
   "loop":{"style":"none","amount":0,"period":2},"keys":[],"more":[{"field":"caps","value":"true"}]},
  {"id":"ghost","name":"Ghost","shape":"image","text":"","font":"sans","weight":400,"size":0.1,"x":0.5,"y":0.5,"w":0.6,"angle":0,"opacity":1,"align":"center","fill":"@0",
   "in":{"style":"none","by":"all","at":0,"length":0,"stagger":0,"ease":"expo"},"out":{"style":"none","by":"all","at":0,"length":0,"stagger":0,"ease":"out"},
   "loop":{"style":"none","amount":0,"period":2},"keys":[],"more":[]}]}]})";
void designing() {
    GraphicBrief brief;
    brief.request = "A title that says Dawn in warm colors";
    brief.film = 30;
    brief.from = 4;
    brief.clips = {{0, 12, "Harbor"}, {12, 30, "Boats leaving"}};
    brief.words = {{3, 5, "We left before the light"}};
    const auto material = graphicMaterial(brief);
    check(material.startsWith("Request\nA title that says Dawn") && material.contains("Boats leaving") &&
              material.contains("before the light") && material.contains("starts at 4.0 s"),
          "The request comes first, with what the film shows and says");
    brief.words = QList<FilmMoment>(400, {1, 2, QString(120, 'a')});
    check(graphicMaterial(brief).size() <= 7500, "A long film still fits");
    brief.words.clear();
    const auto set = parseGraphics(reply, brief);
    const auto& made = set.graphics.first();
    check(made.start == 4 && made.seconds == 5 && made.scene.elements.size() == 2 && made.scene.elements[0].h == .3 &&
              made.scene.elements[0].glass == .8 && made.scene.elements[1].caps && made.scene.elements[1].in.by == "letter",
          "A designed graphic is ready to place, without parts that cannot exist");
    brief.room = 3;
    check(parseGraphics(reply, brief).graphics.first().seconds == 3, "It stays inside the chosen range");
    brief.room = 0;
    brief.job = GraphicJob::Change;
    brief.seconds = 2.5;
    brief.scene = made.scene;
    brief.scene.elements << Element{.id = "ghost", .shape = "image", .picture = "png"};
    const auto changed = parseGraphics(reply, brief).graphics.first();
    check(changed.seconds == 2.5 && changed.scene.elements.size() == 3 && changed.scene.elements[2].picture == "png",
          "A changed graphic keeps its place, its length and its pictures");
    check(graphicInstructions(brief).contains("\"id\":\"words\"") && !graphicInstructions(brief).contains("cG5n"),
          "The designer sees the graphic, not its picture files");
    brief.job = GraphicJob::Package;
    brief.film = 1;
    brief.seconds = 0;
    rejects([&] { parseGraphics(reply, brief); }, "cannot be drawn");
    rejects([&] { parseGraphics(R"({"graphics":[]})", brief); }, "Try again");
    // The service refuses a schema with a field it does not require.
    std::function<void(const QJsonObject&)> strict = [&](const QJsonObject& schema) {
        if (schema["type"] == "object") {
            check(schema["additionalProperties"] == false &&
                      schema["required"].toArray().size() == schema["properties"].toObject().size(),
                  "Every field is required");
            for (const auto& field : schema["properties"].toObject())
                strict(field.toObject());
        }
        if (schema["type"] == "array")
            strict(schema["items"].toObject());
    };
    strict(graphicSchema(GraphicJob::Package));
    QImage frame(wide, QImage::Format_RGB32);
    frame.fill(Qt::darkBlue);
    QList<FilmFrame> frames;
    for (const double at : tellingMoments(made))
        frames << FilmFrame{at, frame};
    const auto over = shownOver(frames, made);
    check(over[2].picture != frame && QImage::fromData(frameSheet(over, 3)).width() == 3 * 384,
          "The designer can look at its own work");
}
// A page to look at: every graphic, over time.
void sheet(const QString& folder) {
    QDir().mkpath(folder);
    const QSize cell(384, 216);
    const auto& all = graphicTemplates();
    QImage page(cell.width() * 5, cell.height() * int(all.size()), QImage::Format_RGB32);
    QPainter painter(&page);
    QElapsedTimer timer;
    timer.start();
    int row = 0;
    for (const auto& t : all) {
        int column = 0;
        for (const double part : {.06, .16, .3, .6, .97}) {
            QImage image(cell * 2, QImage::Format_RGB32);
            QPainter over(&image);
            QLinearGradient dusk(0, 0, 0, image.height());
            dusk.setColorAt(0, "#34506b");
            dusk.setColorAt(.6, "#b0705a");
            dusk.setColorAt(1, "#2a2320");
            over.fillRect(image.rect(), dusk);
            for (int i = 0; i < 9; ++i)
                over.fillRect(i * 90 + 20, 250 + (i * 37) % 90, 46, 300, QColor(30, 26, 30));
            paintScene(over, image.size(), t.scene, t.seconds * part, t.seconds);
            over.end();
            painter.drawImage(QRect(QPoint(column++ * cell.width(), row * cell.height()), cell), image);
        }
        ++row;
    }
    painter.end();
    std::cout << "ms per frame: " << timer.elapsed() / double(all.size() * 5) << '\n';
    page.save(folder + "/templates.png");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    return runTests([&] {
        if (argc > 1)
            return sheet(argv[1]);
        reading();
        moving();
        typing();
        light();
        placing();
        filling();
        lifting();
        designing();
    });
}
