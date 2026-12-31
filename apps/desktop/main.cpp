#include "Film.hpp"
#include "Updates.hpp"
#include "Window.hpp"
#include <QDir>
#include <QGuiApplication>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QThreadPool>
#include <QTimer>
#ifdef Q_OS_MACOS
#include <QQuickStyle>
#include <QStorageInfo>
#include <QTextStream>
#endif
#ifdef AUREON_ENABLE_PROBES
#include "tests/BundleProbe.hpp"
#include <QTemporaryDir>
#endif

using namespace aureon::desktop;
namespace {
// What the editor leaves for the moment after its windows are gone.
struct Closing {
    bool restart = false;
    QString project;
    std::shared_ptr<void> speed;
};
// Get new versions while the editor is open. The switch itself waits until it has closed.
void keepUpdated(QQmlApplicationEngine& engine, const SelfUpdate& update) {
    auto* updates = engine.singletonInstance<Updates*>("Aureon", "Updates");
    if (!updates)
        return;
    QTimer::singleShot(5000, updates, [updates, update] {
        QThreadPool::globalInstance()->start([updates = QPointer<Updates>(updates), update] {
            // A copy built on this computer has nothing to do with published versions.
            if (!update.supported())
                return;
            if (const auto claim = update.claim())
                update.clean();
            QMetaObject::invokeMethod(qApp, [updates] {
                if (updates)
                    updates->begin();
            });
        });
    });
}
} // namespace
#ifdef Q_OS_MACOS
namespace aureon::desktop {
void installMacWindowChrome(QQuickWindow* window, bool unifiedToolbar);
}
namespace {
QUrl installerDisk() {
    const QDir disk(QDir(QCoreApplication::applicationDirPath() + "/../../..").canonicalPath());
    const QStorageInfo volume(disk);
    if (!volume.isValid() || !volume.isReadOnly() || volume.rootPath() != disk.path())
        return {};
    const QFileInfo shortcut(disk.filePath("Applications"));
    if (!shortcut.isSymbolicLink() || shortcut.symLinkTarget() != "/Applications")
        return {};
    return QUrl::fromLocalFile(disk.path());
}

int showInstaller(QGuiApplication& app, const QUrl& disk, bool verify) {
    QQuickStyle::setStyle("Basic");
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"disk", disk}});
    engine.loadFromModule("Aureon", "InstallGuide");
    if (engine.rootObjects().isEmpty())
        return 1;
    auto* installerWindow = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    installMacWindowChrome(installerWindow, false);
#ifdef AUREON_ENABLE_PROBES
    if (verify)
        aureon::test::verifyInstaller(*installerWindow);
#else
    Q_UNUSED(verify);
#endif
    return app.exec();
}
} // namespace
#endif

static int openEditor(QGuiApplication& app, const std::optional<SelfUpdate>& update, Closing& closing);

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName("Aureon.video");
    QCoreApplication::setOrganizationDomain("aureon.video");
    QCoreApplication::setApplicationName("Aureon.video");
    QCoreApplication::setApplicationVersion(AUREON_VERSION);
    QGuiApplication::setApplicationDisplayName("Aureon.video beta");
    const auto args = app.arguments();
#ifdef AUREON_MANUAL_MEDIA_CHECK
    if (args.size() == 3 && args[1] == "--verify-connected-media") {
        extern int runConnectedMedia(const QString&);
        return runConnectedMedia(args.at(2));
    }
#endif
#ifdef AUREON_ENABLE_PROBES
    if (args.size() == 2 && args[1] == "--verify-score")
        return aureon::test::verifyScore();
    if (args.size() == 2 && args[1] == "--verify-voice")
        return aureon::test::verifyVoice();
    if (args.size() == 2 && args[1] == "--verify-music")
        return aureon::test::verifyMusic();
#endif
#ifdef Q_OS_MACOS
    const QUrl disk = installerDisk();
