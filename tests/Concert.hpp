#pragma once
#include "Narrators.hpp"
#include "Players.hpp"
#include "apps/desktop/Workspace.hpp"
#include <QJsonArray>

// Shots that came with music of their own, and a stand-in for the service that plays a score.
// A shot with its own sound: the picture of the sample movie over a recording.
inline QString shot(const QString& movie, const QString& path, const QByteArray& pcm) {
    const auto sound = path + ".wav";
    aureon::creative::writeStereo(sound, pcm);
    check(QProcess::execute(FFMPEG_PATH, {"-y", "-v", "error", "-i", movie, "-i", sound, "-map", "0:v:0", "-map", "1:a:0", "-c:v", "copy", "-c:a", "pcm_s16le",
                                          "-t", QString::number(double(pcm.size() / 4) / aureon::sampleRate), path}) == 0,
          "Make a shot");
    return path;
}
struct Stage {
    QTemporaryDir dir;
    QByteArray music = tune(7, .4), wood = mixed(wind(7, .02), music), field = wind(5, .02, 7);
    QString forest, meadow, song;
    std::shared_ptr<aureon::providers::Runtime> runtime = std::make_shared<aureon::providers::Runtime>();
    explicit Stage(const QString& movie)
        : forest(shot(movie, dir.filePath("Forest.mov"), wood)), meadow(shot(movie, dir.filePath("Meadow.mov"), field)), song(dir.filePath("Song.wav")) {
        aureon::creative::writeStereo(song, tune(3, .4, 5));
        runtime->vault = std::make_shared<Memory>();
    }
    aureon::desktop::Paths paths(const QString& movie, const QString& ears = {}) const {
        return {movie, dir.filePath("movies"), dir.filePath("cache"), dir.filePath("prefs.ini"), runtime, ears};
    }
};
// A service that plays any score as one tune.
struct Concert {
    QMutex lock;
    QList<QJsonObject> asked;
    QByteArray piece;
    bool refuse = false;
    std::atomic_bool finished = true;
    Concert(Stage& set, const QByteArray& played) {
        const auto file = set.dir.filePath("piece.wav");
        aureon::creative::writeStereo(file, played);
        piece = contents(file);
        set.runtime->wire = [this](const aureon::providers::Packet& packet, const aureon::media::Work&) { return answer(packet); };
    }
    aureon::providers::Reply answer(const aureon::providers::Packet& packet) {
        const QMutexLocker held(&lock);
        const auto reply = [](const QJsonObject& body) { return aureon::providers::Reply{200, QJsonDocument(body).toJson(), 0}; };
        if (packet.method == "POST") {
            if (refuse)
                return {422, "{}", 0};
            check(packet.url.path() == "/elevenlabs/music/v2.5", "The score is ordered where it is played");
            asked << QJsonDocument::fromJson(packet.body).object();
            return reply({{"request_id", QString("score-%1").arg(asked.size())}});
        }
        if (packet.url.path().endsWith("/status"))
            return reply({{"status", finished ? "COMPLETED" : "IN_PROGRESS"}});
        if (packet.url.path().contains("/requests/"))
            return reply({{"audio", QJsonObject{{"url", "https://v3.fal.media/score.wav"}}}});
        return {200, piece, 0};
    }
};
