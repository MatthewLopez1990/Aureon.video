#include "Checks.hpp"
#include "creative/Assistant.hpp"
#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>
#include <QTextStream>
using namespace aureon;
using namespace aureon::creative;
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const auto helper = app.applicationDirPath() + "/LocalWriter";
    if (!QFileInfo::exists(helper) || QProcess::execute(helper, {"--available"}) == 77)
        return 77;
    return runTests([] {
        auto result = appleSuggestion(
            "shots", "A fox discovers its first snowfall and leaves a trail through a pine clearing.",
            {});
        check(result.shots.size() == 3, "Apple generated and validated three shots");
        for (auto& shot : result.shots)
            QTextStream(stdout) << shot.title << " • " << shot.seconds << " s" << Qt::endl;
        const Source movie{"movie", Rate(), 480, true};
        const EditCut cut{
            applyEdits(Sequence("cut"), Edits{Place{clipFrom("a", movie, {0, 96})},
                                              Place{clipFrom("b", movie, {96, 192}, 96)}})};
        const auto edit =
            appleSuggestion("edit", describeCut(cut, "Trim half a second from the end of clip 2."), {});
        for (const auto& step : edit.steps)
            QTextStream(stdout) << step.op << " clip " << step.clip << " value " << step.value
                                << Qt::endl;
        check(!edit.steps.isEmpty() && edit.steps.first().op == "trim_end" &&
                  edit.steps.first().clip == 2 && edit.steps.first().value == .5,
              "Apple’s model turns a plain request into an edit step");
    });
}
