#pragma once
#include "Checks.hpp"
#include "providers/Connections.hpp"
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <atomic>

namespace shot_test {
using namespace aureon;
using namespace aureon::providers;
struct Memory final : Vault {
    void save(const QString&, const QByteArray&) override {}
    void remove(const QString&) override {}
    QByteArray read(const QString&) override { return "test-key"; }
};
inline void ffmpeg(const QStringList& args) {
    check(QProcess::execute(QStringLiteral(FFMPEG_PATH), QStringList{"-v", "error", "-y"} + args) == 0,
          "Prepare test footage");
}
// A shot whose motion goes back four frames at frame 60, the way an uneven extension would.
inline QString glitched(const QString& sample, const QString& folder) {
    const auto moving = folder + "/moving.mov", path = folder + "/fox.mov";
    ffmpeg({"-i", sample, "-filter_complex",
            "testsrc=size=360x240:rate=24[box];[0:v][box]overlay=x='60+n*7':y=220:shortest=1", "-t", "5",
            "-c:v", "libx264", "-crf", "12", "-pix_fmt", "yuv420p", "-c:a", "pcm_s16le", moving});
    ffmpeg({"-i", moving, "-i", moving, "-filter_complex",
            "[0:v]trim=end_frame=60,setpts=PTS-STARTPTS[a];[1:v]trim=start_frame=56:end_frame=116,"
            "setpts=PTS-STARTPTS[b];[a][b]concat=n=2:v=1[v]",
            "-map", "[v]", "-map", "0:a", "-c:v", "libx264", "-crf", "10", "-pix_fmt", "yuv420p", "-c:a",
            "pcm_s16le", path});
    return path;
}
// A connected ChatGPT and a fal account that answers every video edit with a red picture.
struct Service {
    std::shared_ptr<Runtime> runtime = std::make_shared<Runtime>();
    std::atomic_int orders = 0, uploads = 0, remakes = 0;
    std::atomic_bool refuse = false; // Turn the next paid order down.
    std::atomic_bool hold = false;   // Keep an order running until this is cleared.
    QList<QJsonObject> drawings; // Read only while no job is running.
    QList<std::pair<QString, QJsonObject>> films; // New shots from words or references, with their model.
    Service(const QString& folder, const QString& client) {
        const auto red = folder + "/red.mp4";
        ffmpeg({"-f", "lavfi", "-i", "color=red:size=1280x720:rate=24:d=5", "-c:v", "libx264", "-pix_fmt",
                "yuv420p", red});
        QFile result(red);
        check(result.open(QIODevice::ReadOnly), "Read the edited shot");
        const auto movie = result.readAll();
        runtime->clients = {folder + "/signins", client, client, {}};
        runtime->vault = std::make_shared<Memory>();
        QDir().mkpath(folder + "/signins/chatgpt");
        QFile mode(folder + "/signins/chatgpt/mode");
        check(mode.open(QIODevice::WriteOnly) && mode.write("project") == 7, "Fixture");
        mode.close();
        QImage picture(1344, 768, QImage::Format_RGB32);
        picture.fill(Qt::blue);
        QBuffer drawn;
        check(drawn.open(QIODevice::WriteOnly) && picture.save(&drawn, "PNG"), "Prepare a drawing");
        runtime->wire = [this, movie, blue = drawn.data()](const Packet& packet, const media::Work&) {
            if (packet.url.path().contains("initiate"))
                return Reply{200, R"({"upload_url":"https://v3.fal.media/up","file_url":"https://v3.fal.media/in.mp4"})"};
            if (packet.method == "PUT") {
                ++uploads;
                return Reply{200, {}};
            }
            // An image model answers with a blue widescreen picture.
            if (packet.url.path().contains("nano-banana")) {
                if (packet.method == "POST") {
                    drawings << QJsonDocument::fromJson(packet.body).object();
                    return Reply{200, R"({"request_id":"drawing)" + QByteArray::number(drawings.size()) +
                                          R"("})"};
                }
                if (packet.url.path().endsWith("/status"))
                    return Reply{200, R"({"status":"COMPLETED"})"};
                return Reply{200, R"({"images":[{"url":"https://v3.fal.media/drawing.png"}]})"};
            }
            if (packet.url.path().endsWith("drawing.png"))
                return Reply{200, blue};
            if (packet.method == "POST" && refuse)
                return Reply{422, R"({"detail":"The provider could not make this clip."})"};
            if (packet.method == "POST") {
                const auto sent = QJsonDocument::fromJson(packet.body).object();
                if (packet.url.path().endsWith("/text-to-video") ||
                    packet.url.path().endsWith("/reference-to-video") ||
                    (packet.url.path().endsWith("/edit") && !sent["prompt"].toString().startsWith("Make it snow."))) {
                    films.append({packet.url.path(), sent});
                    return Reply{200, R"({"request_id":"film1"})"};
                }
                if (packet.url.path().endsWith("/image-to-video")) {
                    check(sent["prompt"].toString().startsWith("Keep the box moving right.") &&
                              sent["prompt"].toString().contains("Evening snow falls") &&
                              sent["duration"].toVariant().toInt() == 5 && !sent["generate_audio"].toBool() &&
                              (sent["start_image_url"].toString() + sent["image_url"].toString())
                                  .startsWith("https://v3.fal.media/"),
                          "Order the new shot that was approved");
                    ++remakes;
                } else
                    check(packet.url.path() == "/kling/v4/video-to-video/edit" &&
                              sent["prompt"].toString().startsWith("Make it snow.") &&
                              sent["video_url"] == "https://v3.fal.media/in.mp4",
                          "Order the edit that was approved");
                ++orders;
                return Reply{200, R"({"request_id":"edit1"})"};
            }
            if (packet.url.host() == "v3.fal.media")
                return Reply{200, movie};
            if (packet.url.path().endsWith("/status"))
                return Reply{200, hold ? R"({"status":"IN_PROGRESS"})" : R"({"status":"COMPLETED"})"};
            return Reply{200, R"({"video":{"url":"https://v3.fal.media/out.mp4"}})"};
        };
    }
};
} // namespace shot_test
