#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include <QDir>
#include <QMetaMethod>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QTemporaryDir>
#include <memory>
using namespace aureon::desktop;
using namespace ui_test;
// A panel made while the script engine was tidying memory could lose every function it declares,
// for as long as it stayed open. Open the editor again and again while script makes garbage.
namespace {
QStringList declared(const QObject* object) {
    QStringList names;
    for (auto* type = object->metaObject(); type; type = type->superClass())
        if (QByteArrayView(type->className()).contains("_QML"))
            for (int at = type->methodOffset(); at < type->methodCount(); ++at)
                if (type->method(at).methodType() == QMetaMethod::Slot)
                    names.append(QString::fromUtf8(type->method(at).name()));
    names.removeDuplicates();
    return names;
}
std::unique_ptr<QObject> watcher(QQmlEngine& engine) {
    QQmlComponent component(&engine);
    component.setData(R"(import QtQml
        QtObject {
            property var bag: []
            function churn() {
                for (let i = 0; i < 20000; ++i) bag.push({at: i, pair: [i, i]});
                if (bag.length > 100000) bag = [];
            }
            function missing(object, names) { return names.filter(name => typeof object[name] !== "function") }
        })",
                      QUrl("watcher.qml"));
    return std::unique_ptr<QObject>(component.create());
}
void exercise(Studio& studio, QQuickWindow* window, QObject* watch) {
    int checked = 0;
    QStringList lost;
    for (int round = 0; round < 6; ++round) {
        studio.trySample();
        for (int step = 0; step < 40 || !studio.ready(); ++step) {
            QMetaObject::invokeMethod(watch, "churn");
            QTest::qWait(10);
            check(step < 3000, "Open the sample");
        }
        const auto objects = window->findChildren<QObject*>();
        for (auto* object : objects)
            if (const auto names = declared(object); !names.isEmpty()) {
                QVariant result;
                QMetaObject::invokeMethod(watch, "missing", Q_RETURN_ARG(QVariant, result),
                                          Q_ARG(QVariant, QVariant::fromValue(object)),
                                          Q_ARG(QVariant, names));
                checked += int(names.size());
                for (const auto& name : result.toStringList())
                    lost.append(QString::fromUtf8(object->metaObject()->className()) + "." + name);
            }
        studio.closeProject();
        waitFor([&] { return !studio.ready() && !studio.busy(); }, "Close the sample");
    }
    std::printf("Checked %d functions, %d lost\n", checked, int(lost.size()));
    check(checked > 1000, "Find the functions panels declare");
    check(lost.isEmpty(), "Panels keep their functions: " + lost.join(", ").left(400).toStdString());
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("PanelScripts");
    return runTests([&] {
        QTemporaryDir temp;
        check(temp.isValid(), "Test folder");
        Studio studio({app.arguments().at(1), temp.filePath("Movies"), temp.filePath("cache"),
                       temp.filePath("prefs.ini")});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        const auto watch = watcher(engine);
        check(window && watch, "Launch the workspace");
        exercise(studio, window, watch.get());
    });
}
