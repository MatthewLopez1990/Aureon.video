#include "Checks.hpp"
#include "creative/Listener.hpp"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>
#include <cmath>
using namespace aureon;
using namespace aureon::creative;

namespace {
QByteArray tone(double seconds) {
    QByteArray pcm(qsizetype(seconds * sampleRate) * 4, 0);
    auto* samples = reinterpret_cast<qint16*>(pcm.data());
    for (qsizetype i = 0; i < pcm.size() / 2; ++i)
        samples[i] = qint16(8000 * std::sin(double(i / 2) * .05));
    return pcm;
}
#ifndef Q_OS_WIN
QString helper(const QTemporaryDir& folder, const QByteArray& body) {
    static int count = 0;
    const auto path = folder.filePath(QString("helper%1").arg(++count));
    QFile file(path);
    check(file.open(QIODevice::WriteOnly), "stage helper");
    file.write("#!/bin/sh\n" + body + "\n");
    file.close();
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return path;
}
void helperContract() {
    QTemporaryDir folder;
    QList<int> progress;
    media::Work work;
    work.progress = [&](int value) { progress << value; };
    // The helper sees one 16 kHz mono file and the chosen language, and nothing else.
    const auto log = folder.filePath("arguments");
    const auto fake =
        helper(folder, "echo \"$#|$2|$(head -c 40 \"$1\" | od -An -t u2 | tr -s ' \\n' ' ')\" >'" +
                           log.toUtf8() +
                           "'\necho 40 >&2\nprintf '{\"language\":\"en-US\",\"words\":"
                           "[[0.5,1.0,\"Hello\"],[1.0,9.0,\" there. \"],[1.2,1.3,\"\"]]}'");
    const auto words = Listener{fake, "en-US", false}.hear(tone(2), work);
    check(words == Transcript{{24000, 48000, "Hello"}, {48000, 96000, "there."}},
          "Words arrive on the source clock and never pass its end");
    check(progress.contains(40), "Long recordings report progress");
    QFile seen(log);
    check(seen.open(QIODevice::ReadOnly), "helper ran");
    const auto line = seen.readAll();
    check(line.startsWith("2|en-US|") && line.contains(" 1 1 16000 0 "), line.toStdString());

    const auto fails = [&](const char* body, const char* reason) {
        rejects([&] { Listener{helper(folder, body), {}, false}.hear(tone(1), {}); }, reason);
    };
    fails("exit 77", "macOS 26");
    fails("exit 79", "another language");
    fails("exit 3", "could not be transcribed");
    fails("kill -9 $$", "could not be transcribed");
    fails("echo nonsense", "could not be read");
    fails("printf '{\"words\":[[2,1,\"x\"]]}'", "invalid times");
    bool asked = false;
    try {
        Listener{helper(folder, "exit 78"), {}, false}.hear(tone(1), {});
    } catch (const LanguageNeeded&) {
        asked = true;
    }
    check(asked, "A missing language model is offered, never downloaded silently");
    const auto downloads = helper(folder, "test \"$1\" = --download || exit 78\necho '{\"words\":[]}'");
    check(Listener{downloads, "fr-FR", true}.hear(tone(1), {}).empty(),
          "An approved download continues");

    media::Work stopped;
    std::unique_ptr<QThread> stopper(QThread::create([&] {
        QThread::msleep(150);
        stopped.cancel();
    }));
    stopper->start();
    QElapsedTimer clock;
    clock.start();
    rejects([&] { Listener{helper(folder, "exec sleep 20"), {}, false}.hear(tone(1), stopped); },
            "ancel");
    stopper->wait();
    check(clock.elapsed() < 5000, "Cancelling stops the helper");
}
#endif
void storage() {
    const Speech speech{{"a", {{10, 20, "Caf\xc3\xa9,"}, {20, 40, "\"quoted\""}}}, {"silent", {}}};
    check(decodeSpeech(encodeSpeech(speech)) == speech,
          "Words survive saving, and so does known silence");
    check(decodeSpeech({}).empty(), "Older projects have no words");
    rejects([] { decodeSpeech("{\"version\":2,\"sources\":{}}"); }, "newer version");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([] {
        storage();
        rejects([] { Listener{}.hear(tone(1), {}); }, "import an SRT");
#ifndef Q_OS_WIN
        helperContract();
#endif
    });
}
