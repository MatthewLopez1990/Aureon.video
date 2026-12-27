#include "Window.hpp"
#include "media/StripCache.hpp"
#include "ui/Types.hpp"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlExtensionPlugin>
#include <QQuickImageProvider>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStyleHints>
Q_IMPORT_QML_PLUGIN(AureonPlugin)

namespace aureon::desktop {
namespace {
class ProjectPosters final : public QQuickImageProvider {
  public:
    explicit ProjectPosters(const QString& cache)
        : QQuickImageProvider(Image, ForceAsynchronousImageLoading), root(cache) {}

    QImage requestImage(const QString& id, QSize* size, const QSize&) override {
        bool valid = false;
        const auto key = id.section('#', 0, 0);
        const auto at = key.mid(65).toInt(&valid);
        QImage tile;
        if (valid && key.size() > 65 && key.at(64) == '/')
            tile = media::cachedTile(root, key.left(64), at);
        // A cleared cache is a normal state. Reveal the placeholder under the image.
        if (tile.isNull()) {
            tile = QImage(1, 1, QImage::Format_ARGB32);
            tile.fill(Qt::transparent);
        }
        if (size)
            *size = tile.size();
        return tile;
    }

  private:
    const QString root;
};
// Qt 6.8 and later tidy script memory in small steps between frames. A panel made during those steps
// can lose its functions for as long as it stays open, so finish each pass at once. An engine reads
// this when it is made, which is always after the application.
void tidyAtOnce() {
    if (!qEnvironmentVariableIsSet("QV4_GC_TIMELIMIT"))
        qputenv("QV4_GC_TIMELIMIT", "0");
}
Q_COREAPP_STARTUP_FUNCTION(tidyAtOnce)
} // namespace
#ifdef Q_OS_MACOS
void installMacMenu(QQuickWindow* window);
#endif
QQuickWindow* openWindow(QQmlApplicationEngine& engine, Studio& studio, Dictation* speech) {
    if (QQuickStyle::name() != "Basic")
        QQuickStyle::setStyle("Basic");
    QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
    StudioSingleton::instance = &studio;
    DictationSingleton::instance = speech ? speech : new Dictation(systemSpeech(), &engine);
    engine.addImageProvider("recent", new ProjectPosters(studio.previewDirectory()));
    engine.loadFromModule("Aureon", "Main");
    if (engine.rootObjects().isEmpty())
        return nullptr;
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
#ifdef Q_OS_MACOS
    installMacMenu(window);
#endif
    return window;
}
} // namespace aureon::desktop
