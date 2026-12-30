#include "LocalMedia.hpp"
#include "media/Codec.hpp"
#include <QDataStream>
#include <QFile>
#include <QProcess>
#include <QRandomGenerator>
#include <QtEndian>
#include <cmath>
#include <numbers>

namespace aureon::creative {
namespace {
constexpr double pi = std::numbers::pi;
double tone(double frequency, double phase) {
    return std::sin(2 * pi * frequency * phase);
}
struct Noise {
    QRandomGenerator rng;
    double low = 0, mid = 0;
    explicit Noise(int seed) : rng(quint32(seed)) {}
    double next() { return 2 * rng.generateDouble() - 1; }
    double step(int type, double t) {
        const auto n = next();
        low += .017 * (n - low);
        mid += .118 * (n - mid);
        if (type == 0)
            return (low * 1.1 + mid * .09) * (.22 + .08 * tone(.25, t) + .04 * tone(.62, t));
        if (type == 1) {
            const double s = std::fmod(t, .44643);
            return std::exp(-s * 26) * (.41 * tone(126 - 113 * s, s) + .31 * mid + .12 * n) +
                   .075 * mid * std::exp(-s * 7);
        }
        if (type == 2)
            return std::exp(-t * 115) * (.61 * std::cos(2018 * t) + .15 * n) +
                   std::exp(-t * 16) * (.22 * tone(115, t) + .14 * tone(280, t)) +
                   std::exp(-t * 7) * .08 * tone(671, t);
        if (type == 3) {
            const auto s = std::fmod(t, 1.5);
            const double f = 440 * std::pow(2., int(t / 1.5) % 4 * .1666667);
            return std::exp(-s * 2.3) *
                   (.24 * tone(f, s) + .09 * tone(f * 2.01, s) + .04 * tone(f * 4, s));
        }
        if (type == 4) {
            const auto s = std::fmod(t, .51);
            return (.07 * tone(110, t) + .05 * tone(164.81, t) + .07 * tone(220.2, t)) *
                       (.67 + .28 * tone(.36, t)) +
                   .16 * tone(55, s) * std::exp(-s * 9.);
        }
        return (.07 * n + .23 * mid) * (.6 + .18 * tone(.47, t)) + .08 * low;
    }
};
constexpr auto noteName = "aurn";
void wavHeader(QFile& file, int bytes, int more = 0) {
    QDataStream stream(&file);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.writeRawData("RIFF", 4);
    stream << quint32(36 + bytes + more);
    stream.writeRawData("WAVEfmt ", 8);
    stream << quint32(16) << quint16(1) << quint16(2) << quint32(sampleRate) << quint32(sampleRate * 4)
           << quint16(4) << quint16(16);
    stream.writeRawData("data", 4);
    stream << quint32(bytes);
}
} // namespace
QByteArray voiceWave(const QByteArray& pcm) {
    constexpr int voiceRate = 24000;
    const int step = sampleRate / voiceRate;
    const qsizetype samples = pcm.size() / 4 / step;
    QByteArray result(44 + samples * 2, Qt::Uninitialized);
    auto* out = result.data();
    const auto word = [&](int at, quint32 value) { qToLittleEndian(value, out + at); };
    const auto half = [&](int at, quint16 value) { qToLittleEndian(value, out + at); };
    std::copy_n("RIFF", 4, out);
    word(4, quint32(36 + samples * 2));
    std::copy_n("WAVEfmt ", 8, out + 8);
    word(16, 16);
    half(20, 1);
    half(22, 1);
    word(24, voiceRate);
    word(28, voiceRate * 2);
    half(32, 2);
    half(34, 16);
    std::copy_n("data", 4, out + 36);
    word(40, quint32(samples * 2));
    for (qsizetype i = 0; i < samples; ++i) {
        int sum = 0;
        for (int k = 0; k < step * 2; ++k)
            sum += qFromLittleEndian<qint16>(pcm.constData() + (i * step * 2 + k) * 2);
        qToLittleEndian<qint16>(qint16(sum / (step * 2)), out + 44 + i * 2);
    }
    return result;
}
void writeStereo(const QString& path, const QByteArray& pcm, const QByteArray& note) {
    QFile file(path);
    media::ensure(file.open(QIODevice::WriteOnly | QIODevice::NewOnly), "Cannot stage this sound.");
    QByteArray extra;
    if (!note.isEmpty()) {
        extra = noteName + QByteArray(4, 0) + note;
        qToLittleEndian(quint32(note.size()), extra.data() + 4);
        if (note.size() % 2)
            extra += '\0';
    }
    wavHeader(file, int(pcm.size()), int(extra.size()));
    media::ensure(file.write(pcm) == pcm.size() && file.write(extra) == extra.size() && file.flush(),
                  "Not enough space for this sound.");
}
QByteArray noteIn(const QString& path) {
    constexpr quint32 most = 8 << 20;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.read(4) != "RIFF" || !file.seek(12))
        return {};
    for (;;) {
        const auto head = file.read(8);
        if (head.size() < 8)
            return {};
        const auto size = qFromLittleEndian<quint32>(head.constData() + 4);
        if (head.startsWith(noteName))
            return size <= most ? file.read(size) : QByteArray{};
        if (!file.seek(file.pos() + size + size % 2))
            return {};
    }
}
QStringList soundChoices() {
    return {"Wind", "Footsteps", "Impact", "Chimes", "Low pulse", "Rain"};
}
void writeSound(const QString& path, const QString& type, Sample samples, int seed,
                const media::Work& work) {
    const auto index = soundChoices().indexOf(type);
    media::ensure(index >= 0 && samples >= 1 && samples <= sampleRate * 600,
                  "Choose a sound and a duration up to ten minutes.");
    QFile file(path);
    media::ensure(file.open(QIODevice::WriteOnly | QIODevice::NewOnly), "Choose a new sound file.");
    wavHeader(file, int(samples * 4));
    Noise left(seed), right(seed + 1);
    constexpr int block = 4096;
    QByteArray bytes(block * 4, Qt::Uninitialized);
    for (Sample start = 0; start < samples; start += block) {
        work.check();
        int n = int(std::min<Sample>(block, samples - start));
        for (int i = 0; i < n; ++i) {
            auto frame = start + i;
            const auto t = double(frame) / sampleRate;
            const auto tail = std::min(1., (samples - 1 - frame) / 480.);
            const double l = left.step(int(index), t), r = right.step(int(index), t);
            auto value = [&](double v) { return qint16(std::clamp(v * tail, -1., 1.) * 32760); };
            qToLittleEndian(value(l), bytes.data() + 4 * i);
            qToLittleEndian(value(.35 * l + .65 * r), bytes.data() + 4 * i + 2);
        }
        media::ensure(file.write(bytes.constData(), n * 4) == n * 4,
                      "Insufficient space to create this sound.");
    }
    media::ensure(file.flush(), "Could not save the sound.");
}

