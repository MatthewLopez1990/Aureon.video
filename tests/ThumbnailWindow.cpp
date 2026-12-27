#include "FoxWindow.hpp"

using namespace fox_test;
namespace {
QString source(Screen& ui, const char* name) {
    return ui.get(name)->property("source").toUrl().toLocalFile();
}
void loaded(Screen& ui, const char* name) {
    waitFor([&] { return ui.get(name)->property("ready").toBool(); }, "Load the pictures");
}
void exercise(Fox& fox) {
    auto& [studio, film, service, ui] = fox;
    studio.exportMovie(QUrl::fromLocalFile(studio.home().toLocalFile() + "/Fox.mp4"), 0);
    fox.untilMade([&] { return ui.find("publishYouTube") != nullptr; }, "Export the film");
    ui.click("publishYouTube");
    ui.capture("youtube-empty");

    // Free: a frame and a headline.
    ui.click("createThumbnail");
    fox.untilMade([&] { return ui.find("thumbnailPicture3") && !source(ui, "thumbnailPreview").isEmpty(); },
                  "Offer frames from the film");
    check(!ui.find("makeThumbnails"), "Explain how to connect an image model");
    const auto plain = source(ui, "thumbnailPreview");
    fox.type("thumbnailHeadline", "The fox came back");
    waitFor([&] { return source(ui, "thumbnailPreview") != plain; }, "Show the headline");
    loaded(ui, "thumbnailPicture3");
    ui.capture("thumbnail-frame");
    ui.click("useThumbnail");
    waitFor([&] { return source(ui, "youtubeCover").endsWith("Fox thumbnail.jpg"); }, "Attach the thumbnail");
    check(QImage(source(ui, "youtubeCover")).size() == QSize(1280, 720), "Ready for YouTube");
    ui.capture("youtube-cover");

    // With ChatGPT connected, no other account is needed.
    fox.connect();
    ui.click("createThumbnail");
    ui.get("thumbnailPicture3");
    fox.type("thumbnailPrompt", "Evening snow around the fox");
    waitFor([&] { return ui.get("thumbnailQuote")->property("text").toString().contains("Plan usage"); },
            "ChatGPT comes first");
    ui.capture("thumbnail-ai");
    ui.click("makeThumbnails");
    fox.untilMade([&] { return film.covers().size() == 2; }, "Make two versions");
    waitFor([&] { return QImage(source(ui, "thumbnailPreview")).pixelColor(900, 100).blue() > 240; },
            "Show the new picture");
    loaded(ui, "thumbnailPicture3");
    check(service.drawings.isEmpty(), "The plan made them");
    ui.capture("thumbnail-made");
    ui.click("useThumbnail");
    waitFor([&] { return source(ui, "youtubeCover").endsWith("Fox thumbnail 2.jpg"); }, "Use the new picture");

    fox.resize(900, 610);
    ui.click("createThumbnail");
    ui.get("thumbnailPicture3");
    loaded(ui, "thumbnailPicture3");
    ui.capture("thumbnail-compact");
    ui.click("useThumbnail");
}
} // namespace
int main(int argc, char** argv) {
    return run(argc, argv, "ThumbnailWindow", exercise);
}
