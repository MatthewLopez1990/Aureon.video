#pragma once
#include "media/Engine.hpp"
#include <QAudioSink>
#include <QBuffer>
#include <QCache>
#include <QElapsedTimer>
#include <QTimer>

namespace aureon::desktop {
class PlaybackClock final : public QObject {
    Q_OBJECT
  public:
    PlaybackClock();
    void begin(quint64 generation, Plan plan, media::PreviewPtr media, int frame, bool mute,
               double speed = 1.0);
    void stop();
  signals:
    void advanced(quint64 generation, int position, bool audio, bool ended, qint64 sample,
                  qint64 elapsedUs, int underruns);
    void silentFallback(quint64 generation);

  private:
    bool startAudio();
    void tick();
    void resetSink();

    QTimer timer{this};
    QElapsedTimer elapsed;
    std::optional<Plan> plan;
    media::PreviewPtr media;
    QBuffer data{this};
    std::unique_ptr<QAudioSink> sink;
    quint64 generation = 0;
    Sample start = 0, last = 0;
    qint64 lastProgress = 0;
    double speed = 1.0;
    int previous = -1, underruns = 0;
};

class FrameReader final : public QObject {
    Q_OBJECT
  public:
    // Requests older than `oldest` belong to a moment the viewer has left. During playback the
    // two drift apart, and a frame that took too long is still worth showing.
    std::atomic<quint64> newest{0}, oldest{0};
    void decode(quint64 generation, media::PreviewPtr preview, int frame, bool prefetch);
  signals:
    void ready(quint64 generation, int frame, QImage picture, QString message);

  private:
    QImage get(int frame);
    QCache<int, QImage> recent{128 * 1024};
    std::weak_ptr<const media::Preview> current;
};
} // namespace aureon::desktop
