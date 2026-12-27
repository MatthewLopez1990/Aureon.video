#pragma once
#include "media/Engine.hpp"
namespace aureon::creative {
QStringList soundChoices();
void writeStereo(const QString& path, const QByteArray& pcm);
void writeSound(const QString& path, const QString& type, Sample samples, int seed,
                const media::Work& work = {});
void writeMotion(const QString& path, int frames, Rate rate, const std::function<QImage(int)>& draw,
                 const media::Work& work = {}, QSize size = {1280, 720});
} // namespace aureon::creative
