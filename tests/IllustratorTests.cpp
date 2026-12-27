#include "Checks.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include "creative/Artwork.hpp"
#include "creative/Illustration.hpp"
#include "media/Codec.hpp"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

using namespace aureon;
using namespace aureon::desktop;
using namespace aureon::creative;
namespace {
void ready(Studio& app) {
    check(QTest::qWaitFor([&] { return !app.busy(); }, 10000), "Project ready");
    check(app.error().isEmpty(), app.error().toStdString());
}
void exercise(const QString& sample) {
    QTemporaryDir temp;
    Studio app({sample, temp.filePath("Movies"), temp.filePath("cache"), temp.filePath("test.ini")});
    auto& film = *app.film();
    app.example();
    ready(app);
    const auto asset = film.assets().first().toMap();
    const auto id = asset["id"].toString();
    film.planImage(id, "Profile", "local.playground");
    auto request = film.review();
    check(!request["remote"].toBool() && request["price"] == "Free" &&
              request["references"].toList().size() == 1 &&
              request["references"].toList().first().toMap()["view"] == "Front",
          "Review the exact approved front image with an optional on-device system editor");
    check(!film.working() && !film.online() && film.jobs().isEmpty(),
          "No startup or pre-approval generation");
    film.discardReview();
    auto board = Project::open(app.folder().toLocalFile());
    auto book = Book::open(*board);
    const auto& ref = *book.asset(id).latest("Front");
    auto encoded = illustrationInput(board->folder(), "Turn to the right",
                                     {{id, ref.id, ref.view, ref.digest}}, {});
    check(!encoded.contains(temp.path().toUtf8()) && encoded.size() < 8000000,
          "Only the prepared image and text cross the helper boundary");
    QProcess helper;
    helper.start(QCoreApplication::applicationDirPath() + "/IllustrationContract", QStringList{});
    check(helper.waitForStarted(), "Illustration helper built");
    helper.write(encoded);
    helper.closeWriteChannel();
    check(helper.waitForFinished(16000) && helper.exitCode() == 0,
          "Apple controller and selected image contract");
    auto result = decodeIllustration(helper.readAllStandardOutput());
    check(!result.isNull() && result.width() == 720,
          "User-approved selection returned in a bounded PNG");
    rejects([&] { decodeIllustration("invalid"); }, "image");
    rejects(
        [&] {
            illustrationInput(board->folder(), "A concept", {{id, ref.id, ref.view, QString(64, '0')}},
                              {});
        },
        "missing");
    film.planImage(id, "Front", "local.playground");
    check(film.review()["references"].toList().isEmpty(),
          "No unexpected reference when creating the first view");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] { exercise(app.arguments().at(1)); });
}
