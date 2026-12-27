#pragma once
#include "core/edit/Speech.hpp"
#include "media/Engine.hpp"

namespace aureon::creative {
// The language is supported, but its model has not been downloaded to this computer yet.
class LanguageNeeded : public std::runtime_error {
  public:
    using std::runtime_error::runtime_error;
};
// Turns the 48 kHz stereo sound of one source into timed words, entirely on this computer.
// An empty language follows the system.
struct Listener {
    QString program, language;
    bool download = false;
    static QString systemProgram();
    Transcript hear(const QByteArray& pcm, const media::Work& work) const;
};
Transcript parseHeard(const QByteArray& json, Sample length);

// Words belong to the footage, not to one cut. They are saved once per source beside the edit
// history, so undo never discards a transcript.
constexpr auto speechKey = "speech";
std::string encodeSpeech(const Speech&);
Speech decodeSpeech(const std::string&);
} // namespace aureon::creative
