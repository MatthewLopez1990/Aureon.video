#pragma once
#include "providers/Jobs.hpp"

namespace aureon::creative {
QList<QImage> motionPictures(const QString& folder, const References& references,
                             const media::Work& work);
void renderTitle(const QString& folder, const Shot& card, const QString& path, const media::Work& work,
                 const QString& aspectRatio = "16:9");
// The voice the listener chose for this computer. It costs nothing, so a narration can be tried out first.
// Writes one channel at 48 kHz.
void speakLine(const QString& file, const QString& text, const media::Work& work);
providers::Result localResult(const providers::Workload&, const media::Engine&, const media::Work&);
providers::Result acceptOutput(const providers::Workload&, const media::Engine&, const QString& file,
                               const media::Work&);
Take importFootage(const QString& folder, const Shot& card, const media::Engine& engine,
                   const QString& path, const media::Work& work);
media::Asset materialize(const QString& folder, const Take&, const media::Engine&, const media::Work&);
} // namespace aureon::creative
