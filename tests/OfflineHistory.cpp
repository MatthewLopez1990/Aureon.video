#include "Checks.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>
using namespace aureon;
using namespace aureon::desktop;
using namespace aureon::providers;
namespace {
void wait(Studio& editor) {
    check(QTest::qWaitFor([&] { return !editor.busy() && !editor.exporting(); }, 16000),
          "Wait for editor");
    check(editor.error().isEmpty(), editor.error().toStdString());
}
void exercise(const QString& sample) {
    QTemporaryDir tmp;
    auto runtime = std::make_shared<Runtime>();
    std::atomic_int calls = 0;
    runtime->wire = [&](const Packet&, const media::Work&) {
        ++calls;
        return Reply{0, {}, 0};
    };
    Paths paths{sample, tmp.filePath("Movies"), tmp.filePath("cache"), tmp.filePath("preferences.ini"),
                runtime};
    Studio editor(paths);
    editor.trySample();
    wait(editor);
    auto path = editor.folder();
    editor.closeProject();
    wait(editor);
    Request request;
    request.route = "fal.kling";
    request.account = "Studio";
    request.binding = QString(64, '2');
    request.prompt = "A ferry crosses the water.";
    request.title = "Harbor";
    request.seconds = 4;
    QString id;
    {
        auto p = Project::open(path.toLocalFile());
        Jobs ledger;
        id = ledger.approve(request, digest(request), -1);
        ledger.begin(id);
        ledger.acknowledge(id, "saved-id");
        auto& record = ledger.get(id);
        check(record.terms["unit"] == "second" && record.terms["currency"] == "USD" &&
                  record.terms["endpoint"] == route("fal.kling").endpoint &&
                  !record.terms["asOf"].toString().isEmpty(),
              "Persist the reviewed route and price basis");
        record.estimate = 155000;
        record.seal = approvalDigest(record.request, record.terms, record.estimate);
        ledger.store(*p);
        auto history = Jobs::open(*p);
        check(!history.at(id).available && history.at(id).estimate == 155000 &&
                  history.exposure().reserved == 155000,
              "Preserve old price and reserve it without re-submission");
        auto& past = history.get(id);
        past.request.route = "fal.discontinued";
        past.terms["endpoint"] = "historical/endpoint";
        past.seal = approvalDigest(past.request, past.terms, past.estimate);
        history.store(*p);
        auto retired = Jobs::open(*p);
        check(!retired.at(id).available && retired.at(id).remote == "saved-id",
              "Retired route keeps the original receipt");
        rejects([&] { retired.resume(id); }, "unavailable");
        rejects([&] { retired.requestCancel(id); }, "unavailable");
    }
    editor.openProject(path);
    wait(editor);
    auto& film = *editor.film();
    auto archived = film.jobs().first().toMap();
    const auto advice = archived["issue"].toString();
    check(editor.ready() && archived["remote"] == "saved-id" && archived["cost"] == 155000 &&
              advice.contains("model or price changed") && advice.contains("history") &&
              !archived["canResume"].toBool() && !archived["canCancel"].toBool(),
          "A retired route retains its receipt, original price and provider history guidance");
    film.resumeJob(id);
    check(!editor.error().isEmpty() && !film.working() && calls == 0, "No replay of archived requests");
    editor.clearError();
    editor.trim(0, 192, editor.revision());
    wait(editor);
    editor.exportMovie(QUrl::fromLocalFile(tmp.filePath("offline.mp4")));
    wait(editor);
    check(!editor.lastExport().isEmpty() && calls == 0,
          "Retired provider does not block editing or local export");
    editor.closeProject();
    wait(editor);
    {
        auto p = Project::open(path.toLocalFile());
        auto doc = p->document("operations");
        doc.body = "[{}]";
        p->put({doc});
    }
    editor.openProject(path);
    wait(editor);
    check(editor.ready() && !film.historyIssue().isEmpty(),
          "Damaged job metadata is isolated from the local editing graph");
    film.planSound("Wind", "Wind", 2, "local.sound", 1);
    check(!editor.error().isEmpty() && film.review().isEmpty() && calls == 0,
          "Never overwrite a damaged ledger or lose its cost guard");
    editor.clearError();
    editor.closeProject();
    wait(editor);
    auto p = Project::open(path.toLocalFile());
    check(p->document("operations").body == "[{}]", "Damaged history preserved for recovery");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] { exercise(app.arguments().at(1)); });
}
