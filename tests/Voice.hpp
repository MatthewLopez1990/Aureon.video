#pragma once
#include "Checks.hpp"
#include <QDataStream>
#include <QFile>
#include <cmath>

// A synthetic voice and a stand-in for the speech model that always hears the same words.
inline void write(const QString& path, const QByteArray& body, bool program = false) {
    QFile file(path);
    check(file.open(QIODevice::WriteOnly) && file.write(body) == body.size(), "Stage a file");
    file.close();
    if (program)
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
}
// Six seconds: two of sound, two of silence, two of sound.
inline void writeVoice(const QString& path) {
    QByteArray data;
    QDataStream out(&data, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    for (int i = 0; i < 6 * 48000; ++i)
        out << qint16(i / 96000 == 1 ? 0 : 9000 * std::sin(i * .04));
    QByteArray head;
    QDataStream wav(&head, QIODevice::WriteOnly);
    wav.setByteOrder(QDataStream::LittleEndian);
    wav.writeRawData("RIFF", 4);
    wav << quint32(36 + data.size());
    wav.writeRawData("WAVEfmt ", 8);
    wav << quint32(16) << quint16(1) << quint16(1) << quint32(48000) << quint32(96000) << quint16(2)
        << quint16(16);
    wav.writeRawData("data", 4);
    wav << quint32(data.size());
    write(path, head + data);
}
// The picture's own sound is ten seconds long and has no speech in it.
inline void writeListener(const QString& helper) {
    write(helper, R"SH(#!/bin/sh
test "$1" = --download && shift && touch "$0.installed"
test -e "$0.installed" || exit 78
size=$(wc -c < "$1")
if test "$size" -gt 250000; then echo '{"words":[]}'; exit 0; fi
echo '{"words":[[0.0,0.5,"Good"],[0.5,1.0,"morning,"],[1.0,1.5,"um,"],[1.5,2.0,"everyone."],[4.0,5.0,"Let us"],[5.0,6.0,"begin."]]}'
)SH",
          true);
}
