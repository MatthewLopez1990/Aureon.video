#pragma once
#include "creative/Clearing.hpp"
#include "creative/Narrator.hpp"
#include "media/Composition.hpp"

// The sounds of a cut while a job works on them, shared by the narrator and the score.
namespace aureon::desktop {
class Workspace;
// Opens each recording once and lifts its voice once.
class Tape {
  public:
    Tape(QString folder, Library library, media::PreviewMap open, media::Engine engine, media::Work work);
    const media::PreviewPtr& opened(const Id& source);
    const QByteArray& sound(const Id& source) { return opened(source)->pcm; }
    const QByteArray& voice(const Id& source);
    QByteArray voice(const creative::Line& line) { return voice(line.source).mid(line.at.first * 4, line.at.size() * 4); }
    const Library& files() const { return library; }
    // Saves a sound that was made from `source` with the project. `kind` ends its name.
    MediaFile keep(const Id& source, const QByteArray& pcm, const QString& kind);

  private:
    QString folder;
    Library library;
    media::PreviewMap open;
    media::Engine engine;
    media::Work work;
    std::map<Id, QByteArray> voices;
};
// What a cut needs to play without the music of its own shots.
struct Cleared {
    creative::Clearing known;
    std::map<Id, Source> now;        // What plays in place of each sound that had music in it.
    std::vector<MediaFile> incoming; // New sounds, which the project does not have yet.
    Speech words;                    // They say what the old ones say.
    int locked = 0;                  // Shots that keep their sound because their track is locked.
};
// Listens to every sound the shots came with, once. `made` leads narrated sounds back to their recordings.
Cleared clearMusic(Tape&, const Sequence&, creative::Clearing known, const std::map<Id, Id>& made, const Speech&, const media::Work&);
// Saves new sounds with the project before an edit plays them. A cut may use only some of them, and the next one finds
// the rest here.
void keepSounds(Workspace&, const std::vector<MediaFile>&, const creative::Clearing&);
} // namespace aureon::desktop
