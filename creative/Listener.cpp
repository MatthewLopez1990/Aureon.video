#include "Listener.hpp"
#include "media/Codec.hpp"
#include <QCoreApplication>
#include <QDataStream>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QOperatingSystemVersion>
#include <QProcess>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>

namespace aureon::creative {
using media::ensure;
namespace {
constexpr int listeningRate = 16000, channels = 2;
constexpr size_t maxWords = 60000, maxLetters = 120;

// Speech models listen to one channel at 16 kHz. Averaging also filters the sound.
void writeSpeechSound(const QString& path, const QByteArray& pcm) {
    constexpr int step = sampleRate / listeningRate;
    const auto* input = reinterpret_cast<const qint16*>(pcm.constData());
    const qsizetype count = pcm.size() / qsizetype(sizeof(qint16) * channels) / step;
    QFile file(path);
    ensure(file.open(QIODevice::WriteOnly), "Cannot prepare this sound for transcription.");
    QDataStream out(&file);
    out.setByteOrder(QDataStream::LittleEndian);
    const auto bytes = quint32(count * 2);
    file.write("RIFF");
    out << quint32(36 + bytes);
    file.write("WAVEfmt ");
    out << quint32(16) << quint16(1) << quint16(1) << quint32(listeningRate)
        << quint32(listeningRate * 2) << quint16(2) << quint16(16);
    file.write("data");
    out << bytes;
    QVector<qint16> mono(count);
    for (qsizetype i = 0; i < count; ++i) {
        int sum = 0;
        for (int k = 0; k < step * channels; ++k)
            sum += input[i * step * channels + k];
        mono[i] = qint16(sum / (step * channels));
    }
    ensure(file.write(reinterpret_cast<const char*>(mono.constData()), bytes) == bytes && file.flush(),
           "Cannot prepare this sound for transcription.");
}
void explain(int code) {
    if (code == 77)
        throw std::runtime_error("Transcription needs macOS 26 or later on a Mac with Apple speech "
                                 "models. You can still import an SRT or VTT file.");
    if (code == 78)
        throw LanguageNeeded("Apple’s speech model for this language is not on this Mac yet.");
    if (code == 79)
        throw std::runtime_error("This Mac cannot transcribe that language. Choose another language.");
    ensure(code == 0, "This sound could not be transcribed. Check the clip and try again.");
}
} // namespace

QString Listener::systemProgram() {
#ifdef Q_OS_MACOS
    const auto path = QCoreApplication::applicationDirPath() + "/LocalListener";
    if (QOperatingSystemVersion::current().majorVersion() >= 26 && QFileInfo(path).isExecutable())
        return path;
#endif
    return {};
}

Transcript Listener::hear(const QByteArray& pcm, const media::Work& work) const {
    ensure(!program.isEmpty(), "Transcription needs macOS 26 or later. You can still import an SRT or "
                               "VTT file.");
    const auto length = Sample(pcm.size() / qsizetype(sizeof(qint16) * channels));
    if (length < sampleRate / 10)
        return {};
    QTemporaryDir stage;
    ensure(stage.isValid(), "Cannot prepare this sound for transcription.");
    const auto sound = stage.filePath("sound.wav");
    writeSpeechSound(sound, pcm);
    work.check();
    QStringList arguments;
    if (download)
        arguments << "--download";
    arguments << sound << language;
    QProcess runner;
    runner.start(program, arguments);
    ensure(runner.waitForStarted(4500), "The transcription helper could not start.");
    QByteArray reports;
    while (runner.state() != QProcess::NotRunning) {
        runner.waitForFinished(60);
        reports += runner.readAllStandardError();
        // Whole lines only. The last complete number is the newest progress.
        const auto newest = reports.left(std::max<qsizetype>(0, reports.lastIndexOf('\n'))).split('\n');
        bool valid = false;
        const int percent = newest.last().trimmed().toInt(&valid);
        if (valid && work.progress)
            work.progress(std::clamp(percent, 0, 99));
        reports = reports.mid(reports.lastIndexOf('\n') + 1).right(256);
        if (work.cancelled->load()) {
            runner.kill();
            runner.waitForFinished(3000);
            work.check();
        }
    }
    ensure(runner.exitStatus() == QProcess::NormalExit,
           "This sound could not be transcribed. Check the clip and try again.");
    explain(runner.exitCode());
    return parseHeard(runner.readAllStandardOutput(), length);
}

namespace {
Transcript readWords(const QJsonArray& rows, double unit, Sample length) {
    ensure(size_t(rows.size()) <= maxWords, "This transcript is too long.");
    Transcript words;
    for (const auto& row : rows) {
        const auto fields = row.toArray();
        const auto start = fields.at(0).toDouble(-1) * unit, end = fields.at(1).toDouble(-1) * unit;
        const auto text = fields.at(2).toString().simplified().left(qsizetype(maxLetters));
        ensure(fields.size() == 3 && std::isfinite(start) && std::isfinite(end) && start >= 0 &&
                   end >= start && end < 1e13,
               "This transcript has invalid times.");
        const auto first = std::min(Sample(std::llround(start)), length);
        const auto last = std::min(Sample(std::llround(end)), length);
        if (last > first && !text.isEmpty())
            words.push_back({first, last, text.toStdString()});
    }
    std::ranges::stable_sort(words, {}, &Word::start);
    return words;
}
} // namespace

Transcript parseHeard(const QByteArray& json, Sample length) {
    const auto reply = QJsonDocument::fromJson(json).object();
    ensure(reply["words"].isArray(), "The transcript could not be read.");
    return readWords(reply["words"].toArray(), sampleRate, length);
}

std::string encodeSpeech(const Speech& speech) {
    QJsonObject sources;
    for (const auto& [id, words] : speech) {
        QJsonArray rows;
        for (const auto& word : words)
            rows.append(
                QJsonArray{qint64(word.start), qint64(word.end), QString::fromStdString(word.text)});
        sources[QString::fromStdString(id)] = rows;
    }
    return QJsonDocument(QJsonObject{{"version", 1}, {"sources", sources}})
        .toJson(QJsonDocument::Compact)
        .toStdString();
}
Speech decodeSpeech(const std::string& body) {
    if (body.empty())
        return {};
    const auto saved = QJsonDocument::fromJson(QByteArray::fromStdString(body)).object();
    ensure(saved["version"].toInt() == 1 && saved["sources"].isObject(),
           "This transcript was saved by a newer version of Aureon.video.");
    Speech speech;
    const auto sources = saved["sources"].toObject();
    for (auto it = sources.begin(); it != sources.end(); ++it)
        speech[it.key().toStdString()] = readWords(it->toArray(), 1, std::numeric_limits<Sample>::max());
    return speech;
}
} // namespace aureon::creative
