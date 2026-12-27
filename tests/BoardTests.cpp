#include "Checks.hpp"
#include "creative/Artwork.hpp"
#include "creative/Assistant.hpp"
#include "creative/LocalProvider.hpp"
#include "creative/Storyboard.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QImage>
#include <QTemporaryDir>
using namespace aureon::creative;
namespace {
void checkFrame(const QImage& sample, const QString& source) {
    const QImage plate(":/films/" + source + ".webp");
    check(!plate.isNull(), "The editor ships all of its offline sample images");
    auto layout = [](const QImage& image) {
        return image.scaled(10, 6, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    };
    const auto expected = layout(plate), actual = layout(sample);
    int error = 0;
    for (int y = 0; y < actual.height(); ++y) {
        for (int x = 0; x < actual.width(); ++x) {
            const auto a = actual.pixelColor(x, y), b = expected.pixelColor(x, y);
            error += std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) +
                     std::abs(a.blue() - b.blue());
        }
    }
    check(error < 60 * 3 * 14, "Sample frame matches the intended film image after camera motion");
}

int orangePixels(const QImage& frame) {
    int count = 0;
    for (int y = 0; y < frame.height(); y += 3)
        for (int x = 0; x < frame.width(); x += 3) {
            auto c = frame.pixelColor(x, y);
            count += c.red() > 94 && c.red() > c.green() + 32 && c.red() > c.blue() + 40;
        }
    return count;
}
void checkBoards(const QString& output) {
    check(QDir().mkpath(output), "Storyboard checks directory");
    const auto source = QImage(":/films/noah-front.webp");
    check(!source.isNull() &&
              study("Character", "Front", "Noah", 1) ==
                  source.scaled(720, 720, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                      .convertToFormat(QImage::Format_RGB32),
          "The editor offers the actual production portrait, not a placeholder");
    const auto front = study("Character", "Front", "Noah", 1);
    const auto close = study("Character", "Closeup", "Noah", 1);
    const auto wide = study("Character", "Wide", "Noah", 1);
    check(front != close && front != wide && close != wide, "Optional framings use distinct samples");
    check(study("Character", "Front", "Fox", 1) != study("Character", "Front", "Noah", 1),
          "The fox reference stays in the winter scene");
    check(study("Character", "Profile", "Noah", 1) != study("Character", "Profile", "Noah", 2),
          "A second sample offers a real framing alternative");
    const QImage mallet(":/films/rain-mallet.webp");
    check(mallet.hasAlphaChannel() && qAlpha(mallet.pixel(1, 1)) == 0,
          "Mallet projects cleanly onto the nail plate");
    checkFrame(deck(Scene::Wide, .4), "rain-wide");
    checkFrame(deck(Scene::Follow, .4), "rain-follow");
    checkFrame(deck(Scene::Strike, .6), "rain-impact");
    for (const auto scene : {Scene::Wide, Scene::Follow, Scene::Strike}) {
        const auto early = deck(scene, .1);
        check(early.size() == QSize(1280, 720) && early != deck(scene, .75) &&
                  early == deck(scene, .1) && early != deck(scene, .1, 3),
              "Each shot has reproducible movement and alternate takes");
        check(deck(scene, 1.).save(output + "/shot-" + QString::number(int(scene)) + ".png"),
              "Inspect composited sample frame");
    }
    const auto a = titleBackground("Clouds", 1, .2);
    check(a.size() == QSize(1280, 720) && a == titleBackground("Clouds", 1, .2) &&
              a != titleBackground("New day", 1, .2) && a != titleBackground("Clouds", 1, .8),
          "Unillustrated cards get a distinct, animated backdrop");
    a.save(output + "/title.png");
    for (int index = 0; index < 3; ++index) {
        const auto start = winterScene(index, .02), middle = winterScene(index, .5),
                   end = winterScene(index, .98);
        check(start != middle && middle != end && middle == winterScene(index, .5),
              "Deterministic motion on all three angles");
        checkFrame(middle, QStringList{"snow-wide", "snow-close", "snow-tracks"}[index]);
        check(index < 2 ? orangePixels(middle) > 3500 : orangePixels(end) < 50,
              "Rust coat visible in the first shots, final shot holds on blue tracks");
        check(middle.save(output + "/angle-" + QString::number(index) + ".png"), "Save artwork check");
        if (index == 2)
            end.save(output + "/end.png");
    }
    for (auto view : {"Front", "Profile", "Back"}) {
        auto sheet = study("Character", view, "Noah", 1);
        check(sheet.save(output + "/character-" + view + ".png"), "Record the actual turnaround");
    }
    auto back = study("Character", "Back", "Noah", 1);
    auto sampleDark = [&](int left, int right) {
        int count = 0;
        for (int y = 423; y < 605; ++y)
            for (int x = left; x < right; ++x)
                count += qGray(back.pixel(x, y)) < 92;
        return count;
    };
    check(sampleDark(480, 700) > sampleDark(20, 240),
          "Back view carries the hammer in the same right hand");
    const auto deck = study("Set", "Wide", "Deck", 2);
    check(deck != study("Set", "Detail", "Deck", 2) && deck != study("Set", "Lighting", "Deck", 2),
          "A close detail and a lighting study show different aspects of the location");
    check(study("Prop", "Main", "Hammer", 2) != study("Prop", "Detail", "Hammer", 2),
          "A prop detail shows a different framing");
    auto subjects =
        templateSuggestion("assets", "A fox runs across the snow. Wind shakes a pine branch.");
    check(subjects.assets.first().name == "Fox" && subjects.assets.at(1).name.contains("Snow"),
          "Quick reference list draws the subject and setting from the supplied scene");

    QTemporaryDir temp;
    check(temp.isValid(), "Storyboard aspect ratio temp directory");
    auto project = aureon::Project::create(temp.filePath("Story.aureon"), "Story");
    aureon::media::Engine engine(temp.filePath("cache"));
    for (const auto& [ratio, expected] :
         QList<QPair<QString, QSize>>{{"9:16", {720, 1280}},
                                      {"1:1", {720, 720}},
                                      {"16:9", {1280, 720}}}) {
        check(titleBackground("Clouds", 1, .2, expected).size() == expected,
              "Title background matches requested aspect ratio");
        Book book;
        book.setAspectRatio(ratio);
        const auto shotId = book.saveShot({}, "Opening", "Storm over the pier.", 1);
        aureon::providers::Job job;
        job.id = fresh();
        job.request = aureon::providers::motion(book.shot(shotId), "local.story", 3, ratio);
        job.seal = aureon::providers::digest(job.request);
        const auto result = localResult({project->folder(), job}, engine, {});
        check(result.take.has_value(), "Storyboard rendered for " + ratio.toStdString());
        const auto movie = takePath(project->folder(), result.take->digest, result.take->suffix);
        const auto info = engine.inspect(movie);
        check(QSize(info.width, info.height) == expected,
              "local.story output dimensions match " + ratio.toStdString());
    }
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] { checkBoards(app.arguments().at(1)); });
}
