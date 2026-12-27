#include "Landscape.hpp"
#include <QDir>
#include <QGuiApplication>
#include <QProcess>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QtEndian>
#include <cmath>
#include <numbers>

namespace {
constexpr int sampleRate = 48000;
double tone(double frequency, double t) {
    return std::sin(2 * std::numbers::pi * frequency * t);
}

QByteArray stereoBed() {
    QByteArray pcm;
    pcm.reserve(sampleRate * 10 * 4);
    for (int i = 0; i < sampleRate * 10; ++i) {
        const auto t = double(i) / sampleRate;
        const auto beat = double(i % sampleRate) / sampleRate;
        const double click = 0.56 * std::cos(2 * std::numbers::pi * 1200 * beat) * std::exp(-beat * 71);
        const double pulse = 0.4 + 0.3 * tone(0.35, t) + 0.3 * tone(0.7, t);
        for (int channel : {0, 1}) {
            const double pad = 0.048 * tone(146.83, t) + 0.034 * tone(220.0 + channel * .27, t) +
                               0.026 * tone(293.66 + channel * .18, t) +
                               0.017 * tone(369.99 - channel * .45, t);
            const auto value = qToLittleEndian(qint16(32767 * (click + pulse * pad)));
            pcm.append(reinterpret_cast<const char*>(&value), sizeof(value));
        }
    }
    return pcm;
}

bool publishFixture(const QString& path, const QString& filename) {
    QFile input(path);
    QSaveFile output(QDir(SAMPLE_DIR).filePath(filename));
    if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly))
        return false;
    while (!input.atEnd()) {
        const auto part = input.read(1024 * 1024);
        if (part.isEmpty() || output.write(part) != part.size())
            return false;
    }
    return output.commit();
}

bool render() {
    if (!QDir().mkpath(SAMPLE_DIR))
        return false;
    QTemporaryDir staging(QDir(SAMPLE_DIR).filePath("fixture-XXXXXX"));
    QFile audio(staging.filePath("ticks.pcm"));
    const auto samples = stereoBed();
    if (!staging.isValid() || !audio.open(QIODevice::WriteOnly) ||
        audio.write(samples) != samples.size())
        return false;
    audio.close();
    QProcess encoder;
    encoder.setProcessChannelMode(QProcess::ForwardedErrorChannel);
    encoder.start(FFMPEG_PATH, {"-v",
                                "error",
                                "-nostdin",
                                "-f",
                                "rawvideo",
                                "-pix_fmt",
                                "bgra",
                                "-s",
                                "1280x720",
                                "-framerate",
                                "24",
                                "-i",
                                "pipe:0",
                                "-f",
                                "s16le",
                                "-ar",
                                "48000",
                                "-ac",
                                "2",
                                "-i",
                                audio.fileName(),
                                "-vf",
                                "scale=out_color_matrix=bt709:out_range=tv,format=yuv420p,setparams="
                                "color_primaries=bt709:color_trc=bt709:colorspace=bt709:range=tv",
                                "-colorspace",
                                "bt709",
                                "-color_primaries",
                                "bt709",
                                "-color_trc",
                                "bt709",
                                "-color_range",
                                "tv",
                                "-c:v",
                                "libx264",
                                "-preset",
                                "veryfast",
                                "-crf",
                                "13",
                                "-g",
                                "24",
                                "-c:a",
                                "pcm_s16le",
                                "-movflags",
                                "+faststart",
                                staging.filePath("movie.mov")});
    if (!encoder.waitForStarted())
        return false;
    for (int frame = 0; frame < 240; ++frame) {
        const auto image = landscape(frame, true);
        auto bytes = reinterpret_cast<const char*>(image.constBits());
        if (encoder.write(bytes, image.sizeInBytes()) != image.sizeInBytes())
            return false;
        while (encoder.bytesToWrite() > image.sizeInBytes()) {
            if (!encoder.waitForBytesWritten())
                return false;
        }
    }
    encoder.closeWriteChannel();
    if (!encoder.waitForFinished(60000) || encoder.exitStatus() != QProcess::NormalExit ||
        encoder.exitCode())
        return false;
    if (!landscape(94, false).save(staging.filePath("poster.jpg"), "JPG", 96))
        return false;
    return publishFixture(staging.filePath("movie.mov"), "Golden Hour.mov") &&
           publishFixture(staging.filePath("poster.jpg"), "poster.jpg");
}
} // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    if (app.arguments().size() != 1 || !render()) {
        qCritical(
            "Could not build the sample. This tool takes no arguments and writes only build fixtures.");
        return 1;
    }
    return 0;
}
