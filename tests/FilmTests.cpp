#include "Checks.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include <QCoreApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
using namespace aureon::desktop;
namespace {
void wait(Studio& editor) {
    check(QTest::qWaitFor([&] { return !editor.busy(); }, 14000), "Editing action finished");
    check(editor.error().isEmpty(), editor.error().toStdString());
}
void generate(Studio& app) {
    auto& film = *app.film();
    check(!film.review().isEmpty() && film.review().value("issue").toString().isEmpty(),
          "Review can be approved");
    film.approveReview();
    check(QTest::qWaitFor([&] { return !app.busy() && !film.working() && film.review().isEmpty(); },
                          18000),
          "Generation completed");
    check(app.error().isEmpty(), app.error().toStdString());
    check(film.jobs().first().toMap()["status"] == "Ready", "Verified job is ready");
}
QString first(const QVariantList& entries) {
    return entries.first().toMap()["id"].toString();
}
void production(QString fixture) {
    QTemporaryDir temp;
    Paths paths{fixture, temp.path() + "/Movies", temp.path() + "/Cache", temp.path() + "/local.ini"};
    Studio editor(paths);
    auto& film = *editor.film();
    editor.createProject("Director", editor.home());
    wait(editor);
    film.storeScript("A builder crosses the deck.");
    wait(editor);
    film.addAsset("Character", "Noah", "A beard");
    wait(editor);
    auto id = first(film.assets());
    for (auto name : QStringList{"Front", "Profile", "Back"}) {
        film.planImage(id, name, "local.study");
        generate(editor);
        const auto views = film.views(id);
        for (const auto& v : views)
            if (v.toMap()["name"] == name) {
                auto ref = v.toMap();
                check(!ref["approved"].toBool(), "Review before use");
                film.approveView(ref["id"].toString());
                wait(editor);
            }
    }
    film.storeShot({}, "Walk", "Follow @Noah down the deck.", 2);
    wait(editor);
    const auto shot = first(film.shots());
    check(film.refs(shot).size() == 3, "All three character views pinned");
    film.planMotion(shot, "local.story", "", 1, false);
    generate(editor);
    auto a = first(film.takes());
    check(editor.clipCount() == 0 && editor.library().isEmpty(), "A new take never edits the cut");
    film.planMotion(shot, "local.story", "", 2, false);
    generate(editor);
    auto b = first(film.takes());
    check(b != a && film.takes().size() == 2, "New take leaves previous one");
    film.compare(a, b);
    check(QTest::qWaitFor(
              [&] { return film.comparing() && !film.left().isNull() && !film.right().isNull(); }, 9000),
          "Synchronized take viewers");
    film.seek(12);
    check(QTest::qWaitFor([&] { return film.compareAt() == 12; }, 4000), "Scrub comparison");
    film.stopComparison();
    film.keep(b, shot);
    wait(editor);
    check(editor.library().size() == 1 && editor.clipCount() == 0, "Keep first");
    QSignalSpy inserted(&film, &Film::inserted);
    film.insert(b, "invalid");
    check(!editor.error().isEmpty() && inserted.isEmpty() && !editor.busy(),
          "Keep user on shot board when placement fails");
    editor.clearError();
    film.insert(b, "append");
    check(inserted.isEmpty(), "Navigation waits for a committed edit");
    wait(editor);
    check(inserted.count() == 1, "Successful insert opens the cut once");
    check(editor.clipCount() == 1 && editor.duration() == 48, "Explicit Insert");
    film.planSound("Wind", "Gentle wind", 2, "local.sound", 99);
    generate(editor);
    const auto sound = first(film.takes());
    film.keep(sound, {});
    wait(editor);
    film.insert(sound, "sound");
    wait(editor);
    check(editor.clipCount() == 2 && editor.hasAudio() && editor.duration() == 48,
          "Cue on an independent audio lane");
    auto path = editor.folder();
    editor.closeProject();
    wait(editor);
    editor.openProject(path);
    wait(editor);
    check(film.shots().size() == 1 && film.assets().size() == 1 && film.takes().size() == 3 &&
              film.jobs().size() == 6 && film.script().contains("builder"),
          "Creative project restored");
    editor.closeProject();
    wait(editor);
    editor.example();
    wait(editor);
    check(editor.duration() == 288 && film.assets().size() == 4 && film.shots().size() == 3 &&
              film.takes().size() == 3,
          "Complete example includes its production history");
    check(editor.ready() && editor.clipCount() == 6, "Sample ready in one action");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] { production(app.arguments().at(1)); });
}
