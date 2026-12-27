#include "Checks.hpp"
#include "creative/MotionArt.hpp"
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QPainter>
#include <array>
#include <cmath>
#include <ctime>
#include <limits>
#include <thread>
#include <vector>

using namespace aureon::creative;
namespace {
const QSize Wide(256, 144), Tall(144, 256);

struct Look {
    QColor accent, sky;
};
// The colors each scene is art-directed around. Tests that vary color start from here.
Look look(const QString& scene) {
    if (scene == "ridge")
        return {"#ff9a4d", "#3f6fb5"};
    if (scene == "orbit")
        return {"#ffb36b", "#2a3f8f"};
    if (scene == "ocean")
        return {"#ff8a4a", "#2f6f8f"};
    if (scene == "city")
        return {"#ff2f92", "#3a2f9f"};
    if (scene == "aurora")
        return {"#3dffa0", "#1d3a78"};
    return {"#ff5d8f", "#3b2fd0"};
}
struct Shot {
    double progress = .4;
    int seed = 7;
    QSize size = Wide;
    double energy = 1.;
};
QImage frame(const QString& scene, Shot shot = {}) {
    const auto colors = look(scene);
    return motionArt(scene, colors.accent, colors.sky, shot.progress, shot.seed, shot.size, shot.energy);
}

// Mean absolute channel difference, 0 to 255.
double difference(const QImage& a, const QImage& b) {
    check(a.size() == b.size(), "Comparable frames");
    double sum = 0;
    for (int y = 0; y < a.height(); ++y) {
        const auto *left = a.constScanLine(y), *right = b.constScanLine(y);
        for (int x = 0; x < a.width() * 4; ++x)
            sum += x % 4 == 3 ? 0 : std::abs(int(left[x]) - int(right[x]));
    }
    return sum / (a.width() * a.height() * 3.);
}
struct Tone {
    double mean{}, deviation{}, red{}, blue{};
};
Tone tone(const QImage& image) {
    Tone out;
    double squares = 0;
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
            const auto pixel = image.pixel(x, y);
            const double light = qGray(pixel);
            out.mean += light;
            squares += light * light;
            out.red += qRed(pixel);
            out.blue += qBlue(pixel);
        }
    const double count = image.width() * image.height();
    out.mean /= count;
    out.red /= count;
    out.blue /= count;
    out.deviation = std::sqrt(squares / count - out.mean * out.mean);
    return out;
}
std::string named(const QString& scene, const char* reason) {
    return (scene + ": " + reason).toStdString();
}

