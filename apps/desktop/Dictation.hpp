#pragma once
#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>
#include <functional>
#include <memory>

namespace aureon::desktop {
struct SpeechUpdate {
    enum Kind { Started, Level, Partial, Final, Failure } kind;
    QString text = {};
    double level = 0;
};
class SpeechInput {
  public:
    // Sessions report on the application thread. No samples leave the native input.
    using Sink = std::function<void(SpeechUpdate)>;
    virtual ~SpeechInput() = default;
    virtual void begin(Sink) = 0;
    virtual void stop() = 0;
    virtual void cancel() = 0;
};
std::unique_ptr<SpeechInput> systemSpeech();

class Dictation final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool supported READ supported CONSTANT)
    Q_PROPERTY(QObject* target READ target NOTIFY changed)
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString words READ words NOTIFY changed)
    Q_PROPERTY(double level READ level NOTIFY meterChanged)
    Q_PROPERTY(int seconds READ seconds NOTIFY meterChanged)
  public:
    explicit Dictation(std::unique_ptr<SpeechInput> input, QObject* parent = nullptr);
    ~Dictation() override;
    bool supported() const { return bool(capture); }
    QObject* target() const { return destination; }
    QString state() const { return phase; }
    QString words() const { return transcript; }
    double level() const { return amplitude; }
    int seconds() const { return duration; }
    Q_INVOKABLE void begin(QObject* field);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void cancel();

  signals:
    void changed();
    void meterChanged();
    void insertText(QObject* field, int first, int last, QString text);

  private:
    void receive(const SpeechUpdate& update);
    void commit(QString text);
    void fail(const QString& reason);
    void release();
    std::unique_ptr<SpeechInput> capture;
    QPointer<QObject> destination;
    QMetaObject::Connection removed;
    QString phase = "idle", transcript, original;
    int first = 0, last = 0, duration = 0;
    quint64 generation = 0;
    double amplitude = 0;
    QTimer clock;
    QElapsedTimer elapsed;
};
} // namespace aureon::desktop
