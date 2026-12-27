// Operate on a disposable copy and a new movie path, retaining the supplied project for review.
#include "Checks.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include "media/Codec.hpp"
#include <QCoreApplication>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QTest>
#include <QTextStream>
using namespace aureon;
using namespace aureon::desktop;
namespace {
void wait(Studio& editor) {
    check(QTest::qWaitFor([&] { return !editor.busy() && !editor.exporting(); }, 150000),
          "Operation finished");
    check(editor.error().isEmpty(), editor.error().toStdString());
}
void checkCopy(const QStringList& args) {
    check(args.size() == 4, "Pass a temporary project copy, expected frame count and a fresh .mp4 path");
    const auto count = args[2].toInt();
    check(count == 192 || count == 288, "Expected project timing");
    QTemporaryDir scratch;
    auto runtime = std::make_shared<providers::Runtime>();
    std::atomic_int calls = 0;
    runtime->wire = [&](const providers::Packet&, const media::Work&) {
        ++calls;
        return providers::Reply{};
    };
    Studio editor({{},
                   scratch.filePath("Movies"),
                   scratch.filePath("Cache"),
                   scratch.filePath("Prefs.ini"),
                   runtime});
    auto path = QUrl::fromLocalFile(QFileInfo(args[1]).absoluteFilePath());
    editor.openProject(path);
    wait(editor);
    check(editor.ready() && !editor.readOnly() && editor.duration() == count &&
              !editor.film()->online() && editor.hasAudio(),
          "Open the complete moved project offline");
    const auto selected = editor.selectedId();
    auto before = editor.revision();
    if (count == 288) {
        check(editor.film()->shots().size() == 3 && editor.clipCount() == 6,
              "Complete production board");
        if (editor.title() == "First Snow") {
            check(editor.film()->jobs().size() == 3 && editor.film()->historyIssue().isEmpty(),
                  "Job snapshots travel without requiring a provider");
        }
    }
    for (int n : {0, 65, count - 1}) {
        editor.player()->seek(n);
        check(QTest::qWaitFor([&] { return editor.player()->presented() == n; }, 8000),
              "Preview a frame after moving");
    }
    editor.markAt(48);
    wait(editor);
    editor.undo();
    wait(editor);
    check(editor.duration() == count && editor.revision() == before + 2 &&
              editor.selectedId() == selected,
          "The copy remains editable");
    editor.save();
    wait(editor);
    editor.closeProject();
    wait(editor);
    editor.openProject(path);
    wait(editor);
    check(editor.ready() && editor.revision() == before + 2, "Reopen after explicit save");
    auto movie = QUrl::fromLocalFile(QFileInfo(args[3]).absoluteFilePath());
    editor.exportMovie(movie);
    wait(editor);
    const auto receipt = editor.lastExport();
    check(receipt["movie"].toUrl() == movie && receipt["frames"].toInt() == count &&
              receipt["samples"].toLongLong() == 2000LL * count && !calls,
          "Export the moved movie without a network request");
    QTextStream(stdout) << editor.title() << "  revision " << before << " -> " << editor.revision()
                        << "  frames " << count << "  samples " << receipt["samples"].toLongLong()
                        << "  external calls " << calls.load() << Qt::endl;
    editor.closeProject();
    wait(editor);
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] { checkCopy(app.arguments()); });
}
