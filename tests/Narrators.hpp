#pragma once
#include "Talker.hpp"
#include "Voice.hpp"
#include "creative/LocalMedia.hpp"
#include "creative/Narrator.hpp"
#include "providers/Connections.hpp"
#include <QJsonDocument>
#include <QMutex>
#include <QProcess>
#include <QTemporaryDir>

// Two recordings by two people, a stand-in for the service that reads lines, and one for the speech model.
struct Memory final : aureon::providers::Vault {
    QMap<QString, QByteArray> values;
    void save(const QString& alias, const QByteArray& bytes) override { values.insert(alias, bytes); }
    QByteArray read(const QString& alias) override { return values.value(alias); }
    void remove(const QString& alias) override { values.remove(alias); }
};
inline QByteArray contents(const QString& path) {
    QFile file(path);
    check(file.open(QIODevice::ReadOnly), "Read a file");
    return file.readAll();
}
// Real speech, from the voices every Mac has. Telling a voice from other sound needs a voice.
inline QByteArray speak(const QString& text, const QString& voice) {
    QTemporaryDir dir;
    const auto file = dir.filePath("speech.wav");
    check(QProcess::execute("/usr/bin/say", {"-v", voice, "-o", file, "--file-format=WAVE", "--data-format=LEI16@48000", text}) == 0, "Speak a line");
    const auto wave = contents(file);
    const auto data = wave.indexOf("data") + 8;
    QByteArray pcm;
    for (auto i = data; i + 1 < wave.size(); i += 2)
        pcm += wave.mid(i, 2) + wave.mid(i, 2);
    return aureon::creative::trimmed(pcm);
}
// A service that says every line in one low voice, and remembers what it was asked.
struct Studios {
    QMutex lock;
    QList<QJsonObject> asked;
    QList<QByteArray> samples;
    QByteArray line;
    QString refuse; // The words of a line it cannot say.
    aureon::providers::Reply answer(const aureon::providers::Packet& packet) {
        const QMutexLocker held(&lock);
        const auto reply = [](const QJsonObject& body) { return aureon::providers::Reply{200, QJsonDocument(body).toJson(), 0}; };
        const auto path = packet.url.path();
        if (packet.url.host() == "rest.fal.ai")
            return reply({{"upload_url", "https://v3.fal.media/put"}, {"file_url", "https://v3.fal.media/voice.wav"}});
        if (packet.method == "PUT") {
            samples << packet.body;
            return reply({});
        }
        if (packet.method == "POST") {
            const auto body = QJsonDocument::fromJson(packet.body).object();
            if (!refuse.isEmpty() && body["text"].toString().contains(refuse))
                return {422, "{}", 0};
            asked << body;
            return reply({{"request_id", QString("line-%1").arg(asked.size())}});
        }
        if (path.endsWith("/status"))
            return reply({{"status", "COMPLETED"}});
        if (path.contains("/requests/"))
            return reply({{"audio", QJsonObject{{"url", "https://v3.fal.media/line.wav"}}}});
        return {200, line, 0};
    }
};
// Hears four recordings by their length: two old ones, and the same two with the new voice.
inline void writeEars(const QString& helper) {
    write(helper, R"SH(#!/bin/sh
size=$(($(wc -c < "$1") / 800))
case $size in
  50[0-9]) echo '{"words":[[1.0,2.0,"The"],[2.0,3.0,"harbor"],[3.0,4.8,"sleeps."],[9.0,9.6,"Boats"],[9.6,10.5,"wait."]]}';;
  35[0-9]) echo '{"words":[[2.0,2.4,"Morning"],[2.4,2.6,"will"],[2.6,3.1,"come."]]}';;
  51[0-9]) echo '{"words":[[1.0,1.2,"The"],[1.2,1.5,"harbor"],[1.5,1.7,"sleeps."],[9.0,9.3,"Something"],[9.3,9.6,"else."]]}';;
  36[0-9]) echo '{"words":[[2.0,2.2,"Morning"],[2.2,2.4,"will"],[2.4,2.7,"come."]]}';;
  *) echo '{"words":[]}';;
esac
)SH",
          true);
}
struct Recordings {
    QString harbor, dawn, ears;
    QByteArray low, line;
    explicit Recordings(const QString& folder) : harbor(folder + "/Harbor.wav"), dawn(folder + "/Dawn.wav"), ears(folder + "/ears") {
        using namespace aureon;
        constexpr Sample second = sampleRate;
        // A deep narrator says two lines in the first recording. Someone else speaks in the second.
        low = speak("The harbor sleeps under a blanket of fog, and nobody hears the bell.", "Daniel");
        creative::writeStereo(harbor, mixed(mixed(wind(12.6, .004), low, second), speak("Boats wait for the tide.", "Daniel"), second * 9));
        creative::writeStereo(dawn, mixed(wind(8.8, .004, 5), speak("Morning will come.", "Samantha"), second * 2));
        writeEars(ears);
        const auto said = folder + "/line.wav";
        creative::writeStereo(said, QByteArray(second, 0) + speak("Boats wait.", "Fred") + QByteArray(second, 0));
        line = contents(said);
    }
};
