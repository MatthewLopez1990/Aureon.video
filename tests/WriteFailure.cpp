#include "Checks.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include "storage/Sqlite.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QTest>
using namespace aureon;
using namespace aureon::desktop;
namespace {
void ready(Studio& editor) {
    check(QTest::qWaitFor([&] { return !editor.busy() && !editor.film()->working(); }, 10000),
          "Controller settled");
    check(editor.error().isEmpty(), editor.error().toStdString());
}
void exercise() {
    QTemporaryDir temp;
    Studio app({{}, temp.filePath("Movies"), temp.filePath("Cache"), temp.filePath("State.ini")});
    app.createProject("Write check", app.home());
    ready(app);
    auto folder = app.folder();
    auto db = folder.toLocalFile() + "/project.sqlite";
    {
        sql::Database test(db, SQLITE_OPEN_READWRITE);
        test.exec(R"sql(CREATE TRIGGER simulate_full_drive BEFORE UPDATE ON documents
          WHEN NEW.key='operations' AND instr(NEW.body,'"phase":5')>0
          BEGIN SELECT RAISE(ABORT,'simulated storage failure'); END)sql");
    }
    auto& film = *app.film();
    film.planSound("Wind", "A wind cue", 1, "local.sound", 92);
    film.approveReview();
    check(QTest::qWaitFor([&] { return !app.error().isEmpty(); }, 10000),
          "Surface the failed last write");
    check(app.error().contains("simulated storage failure") && !film.working() && !app.busy(),
          "Recover from failed completion without a permanently busy workspace");
    check(film.takes().isEmpty() && app.revision() == 0, "No half-registered result");
    app.clearError();
    app.closeProject();
    ready(app);
    {
        sql::Database test(db, SQLITE_OPEN_READWRITE);
        test.exec("DROP TRIGGER simulate_full_drive");
    }
    app.openProject(folder);
    ready(app);
    auto row = film.jobs().first().toMap();
    check(row["canResume"].toBool() && film.takes().isEmpty(), "Reconcile the last committed job");
    film.resumeJob(row["id"].toString());
    ready(app);
    check(film.takes().size() == 1 && film.jobs().size() == 1,
          "Single result after retrying a local operation");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests(exercise);
}
