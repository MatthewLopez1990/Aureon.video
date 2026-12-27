#include "Performance.hpp"
#include "apps/desktop/Window.hpp"
#include <QFile>
#include <QQmlApplicationEngine>
#include <QRandomGenerator>
#include <QSGRendererInterface>
#include <QTemporaryDir>
#include <QTimer>
using namespace aureon;
using namespace aureon::desktop;
using namespace performance;

namespace {
constexpr int length = 24 * 300;
constexpr int sections = 250;
constexpr int cuts = sections * 4;
struct Fixture {
    QString project;
    std::vector<int> ids;
};
Fixture prepare(const QString& temp, const QString& cache, const QStringList& sources) {
    media::Engine media(cache);
    auto folder = temp + "/Five minutes.aureon";
    auto project = Project::create(folder, "Five minutes");
    auto view = project->read();
    auto cmd = view.command(Edits{});
    auto& commands = std::get<Edits>(cmd.operation);
    std::vector<int> expected;
    for (const auto& file : sources) {
        auto asset = media.ingest(folder, file, Origin::Copy);
        const auto& src = asset.file.source;
        check(src.hasAudio && src.rate == Rate(24, 1) && src.frames == 240 && asset.file.width == 1920 &&
                  asset.file.height == 1080 && asset.preview->frame(0).size() == QSize(1280, 720),
              "Fixture is 1080p24 with a 720p proxy");
        cmd.incoming.push_back(asset.file);
    }
    for (int i = 0; i < sections; ++i) {
        const auto frame = length * i / sections;
        auto count = length * (i + 1) / sections - frame;
        for (int lane = 0; lane < 4; ++lane) {
            const auto in = (i * 47 + lane * 85) % (240 - count);
            const auto& src = cmd.incoming.at(lane % 2).source;
            auto clip = clipFrom("part-" + std::to_string(i * 4 + lane), src, {in, in + count}, frame,
                                 lane < 2 ? lane : -1, lane);
            if (lane == 0)
                for (int j = 0; j < count; ++j)
                    expected.push_back(in + j);
            if (lane == 1)
                clip.look.motion = {{0, .70, .31, .42, .92}};
            clip.mix.gain = .25;
            commands.emplace_back(Place{std::move(clip)});
        }
    }
    auto result = project->dispatch(cmd);
    check(result.sequence.length() == length && result.sequence.clips.size() == cuts,
          "1,000 clip sequence");
    return {folder, expected};
}
int delegates(QQuickItem* parent) {
    int count = parent->objectName() == "videoClip" || parent->objectName() == "audioClip" ? 1 : 0;
    for (auto* child : parent->childItems())
        count += delegates(child);
    return count;
}
int readId(const QImage& frame) {
    int id = 0;
    for (int i = 0; i < 8; ++i)
        id = id * 2 + (frame.pixelColor(1084 + 20 * i, 674).green() > 170);
    return id;
}
void open(Studio& studio, ui_test::Screen ui, const Fixture& data, Samples& responses, bool recent) {
    Trace trace(ui.window, studio, 0);
    if (recent) {
        const auto where = ui.point("recent0");
        trace.begin();
        QTest::mouseClick(ui.window, Qt::LeftButton, Qt::NoModifier, where);
    } else {
        trace.begin();
        studio.openProject(QUrl::fromLocalFile(data.project));
    }
    trace.collect(nullptr, &responses);
    check(studio.ready() && studio.duration() == length && studio.clipCount() == cuts,
          "Opened the five-minute sequence");
}
void scrub(Studio& studio, ui_test::Screen ui, const Fixture& fixture) {
    auto* line = ui.get("playhead");
    auto* lanes = ui.get("lanes");
    QRandomGenerator random(76110);
    Samples feedback{"1000 · ruler press to playhead", {}},
        image{"1000 · ruler press to verified frame", {}};
    // The fitted ruler includes room after the last shot for another placement.
    // Sample the actual cut, then exercise the remaining ruler space separately.
    const int extent = studio.extent();
    check(extent == length + length / 5, "Fitted five-minute cut has one minute of editing space");
    const int span = int((lanes->width() - 28) * length / extent);
    for (int i = 0; i < 100; ++i) {
        const int pixel = int(random.bounded(span));
        auto at = lanes->mapToScene(QPointF(14. + pixel, 14.)).toPoint();
        const auto local = lanes->mapFromScene(at);
        const int frame = qRound((local.x() - 14) * extent / (lanes->width() - 28.));
        if (frame == studio.player()->position()) {
            --i;
            continue;
        }
        Trace trace(ui.window, studio, frame);
        trace.listen(line, &QQuickItem::xChanged);
        trace.begin();
        QTest::mouseClick(ui.window, Qt::LeftButton, Qt::NoModifier, at);
        check(studio.player()->position() == frame, "Correct playhead throughout a long cut");
        trace.collect(&feedback, &image);
        check(readId(studio.player()->picture()) == fixture.ids.at(frame),
              "Verify the displayed proxy frame at each cut");
    }
    feedback.print();
    image.print();
    const auto tail = lanes->mapToScene(QPointF(lanes->width() - 20., 14.)).toPoint();
    QTest::mouseClick(ui.window, Qt::LeftButton, Qt::NoModifier, tail);
    check(studio.player()->position() == length - 1, "The empty tail seeks to the last image");
    waitFor([&] { return studio.player()->presented() == length - 1; }, "Present the last frame");
    check(readId(studio.player()->picture()) == fixture.ids.back(), "Verify the actual last image");
}
void playback(Studio& studio, ui_test::Screen ui) {
    auto* player = studio.player();
    player->seek(0);
    waitFor([&] { return player->presented() == 0; }, "Return to beginning");
    QTest::qWait(120);
    struct Record {
        std::atomic<int> last{0}, current{0}, synced{0}, submitted{1};
    };
    auto record = std::make_shared<Record>();
    int underruns = 0, unclocked = 0, badFrame = 0;
    qint64 drift = 0, maxError = 0;
    bool ended = false;
    QObject callbacks;
    QObject::connect(player, &Transport::clockObserved, &callbacks,
                     [&](int frame, qint64 sample, qint64 usec, int n, bool device, bool done) {
                         underruns = n;
                         if (!device)
                             ++unclocked;
                         if (!done && sample / 2000 != frame)
                             ++badFrame;
                         drift = usec - (sample * 1000000 + 24000) / 48000;
                         maxError = std::max(maxError, std::abs(drift));
                         ended = done;
                         if (frame % 1440 == 0 || done)
                             QTextStream(stdout)
                                 << "position=" << frame << " sample=" << sample
                                 << " audio_drift_us=" << drift << " underruns=" << n
                                 << " submitted=" << record->submitted.load() << Qt::endl;
                     });
    QObject::connect(player, &Transport::pictureChanged, &callbacks,
                     [player, record] { record->current = player->presented(); });
    QObject::connect(
        ui.window, &QQuickWindow::beforeSynchronizing, &callbacks,
        [record] { record->synced = record->current.load(); }, Qt::DirectConnection);
    QObject::connect(
        ui.window, &QQuickWindow::frameSwapped, &callbacks,
        [record] {
            auto id = record->synced.load();
            if (id > record->last) {
                record->last = id;
                ++record->submitted;
            }
        },
        Qt::DirectConnection);
    QEventLoop playbackLoop;
    QTimer watch;
    watch.setSingleShot(true);
    QObject::connect(&watch, &QTimer::timeout, &playbackLoop, [&] { playbackLoop.exit(3); });
    QObject::connect(player, &Transport::stateChanged, &playbackLoop, [&] {
        if (!player->playing())
            QTimer::singleShot(175, &playbackLoop, &QEventLoop::quit);
    });
    watch.start(330000);
    const auto begin = now();
    ui.click("playButton");
    check(player->playing(), "Playing");
    check(playbackLoop.exec() == 0 && !player->playing() && ended && record->last == length - 1,
          "Complete five-minute playback");
    QTextStream(stdout) << "RESULT frames=" << record->submitted.load()
                        << " missed=" << (length - record->submitted)
                        << " drop_pct=" << (100. * (length - record->submitted) / length)
                        << " underruns=" << underruns << " clock_errors=" << badFrame
                        << " silent_fallback=" << unclocked << " drift_us=" << drift
                        << " max_abs_wall_minus_audio_us=" << maxError
                        << " elapsed_ms=" << (now() - begin) / 1000000. << Qt::endl;
    check(!underruns && !unclocked && !badFrame, "Healthy audio clock");
    check((length - record->submitted) * 200 < length,
          "Less than 0.5 percent of submitted frames missed");
}
void exercise(Studio& studio, ui_test::Screen ui, const Fixture& data, const QString& mode) {
    ui.window->resize(1440, 900);
    waitFor([&] { return ui.window->isExposed(); }, "Show the measured window");
    QTest::qWait(240);
    qInfo() << "Backend" << ui.window->rendererInterface()->graphicsApi() << "size" << ui.window->size();
    Samples initial{"1000 · prepared open", {}};
    open(studio, ui, data, initial, false);
    initial.print();
    QTest::qWait(450);
    auto count = delegates(ui.get("lanes"));
    qInfo() << "Full clip items at fit" << count;
    ui.capture("overview");
    check(count <= 180, "At fit, dense tracks must not instantiate every clip and waveform");
    auto* overview = ui.get("overview");
    const auto mid = overview->mapToScene(QPointF(overview->width() * .5 + 3, 17)).toPoint();
    QTest::mouseClick(ui.window, Qt::LeftButton, Qt::NoModifier, mid);
    check(studio.selectedPart().value("videoLane").toInt() == 1 &&
              studio.player()->position() > length / 2,
          "Pick a narrow clip in the overview");
    if (mode == "play")
        return playback(studio, ui);
    if (mode == "open") {
        Samples opens{"1000 · recent to first frame", {}};
        for (int i = 0; i < 30; ++i) {
            studio.closeProject();
            waitFor([&] { return !studio.editing() && !studio.busy(); }, "Close between opens");
            open(studio, ui, data, opens, true);
        }
        opens.print();
    }
    scrub(studio, ui, data);
    for (int i = 0; i < 7; ++i)
        ui.click("zoomIn");
    QTest::qWait(300);
    auto expanded = delegates(ui.get("lanes"));
    check(expanded > 0 && expanded <= 180, "Zoom exposes a bounded number of fully editable clips");
    ui.capture("detail");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("LongCut");
    return runTests([&] {
        QTemporaryDir dir;
        const auto args = app.arguments();
        check(dir.isValid() && args.size() == 5 && QDir().mkpath(args[3]),
              "Pass two 1080p test clips, output and mode");
        auto cache = dir.filePath("cache");
        auto data = prepare(dir.path(), cache, {args[1], args[2]});
        Studio studio({args[1], dir.filePath("Movies"), cache, dir.filePath("test.ini")});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Launch measured workspace");
        exercise(studio, {window, args[3]}, data, args[4]);
    });
}
