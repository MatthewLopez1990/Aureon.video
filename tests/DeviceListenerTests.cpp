// Runs Apple's on-device speech model on a voice made by this Mac. Skipped where either is missing.
#include "Checks.hpp"
#include "creative/Listener.hpp"
#include "media/Codec.hpp"
#include <QCoreApplication>
#include <QProcess>
#include <QTemporaryDir>
#include <QTextStream>
using namespace aureon;
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const auto program = creative::Listener::systemProgram();
    QTemporaryDir folder;
    const auto voice = folder.filePath("voice.wav"), pcm = folder.filePath("voice.pcm");
    if (program.isEmpty() || QProcess::execute(program, {"--available", "en-US"}) != 0 ||
        QProcess::execute("/usr/bin/say",
                          {"--data-format=LEI16@48000", "-o", voice,
                           "Today we are building a deck. [[slnc 1500]] It might rain."}) != 0 ||
        QProcess::execute(media::encoder(), {"-v", "error", "-i", voice, "-f", "s16le", "-ar", "48000",
                                             "-ac", "2", pcm}) != 0)
        return 77;
    return runTests([&] {
        QFile sound(pcm);
        check(sound.open(QIODevice::ReadOnly), "voice");
        Transcript words;
        try {
            words = creative::Listener{program, "en-US", false}.hear(sound.readAll(), {});
        } catch (const creative::LanguageNeeded&) {
            std::exit(77);
        }
        std::string line;
        for (const auto& word : words)
            line += word.text + " ";
        QTextStream(stdout) << QString::fromStdString(line) << Qt::endl;
        check(line.find("deck") != line.npos && line.find("rain") != line.npos, "Heard both sentences");
        const auto deck = std::ranges::find_if(
            words, [](const Word& w) { return w.text.find("deck") != w.text.npos; });
        check(deck + 1 < words.end() && (deck + 1)->start - deck->end > sampleRate,
              "The pause between sentences is timed");
    });
}
