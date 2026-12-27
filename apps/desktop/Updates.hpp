#pragma once
#include "SelfUpdate.hpp"
#include <QObject>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <functional>

namespace aureon::desktop {
struct UpdateResult {
    enum Kind { Ready, Manual, Failed } kind;
    QString detail; // The version that is ready, or why there is none.
};
// The parts that leave this process, so tests can answer for them.
struct UpdateSteps {
    using Reply = std::function<void(QByteArray)>;
    std::function<void(Reply)> lookup = {};
    // Runs away from the window. Download a release, check it and leave it ready.
    std::function<UpdateResult(const Release&, const media::Work&)> get = {};
};
UpdateSteps systemUpdateSteps(QObject* owner);
#ifdef Q_OS_MACOS
// Save a file with the Mac's own download tool, so nothing else has to be installed. Throws when it
// stops.
void fetchRelease(const QUrl& from, const QString& path, qint64 bytes, const media::Work& work);
#endif

// Finds a new version, gets it in the background and keeps it ready for the next quit.
class Updates final : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY changed)
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(int progress READ progress NOTIFY changed)
    Q_PROPERTY(bool automatic READ automatic WRITE setAutomatic NOTIFY changed)
    Q_PROPERTY(bool restarting MEMBER restartWanted NOTIFY changed)
    Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
    Q_PROPERTY(QString latestVersion READ latestVersion NOTIFY changed)
    Q_PROPERTY(QString readyVersion MEMBER waiting NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
  public:
    using Reply = UpdateSteps::Reply;
    explicit Updates(UpdateSteps steps = {}, QObject* parent = nullptr);
    ~Updates() override;
    bool running() const { return stage == Stage::Checking || stage == Stage::Getting; }
    bool available() const { return newerVersion(latest.version, currentVersion()); }
    bool ready() const { return !waiting.isEmpty(); }
    int progress() const { return percent; }
    bool automatic() const { return hourly; }
    void setAutomatic(bool on);
    bool restarting() const { return restartWanted; }
    QString currentVersion() const;
    QString latestVersion() const { return latest.version; }
    QString message() const;
    QUrl releaseUrl() const;
    // Look now and then every few hours while the app is open.
    void begin(int firstMilliseconds = 15000);
    Q_INVOKABLE void check();
    Q_INVOKABLE void openRelease();

  signals:
    void changed();
    void prepared(QString version);

  private:
    enum class Stage { Idle, Checking, Current, Unknown, Manual, Getting, Ready, Failed };
    void received(const QByteArray& json);
    void get();
    void finished(const UpdateResult& result);
    void show(Stage next);
    UpdateSteps steps;
    Release latest;
    QString issue, waiting; // The version that installs on quit.
    Stage stage = Stage::Idle;
    media::Work work;
    QTimer clock;
    QThreadPool worker;
    quint64 attempt = 0;
    int percent = 0;
    bool hourly = true, begun = false, restartWanted = false;
};
} // namespace aureon::desktop