void catalog() {
    check(motionScenes() == QStringList{"ridge", "orbit", "ocean", "city", "aurora", "ribbon"},
          "Scene keys and their order are stable");
}
void refusals() {
    rejects([] { frame("meadow"); }, "meadow");
    rejects([] { frame("ridge", {.size = QSize(0, 180)}); }, "size");
    rejects([] { frame("ridge", {.size = QSize(320, -1)}); }, "size");
    rejects([] { frame("ridge", {.size = QSize(20000, 180)}); }, "size");
}
void pictures(const QString& scene) {
    for (const auto size : {Wide, Tall, QSize(200, 200), QSize(33, 17), QSize(1, 1)}) {
        const auto image = frame(scene, {.size = size});
        check(image.size() == size && image.format() == QImage::Format_RGB32,
              named(scene, "RGB32 at the requested size"));
        for (int y = 0; y < size.height(); ++y)
            for (int x = 0; x < size.width(); ++x)
                check(qAlpha(image.pixel(x, y)) == 255, named(scene, "opaque"));
    }
    for (const auto size : {Wide, Tall})
        for (const double progress : {0., .25, .5, .75, 1.}) {
            const auto light = tone(frame(scene, {.progress = progress, .size = size}));
            check(light.mean > 12 && light.mean < 190,
                  named(scene, "exposed at every moment") + " " + std::to_string(light.mean));
            check(light.deviation > 18,
                  named(scene, "contrast at every moment") + " " + std::to_string(light.deviation));
        }
}
void seeking(const QString& scene) {
    const auto later = frame(scene, {.progress = .8});
    const auto early = frame(scene, {.progress = .1});
    check(frame(scene, {.progress = .8}) == later && frame(scene, {.progress = .1}) == early,
          named(scene, "seeking back and forth repeats each frame exactly"));
    std::vector<QImage> parallel(4);
    std::vector<std::thread> workers;
    for (int i = 0; i < 4; ++i)
        workers.emplace_back([&, i] { parallel[i] = frame(scene, {.progress = i % 2 ? .1 : .8}); });
    for (auto& worker : workers)
        worker.join();
    for (int i = 0; i < 4; ++i)
        check(parallel[i] == (i % 2 ? early : later), named(scene, "concurrent frames agree"));
}
void motion(const QString& scene) {
    // Neighboring frames of an eight second film at 30 frames per second. A drive down a street
    // changes more per frame than a sunrise, so a jump is judged against the pace of its own scene.
    constexpr double Step = 1. / 240;
    constexpr int Moments = 14;
    double sum = 0, largest = 0;
    for (int i = 0; i < Moments; ++i) {
        const double at = i * (1 - Step) / (Moments - 1);
        const double step =
            difference(frame(scene, {.progress = at}), frame(scene, {.progress = at + Step}));
        check(step > .02, named(scene, "keeps moving") + " " + std::to_string(step));
        sum += step;
        largest = std::max(largest, step);
    }
    check(largest < 2.5 * sum / Moments, named(scene, "moves without a jump") + " " +
                                             std::to_string(largest) + " against " +
                                             std::to_string(sum / Moments));
    const auto first = frame(scene, {.progress = 0}), last = frame(scene, {.progress = 1});
    check(difference(first, frame(scene, {.progress = .5})) > 7 && difference(first, last) > 7,
          named(scene, "evolves into a different picture"));
}
void controls(const QString& scene) {
    const auto normal = frame(scene);
    check(difference(normal, frame(scene, {.seed = 8})) > 1, named(scene, "seed varies the picture"));
    check(difference(normal, frame(scene, {.seed = -2147483647 - 1})) > 1,
          named(scene, "every seed is usable"));
    const auto calm = [&](double at) { return frame(scene, {.progress = at, .energy = 0}); };
    const auto lively = [&](double at) { return frame(scene, {.progress = at, .energy = 2}); };
    check(difference(lively(.4), lively(.42)) > difference(calm(.4), calm(.42)),
          named(scene, "energy drives the movement"));
    check(tone(calm(.4)).deviation > 18, named(scene, "a calm scene is still a full picture"));

    const auto painted = [&](const QColor& accent, const QColor& sky) {
        const auto light = tone(motionArt(scene, accent, sky, .5, 7, Wide));
        return light.red - light.blue;
    };
    const auto base = look(scene);
    check(painted("#ff4020", base.sky) > painted("#2040ff", base.sky) + 6,
          named(scene, "accent colors the light"));
    check(painted(base.accent, "#a03020") > painted(base.accent, "#2030a0") + 3,
          named(scene, "sky colors the air"));
    for (const auto& [accent, sky] :
         {Look{Qt::black, Qt::black}, Look{Qt::white, Qt::white}, Look{QColor(), QColor()}}) {
        const auto light = tone(motionArt(scene, accent, sky, .5, 7, Wide));
        check(light.mean > 6 && light.mean < 225 && light.deviation > 12,
              named(scene, "extreme colors stay legible"));
    }
}
// A seed is picked at random, so none of them may leave the scene without its subject.
void seeds(const QString& scene) {
    const auto usual = tone(frame(scene, {.progress = .6}));
    for (int seed = 100; seed < 108; ++seed) {
        const auto light = tone(frame(scene, {.progress = .6, .seed = seed}));
        check(light.mean > .55 * usual.mean && light.mean < 1.8 * usual.mean &&
                  light.deviation > .55 * usual.deviation,
              named(scene, "every seed is a full picture") + " " + std::to_string(seed) + " " +
                  std::to_string(light.mean) + " against " + std::to_string(usual.mean));
    }
}
void limits(const QString& scene) {
    const auto at = [&](double progress, double energy) {
        return frame(scene, {.progress = progress, .energy = energy});
    };
    constexpr double Missing = std::numeric_limits<double>::quiet_NaN();
    check(at(-3, 1) == at(0, 1) && at(9, 1) == at(1, 1), named(scene, "progress is clamped"));
    check(at(.3, -1) == at(.3, 0) && at(.3, 7) == at(.3, 2), named(scene, "energy is clamped"));
    check(at(Missing, 1) == at(0, 1) && at(.3, Missing) == at(.3, 1),
          named(scene, "missing numbers fall back to the defaults"));
}
void variety() {
    // Compare structure in gray under one palette, so color alone cannot make scenes distinct.
    std::vector<QImage> all;
    for (const auto& scene : motionScenes())
        all.push_back(motionArt(scene, "#ff9a4d", "#3f6fb5", .5, 7, Wide)
                          .convertToFormat(QImage::Format_Grayscale8)
                          .convertToFormat(QImage::Format_RGB32));
    for (std::size_t a = 0; a < all.size(); ++a)
        for (std::size_t b = a + 1; b < all.size(); ++b)
            check(difference(all[a], all[b]) > 15, "Every scene has its own composition");
}
// Keeps the best of several tries, because other work on the computer only ever adds time.
void measure(const QString& scene, QSize size, int tries) {
    qint64 wall = std::numeric_limits<qint64>::max(), processor = wall;
    for (int i = 0; i < tries; ++i) {
        QElapsedTimer clock;
        clock.start();
        const auto before = std::clock();
        frame(scene, {.progress = .5, .size = size});
        processor = std::min(processor, qint64((std::clock() - before) * 1000 / CLOCKS_PER_SEC));
        wall = std::min(wall, clock.elapsed());
    }
    std::cout << scene.toStdString() << ' ' << size.width() << 'x' << size.height() << ' ' << wall
              << " ms, " << processor << " ms of processor\n";
    check(wall < 4000, named(scene, "a frame renders promptly"));
}
void benchmark(const QString& scene) {
    frame(scene); // Prepares any landscape once.
    // The tiny frame shows what a scene costs before its first pixel.
    for (const auto size : {QSize(16, 9), QSize(400, 225), QSize(1280, 720), QSize(720, 1280)})
        measure(scene, size, 6);
}

