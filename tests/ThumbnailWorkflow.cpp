#include "ShotFixture.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include <QGuiApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace aureon;
using namespace aureon::desktop;
namespace {
void wait(Studio& app) {
    check(QTest::qWaitFor([&] { return !app.busy() && !app.film()->working(); }, 20000),
          "The operation finishes");
    check(app.error().isEmpty(), app.error().toStdString());
}
void exercise(const QString& sample, const QString& client) {
    QTemporaryDir dir;
    shot_test::Service service(dir.path(), client);
    Studio app({sample, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini"),
                service.runtime});
    auto& film = *app.film();
    app.createProject("Night Fox", app.home());
    wait(app);
    const auto movie = QUrl::fromLocalFile(dir.filePath("red.mp4"));

    QSignalSpy ready(&film, &Film::stillsReady);
    film.prepareStills(movie);
    check(ready.wait(20000) && !app.busy(), "Frames arrive without blocking the editor");
    const auto frames = ready.first().at(1).toList();
    check(ready.first().at(2).toString().isEmpty() && frames.size() == 7, "Seven frames to start from");
    const auto frame = frames.first().toMap()["image"].toUrl();

    // A frame and a headline need no model, account or network.
    check(film.coverModels(true).isEmpty() && film.coverModels(false).isEmpty(), "No models yet");
    const auto preview = film.previewCover(frame, "Night Fox", "left");
    check(QImage(preview.toLocalFile()).size() == QSize(1280, 720), "Preview what will be uploaded");
    const auto first = film.saveCover(movie, frame, "Night Fox", "left");
    const auto second = film.saveCover(movie, frame, {}, {});
    check(first.fileName() == "red thumbnail.jpg" && second.fileName() == "red thumbnail 2.jpg" &&
              film.savedCover(movie) == second,
          "Save beside the movie and never replace an earlier one");

    film.setOnline(true);
    film.connectPlan("chatgpt");
    wait(app);
    check(film.coverModels(true).size() == 1 && film.coverModels(true).first().toMap()["id"] == "chatgpt.image",
          "A ChatGPT plan is enough");
    check(film.estimate("chatgpt.image", 2)["price"] == "Plan usage", "No charge on a plan");
    film.makeCovers("Evening snow around the fox", "Cinematic light.", "left", "chatgpt.image", 2, frame);
    check(QTest::qWaitFor([&] { return film.coverJobs() == 2; }) && !film.videoWorking(),
          "Two pictures are on their way");
    wait(app);
    check(film.covers().size() == 2 && film.coverJobs() == 0 && film.assets().isEmpty() &&
              film.takes().isEmpty(),
          "Thumbnails never mix with the film's references or takes");
    const auto made = film.covers().first().toMap();
    check(!QImage(made["image"].toUrl().toLocalFile()).isNull() &&
              made["prompt"].toString().contains("Evening snow around the fox"),
          "Keep the picture and how it was made");
    // The plan can also draw one from words alone.
    film.makeCovers("Evening snow over the forest", {}, {}, "chatgpt.image", 1);
    wait(app);
    check(film.covers().size() == 3, "Draw from a description");

    film.saveConnection("fal", "Studio", {}, "test-key");
    wait(app);
    check(film.coverModels(true).size() == 4 && film.coverModels(false).size() > 3, "Add image models");
    check(film.estimate("fal.nano2-edit", 3)["price"] == "$0.24" &&
              film.estimate("fal.nano2-edit", 3)["budgetBlocked"].toBool(),
          "Show the full price first");
    film.makeCovers("Fox", {}, {}, "fal.nano2-edit", 2, frame);
    check(!app.error().isEmpty() && service.drawings.isEmpty(), "Never go over the project limit");
    app.clearError();
    film.setBudget(1);
    film.makeCovers("Fox", {}, "right", "fal.nano2-edit", 2, frame);
    wait(app);
    check(service.drawings.size() == 2 && film.covers().size() == 5, "One order for each picture");
    const auto order = service.drawings.first();
    check(order["image_urls"].toArray().size() == 1 && order["aspect_ratio"] == "16:9" &&
              order["prompt"].toString().contains("leave the right side calm") &&
              order["prompt"] != service.drawings.last()["prompt"],
          "Send the frame, and ask for distinct versions");
    film.removeCover(film.covers().first().toMap()["id"].toString());
    wait(app);
    check(film.covers().size() == 4, "Remove one");
    const auto project = app.folder();
    app.closeProject();
    wait(app);
    app.openProject(project);
    wait(app);
    check(film.covers().size() == 4, "They are there next time");
    film.makeCovers({}, {}, {}, "chatgpt.image", 1);
    check(app.error().contains("Describe"), "Ask for a direction");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    return runTests([&] { exercise(app.arguments().at(1), app.arguments().at(2)); });
}
