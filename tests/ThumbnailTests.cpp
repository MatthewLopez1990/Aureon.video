#include "Checks.hpp"
#include "creative/Thumbnail.hpp"
#include "media/Stills.hpp"
#include <QGuiApplication>
#include <QProcess>
#include <QRandomGenerator>
#include <QTemporaryDir>

using namespace aureon;
using namespace aureon::creative;
namespace {
void prompts() {
    ThumbnailIdea idea{"Night Fox", "A fox looks straight at us in falling snow", "Cinematic light.", "left"};
    const auto text = thumbnailPrompt(idea);
    check(text.contains("Night Fox") && text.contains("falling snow.") && text.contains("Cinematic") &&
              text.contains("leave the left side calm") && text.contains("subject on the right") &&
              !text.contains("attached") && !text.contains("version"),
          "Ask for a thumbnail with room for the headline");
    idea.guided = true;
    idea.side.clear();
    check(thumbnailPrompt(idea, 1, 3).contains("attached film frame") &&
              thumbnailPrompt(idea, 1, 3).contains("version 2 of 3") &&
              !thumbnailPrompt(idea).contains("headline"),
          "Start from a frame, with distinct versions");
    idea.direction.clear();
    check(!thumbnailPrompt(idea).isEmpty(), "A frame is direction enough");
    idea.guided = false;
    rejects([&] { thumbnailPrompt(idea); }, "Describe");
    idea.direction = QString(2600, 'x');
    rejects([&] { thumbnailPrompt(idea); }, "2,500");
}
int whites(const QImage& image, QRect area) {
    int count = 0;
    for (int y = area.top(); y <= area.bottom(); ++y)
        for (int x = area.left(); x <= area.right(); ++x)
            count += qGray(image.pixel(x, y)) > 250;
    return count;
}
void layout() {
    QImage square(1024, 1024, QImage::Format_RGB32), tall(720, 1280, QImage::Format_RGB32),
        wide(1536, 1024, QImage::Format_RGB32);
    square.fill(QColor(200, 30, 30));
    tall.fill(QColor(30, 160, 30));
    wide.fill(QColor(30, 30, 200));
    for (const auto& picture : {square, tall, wide})
        check(composeThumbnail(picture, {}, {}).size() == QSize(1280, 720), "Always a 1280 by 720 picture");
    check(composeThumbnail(wide, {}, {}).pixelColor(2, 2).blue() > 190, "Fill the frame with a wide picture");
    const auto phone = composeThumbnail(tall, {}, {});
    check(phone.pixelColor(640, 3).green() > 150 && phone.pixelColor(5, 360).green() < 140 &&
              phone.pixelColor(5, 360).green() > 40,
          "A vertical film keeps its whole frame");
    const QRect left(0, 0, 640, 720), right(640, 0, 640, 720), corner(1100, 640, 180, 80);
    const auto titled = composeThumbnail(wide, "The fox that came back", "left");
    check(whites(titled, left) > 4000 && whites(titled, right) == 0, "Draw the headline on its side");
    // Every letter is filled: no dark specks inside a thick stroke.
    const auto bar = composeThumbnail(wide, "e", "left");
    int inside = 0, gaps = 0;
    for (int y = 1; y < 719; ++y)
        for (int x = 1; x < 639; ++x)
            if (qGray(bar.pixel(x - 1, y)) > 250 && qGray(bar.pixel(x + 1, y)) > 250) {
                ++inside;
                gaps += qGray(bar.pixel(x, y)) < 250;
            }
    check(inside > 1000 && gaps == 0, "Letters are solid");
    const auto other = composeThumbnail(wide, "The fox that came back", "right");
    check(whites(other, right) > 4000 && whites(other, left) == 0 && whites(other, corner) == 0,
          "Keep the headline clear of the length badge");
    rejects([&] { composeThumbnail(wide, QString(60, 'W'), "left"); }, "shorter headline");
    rejects([&] { composeThumbnail({}, "Fox", "left"); }, "Choose a picture");
}
void files() {
    QImage noise(1280, 720, QImage::Format_RGB32);
    auto random = QRandomGenerator(7);
    for (int y = 0; y < noise.height(); ++y)
        for (int x = 0; x < noise.width(); ++x)
            noise.setPixel(x, y, random.generate());
    const auto bytes = thumbnailFile(noise);
    check(bytes.size() <= thumbnailLimit && QImage::fromData(bytes, "JPEG").size() == noise.size(),
          "Even a busy picture fits the upload limit");
}
void frames() {
    QTemporaryDir dir;
    const auto movie = dir.filePath("film.mp4");
    // Black opening, then red, green and blue thirds.
    check(QProcess::execute(FFMPEG_PATH,
                            {"-v", "error", "-f", "lavfi", "-i", "color=black:s=640x360:r=24:d=2", "-f",
                             "lavfi", "-i", "color=red:s=640x360:r=24:d=2", "-f", "lavfi", "-i",
                             "color=lime:s=640x360:r=24:d=2", "-f", "lavfi", "-i",
                             "color=blue:s=640x360:r=24:d=2", "-filter_complex", "concat=n=4,format=yuv420p",
                             "-c:v", "libx264", movie}) == 0,
          "Make a film");
    media::Engine engine(dir.filePath("cache"));
    const auto stills = media::movieStills(movie, engine.inspect(movie), 4, {});
    check(stills.size() == 3 && stills[0].size() == QSize(640, 360) &&
              stills[0].pixelColor(300, 100).red() > 200 && stills[1].pixelColor(300, 100).green() > 200 &&
              stills[2].pixelColor(300, 100).blue() > 200,
          "Offer one frame from each part and skip the black opening");
    media::Work stopped;
    stopped.cancel();
    rejects([&] { media::movieStills(movie, engine.inspect(movie), 4, stopped); }, "");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    return runTests([] {
        prompts();
        layout();
        files();
        frames();
    });
}
