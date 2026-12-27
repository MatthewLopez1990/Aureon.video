#pragma once
#include "media/Repair.hpp"
#include <QJsonObject>
#include <QStringList>

// Change a finished shot in place. The clip keeps its length, position, look and sound.
namespace aureon::creative {
// The frames of a source file one picture clip shows, and how much of that file a repaired copy
// needs. Long recordings are not written out again for a few seconds of repair.
struct Footage {
    Span shown;   // Source frames on the timeline.
    Span written; // Source frames kept in the repaired copy.
    int shift = 0; // Clip frames the picture range moves down in the copy.
};
Footage footageOf(const Clip& clip, Rate project);
// Where a source frame first appears on the timeline.
int timelineFrame(const Clip& clip, Rate project, int sourceFrame);
// The same clip showing a repaired copy. Its original sound keeps playing.
Clip withPicture(const Clip& clip, const Source& repaired, const Footage& footage);

// Every piece of one continuous shot, in order. Splitting a shot to change its speed or look does not
// make it two shots.
std::vector<Clip> wholeShot(const Sequence& sequence, const Id& clip);
// Show one new picture in the place of all its pieces. Sound, look and length stay.
Edits remakeShot(const Sequence& sequence, const Id& clip, const Source& take);

QString describe(const media::Glitch& glitch);
// A shot scanned in pieces, so memory stays small for long footage.
QList<media::Glitch> scanMotion(const media::Preview& preview, Span frames, const media::Work& work);

// What an assistant that watched the frames suggests. Frames count from the start of the shot.
struct ShotAdvice {
    enum class Way { Smooth, Edit, Remake, Leave } way = Way::Leave;
    QList<media::Glitch> remove;
    Span range;
    QString prompt, note;
    bool newOpening = false; // The first frame itself is wrong, so a new take must not start on it.
};
// What a video model is asked for. The filmmaker's words always lead. Detail is the description of the
// shot, or instructions an assistant wrote, and gives way when the model accepts little text.
struct ShotOrder {
    QString direction, detail;
    enum Kind { Edit, SameOpening, NewOpening } kind = Edit;
};
QString shotOrder(const ShotOrder& order, int limit);
// New footage before a shot is made from its first frame outward, then joined in reverse. Ask the model
// for that direction: the subject goes back the way it came, and the opening is the last thing seen.
QString leadInOrder(const QString& opening, bool empty);
// The words of an order without the rules and picture numbers meant for one model.
QString describedBy(QString order);
// The request is about how the shot begins, which a take pinned to its old first frame cannot change.
bool changesOpening(const QString& direction);
struct ShotQuestion {
    QString request;
    int frames = 0, playhead = 0;
    double fps = 24;
    QList<media::Glitch> suspects; // From the local scan, counted from the start of the shot.
    QString description = {};      // What the shot was generated from, if it was.
    QList<int> speeds = {};        // Percent, for each piece of the shot.
    bool repaired = false;         // Smoothing was already tried.
};
QString shotInstructions();
QString shotMaterial(const ShotQuestion& question);
QJsonObject shotSchema();
ShotAdvice parseAdvice(const QByteArray& json, const ShotQuestion& question);
// Which frames to show. Every frame near a suspect or the playhead, and an even sample of the rest.
QList<int> framesToShow(const ShotQuestion& question, int most);
// How a sheet of frames is laid out. A close-up shows only part of the picture, larger.
struct SheetLayout {
    int columns = 6, rows = 5, width = 256;
    QRectF area = {0, 0, 1, 1};
};
QList<QByteArray> shotSheets(const media::Preview& preview, Span shown, const QList<int>& frames,
                             const SheetLayout& layout, const media::Work& work);
// The whole picture of the shot, then close-ups of a small moving subject.
QList<QByteArray> shotPictures(const media::Preview& preview, Span shown, const ShotQuestion& question,
                               const media::Work& work);
} // namespace aureon::creative
