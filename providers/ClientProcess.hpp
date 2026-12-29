#pragma once
#include "Subscriptions.hpp"
#include <QElapsedTimer>
#include <QProcess>
#include <QTemporaryDir>

namespace aureon::providers::client {
class Process {
  public:
    Process(const QString& executable, const QString& profile, const Gate&, const media::Work&,
            int patience = 300);
    ~Process();
    void start(const QStringList& args);
    void send(const QByteArray& bytes);
    QByteArray line();
    QByteArray finish(const QStringList& args, const QByteArray& input = {}, bool status = false);
    QString directory() const { return scratch.path(); }
    const QString profile;

  private:
    void check() const;
    const QString program;
    const int patience; // Seconds.
    Gate online;
    media::Work work;
    QTemporaryDir scratch;
    QElapsedTimer elapsed;
    QProcess process;
};
SdkReply identify(const SdkRequest&, const QString& id, const QString& workspace, const QString& plan);
SdkReply chatgpt(Process&, const SdkRequest&, const std::function<bool(const QUrl&)>& browse);
} // namespace aureon::providers::client
