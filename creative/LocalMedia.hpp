#pragma once
#include "media/Engine.hpp"
namespace aureon::creative {
QStringList soundChoices();
// Sound as models want to hear it: a WAV file in one channel at 24 kHz.
QByteArray voiceWave(const QByteArray& pcm);
// `note` is kept inside the file under a name of our own, where players do not look.
void writeStereo(const QString& path, const QByteArray& pcm, const QByteArray& note = {});
QByteArray noteIn(const QString& path);
void writeSound(const QString& path, const QString& type, Sample samples, int seed,
                const media::Work& work = {});
void writeMotion(const QString& path, int frames, Rate rate, const std::function<QImage(int)>& draw,
                 const media::Work& work = {}, QSize size = {1280, 720});
} // namespace aureon::creative
