#include "BundleProbe.hpp"
#include "Players.hpp"
#include "apps/desktop/Film.hpp"
#include "creative/LocalProvider.hpp"
#include "media/Codec.hpp"
#include "media/Music.hpp"
#include "media/Orchestra.hpp"
#include "media/Sound.hpp"
#include "media/Voice.hpp"
#ifdef __APPLE__
#include <mach/mach.h>
#endif
#include <QBuffer>
#include <QCoreApplication>
#include <QFileInfo>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>

namespace aureon::test {
using desktop::Studio;
using desktop::Transport;
namespace {
void finish(const QString& result, int exitCode = 0) {
    QTextStream(stdout) << result << Qt::endl;
    QCoreApplication::exit(exitCode);
}
QQuickItem* visibleControl(QQuickItem* item, const QString& name) {
    if (!item->isVisible() || !item->isEnabled())
        return nullptr;
    if (item->objectName() == name)
        return item;
    for (auto* child : item->childItems())
        if (auto* found = visibleControl(child, name))
            return found;
    return nullptr;
}
bool clickControl(QQuickItem* root, const QString& name) {
    auto* button = visibleControl(root, name);
    return button && QMetaObject::invokeMethod(button, "click");
}
void verifyPanelControls(QQuickItem* root) {
    auto* menu = visibleControl(root, "panelsButton");
    if (!menu || menu->property("text") != "Window" || !clickControl(root, "colorButton") ||
        !visibleControl(root, "detachColor") || !clickControl(root, "detachTimeline"))
        return finish("Missing Window, color or detach controls", 2);
    QTimer::singleShot(250, root, [root] {
        auto* floating = root->window()->findChild<QQuickWindow*>("floating-timeline");
        if (!floating || !floating->isVisible() ||
            !clickControl(floating->contentItem(), "dock-timeline") ||
            !visibleControl(root, "detachTimeline"))
            return finish("Timeline did not detach and reattach", 2);
        finish("PANELS_OK");
    });
}
} // namespace

int verifyScore() {
    QTextStream out(stdout);
    try {
        for (const auto& player : media::instruments()) {
            const double pitch = (player.low + player.high) / 2;
            const auto note = media::perform({{player.id, {{0, 1, pitch, .6}}}}, 2, .3);
            if (note.size() != 2 * sampleRate * 4 || !(media::integratedLoudness(note, 0, note.size() / 4) > -50)) {
                out << "Silent instrument " << player.id << Qt::endl;
                return 2;
            }
        }
    } catch (const std::exception& e) {
        out << e.what() << Qt::endl;
        return 2;
    }
    out << "SCORE_OK" << Qt::endl;
    return 0;
}
int verifyVoice() {
    QTextStream out(stdout);
    try {
        QTemporaryDir dir;
        const auto path = dir.filePath("line.wav");
        creative::speakLine(path, "The harbor sleeps under a blanket of fog, and nobody hears the bell.", {});
        QFile file(path);
        media::ensure(file.open(QIODevice::ReadOnly), "No line was spoken.");
        const auto wave = file.readAll();
        QByteArray line;
        for (auto i = wave.indexOf("data") + 8; i + 1 < wave.size(); i += 2)
            line += wave.mid(i, 2).repeated(2);
        const auto length = line.size() / 4;
        const auto scene = mixed(wind(double(length) / sampleRate, .004), line, 0);
        const auto voice = media::liftVoice(scene, {});
        const auto loud = [&](const QByteArray& pcm) { return media::integratedLoudness(pcm, 0, length); };
        const double kept = loud(voice) - loud(line), left = loud(media::withoutVoice(scene, voice, {{0, length}})) - loud(line);
        if (std::abs(kept) > 3 || left > -15) {
            out << "The voice kept " << kept << " dB and left " << left << " dB behind" << Qt::endl;
            return 2;
        }
    } catch (const std::exception& e) {
        out << e.what() << Qt::endl;
        return 2;
    }
    out << "VOICE_OK" << Qt::endl;
    return 0;
}
// The model inside the app takes a tune out of a windy field and leaves the wind.
int verifyMusic() {
    QTextStream out(stdout);
    try {
        const auto field = wind(5, .03), song = tune(5), scene = mixed(field, song);
        const auto left = media::withoutMusic(scene, media::liftMusic(scene, {}));
        const double music = gone(song, left), place = levelOf(left, sampleRate, 4 * sampleRate) - levelOf(field, sampleRate, 4 * sampleRate);
        if (music < 12 || std::abs(place) > 2) {
            out << "The tune is " << music << " dB quieter and the field changed by " << place << " dB" << Qt::endl;
            return 2;
        }
    } catch (const std::exception& e) {
        out << e.what() << Qt::endl;
        return 2;
    }
    out << "MUSIC_OK" << Qt::endl;
    return 0;
}
void verifyConnections(QQuickWindow& window, Studio& studio) {
    // Exercise the actual bundled QML with an isolated project. Never start a provider.
    auto* root = window.contentItem();
    QObject::connect(&studio, &Studio::projectCreated, &window, [root, &studio] {
        QTimer::singleShot(0, &studio, [root, &studio] {
            const auto click = [root](const QString& name) { return clickControl(root, name); };
            const auto& film = *studio.film();
            const auto services = film.videoProviders();
            if (services.size() < 7 || !visibleControl(root, "skipSetup"))
                return finish("Missing setup guide", 2);
            for (const auto& item : services)
                if (!visibleControl(root, "service-" + item.toMap()["id"].toString()))
                    return finish("Missing video connection", 2);
            if (!click("step1") || !visibleControl(root, "plan-chatgpt") ||
                !visibleControl(root, "plan-claude") || !visibleControl(root, "plan-gemini"))
                return finish("Missing writing connection", 2);
            if (!click("step2") || !visibleControl(root, "projectLimit") || !click("finishSetup") ||
                film.online() || film.budget() != 0 || !film.jobs().isEmpty() ||
                !film.accounts().isEmpty() || film.setupNeeded())
                return finish("Unexpected starting preferences", 2);
            QTextStream(stdout) << "CONNECTIONS_OK" << Qt::endl;
#ifdef Q_OS_MACOS
            if (!visibleControl(root, "dictate-storyText"))
                return finish("Missing story microphone", 2);
#endif
            if (!visibleControl(root, "storyText") || !visibleControl(root, "projectAspectRatio") ||
                !visibleControl(root, "planBudget") || !click("skipToEdit"))
                return finish("Missing guided Story or Skip to Edit", 2);
            QTextStream(stdout) << "GUIDE_OK" << Qt::endl;
            QTimer::singleShot(0, root, [root] { verifyPanelControls(root); });
        });
    });
    QTimer::singleShot(8000, &window, [] { finish("Connection guide check timed out", 2); });
    QTimer::singleShot(0, &studio, [root, &studio] {
        if (!visibleControl(root, "homeConnections"))
            return finish("Missing Projects shortcut", 2);
        studio.createProject("Connection check", studio.home());
    });
}

void verifyInstaller(QQuickWindow& window) {
    auto* animation = window.findChild<QQuickItem*>("installAnimation");
    auto* show = window.findChild<QQuickItem*>("showDisk");
    if (!animation || !show || !show->isEnabled() || !show->isVisible()) {
        QTimer::singleShot(0, &window, [] { finish("Missing installation controls", 2); });
        return;
    }
    const auto initial = animation->property("currentFrame");
    QTimer::singleShot(1100, &window, [animation, initial] {
        if (animation->property("frameCount").toInt() > 1 && animation->isVisible() &&
            animation->property("currentFrame") != initial)
            finish("INSTALL_GUIDE_OK");
        else
            finish("Installation animation did not play", 2);
    });
}

void measureStartup(QQuickWindow& window) {
    // The parent starts its clock before launch. Only respond after a swap with enabled controls.
    QObject::connect(
        &window, &QQuickWindow::frameSwapped, &window,
        [&window] {
            for (const auto* name : {"newProject", "openProject", "trySample"}) {
                const auto* action = window.findChild<QQuickItem*>(name);
                if (!action || !action->isVisible() || !action->isEnabled())
                    return;
            }
            finish("PICKER_READY");
        },
        Qt::QueuedConnection);
    QTimer::singleShot(4500, &window, [] { finish("No picker", 2); });
    window.requestUpdate();
}

void measureIdle(QQuickWindow& window) {
    QTimer::singleShot(30000, &window, [] {
#ifdef __APPLE__
        task_vm_info_data_t info{};
        mach_msg_type_number_t length = TASK_VM_INFO_COUNT;
        auto result =
            task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &length);
        if (result != KERN_SUCCESS)
            return finish("Memory query failed", 6);
        finish(QString("Picker at 30 seconds. Apple phys_footprint %1 bytes, resident %2 bytes.")
                   .arg(info.phys_footprint)
                   .arg(info.resident_size));
#else
        finish("Use the native OS private-memory profiler for this platform.",77);
#endif
    });
}

