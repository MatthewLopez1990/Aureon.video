#pragma once
#include "core/edit/Speech.hpp"
#include "core/project/ProjectView.hpp"
#include "media/Seam.hpp"
#include <QByteArray>
#include <QList>
#include <QSize>
#include <QString>

// What an editor looks and listens for once more before a film goes out.
namespace aureon::creative {
struct Book;
inline constexpr double onlineLoudness = -14; // LUFS, where YouTube plays sound.
// One edit that takes a problem away. It is only offered after it was tried on the cut.
struct Fix {
    QString label;
    Edit edit;
};
struct Finding {
    enum class Kind {
        Motion,
        Black,
        Blink,
        Clipping,
        Loudness,
        // The timeline.
        Repeat,
        Beneath,
        Sync,
        Dissolve,
        Unseen,
        Hurried,
        Solo,
        // Footage, mostly from AI models.
        Replay,
        Color,
        Freeze,
        Dark,
        Cast,
        // Sound.
        Click,
        Cutoff,
        Dropout,
        Jump,
        OneSided,
        Phase,
        // The finished file.
        Bars,
        Edge,
        Soft,
        FrameRate,
        Captions,
    } kind;
    int at = 0, frames = 0; // On the timeline.
    Id clip = {};           // The shot to open, when one is to blame.
    QString text, advice;
    std::optional<Fix> fix = {};
    // True for the mix as a whole, which has no moment to show.
    bool whole() const {
        return kind == Kind::Loudness || kind == Kind::OneSided || kind == Kind::Phase;
    }
};
// Black moments and shots too short to see.
QList<Finding> checkPicture(const Sequence& cut);
// Slips of the hand: frames shown twice, sound out of step, transitions and titles that do nothing.
QList<Finding> checkTimeline(const Sequence& cut);
// Interleaved 16-bit stereo at 48 kHz, starting with the first frame of the cut.
QList<Finding> checkSound(const QByteArray& mix, Rate rate);
// Places in the same mix where a clip starts or ends: clicks, holes and sound that stops dead.
QList<Finding> checkSoundEdits(const Sequence& cut, const QByteArray& mix);
// How loud a clip plays, from its own source. Nothing for a clip that is short or shaped by hand.
std::optional<double> clipLoudness(const Clip& clip, Rate rate, const QByteArray& source);
// Neighbors on one track with very different loudness.
QList<Finding> checkLevels(const Sequence& cut, const std::map<Id, double>& loudness);
// Bars, uncovered edges, enlarged pictures and uneven frame rates in a film of this size.
QList<Finding> checkDelivery(const Sequence& cut, const Library& files, QSize canvas);
std::optional<Finding> checkCaptions(const Sequence& cut, const Speech& speech);
// Shots made from another version of a reference picture than the rest of the film.
QList<Finding> checkCast(const Sequence& cut, const Library& files, const Book& book);
// One line for each shot. Glitches count source frames.
std::optional<Finding> checkMotion(const Clip& clip, Rate rate, QList<media::Glitch> glitches);
// The first and the last source frames a shot shows. Finds black footage and a frozen ending.
std::optional<Finding> checkOpening(const Sequence& cut, const Clip& clip, const media::Strip& head);
std::optional<Finding> checkEnding(const Sequence& cut, const Clip& clip, const media::Strip& tail);
// The picture that ends where this clip starts, if both could be one shot made in two parts.
const Clip* continuedFrom(const Sequence& cut, const Clip& clip);
// Does a continuation carry on, or show a moment again or in another color?
QList<Finding> checkJoin(const Sequence& cut, const Clip& clip, const media::Strip& before,
                         const media::Strip& head);
} // namespace aureon::creative
