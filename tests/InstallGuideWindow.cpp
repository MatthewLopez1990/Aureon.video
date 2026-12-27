#include "Screen.hpp"
#include <QDesktopServices>
#include <QDir>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QTemporaryDir>

using namespace ui_test;
class FolderReceiver : public QObject {
    Q_OBJECT
  public:
    QUrl received;
  public slots:
    void visit(const QUrl& disk) { received = disk; }
};

namespace {
QQuickItem* pauseButton(QQuickItem* parent) {
    if (parent->property("text").toString() == "Pause animation")
        return parent;
    for (auto* item : parent->childItems())
        if (auto* result = pauseButton(item))
            return result;
    return nullptr;
}

void checkGuide(Screen ui, const QUrl& expected) {
    auto* movie = ui.get("installAnimation");
    auto* pause = pauseButton(ui.window->contentItem());
    check(pause, "Guide has a visible way to pause animation");
    waitFor([&] { return movie->property("currentFrame").toInt() > 1; }, "Animation started");
    auto toggle = [&] {
        QTest::mouseClick(ui.window, Qt::LeftButton, Qt::NoModifier,
                          pause->mapToScene(pause->boundingRect().center()).toPoint());
    };
    toggle();
    waitFor([&] { return movie->property("paused").toBool(); }, "Pause tutorial");
    const auto frame = movie->property("currentFrame");
    ui.capture("guide");
    check(movie->property("currentFrame") == frame, "Frame holds on pause");
    toggle();
    waitFor([&] { return movie->property("currentFrame") != frame; }, "Resume tutorial");
    ui.window->resize(ui.window->minimumSize());
    ui.capture("compact");
    FolderReceiver receiver;
    QDesktopServices::setUrlHandler("file", &receiver, "visit");
    ui.click("showDisk");
    QDesktopServices::unsetUrlHandler("file");
    check(receiver.received == expected && !ui.window->isVisible(),
          "Show disk returns to the original Finder volume and closes the guide");
}
} // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle("Basic");
    return runTests([&] {
        const auto output = app.arguments().at(1);
        check(QDir().mkpath(output), "Create guide capture directory");
        QTemporaryDir temp;
        check(temp.isValid(), "Use an isolated sample volume");
        const QUrl disk = QUrl::fromLocalFile(temp.filePath("Aureon.video 1"));
        QQmlApplicationEngine engine;
        engine.setInitialProperties({{"disk", disk}});
        engine.loadFromModule("Aureon", "InstallGuide");
        check(!engine.rootObjects().empty(), "Install guide loads");
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().front());
        check(window, "Guide window is available");
        waitFor([&] { return window->isExposed(); }, "Show tutorial");
        checkGuide({window, output}, disk);
    });
}

#include "InstallGuideWindow.moc"