void verifyExample(Studio& studio) {
    QBuffer imageData;
    QImage test(64, 64, QImage::Format_RGB32);
    test.fill(QColor("#e6bc67"));
    if (!imageData.open(QIODevice::WriteOnly) || !test.save(&imageData, "WEBP") ||
        QImage::fromData(imageData.data(), "WEBP").size() != test.size()) {
        QTimer::singleShot(0, &studio, [] { finish("Missing WebP codec", 7); });
        return;
    }
    QObject::connect(&studio, &Studio::errorChanged, &studio, [&studio] {
        if (!studio.error().isEmpty())
            finish(studio.error(), 3);
    });
    QObject::connect(
        studio.player(), &Transport::pictureChanged, &studio,
        [&studio] {
            if (!studio.ready() || studio.exporting())
                return;
            if (studio.duration() != 288 || studio.clipCount() != 6 ||
                studio.film()->shots().size() != 3 || studio.film()->assets().size() != 4 ||
                !studio.hasAudio())
                return finish("Incomplete bundled example", 4);
            if (studio.player()->presented() == 0)
                studio.player()->seek(240);
            else if (studio.player()->presented() == 240)
                studio.exportMovie(studio.availableMovie("mp4"));
        },
        Qt::QueuedConnection);
    QObject::connect(&studio, &Studio::exportReady, &studio,
                     [](const QUrl& output, qint64 revision, int frames) {
                         if (revision != 1 || frames != 288 || !QFileInfo(output.toLocalFile()).isFile())
                             return finish("Unexpected example output", 5);
                         finish("EXAMPLE_OK");
                     });
    QTimer::singleShot(90000, &studio, [] { finish("Example check timed out", 5); });
    QTimer::singleShot(0, &studio, &Studio::example);
}
void verifySample(Studio& studio) {
    // Runs with a private temporary project root, settings and cache.
    QObject::connect(&studio, &Studio::errorChanged, &studio, [&studio] {
        if (!studio.error().isEmpty())
            finish(studio.error(), 3);
    });
    QObject::connect(
        studio.player(), &Transport::pictureChanged, &studio,
        [&studio] {
            if (!studio.ready() || studio.revision() != 1)
                return;
            auto& player = *studio.player();
            if (player.presented() == 0 && !player.playing())
                player.toggle();
            else if (player.presented() >= 10 && player.playing()) {
                QTextStream(stdout) << "Playback clock " << (player.audible() ? "audio" : "monotonic")
                                    << Qt::endl;
                player.pause();
                studio.trim(0, 192, studio.revision());
            }
        },
        Qt::QueuedConnection);
    QObject::connect(
        &studio, &Studio::changed, &studio,
        [&studio] {
            if (studio.revision() == 2 && studio.duration() == 192)
                studio.exportMovie(studio.suggestedMovie());
        },
        Qt::QueuedConnection);
    QObject::connect(&studio, &Studio::exportReady, &studio,
                     [](const QUrl& movie, qint64 revision, int frames) {
                         if (revision == 2 && frames == 192 && QFileInfo(movie.toLocalFile()).size() > 0)
                             finish("SAMPLE_OK");
                         else
                             finish("Unexpected export", 4);
                     });
    QTimer::singleShot(45000, &studio, [] { finish("Sample check timed out", 5); });
    QTimer::singleShot(0, &studio, &Studio::trySample);
}
} // namespace aureon::test