void contactSheets(const QDir& folder, const QStringList& scenes) {
    check(folder.mkpath("."), "Contact sheet folder");
    for (const auto& scene : scenes) {
        QImage sheet(1280 * 2, 720 * 3, QImage::Format_RGB32);
        QPainter painter(&sheet);
        for (int i = 0; i < 6; ++i) {
            const auto image = frame(scene, {.progress = i / 5., .size = QSize(1280, 720)});
            painter.drawImage(i % 2 * 1280, i / 2 * 720, image);
            check(image.save(folder.filePath(scene + "-" + QString::number(i) + ".png")), "Frame saved");
        }
        painter.end();
        check(sheet.save(folder.filePath(scene + "-sheet.png")), "Contact sheet saved");
        check(frame(scene, {.progress = .5, .size = QSize(720, 1280)})
                  .save(folder.filePath(scene + "-tall.png")),
              "Portrait frame saved");
        // Rows: other seeds, then a calm to a lively finish, then other palettes.
        constexpr QSize Small(640, 360);
        const std::array palettes{Look{"#3fd9ff", "#12305c"}, Look{"#ffd34d", "#7a1f3d"},
                                  Look{"#b57bff", "#0b0b12"}};
        QImage range(Small * 3, QImage::Format_RGB32);
        QPainter variations(&range);
        for (int i = 0; i < 3; ++i) {
            const auto x = i * Small.width(), y = Small.height();
            variations.drawImage(x, 0, frame(scene, {.progress = .6, .seed = 100 + i, .size = Small}));
            variations.drawImage(x, y,
                                 frame(scene, {.progress = 1, .size = Small, .energy = double(i)}));
            variations.drawImage(x, 2 * y,
                                 motionArt(scene, palettes[i].accent, palettes[i].sky, .6, 7, Small));
        }
        variations.end();
        check(range.save(folder.filePath(scene + "-variations.png")), "Variations saved");
    }
}
} // namespace

// motion_art_tests [folder for contact sheets] [scenes, separated by commas] [what to run]
// "sheets" only renders the contact sheets and "speed" only measures.
int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    const auto arguments = app.arguments();
    const auto named = arguments.value(2).split(',', Qt::SkipEmptyParts);
    const auto scenes = named.isEmpty() ? motionScenes() : named;
    return runTests([&] {
        if (arguments.value(3) == "speed") {
            for (const auto& scene : scenes)
                benchmark(scene);
        } else if (arguments.value(3) != "sheets") {
            catalog();
            refusals();
            for (const auto& scene : scenes) {
                pictures(scene);
                seeking(scene);
                motion(scene);
                controls(scene);
                limits(scene);
                seeds(scene);
                measure(scene, QSize(400, 225), 2);
                measure(scene, QSize(1280, 720), 1);
            }
            variety();
        }
        if (!arguments.value(1).isEmpty())
            contactSheets(QDir(arguments[1]), scenes);
    });
}
