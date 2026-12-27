#include "Checks.hpp"
#include "media/Codec.hpp"
#include "media/Composition.hpp"
#include "media/Engine.hpp"
#include "media/Progress.hpp"
#include "media/StripCache.hpp"
#include "storage/Project.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QProcess>
#include <QTemporaryDir>
#include <QtEndian>

using namespace aureon;
using namespace aureon::media;

namespace {
void generate(const QString& input, QStringList options, const QString& output,
              QStringList inputOptions = {}) {
    options.prepend(input);
    options.prepend("-i");
    options = inputOptions + options;
    options.prepend("error");
    options.prepend("-v");
    options.append(output);
    check(QProcess::execute(FFMPEG_PATH, options) == 0, "Build derivative fixture");
}
QByteArray fileContents(const QString& path) {
    QFile input(path);
    check(input.open(QIODevice::ReadOnly), "Read test file");
    return input.readAll();
}
int marked(const QImage& frame) {
    int number = 0;
    for (int i = 0; i < 8; ++i)
        number = number * 2 + (frame.pixelColor(1084 + i * 20, 674).green() > 170);
    return number;
}
void marker(const QImage& frame, int expected) {
    check(frame.size() == QSize(1280, 720), "Source aspect preserved");
    const int number = marked(frame);
    check(number == expected,
          "Proxy ID " + std::to_string(number) + " should be " + std::to_string(expected));
    const auto ink = frame.pixelColor(58, 674);
    check(qAbs(ink.red() - 235) < 14 && qAbs(ink.green() - 166) < 14 && qAbs(ink.blue() - 74) < 14,
          "Preview color");
}
void sourceAndRender(const QString& root, const QString& fixture, const QString& output) {
    auto project = Project::create(root + "/Local.aureon", "Local");
    Engine engine(root + "/Cache");
    const auto info = engine.inspect(fixture);
    check(info.rate == Rate() && info.frames == 240 && info.hasAudio && !info.variable &&
              !info.assumeColor,
          "Detect source format");
    auto asset = engine.ingest(project->folder(), fixture, Origin::Sample);
    const auto& proxy = *asset.preview;
    check(proxy.pcm.size() == 480000 * 4, "Stereo PCM is ready to play");
    check(proxy.peaks.size() > 1000 && proxy.peaks[0] > proxy.peaks[100], "Real peaks include ticks");
    check(proxy.thumbnails.size() >= 10 && !proxy.thumbnails[0].isNull(),
          "Filmstrip comes from the movie");
    marker(proxy.frame(0), 0);
    marker(proxy.frame(239), 239);
    rejects([&] { proxy.frame(240); }, "frame");
    auto view =
        project->dispatch(project->read().command(Edits{Insert{"shot", asset.file.source}}, asset.file));
    view = project->dispatch(view.command(Edits{Trim{"shot", {0, 192}}}));
    const auto pinned = compile(view.sequence);
    view = project->dispatch(view.command(Undo{}));
    check(compile(view.sequence).frames.size() == 240, "Undo");
    view = project->dispatch(view.command(Redo{}));
    project->save();
    project.reset();
    project = Project::open(root + "/Local.aureon");
    view = project->read();
    check(compile(view.sequence).frames == pinned.frames && view.sequence.revision == 4, "Reopen");
    const auto original = engine.sourcePath(project->folder(), *view.media);
    check(original != fixture && QFileInfo(original).isFile(), "Managed copy");
    auto current = engine.open(project->folder(), *view.media);
    marker(current->frame(191), 191);
    const auto request = Render{project->folder(), *view.media, compile(view.sequence), output};
    view = project->dispatch(view.command(Undo{}));
    const auto receipt = engine.render(request);
    check(receipt.revision == 4 && receipt.frames == 192 && receipt.samples == 384000 &&
              QFile::exists(output),
          "Render pins the same edit while the user changes the timeline");
    auto middle = request;
    middle.plan.frames = {25, 199};
    middle.destination = root + "/Middle.mov";
    auto cut = engine.render(middle);
    check(cut.frames == 174 && cut.samples == 348000, "Mid-shot range is maintained");
    auto sharing = request;
    sharing.destination = root + "/Share.mp4";
    const auto encoded = engine.render(sharing);
    check(engine.inspect(encoded.destination).audioCodec == "aac" && encoded.samples == 384000,
          "MP4 with AAC program samples");
    auto other = request;
    other.destination = original;
    rejects([&] { engine.render(other); }, "original");
    const auto before = fileContents(output);
    rejects([&] { engine.render(request); }, "exists");
    check(before == fileContents(output), "Existing destination remains unchanged");
    other.destination = root + "/absent/invalid.mov";
    rejects([&] { engine.render(other); }, "folder");
    other.destination = root + "/cancelled.mov";
    Work stop;
    stop.cancel();
    rejects([&] { engine.render(other, stop); }, "cancel");
    check(!QFile::exists(other.destination), "Cancelled render is not published");
    check(QFile::remove(original), "Simulate a missing original");
    rejects([&] { engine.open(project->folder(), *view.media); }, "missing");
    rejects([&] { engine.render(other); }, "missing");
    check(!QFile::exists(other.destination), "Missing media must stop before output");
    auto relink = engine.ingest(project->folder(), fixture, Origin::Link, asset.file.digest);
    check(relink.file.digest == view.media->digest, "Relink by hash");
    rejects([&] { engine.ingest(project->folder(), output, Origin::Link, asset.file.digest); },
            "same original");
    check(fileContents(fixture) == fileContents(QString::fromStdString(relink.file.locator)),
          "Source remains readable");
}

void formats(const QString& root, const QString& fixture, const QString& output) {
    Engine engine(root + "/Cache");
    auto project = Project::create(root + "/Formats.aureon", "Formats");
    auto insert = [&](const QString& source) {
        return engine.ingest(project->folder(), source, Origin::Link);
    };
    for (const auto& ext : QStringList{"3gp", "mts", "avi", "mxf"}) {
        const auto camera = root + "/Camera." + ext;
        QStringList options{
            "-t", "1", "-an", "-vf", "scale=640:360", "-c:v", ext == "3gp" ? "libx264" : "mpeg2video"};
        generate(fixture, options, camera);
        const auto copied = engine.ingest(project->folder(), camera, Origin::Copy);
        check(copied.preview->frameCount() == 24 && !copied.preview->frame(12).isNull(),
              "Camera container imports and decodes through managed storage");
    }
    QProcess encoders;
    encoders.start(FFMPEG_PATH, {"-hide_banner", "-encoders"});
    if (encoders.waitForFinished(5000) && encoders.readAllStandardOutput().contains("libx265")) {
        const auto phone = root + "/HEVC.mov";
        generate(fixture,
                 {"-t", "1", "-vf", "scale=640:360", "-c:v", "libx265", "-preset", "ultrafast",
                  "-x265-params", "pools=2:log-level=error", "-tag:v", "hvc1", "-c:a", "aac"},
                 phone);
        const auto take = insert(phone);
        check(take.preview->frameCount() == 24 && take.preview->pcm.size() == 48000 * 4,
              "HEVC with AAC keeps phone audio aligned");
    }
    // Muse Video 2 returns SDR with BT.709 primaries and transfer, but a BT.601 matrix.
    for (const QString matrix : {"smpte170m", "bt470bg"}) {
        const auto generated = root + "/" + matrix + ".mp4";
        generate(fixture,
                 {"-t", "1", "-an", "-vf", "scale=640:360:out_color_matrix=bt601", "-c:v", "libx264",
                  "-colorspace", matrix, "-color_primaries", "bt709", "-color_trc", "bt709"},
                 generated);
        const auto take = insert(generated);
        const auto info = engine.inspect(generated);
        check(videoArgs(info, {0, 24}, false).join(",").contains("in_color_matrix=bt601") &&
                  !take.preview->frame(2).isNull(),
              "Decode generated frames using the source matrix");
        const auto cut = applyEdits(Sequence("test"), Edits{Insert{"v", take.file.source}});
        const auto saved = engine.render(
            {project->folder(), take.file, compile(cut), root + "/" + matrix + "-709.mp4"});
        check(engine.inspect(saved.destination).streams.find("bt709") != std::string::npos &&
                  engine.inspect(saved.destination).frames == 24,
              "Convert to tagged Rec. 709 on export");
    }
    const auto pro = root + "/prores.mov";
    generate(fixture,
             {"-t", "1", "-an", "-vf", "scale=640:360", "-pix_fmt", "yuv422p10le", "-color_primaries",
              "bt709", "-color_trc", "bt709", "-colorspace", "bt709", "-c:v", "prores_ks"},
             pro);
    check(insert(pro).preview->frameCount() == 24,
          "Tagged 10-bit ProRes decodes through the proxy path");
    for (auto transfer : {"smpte2084", "arib-std-b67"}) {
        const auto hdr = root + "/" + transfer + ".mov";
        generate(
            fixture,
            {"-t", "1", "-an", "-vf",
             QString("setparams=color_primaries=bt2020:color_trc=%1:colorspace=bt2020nc").arg(transfer),
             "-c:v", "libx264", "-color_primaries", "bt2020", "-colorspace", "bt2020nc", "-color_trc",
             transfer, "-timecode", "01:00:00:00"},
            hdr);
        const auto mapped = insert(hdr);
        const auto hdrCut = applyEdits(Sequence("mapped"),
                                       Edits{Insert{"h", mapped.file.source}, SetFrame{{9, 16, true}}});
        auto saved =
            engine.renderCut({project->folder(), hdrCut, {{mapped.file.source.id, mapped.file}}},
                             root + "/mapped-" + transfer + ".mp4");
        check(engine.inspect(saved.destination).transfer.isEmpty() && saved.frames == 24,
              "HDR composite exports as SDR");
        check(!mapped.preview->frame(3).isNull() &&
                  mapped.file.streamInfo.find("01:00:00:00") != std::string::npos,
              "HDR working proxy retains original timecode");
    }
    const QString vfr = root + "/variable.mov";
    generate(fixture,
             {"-vf", "select=not(eq(mod(n\\,3)\\,1)*lt(n\\,120))", "-fps_mode", "vfr", "-c:v", "libx264",
              "-preset", "veryfast", "-crf", "13", "-c:a", "copy"},
             vfr);
    auto info = engine.inspect(vfr);
    check(info.variable && info.rate == Rate() && info.frames == 240,
          "Variable timestamps map to presentation instants");
    auto asset = insert(vfr);
    for (int i : {0, 1, 2, 4, 118, 119, 120, 191, 239})
        marker(asset.preview->frame(i), i - (i % 3 == 1 && i < 120));
    auto plan = compile(
        applyEdits(Sequence("test"), Edits{Insert{"clip", asset.file.source}, Trim{"clip", {0, 192}}}));
    engine.render({project->folder(), asset.file, plan, output});
    const QString silent = root + "/silent & rotated.mov";
    generate(fixture, {"-t", "1", "-an", "-c:v", "copy"}, silent, {"-display_rotation:v:0", "90"});
    auto rotated = insert(silent);
    check(!rotated.file.source.hasAudio && rotated.preview->pcm.isEmpty(), "Silent clip is usable");
    check(rotated.file.width == 720 && rotated.file.height == 1280 &&
              rotated.preview->frame(0).width() < 720,
          "Portrait rotation and proxy dimensions");
    auto silentPlan = compile(applyEdits(Sequence("portrait"), Edits{Insert{"p", rotated.file.source}}));
    auto silentOut = root + "/portrait.mov";
    engine.render({project->folder(), rotated.file, silentPlan, silentOut});
    check(!engine.inspect(silentOut).hasAudio && engine.inspect(silentOut).width == 720,
          "Silent portrait output");
    const QString ntsc = root + "/fractional.mov";
    generate(fixture,
             {"-t", "5", "-vf", "fps=30000/1001,scale=640:360", "-c:v", "libx264", "-preset", "veryfast",
              "-ar", "44100", "-c:a", "pcm_s16le"},
             ntsc);
    auto fractional = insert(ntsc);
    auto fractionalPlan = compile(applyEdits(
        Sequence("ntsc"), Edits{Insert{"clip", fractional.file.source}, Trim{"clip", {1, 102}}}));
    auto result =
        engine.render({project->folder(), fractional.file, fractionalPlan, root + "/ntsc.mov"});
    check(result.samples == 161761 && result.frames == 101,
          "Resample once and clip at integer boundaries");
    const auto mp4 =
        engine.render({project->folder(), fractional.file, fractionalPlan, root + "/ntsc.mp4"});
    check(mp4.frames == 101 && mp4.samples == 161761, "MP4 fractional out remains sample accurate");
    const auto hdr = root + "/hdr.mov";
    generate(fixture,
             {"-t", "1", "-c:v", "libx264", "-preset", "ultrafast", "-an", "-vf",
              "setparams=color_primaries=bt2020:color_trc=bt709:colorspace=bt2020nc", "-color_trc",
              "bt709", "-color_primaries", "bt2020", "-colorspace", "bt2020nc"},
             hdr);
    rejects([&] { engine.inspect(hdr); }, "SDR");
    const auto invalid = root + "/unreadable.mp4";
    QFile bad(invalid);
    check(bad.open(QIODevice::WriteOnly), "Create malformed media");
    bad.write("not a video");
    bad.close();
    rejects([&] { engine.inspect(invalid); }, "read");
    rejects([&] { engine.inspect("https://example.invalid/clip.mov"); }, "local");
    check(QFile::remove(ntsc) && QFile::copy(fixture, ntsc), "Simulate a changed original");
    rejects([&] { engine.open(project->folder(), fractional.file); }, "changed");
}
void progressStream() {
    QList<int> seen;
    Work work;
    work.progress = [&](int value) { seen.append(value); };
    Progress progress(8 * sampleRate, work);
    progress.consume(
        "out_time_us=9223372036854775807\nout_time_us=N/A\nout_time_us=-9223372036854775808\n");
    check(seen.empty(), "Missing timestamps and the encoder sentinel are never progress");
    progress.consume("fps=23.0\nout_ti");
    progress.consume("me_us=400");
    check(seen.empty(), "Wait for the complete timestamp before reporting");
    progress.consume("0000\r\nout_time_us=3900000\nout_time_us=not-a-number\n");
    check(seen == QList<int>{50}, "Support split reads and keep progress monotonic");
    progress.consume(QByteArray(8000, 'a'));
    progress.consume("out_time_us=7200000\nout_time_us=6000000\n");
    progress.consume("out_time_us=18446744073709551615\nout_time_us=8200000\n");
    check(seen == QList<int>{50, 75, 99},
          "Discard oversized reports and reserve completion for final verification");
    Progress invalid(0, work);
    invalid.consume("out_time_us=25\n");
    check(seen.size() == 3, "Zero-length requests are ignored");
}

void interruptedWork(const QString& root, const QString& fixture) {
    Engine engine(root + "/Cache");
    auto project = Project::create(root + "/Safe.aureon", "Safe");
    auto asset = engine.ingest(project->folder(), fixture, Origin::Link);
    const auto plan = compile(applyEdits(Sequence("p"), Edits{Insert{"clip", asset.file.source}}));
    const Render job{project->folder(), asset.file, plan, root + "/during.mov"};
    Work stop;
    bool started = false;
    stop.progress = [&](int) {
        started = true;
        stop.cancel();
    };
    rejects([&] { engine.render(job, stop); }, "cancel");
    check(started && !QFile::exists(job.destination),
          "Cancellation after encoder progress discards staging");
    Work race;
    race.progress = [&](int) {
        if (QFile::exists(job.destination))
            return;
        QFile before(job.destination);
        check(before.open(QIODevice::WriteOnly | QIODevice::NewOnly), "Race fixture");
        before.write("preserve me");
    };
    rejects([&] { engine.render(job, race); }, "publish");
    check(fileContents(job.destination) == "preserve me",
          "Do not overwrite a file created during rendering");
    check(QDir(root).entryList({"Aureon-rendering-*"}, QDir::Dirs | QDir::Hidden).isEmpty(),
          "No failed render left behind");

    auto cache = QFileInfo(asset.preview->pictures).absolutePath();
    asset.preview.reset();
    check(QFile::remove(cache + "/seek.idx"), "Simulate incomplete cache");
    auto rebuilt = engine.open(project->folder(), asset.file);
    marker(rebuilt->frame(175), 175);
}

void commonFiles(const QString& root, const QString& fixture) {
    Engine engine(root + "/Cache");
    auto project = Project::create(root + "/External.aureon", "External");
    const auto phone = root + "/A video (1) – 4:3.MP4";
    generate(fixture,
             {"-t", "2", "-vf", "scale=640:480,setsar=1", "-c:v", "libx264", "-preset", "veryfast",
              "-ar", "44100", "-ac", "1", "-c:a", "aac"},
             phone);
    auto linked = engine.ingest(project->folder(), phone, Origin::Copy);
    check(linked.preview->pcm.size() == 96000 * 4, "Full two seconds from 44.1 kHz mono AAC");
    auto first = compile(
        applyEdits(Sequence("mp4"), Edits{Insert{"clip", linked.file.source}, Trim{"clip", {17, 18}}}));
    auto one = engine.render({project->folder(), linked.file, first, root + "/one.mov"});
    check(one.frames == 1 && one.samples == 2000, "A one-frame edit is still a valid movie");
    const auto delayed = root + "/delay.mov";
    generate(
        fixture,
        {"-itsoffset", "0.25", "-i", fixture, "-map", "0:v:0", "-map", "1:a:0", "-t", "2", "-c", "copy"},
        delayed);
    auto delayedClip = engine.ingest(project->folder(), delayed, Origin::Link);
    const auto& pcm = delayedClip.preview->pcm;
    check(pcm.left(12000 * 4) == QByteArray(12000 * 4, 0) &&
              qFromLittleEndian<qint16>(pcm.constData() + 48000) > 12000,
          "A quarter second of leading silence precedes the first tick");
    const auto untagged = root + "/untagged.mkv";
    generate(fixture,
             {"-t", "2", "-vf",
              "scale=480:270,setparams=color_primaries=unknown:color_trc=unknown:colorspace=unknown",
              "-c:v", "libx264", "-preset", "veryfast", "-c:a", "pcm_s16le"},
             untagged);
    check(engine.inspect(untagged).assumeColor, "Untagged input is identified before approval");
    auto mkv = engine.ingest(project->folder(), untagged, Origin::Link);
    check(mkv.preview->offsets.size() == 49, "Matroska timestamps preserve 48 frames");
    const auto browser = root + "/web.webm";
    generate(fixture,
             {"-t", "2", "-vf", "scale=480:270", "-c:v", "libvpx-vp9", "-cpu-used", "6", "-deadline",
              "realtime", "-c:a", "libopus"},
             browser);
    auto webm = engine.ingest(project->folder(), browser, Origin::Link);
    check(webm.file.source.frames == 48 && webm.preview->offsets.size() == 49,
          "WebM video duration excludes Opus pre-skip");
    auto plan = compile(applyEdits(Sequence("web"), Edits{Insert{"clip", webm.file.source}}));
    const auto movie = engine.render({project->folder(), webm.file, plan, root + "/web-export.mov"});
    check(movie.frames == 48 && movie.samples == 96000, "WebM to QuickTime");
}
// The fixture counts its own frames, so a wrong frame is visible in the picture.
void lateCuts(const QString& root, const QString& fixture) {
    Engine engine(root + "/Cache");
    auto project = Project::create(root + "/Late.aureon", "Late");
    const QStringList encode{"-an", "-c:v", "libx264", "-preset", "veryfast", "-bf", "3", "-g", "90"};
    const auto movie = root + "/long.mp4", offset = root + "/offset.mkv", uneven = root + "/uneven.mkv";
    generate(fixture, encode, movie, {"-stream_loop", "3"});
    generate(movie, {"-c", "copy", "-output_ts_offset", "1.7"}, offset);
    generate(movie, encode + QStringList{"-vf", "select='gte(mod(n,5),1)'", "-fps_mode", "vfr"}, uneven);
    for (const auto& path : {movie, offset, uneven}) {
        const auto clip = engine.ingest(project->folder(), path, Origin::Link);
        const auto& src = clip.file.source;
        auto seq = applyEdits(Sequence("late"), Edits{Place{clipFrom("a", src, {902, 914})},
                                                      Place{clipFrom("b", src, {421, 433}, 12)},
                                                      Place{clipFrom("c", src, {700, 712}, 24)}});
        const auto output = path + ".cut.mov";
        engine.renderCut({project->folder(), seq, {{src.id, clip.file}}}, output);
        const auto cut = engine.ingest(project->folder(), output, Origin::Link);
        for (auto [at, source] :
             {std::pair{0, 902}, {11, 913}, {12, 421}, {23, 432}, {24, 700}, {35, 711}})
            marker(cut.preview->frame(at), marked(clip.preview->frame(source)));
    }
}
void unevenTiming(const QString& root, const QString& fixture) {
    const auto shaky = root + "/shaky.mp4";
    generate(fixture,
             {"-an", "-t", "4", "-vf", "fps=60,settb=1/90000,setpts='PTS+1000*random(0)'", "-fps_mode",
              "passthrough", "-enc_time_base", "1:600", "-c:v", "libx264", "-preset", "veryfast"},
             shaky);
    const Engine engine(root + "/Cache");
    const auto info = engine.inspect(shaky);
    check(info.rate == Rate(60, 1) && info.frames >= 239,
          "A 60 fps recording with uneven timing stays at 60, not " + std::to_string(info.rate.fps()));
    // Earlier versions chose 24 for this file. Their projects must still open.
    MediaFile saved;
    saved.source.rate = Rate(24, 1);
    check(engine.inspect(shaky, {}, &saved).rate == Rate(24, 1), "A project keeps the rate it chose");
}
void boundedPreviews(const QString& root, const QString& fixture) {
    auto project = Project::create(root + "/Cache.aureon", "Preview check");
    const auto cache = root + "/SmallCache";
    const auto mediaDir = project->folder() + "/Media";
    Engine engine(cache, 1); // Deliberate pressure. Active entries remain pinned.
    Work stop;
    stop.progress = [&](int) { stop.cancel(); };
    rejects([&] { engine.ingest(project->folder(), fixture, Origin::Copy, {}, stop); }, "cancel");
    check(QDir(mediaDir).entryList(QDir::Files | QDir::Hidden).isEmpty(),
          "No uncommitted original on cancellation");
    auto primary = engine.ingest(project->folder(), fixture, Origin::Copy);
    const auto pictures = primary.preview->pictures;
    const auto strips = QFileInfo(pictures).absolutePath() + "/strips-v1.bin";
    check(QFileInfo(strips).size() > 32768, "Cache real thumbnails and peaks for recent projects");
    const auto digest = QString::fromStdString(primary.file.digest);
    const auto last = primary.file.source.frames - 1;
    check(cachedTile(cache, digest, 0) == primary.preview->thumbnails.first() &&
              cachedTile(cache, digest, last) == primary.preview->thumbnails.last(),
          "Project browsing reuses the original cached strip, including both edges");
    check(cachedTile(cache, digest, -1).isNull() && cachedTile(cache, digest, last + 1).isNull() &&
              cachedTile(cache, "../" + digest, 0).isNull() && cachedTile(cache, {}, 0).isNull(),
          "Only valid local preview addresses are accepted");
    auto previous = fileContents(strips);
    auto validate = [&] {
        auto reopened = engine.open(project->folder(), primary.file);
        check(reopened->thumbnails == primary.preview->thumbnails &&
                  reopened->peaks == primary.preview->peaks,
              "Cached strip has the original thumbnail pixels and waveform values");
    };
    validate();
    check(fileContents(strips) == previous, "An unchanged cache is reusable");
    QFile bad(strips);
    check(bad.open(QIODevice::WriteOnly) && bad.write("broken", 6) == 6,
          "Simulate a truncated derived cache");
    bad.close();
    check(cachedTile(cache, digest, 0).isNull() && QFileInfo(strips).size() == 6,
          "Browsing never repairs or regenerates a partial strip");
    validate();
    check(fileContents(strips) == previous, "Repair a truncated strip from the media cache");
    check(bad.open(QIODevice::ReadWrite) && bad.seek(108) && bad.putChar(char(previous.at(108) ^ 42)),
          "Flip a byte in the derived strip");
    bad.close();
    check(cachedTile(cache, digest, last).isNull(), "Browsing skips damaged full-length strips");
    validate();
    check(fileContents(strips) == previous, "Discard a damaged full-length thumbnail strip");
    const auto second = root + "/alternate.mov";
    generate(fixture, {"-t", "1", "-an", "-c:v", "copy"}, second);
    auto alternate = engine.ingest(project->folder(), second, Origin::Link);
    check(QFileInfo::exists(pictures), "Active preview retained under pressure");
    const auto foreign = cache + "/v1-" + QString(64, 'c');
    check(QDir().mkdir(foreign), "Unknown folder");
    QFile sentinel(foreign + "/keep.mov");
    check(sentinel.open(QIODevice::WriteOnly), "Keep marker");
    sentinel.write("not cache data");
    sentinel.close();
    primary.preview.reset();
    auto opened = engine.open(project->folder(), alternate.file);
    check(!QFileInfo::exists(pictures) && !opened->frame(0).isNull(), "Unused previews reclaimed");
    check(cachedTile(cache, digest, 0).isNull() && !QFileInfo::exists(strips),
          "Preview cleanup also removes project picker pictures");
    check(QFileInfo::exists(sentinel.fileName()) &&
              QFileInfo::exists(engine.sourcePath(project->folder(), primary.file)),
          "Cleanup preserves unrelated entries and all originals");
}
} // namespace

