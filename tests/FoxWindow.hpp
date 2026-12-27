#pragma once
#include "Screen.hpp"
#include "ShotFixture.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Studio.hpp"
#include "apps/desktop/Window.hpp"
#include <QQmlApplicationEngine>
#include <QTemporaryDir>

// The editor window with one glitched shot in the cut, and services that answer on this computer.
namespace fox_test {
using namespace ui_test;
using aureon::desktop::Studio;
struct Fox {
    Studio& studio;
    aureon::desktop::Film& film;
    shot_test::Service& service;
    Screen ui;
    bool idle() const { return !studio.busy() && !film.working(); }
    void settle(const char* reason) const {
        waitFor([&] { return idle(); }, reason);
        check(studio.error().isEmpty(), studio.error().toStdString());
    }
    template <class Condition> void untilMade(Condition ready, const char* reason) const {
        waitFor([&] { return idle() && ready(); }, reason, making);
        check(studio.error().isEmpty(), studio.error().toStdString());
    }
    void open(const QString& footage) {
        ui.window->resize(1440, 900);
        waitFor([&] { return ui.window->isExposed(); }, "Expose the editor");
        ui.window->requestActivate();
        studio.createProject("Fox", studio.home());
        settle("Create a project");
        studio.reviewImport(QUrl::fromLocalFile(footage));
        settle("Read the footage");
        studio.acceptImport(true);
        waitFor([&] { return idle() && studio.selected(); }, "Place the shot");
        ui.click("closeAccounts");
        ui.click("roomEdit");
    }
    void connect() {
        film.setOnline(true);
        film.connectPlan("chatgpt");
        settle("Connect ChatGPT");
        film.saveConnection("fal", "Studio", {}, "test-key");
        settle("Connect fal");
        film.setBudget(5);
    }
    void type(const char* field, const QString& text) {
        ui.click(field);
        auto* window = ui.get(field)->window();
        QTest::keySequence(window, QKeySequence::SelectAll);
        for (const auto c : text)
            QTest::keyClick(window, c.toLatin1());
    }
    void resize(int width, int height) {
        ui.window->resize(width, height);
        QTest::qWait(120);
    }
};
template <class Exercise> int run(int argc, char** argv, const char* name, Exercise exercise) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName(name);
    return runTests([&] {
        QTemporaryDir temp;
        const auto args = app.arguments();
        check(temp.isValid() && QDir().mkpath(args.at(3)), "Test area");
        shot_test::Service service(temp.path(), args.at(2));
        const auto footage = shot_test::glitched(args.at(1), temp.path());
        Studio studio({args.at(1), temp.path() + "/Projects", temp.path() + "/Cache",
                       temp.path() + "/prefs.ini", service.runtime});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load the editor");
        Fox fox{studio, *studio.film(), service, {window, args.at(3)}};
        fox.open(footage);
        exercise(fox);
    });
}
} // namespace fox_test