void writeMotion(const QString& path, int frames, Rate rate, const std::function<QImage(int)>& draw,
                 const media::Work& work, QSize size) {
    media::ensure(frames > 0 && frames <= rate.fps() * 120,
                  "Choose a duration of up to two minutes for one take.");
    media::ensure(size.width() >= 16 && size.height() >= 16 && size.width() <= 4096 &&
                      size.height() <= 4096 && size.width() % 2 == 0 && size.height() % 2 == 0,
                  "Choose even video dimensions between 16 and 4096 pixels.");
    const QString dimensions = QString("%1x%2").arg(size.width()).arg(size.height());
    QProcess encode;
    encode.setStandardErrorFile(QProcess::nullDevice());
    encode.start(media::encoder(), {"-v",
                                    "error",
                                    "-n",
                                    "-nostdin",
                                    "-f",
                                    "rawvideo",
                                    "-pix_fmt",
                                    "bgra",
                                    "-s",
                                    dimensions,
                                    "-framerate",
                                    QString("%1/%2").arg(rate.numerator()).arg(rate.denominator()),
                                    "-i",
                                    "pipe:0",
                                    "-vf",
                                    "scale=out_color_matrix=bt709:out_range=tv,format=yuv420p,setparams="
                                    "color_primaries=bt709:color_trc=bt709:colorspace=bt709:range=tv",
                                    "-colorspace",
                                    "bt709",
                                    "-color_trc",
                                    "bt709",
                                    "-color_primaries",
                                    "bt709",
                                    "-color_range",
                                    "tv",
                                    "-c:v",
                                    "libx264",
                                    "-crf",
                                    "15",
                                    "-threads:v",
                                    "4",
                                    "-preset",
                                    "veryfast",
                                    "-g",
                                    "24",
                                    "-movflags",
                                    "+faststart",
                                    path});
    media::ensure(encode.waitForStarted(), "Could not start the local video encoder.");
    try {
        for (int i = 0; i < frames; ++i) {
            work.check();
            auto picture = draw(i).convertToFormat(QImage::Format_RGB32);
            media::ensure(picture.size() == size,
                          "The local source returned an invalid frame.");
            auto bytes = reinterpret_cast<const char*>(picture.constBits());
            media::ensure(encode.write(bytes, picture.sizeInBytes()) == picture.sizeInBytes(),
                          "Could not encode this take.");
            while (encode.bytesToWrite() > picture.sizeInBytes()) {
                work.check();
                media::ensure(encode.waitForBytesWritten(5000), "Video encoder stopped.");
            }
            if (work.progress)
                work.progress(99 * (i + 1) / frames);
        }
        encode.closeWriteChannel();
        media::ensure(encode.waitForFinished(45000) && encode.exitStatus() == QProcess::NormalExit &&
                          encode.exitCode() == 0,
                      "The local video encoder could not finish.");
    } catch (...) {
        encode.kill();
        encode.waitForFinished(3000);
        throw;
    }
}
} // namespace aureon::creative