namespace {
void independentlyVerify(const QString& path, bool variable = false, int first = 0, int frames = 192) {
#ifdef __APPLE__
    QStringList args{path, QString::number(first), QString::number(frames)};
    if (variable)
        args << "--vfr";
    check(QProcess::execute(QCoreApplication::applicationDirPath() + "/verify_movie", args) == 0,
          "Independent AVFoundation verification");
#else
    check(QFileInfo(path).size() > 0, "Nonempty export");
    Q_UNUSED(variable);
    Q_UNUSED(first);
    Q_UNUSED(frames);
#endif
}
} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([&] {
        const auto args = app.arguments();
        check(args.size() == 3, "Expected fixture and test case");
        QTemporaryDir temp;
        check(temp.isValid(), "Scratch space");
        const auto before = fileContents(args[1]);
        const auto root = temp.path();
        if (args[2] == "interview") {
            // Optional 36-minute, 24 fps H.264/AAC stress fixture.
            const auto path = args[1];
            const int frames = 2160 * 24;
            const auto info = Engine(root).inspect(path);
            MediaFile file{{"long", Rate(), frames, true},
                           hashFile(path, {}),
                           "long",
                           path.toStdString(),
                           Origin::Link,
                           320,
                           180,
                           "{}"};
            rejects([&] { checkSpace(root, 1000000000000000LL); }, "free space");
            Work cancel;
            cancel.progress = [&](int n) {
                if (n >= 5)
                    cancel.cancel();
            };
            auto prepare = [&](Work work) {
                return preparePreview(root, 4LL << 30, path, info, file, work);
            };
            rejects([&] { prepare(cancel); }, "cancelled");
            auto proxy = prepare({});
            check(proxy->audioFile && proxy->frameCount() == frames &&
                      !proxy->frame(frames - 2).isNull(),
                  "Mapped source and late seek");
            Sequence seq("interview");
            seq.clips.push_back(clipFrom("camera", file.source, {0, frames}));
            seq.clips[0].mix.gain = .8;
            validateSequence(seq);
            check(compile(seq).frames.size() == frames, "Full interview fits the timeline");
            QFile output(root + "/interview.pcm");
            check(output.open(QIODevice::WriteOnly), "Disk staging");
            streamMix(seq, [&](const Id&) { return proxy->pcm; }, {}, output);
            check(output.size() == 2160LL * 48000 * 4, "Full streamed mix length");
            qInfo() << "frames" << frames << "bytes" << output.size() << "picture cache"
                    << QFileInfo(proxy->pictures).size();
        } else if (args[2] == "roundtrip") {
            sourceAndRender(root, args[1], root + "/Cut.mov");
            independentlyVerify(root + "/Cut.mov");
            independentlyVerify(root + "/Middle.mov", false, 25, 174);
            independentlyVerify(root + "/Share.mp4");
        } else if (args[2] == "timing") {
            formats(root, args[1], root + "/Held.mov");
            independentlyVerify(root + "/Held.mov", true);
        } else if (args[2] == "formats") {
            commonFiles(root, args[1]);
        } else if (args[2] == "late") {
            lateCuts(root, args[1]);
            unevenTiming(root, args[1]);
        } else if (args[2] == "safety") {
            progressStream();
            interruptedWork(root, args[1]);
        } else if (args[2] == "cache") {
            boundedPreviews(root, args[1]);
        } else {
            check(false, "Unknown test case");
        }
        check(before == fileContents(args[1]), "No routine may mutate original media");
    });
}
