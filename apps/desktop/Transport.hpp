#pragma once
#include "media/Engine.hpp"
#include <QObject>
#include <QThread>

namespace aureon::desktop {
class FrameReader;
class PlaybackClock;

class Transport : public QObject {
    Q_OBJECT
    Q_PROPERTY(int position READ position NOTIFY moved)
    Q_PROPERTY(QString timecode READ timecode NOTIFY moved)
    Q_PROPERTY(bool playing READ playing NOTIFY stateChanged)
    Q_PROPERTY(bool playingRange READ playingRange NOTIFY stateChanged)
    Q_PROPERTY(double rate READ rate NOTIFY stateChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY stateChanged)
    Q_PROPERTY(bool audible READ audible NOTIFY stateChanged)
    Q_PROPERTY(QImage picture READ picture NOTIFY pictureChanged)
    Q_PROPERTY(int presented READ presented NOTIFY pictureChanged)
  public:
    explicit Transport(QObject* parent = nullptr);
    ~Transport() override;
    void setClip(const Plan& plan, media::PreviewPtr preview, int position = 0);
    void clear();
    int position() const { return cursor; }
    QString timecode() const;
    bool playing() const { return running; }
    bool playingRange() const { return running && stopFrame >= 0; }
    int rangeEnd() const { return stopFrame; }
    double rate() const { return playbackRate; }
    bool muted() const { return silent; }
    bool audible() const { return audioClock; }
    QImage picture() const { return image; }
    int presented() const { return displayed; }
    void setMuted(bool muted);
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void playRange(int first, int end);
    Q_INVOKABLE void shuttle(int direction);
    Q_INVOKABLE void pause();
    Q_INVOKABLE void seek(int position);
    Q_INVOKABLE void step(int frames);
    void previewFrom(media::PreviewPtr other, int frame);
    Q_INVOKABLE void previewSource(int frame);

  signals:
    void stateChanged();
    void rangeFinished();
    void moved();
    void pictureChanged();
    void warning(QString message);
    void clockObserved(int position, qint64 sample, qint64 elapsedUs, int underruns, bool hardware,
                       bool ended);

  private:
    void play(int end = -1);
    void move(int position);
    quint64 leaveFor();
    void request(int frame);
    void showFrame(quint64 generation, int sourceFrame, QImage result, QString error);
    void tick(quint64 generation, int position, bool audio, bool ended, qint64 sample, qint64 elapsedUs,
              int underruns);

    QThread readerThread, clockThread;
    FrameReader* reader;
    PlaybackClock* clock;
    std::optional<Plan> plan;
    media::PreviewPtr source;
    QImage image;
    int cursor = 0, displayed = -1;
    int stopFrame = -1;
    quint64 transportGeneration = 0;
    quint64 visit = 0; // The request that shows another clip's frame instead of the cut.
    double playbackRate = 1.0;
    bool running = false, silent = false, audioClock = false;
};
} // namespace aureon::desktop
