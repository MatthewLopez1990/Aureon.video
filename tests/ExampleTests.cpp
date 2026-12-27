#include "Checks.hpp"
#include "creative/Example.hpp"
#include "media/Composition.hpp"
#include <QCoreApplication>
#include <QProcess>
#include <QTemporaryDir>
#include <QtEndian>
using namespace aureon;
namespace {
void demo(const QString& root) {
    QTemporaryDir temp;
    auto project = Project::create(temp.path() + "/Rain.aureon", "Before the Rain");
    media::Engine engine(temp.path() + "/preview");
    auto view = creative::insertExample(*project, engine, root, {});
    const auto& seq = view.sequence;
    check(seq.length() == 288 && seq.rate == Rate(24, 1) && seq.clips.size() == 6,
          "12 seconds, picture plus individual sounds");
    check(seq.at(0, 95)->label == "Wide" && seq.at(0, 96)->label == "Follow" &&
              seq.at(0, 215)->label == "Follow" && seq.at(0, 216)->label == "Strike",
          "Exact cuts 96 and 216");
    check(seq.get("steps").sound->at == 84 && seq.get("steps").sound->end() == 228 &&
              seq.get("hit").sound->at == 240,
          "12-frame pre-roll, 12-frame tail and impact");
    media::PreviewMap previews;
    for (const auto& [id, f] : view.library)
        previews[id] = engine.open(project->folder(), f);
    media::Timeline cut{project->folder(), seq, view.library};
    const auto preview = compose(cut, previews);
    check(preview->pcm.size() == 576000 * 4 &&
              qAbs(qFromLittleEndian<qint16>(preview->pcm.constData() + 240 * 2000 * 4)) > 12500,
          "Hit is exactly at 10 seconds");
    for (int at : {0, 96, 216, 240}) {
        const auto image = preview->frame(at);
        check(!image.isNull() && image != preview->frame(at + 14), "Animated scene");
    }
    auto result = engine.renderCut(cut, temp.path() + "/film.mp4");
    check(result.frames == 288 && result.samples == 576000, "Program rendered from originals");
    auto output = engine.ingest(project->folder(), result.destination, Origin::Link);
    for (int at : {1, 95, 96, 214, 216, 239, 240, 280}) {
        auto expected = preview->frame(at), actual = output.preview->frame(at);
        double error = 0;
        int n = 0;
        for (int y = 6; y < 720; y += 24)
            for (int x = 6; x < 1280; x += 24) {
                error += qAbs(qGray(expected.pixel(x, y)) - qGray(actual.pixel(x, y)));
                n++;
            }
        check(error / n < 6, "Picture matches preview at each cut and impact");
    }
    auto empty = project->dispatch(view.command(Undo{}));
    check(empty.sequence.clips.empty() && empty.library.size() == 6,
          "Undo demo in one command without throwing away media");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] { demo(app.arguments().at(1)); });
}
