#pragma once
#include "providers/Jobs.hpp"
namespace aureon::creative {
QByteArray referencePng(const QString& folder, const Reference& ref, const media::Work& work);
QByteArray illustrationInput(const QString& folder, const QString& prompt, const References& refs,
                             const media::Work& work);
QImage decodeIllustration(const QByteArray& bytes);
providers::Result drawReference(const providers::Workload& input, const media::Work& work);
} // namespace aureon::creative