#ifdef AUREON_ENABLE_PROBES
    if (args.size() == 2 && args[1] == "--verify-install-animation")
        return showInstaller(app, QUrl::fromLocalFile(QDir::tempPath()), true);
    if (args.size() == 2 && args[1] == "--verify-install-state") {
        if (!disk.isEmpty())
            return showInstaller(app, disk, true);
        QTextStream(stdout) << "INSTALLED_COPY" << Qt::endl;
        return 0;
    }
#endif
    if (!disk.isEmpty())
        return showInstaller(app, disk, false);
#endif
    // Checks and recovery commands always run the version they were given.
    const bool everyday = args.size() < 2 || !args[1].startsWith('-');
    const auto update = everyday ? SelfUpdate::forThisApp() : std::nullopt;
    // A version can still be waiting when the last session ended without quitting.
    if (update && update->install()) {
        update->reopen(args.value(1));
        return 0;
    }
    Closing closing;
    const int code = openEditor(app, update, closing);
    if (update) {
        update->install();
        if (closing.restart)
            update->reopen(closing.project);
    }
    return code;
}

static int openEditor(QGuiApplication& app, const std::optional<SelfUpdate>& update, Closing& closing) {
    const auto args = app.arguments();
    auto relative = QStringLiteral("/fixtures/Golden Hour.mov");
#ifdef Q_OS_MACOS
    relative.prepend("/../Resources");
#endif
    Paths paths{QDir::cleanPath(app.applicationDirPath() + relative),
                QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + "/Aureon",
                QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/Previews",
                QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/studio.ini"};
#ifdef AUREON_ENABLE_PROBES
    std::unique_ptr<QTemporaryDir> scratch;
    const bool checkSample = args.size() == 2 && args[1] == "--verify-sample";
    const bool checkExample = args.size() == 2 && args[1] == "--verify-example";
    const bool checkConnections = args.size() == 2 && args[1] == "--verify-connections";
    const bool freshProfile = args.size() == 2 && args[1] == "--measure-fresh";
    const bool idle = args.size() == 2 && args[1] == "--measure-idle";
    if (checkSample || freshProfile || checkExample || checkConnections || idle) {
        scratch = std::make_unique<QTemporaryDir>();
        if (!scratch->isValid())
            return 1;
        paths = {paths.sample, scratch->filePath("Movies"), scratch->filePath("Cache"),
                 scratch->filePath("local.ini")};
        QStandardPaths::setTestModeEnabled(true);
    }
#endif
    Studio studio(paths);
    QQmlApplicationEngine engine;
    auto* window = openWindow(engine, studio);
    if (!window)
        return 1;
#ifdef AUREON_ENABLE_PROBES
    if (freshProfile || (args.size() == 2 && args[1] == "--measure-startup"))
        aureon::test::measureStartup(*window);
    if (checkConnections)
        aureon::test::verifyConnections(*window, studio);
    if (checkSample)
        aureon::test::verifySample(studio);
    if (checkExample)
        aureon::test::verifyExample(studio);
    if (idle)
        aureon::test::measureIdle(*window);
#endif
    if (args.size() == 4 && args[1] == "--resume-video") {
        const auto path = QFileInfo(args[2]).canonicalFilePath();
        if (path.isEmpty() || !path.endsWith(".aureon") || args[3].isEmpty())
            return 2;
        QObject::connect(
            &studio, &Studio::changed, &studio,
            [&studio, path, receipt = args[3]] {
                if (studio.editing() &&
                    QFileInfo(studio.folder().toLocalFile()).canonicalFilePath() == path)
                    studio.film()->resumeVideoReceipt(receipt);
            },
            Qt::SingleShotConnection);
        studio.openProject(QUrl::fromLocalFile(path));
    }
    if (args.size() == 2 && !args[1].startsWith('-'))
        studio.drop(QUrl::fromLocalFile(QFileInfo(args[1]).absoluteFilePath()));
    if (update)
        keepUpdated(engine, *update);
    const int code = app.exec();
    closing.speed = fullSpeed("Closing");
    if (auto* updates = engine.singletonInstance<Updates*>("Aureon", "Updates"))
        closing.restart = updates->restarting();
    closing.project = studio.folder().toLocalFile();
    return code;
}
