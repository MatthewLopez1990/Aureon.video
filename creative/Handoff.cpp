#include "Handoff.hpp"
#include "media/Codec.hpp"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>
#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <optional>
#include <ranges>
#include <set>
#include <tuple>

namespace aureon::creative {
namespace {
using media::ensure;

// Names come from files and people. They stay on one line in every format.
QString plain(QString text) {
    for (auto& letter : text)
        if (letter.category() == QChar::Other_Control || letter == QChar::LineSeparator ||
            letter == QChar::ParagraphSeparator)
            letter = ' ';
    return text.simplified();
}
QString plain(const std::string& text) {
    return plain(QString::fromStdString(text));
}
QString fileName(const MediaFile& file) {
    static const QRegularExpression folder(R"([/\\])");
    const auto name = plain(QString::fromStdString(file.name).split(folder).last());
    return name.isEmpty() ? "Unnamed file" : name;
}
QString baseName(const MediaFile& file) {
    const auto name = fileName(file);
    const auto dot = name.lastIndexOf('.');
    return dot > 0 ? name.left(dot) : name;
}
const MediaFile* fileFor(const ProjectView& view, const Source& source) {
    const auto found = view.library.find(source.id);
    return found == view.library.end() ? nullptr : &found->second;
}
QString fileLabel(const ProjectView& view, const Source& source) {
    const auto* file = fileFor(view, source);
    return file ? fileName(*file) : "Missing file";
}
QString clipLabel(const ProjectView& view, const Clip& clip, const Source& source) {
    const auto label = plain(clip.label);
    if (!label.isEmpty())
        return label;
    const auto* file = fileFor(view, source);
    return file ? baseName(*file) : "Clip";
}
// Where a stored file sits inside the project. Linked files keep their location private.
QString projectFile(const MediaFile& file) {
    return file.origin == Origin::Link ? QString() : plain(file.locator);
}
QString storedAs(const MediaFile& file) {
    return file.origin == Origin::Link   ? "Linked original"
           : file.origin == Origin::Copy ? "Project copy"
                                         : "Sample";
}
QString cutName(const ProjectView& view) {
    for (const auto& cut : view.sequences)
        if (cut.id == view.sequence.id)
            return plain(cut.title);
    return {};
}
QString heading(const ProjectView& view) {
    const auto cut = cutName(view);
    return plain(view.name) + (cut.isEmpty() ? "" : " - " + cut);
}
QString counted(qsizetype count, const QString& thing) {
    return QString("%1 %2%3").arg(count).arg(thing, count == 1 ? "" : "s");
}

// Milliseconds are worked out in whole numbers, so 29.97 never drifts.
QString seconds(Sample frame, Rate rate, int percent = 100) {
    const Sample top = frame * rate.denominator() * percent * 10, bottom = rate.numerator();
    const Sample ms = (top + bottom / 2) / bottom;
    return QString("%1.%2").arg(ms / 1000).arg(ms % 1000, 3, 10, QChar('0'));
}
QString timecode(Rate rate, int frame) {
    return QString::fromStdString(rate.timecode(frame));
}
QString speedOf(Rate rate) {
    return QString::number(rate.fps(), 'g', 5);
}
int nominal(Rate rate) {
    return int(std::lround(rate.fps()));
}

struct Event {
    const Clip* clip;
    const Part* part;
    bool sound;
    const Source& source() const { return sound ? clip->audioSource() : clip->source; }
};
std::vector<Event> eventsOf(const Sequence& cut) {
    std::vector<Event> events;
    for (const auto& clip : cut.clips) {
        if (clip.picture)
            events.push_back({&clip, &*clip.picture, false});
        if (clip.sound)
            events.push_back({&clip, &*clip.sound, true});
    }
    std::ranges::sort(events, {},
                      [](const Event& e) { return std::tuple(e.part->at, e.sound, e.part->lane); });
    return events;
}

// CSV and the review page show the same tables.
struct Table {
    QStringList columns;
    QList<QStringList> rows;
};
QByteArray csv(const Table& table) {
    const auto line = [](const QStringList& cells) {
        QStringList out;
        for (auto cell : cells) {
            bool number = false;
            cell.toDouble(&number);
            // A spreadsheet would run a name that starts like a formula.
            if (!number && !cell.isEmpty() && QStringLiteral("=+-@").contains(cell[0]))
                cell.prepend('\'');
            if (cell.contains(',') || cell.contains('"'))
                cell = '"' + cell.replace('"', "\"\"") + '"';
            out << cell;
        }
        return out.join(',') + "\r\n";
    };
    QString text = QChar(0xfeff) + line(table.columns);
    for (const auto& row : table.rows)
        text += line(row);
    return text.toUtf8();
}

QString transition(const Sequence& cut, const Event& event) {
    const auto describe = [](const char* kind, int pre, int total) {
        return total ? QString("%1 %2; %3 before the cut").arg(kind, counted(total, "frame")).arg(pre)
                     : QString();
    };
    if (!event.sound) {
        const auto span = pictureTransitionSpan(cut, *event.clip);
        return describe("Dissolve", span.pre, span.total());
    }
    const auto span = audioTransitionSpan(cut, *event.clip);
    return describe(span.overlap ? "Crossfade" : "Fade out and in", span.pre, span.total());
}
QString decibels(double gain) {
    return gain > 0 ? QString::number(20 * std::log10(gain), 'f', 1) : "-inf";
}
Table clipTable(const ProjectView& view) {
    const auto& cut = view.sequence;
    Table table{{"Event",
                 "Kind",
                 "Track",
                 "Track name",
                 "Live",
                 "Clip",
                 "File",
                 "Starts",
                 "Ends",
                 "Start seconds",
                 "End seconds",
                 "Frames",
                 "Source in seconds",
                 "Source out seconds",
                 "Source in frame",
                 "Source out frame",
                 "Source fps",
                 "Speed %",
                 "Transition",
                 "Fade in",
                 "Fade out",
                 "Level dB",
                 "Pan"},
                {}};
    for (const auto& event : eventsOf(cut)) {
        const auto& [clip, part, sound] = event;
        const auto& track = sound ? cut.audio.at(part->lane) : cut.video.at(part->lane);
        const auto& source = event.source();
        QStringList row{QString::number(table.rows.size() + 1),
                        sound ? "Sound" : "Picture",
                        (sound ? "A" : "V") + QString::number(part->lane + 1),
                        plain(track.name),
                        (sound ? cut.audible(part->lane) : cut.visible(part->lane)) ? "Yes" : "No",
                        clipLabel(view, *clip, source),
                        fileLabel(view, source),
                        timecode(cut.rate, part->at),
                        timecode(cut.rate, part->end()),
                        seconds(part->at, cut.rate),
                        seconds(part->end(), cut.rate),
                        QString::number(part->range.size())};
        if (sound) {
            const int speed = clip->effectiveAudioSpeed();
            row << seconds(part->range.first, cut.rate, speed)
                << seconds(part->range.end, cut.rate, speed) << "" << "" << "" << QString::number(speed);
        } else {
            const int first = clip->frameAt(part->range.first, cut.rate);
            const int end = clip->frameAt(part->range.end - 1, cut.rate) + 1;
            row << seconds(first, source.rate) << seconds(end, source.rate) << QString::number(first)
                << QString::number(end) << speedOf(source.rate) << QString::number(clip->speed);
        }
        row << transition(cut, event) << QString::number(sound ? clip->mix.fadeIn : clip->look.fadeIn)
            << QString::number(sound ? clip->mix.fadeOut : clip->look.fadeOut)
            << (sound ? decibels(clip->mix.gain) : "")
            << (sound ? QString::number(clip->mix.pan, 'f', 2) : "");
        table.rows << row;
    }
    return table;
}

const Clip* pictureAt(const Sequence& cut, int frame) {
    for (int lane = int(cut.video.size()) - 1; lane >= 0; --lane)
        if (cut.visible(lane))
            if (const auto* clip = cut.at(lane, frame))
                return clip;
    return nullptr;
}
MarkerNote markerNote(const Sequence& cut, int frame) {
    const auto known = cut.markerNotes.find(frame);
    return known == cut.markerNotes.end() ? MarkerNote{} : known->second;
}
Table markerTable(const ProjectView& view) {
    const auto& cut = view.sequence;
    const QStringList colors{"Default", "Gold", "Coral", "Rose", "Violet", "Sky", "Mint"};
    Table table{{"Cue", "Timecode", "Seconds", "Frame", "Track", "Picture", "File", "Name", "Color"},
                {}};
    for (int frame : cut.markers) {
        const auto* clip = pictureAt(cut, frame);
        const auto note = markerNote(cut, frame);
        table.rows << QStringList{QString::number(table.rows.size() + 1),
                                  timecode(cut.rate, frame),
                                  seconds(frame, cut.rate),
                                  QString::number(frame),
                                  clip ? "V" + QString::number(clip->picture->lane + 1) : "",
                                  clip ? clipLabel(view, *clip, clip->source) : "",
                                  clip ? fileLabel(view, clip->source) : "",
                                  plain(note.name),
                                  colors.value(note.color)};
    }
    return table;
}

// What the file itself reported when it was added. Generated files and old records can lack it.
std::optional<media::Info> detailsOf(const MediaFile& file) {
    try {
        const auto json = QJsonDocument::fromJson(QByteArray::fromStdString(file.streamInfo));
        return media::parseInfo(json.object(), &file);
    } catch (const std::exception&) {
        return {};
    }
}
Table mediaTable(const ProjectView& view) {
    std::set<Id> used;
    for (const auto& event : eventsOf(view.sequence))
        used.insert(event.source().id);
    Table table{{"File", "Kind", "Used", "Seconds", "Frames", "Fps", "Width", "Height", "Start timecode",
                 "Stored as", "Project file", "SHA-256"},
                {}};
    for (const auto& [id, file] : view.library) {
        const auto& source = file.source;
        const auto details = detailsOf(file);
        const auto number = [&](int value) { return source.audioOnly ? "" : QString::number(value); };
        table.rows << QStringList{fileName(file),
                                  source.audioOnly  ? "Sound"
                                  : source.hasAudio ? "Picture and sound"
                                                    : "Picture",
                                  used.contains(id) ? "Yes" : "No",
                                  seconds(source.frames, source.rate),
                                  number(source.frames),
                                  source.audioOnly ? "" : speedOf(source.rate),
                                  number(file.width),
                                  number(file.height),
                                  details ? plain(details->timecode) : "",
                                  storedAs(file),
                                  projectFile(file),
                                  plain(file.digest)};
    }
    return table;
}

// The first frame's label in a file, counted in frames from midnight.
struct StartCode {
    int frame = 0;
    bool drop = false;
};
std::optional<StartCode> startCode(const QString& text, Rate rate) {
    if (text.isEmpty())
        return StartCode{};
    static const QRegularExpression pattern(R"(^(\d\d):(\d\d):(\d\d)([:;.])(\d\d)$)");
    const auto match = pattern.match(text);
    const int fps = nominal(rate);
    const auto part = [&](int index) { return match.captured(index).toInt(); };
    if (!match.hasMatch() || part(1) >= 24 || part(2) >= 60 || part(3) >= 60 || part(5) >= fps)
        return {};
    StartCode start{((part(1) * 60 + part(2)) * 60 + part(3)) * fps + part(5), match.captured(4) != ":"};
    // Drop-frame skips labels at 29.97 and its multiples, each minute except every tenth.
    if (start.drop && fps % 30 == 0 && rate.denominator() == 1001) {
        const int minutes = part(1) * 60 + part(2);
        start.frame -= fps / 15 * (minutes - minutes / 10);
    }
    return start;
}

// CMX3600: one picture track, whole frames at up to 30 fps, cuts and dissolves.
constexpr int recordHour = 3600;
constexpr int maxEvents = 999, maxDissolve = 255;

// Frames from midnight to the first frame of the file.
int startOf(const MediaFile& file) {
    const auto name = "“" + fileName(file) + "”";
    const auto details = detailsOf(file);
    ensure(details.has_value(),
           "The stored details of " + name + " cannot be read. Locate the file again first.");
    ensure(!details->variable,
           name + " has a variable frame rate, so another editor would count its frames "
                  "differently. Convert it to a constant rate first.");
    const auto start = startCode(details->timecode, file.source.rate);
    ensure(start.has_value(), "The start timecode of " + name + " cannot be read.");
    ensure(!start->drop, name + " uses drop-frame timecode. This EDL is non-drop only.");
    return start->frame;
}
struct Reel {
    QString name;
    int start = 0;
};
class Reels {
  public:
    explicit Reels(const ProjectView& project) : view(project) {}
    const Reel& of(const Source& source) {
        if (const auto known = reels.find(source.id); known != reels.end())
            return known->second;
        const auto* file = fileFor(view, source);
        ensure(file,
               "The stored details of a file in this cut are missing. Locate the file again first.");
        return reels.emplace(source.id, Reel{unique(*file), startOf(*file)}).first->second;
    }

  private:
    QString unique(const MediaFile& file) {
        static const QRegularExpression other("[^A-Z0-9]");
        const auto base = baseName(file).toUpper().remove(other).left(8);
        auto name = base.isEmpty() ? QString("REEL") : base;
        const auto stem = name;
        // BL and AX mean black and an unnamed source.
        for (int copy = 2; name == "BL" || name == "AX" || taken.contains(name); ++copy) {
            const auto digits = QString::number(copy);
            name = stem.left(8 - digits.size()) + digits;
        }
        taken.insert(name);
        return name;
    }
    const ProjectView& view;
    std::map<Id, Reel> reels;
    QSet<QString> taken;
};
QString namesOf(const ProjectView& view, const std::vector<const Clip*>& clips) {
    QStringList names;
    for (const auto* clip : clips | std::views::take(3))
        names << "“" + clipLabel(view, *clip, clip->source) + "”";
    const auto more = qsizetype(clips.size()) - names.size();
    return names.join(", ") + (more ? QString(" and %1 more").arg(more) : "");
}
std::vector<const Clip*> conformable(const ProjectView& view) {
    const auto& cut = view.sequence;
    static const Rate rates[]{Rate(24000, 1001), Rate(24), Rate(25), Rate(30000, 1001), Rate(30)};
    ensure(std::ranges::find(rates, cut.rate) != std::end(rates),
           "This cut runs at " + speedOf(cut.rate) +
               " fps. A CMX3600 EDL holds 23.976, 24, 25, 29.97 or 30 fps. Use the clip list instead.");
    std::vector<const Clip*> clips, retimed, converted;
    for (const auto& clip : cut.clips)
        if (clip.picture && clip.picture->lane == 0)
            clips.push_back(&clip);
    ensure(!clips.empty(), "Put a picture on V1 first. The EDL follows that track only.");
    ensure(cut.visible(0), "V1 is hidden in this cut. Show it before making an EDL.");
    std::ranges::sort(clips, {}, [](const Clip* clip) { return clip->picture->at; });
    std::ranges::copy_if(clips, std::back_inserter(retimed),
                         [](auto* clip) { return clip->speed != 100; });
    std::ranges::copy_if(clips, std::back_inserter(converted),
                         [&](auto* clip) { return clip->source.rate != cut.rate; });
    ensure(retimed.empty(), "This EDL cannot describe a speed change. Set " + namesOf(view, retimed) +
                                " to 100% in a copy of the cut, or use the clip list.");
    ensure(converted.empty(), "The frame rate of " + namesOf(view, converted) + " is not the cut’s " +
                                  speedOf(cut.rate) +
                                  " fps, so an EDL cannot point at exact frames. Use the "
                                  "clip list instead.");
    return clips;
}
QStringList leftBehind(const Sequence& cut) {
    qsizetype sound = 0, above = 0, fades = 0, looks = 0;
    for (const auto& clip : cut.clips) {
        sound += bool(clip.sound);
        if (!clip.picture)
            continue;
        if (clip.picture->lane > 0) {
            ++above;
            continue;
        }
        fades += clip.look.fadeIn || clip.look.fadeOut;
        auto look = clip.look;
        look.fadeIn = look.fadeOut = 0;
        looks += look != Look{};
    }
    QStringList notes;
    const auto note = [&](qsizetype count, const QString& thing, const QString& where = {}) {
        if (count)
            notes << counted(count, thing) + where;
    };
    note(sound, "sound event");
    note(above, "picture clip", " above V1");
    note(fades, "clip", " with a fade to or from black");
    note(looks, "clip", " with color, motion or built-in graphics");
    note(qsizetype(cut.layers.size()), "graphic");
    note(qsizetype(cut.markers.size()), "marker");
    if (cut.captions.on)
        notes << "captions";
    if (cut.frame != Frame{})
        notes << "the frame shape";
    return notes;
}
class Conform {
  public:
    explicit Conform(const ProjectView& project)
        : view(project), cut(project.sequence), reels(project) {}
    QByteArray write() {
        const auto clips = conformable(view);
        out << "TITLE: " + heading(view).left(60) << "FCM: NON-DROP FRAME";
        int reached = 0;
        for (size_t i = 0; i < clips.size(); ++i) {
            const auto& clip = *clips[i];
            const int next = i + 1 < clips.size() ? pictureTransitionSpan(cut, *clips[i + 1]).pre : 0;
            if (clip.picture->at > reached)
                black(reached, clip.picture->at);
            shot(clip, i ? clips[i - 1] : nullptr, clip.picture->end() - next);
            reached = clip.picture->end();
        }
        ensure(event <= maxEvents,
               QString("A CMX3600 EDL holds 999 events. This cut needs %1. Split it into "
                       "reels first.")
                   .arg(event));
        for (const auto& note : leftBehind(cut))
            out << "* NOT INCLUDED: " + note;
        return (out.join("\r\n") + "\r\n").toUtf8();
    }

  private:
    void line(const QString& reel, const QString& edit, int source, int first, int end) {
        const int day = 24 * 3600 * nominal(cut.rate), hour = recordHour * nominal(cut.rate);
        const auto time = [&](int frame) { return timecode(cut.rate, frame % day); };
        out << QString("%1  %2 V     %3 %4 %5 %6 %7")
                   .arg(event, 3, 10, QChar('0'))
                   .arg(reel, -8)
                   .arg(edit, -8)
                   .arg(time(source), time(source + end - first), time(hour + first), time(hour + end));
    }
    void black(int first, int end) {
        ++event;
        line("BL", "C", 0, first, end);
    }
    // The file's frame shown at a place in the program, on the file's own timecode.
    int sourceAt(const Clip& clip, int position) {
        return reels.of(clip.source).start + clip.picture->sourceFrame(position);
    }
    void shot(const Clip& clip, const Clip* previous, int end) {
        const auto span = pictureTransitionSpan(cut, clip);
        const int first = clip.picture->at - span.pre;
        const auto& reel = reels.of(clip.source).name;
        if (!span.total()) {
            if (end == first) // The next dissolve starts with this shot and names it.
                return;
            ++event;
            line(reel, "C", sourceAt(clip, first), first, end);
            name("FROM", clip);
            return;
        }
        ensure(span.total() <= maxDissolve,
               QString("A CMX3600 dissolve holds %1 frames. Shorten the one into “%2”.")
                   .arg(maxDissolve)
                   .arg(clipLabel(view, clip, clip.source)));
        ++event;
        line(reels.of(previous->source).name, "C", sourceAt(*previous, first), first, first);
        line(reel, QString("D    %1").arg(span.total(), 3, 10, QChar('0')), sourceAt(clip, first), first,
             end);
        name("FROM", *previous);
        name("TO", clip);
        if (previous->picture->range.end + span.post > previous->available(cut.rate))
            out << "* CHECK: THE OUTGOING FILE ENDS DURING THIS DISSOLVE. AUREON HOLDS THE LAST FRAME.";
    }
    void name(const QString& side, const Clip& clip) {
        const auto& file = view.library.at(clip.source.id);
        out << "* " + side + " CLIP NAME: " + fileName(file);
        if (const auto label = plain(clip.label); !label.isEmpty() && label != baseName(file))
            out << "* COMMENT: " + label;
        if (const auto stored = projectFile(file); !stored.isEmpty())
            out << "* PROJECT FILE: " + stored;
    }
    const ProjectView& view;
    const Sequence& cut;
    Reels reels;
    QStringList out;
    int event = 0;
};

// OpenTimelineIO: every picture and sound track, with trims on the cut's own clock.
// Schema versions are the ones OpenTimelineIO 0.15 and later read.
QString exact(Rate rate) {
    return QString("%1/%2").arg(rate.numerator()).arg(rate.denominator());
}
QJsonObject schema(const QString& name, QJsonObject fields) {
    fields["OTIO_SCHEMA"] = name;
    return fields;
}
QJsonObject timeOf(double value, Rate rate) {
    return schema("RationalTime.1", {{"value", value}, {"rate", rate.fps()}});
}
QJsonObject rangeOf(double first, double size, Rate rate) {
    return schema("TimeRange.1",
                  {{"start_time", timeOf(first, rate)}, {"duration", timeOf(size, rate)}});
}
QJsonObject described(const QString& name, const QJsonObject& facts = {}) {
    return {{"name", name},
            {"metadata", facts.isEmpty() ? QJsonObject() : QJsonObject{{"aureon", facts}}}};
}
// A track, a clip or a gap.
QJsonObject item(const QString& kind, QJsonObject fields, const QJsonValue& range, bool on = true) {
    fields["source_range"] = range;
    fields["enabled"] = on;
    for (const auto* list : {"effects", "markers"})
        if (!fields.contains(list))
            fields[list] = QJsonArray();
    return schema(kind, fields);
}
class Interchange {
  public:
    explicit Interchange(const ProjectView& project) : view(project), cut(project.sequence) {
        std::set<Id> used;
        for (const auto& event : eventsOf(cut))
            if (const auto* file = fileFor(view, event.source());
                file && file->origin == Origin::Link && used.insert(file->source.id).second)
                ++named[fileName(*file).toCaseFolded()];
    }
    QByteArray write() {
        QJsonArray tracks, markers;
        for (const auto type : {Lane::Video, Lane::Audio})
            for (int lane = 0; lane < cut.trackCount(type); ++lane)
                tracks << track(type == Lane::Audio, lane);
        for (int frame : cut.markers)
            markers << marker(frame, int(markers.size()) + 1);
        auto stack = described("tracks");
        stack["children"] = tracks;
        stack["markers"] = markers;
        auto timeline = described(heading(view), {{"app", "Aureon.video"},
                                                  {"version", cut.revision},
                                                  {"frame_rate", exact(cut.rate)},
                                                  {"warnings", warnings()}});
        timeline["global_start_time"] = timeOf(0, cut.rate);
        timeline["tracks"] = item("Stack.1", stack, {});
        return QJsonDocument(schema("Timeline.1", timeline)).toJson();
    }

  private:
    // The transitions a track can hold around one clip, in frames.
    struct Edges {
        int before = 0, after = 0;   // Across the cut from the clip before it.
        int fadeIn = 0, fadeOut = 0; // To or from an empty stretch of track.
    };
    // A marker without a name of its own takes its number. Zero is the app's own marker color.
    QJsonObject marker(int frame, int number) const {
        static const char* const colors[]{"YELLOW", "YELLOW", "ORANGE", "PINK",
                                          "PURPLE", "BLUE",   "GREEN"};
        const auto note = markerNote(cut, frame);
        const auto name = plain(note.name);
        auto fields = described(name.isEmpty() ? QString("Marker %1").arg(number) : name);
        fields["marked_range"] = rangeOf(frame, 0, cut.rate);
        fields["color"] = colors[std::clamp(note.color, 0, int(std::size(colors)) - 1)];
        return schema("Marker.2", fields);
    }
    void note(const QString& thing, const QString& about) {
        const auto known =
            std::ranges::find(notes, std::pair(thing, about), [](const auto& n) { return n.first; });
        if (known == notes.end())
            notes.push_back({{thing, about}, 1});
        else
            ++known->second;
    }
    QJsonArray warnings() {
        const auto whole = [&](bool present, const QString& text) {
            if (present)
                notes.push_back({{QString(), text}, 1});
        };
        const auto layers = qsizetype(cut.layers.size());
        whole(layers, counted(layers, "graphic") + " not included. The review page lists them.");
        whole(cut.captions.on, "Captions are not included.");
        whole(cut.frame != Frame{}, "The frame shape is not included.");
        whole(cut.limiter, "The sound limiter is not included.");
        QJsonArray list;
        for (const auto& [text, count] : notes)
            list << (text.first.isEmpty() ? text.second
                                          : counted(count, text.first) + ": " + text.second);
        return list;
    }
    QJsonObject track(bool sound, int lane) {
        const auto& settings = sound ? cut.audio.at(lane) : cut.video.at(lane);
        const bool on = sound ? cut.audible(lane) : cut.visible(lane);
        const auto code = (sound ? "A" : "V") + QString::number(lane + 1);
        const auto name = plain(settings.name);
        QJsonObject facts{{"track", code}};
        if (sound && (settings.gain != 1 || settings.pan != 0 || settings.duck != 0)) {
            facts["gain"] = settings.gain;
            facts["pan"] = settings.pan;
            facts["duck"] = settings.duck;
            note("sound track", "level, pan and ducking are listed as metadata only.");
        }
        if (!on)
            note("track", "off in this cut and marked as not enabled. Some apps ignore the mark.");
        auto fields = described(name.isEmpty() ? code : name, facts);
        fields["kind"] = sound ? "Audio" : "Video";
        fields["children"] = children(eventsOn(sound, lane));
        return item("Track.1", fields, {}, on);
    }
    std::vector<Event> eventsOn(bool sound, int lane) const {
        auto events = eventsOf(cut);
        std::erase_if(events, [&](const Event& e) { return e.sound != sound || e.part->lane != lane; });
        return events;
    }
    QJsonArray children(const std::vector<Event>& events) {
        QJsonArray list;
        const auto blend = [&](int before, int after) {
            if (!before && !after)
                return;
            auto fields = described("Dissolve");
            fields["transition_type"] = "SMPTE_Dissolve";
            fields["in_offset"] = timeOf(before, cut.rate);
            fields["out_offset"] = timeOf(after, cut.rate);
            list << schema("Transition.1", fields);
        };
        const auto edges = edgesOf(events);
        int reached = 0;
        for (size_t i = 0; i < events.size(); ++i) {
            const auto& part = *events[i].part;
            if (part.at > reached)
                list << item("Gap.1", described(""), rangeOf(0, part.at - reached, cut.rate));
            blend(edges[i].before, edges[i].after + edges[i].fadeIn);
            list << clip(events[i]);
            blend(edges[i].fadeOut, 0);
            reached = part.end();
        }
        return list;
    }
    std::vector<Edges> edgesOf(const std::vector<Event>& events) {
        std::vector<Edges> edges(events.size());
        const auto touches = [&](size_t i) { // The clip before starts this one.
            return i > 0 && i < events.size() && events[i - 1].part->end() == events[i].part->at;
        };
        for (size_t i = 0; i < events.size(); ++i)
            edges[i] = join(events[i], touches(i) ? &events[i - 1] : nullptr);
        for (size_t i = 0; i < events.size(); ++i) {
            const auto& [clip, part, sound] = events[i];
            const int in = sound ? clip->mix.fadeIn : clip->look.fadeIn;
            const int out = sound ? clip->mix.fadeOut : clip->look.fadeOut;
            const int size = part->range.size();
            const int next = touches(i + 1) ? edges[i + 1].before : 0;
            // Transitions cannot share frames, and only empty track is black or silent.
            if (!touches(i) && in + next <= size)
                edges[i].fadeIn = in;
            if (!touches(i + 1) && edges[i].after + out <= size)
                edges[i].fadeOut = out;
            if (edges[i].fadeIn != in || edges[i].fadeOut != out)
                note(sound ? "sound clip" : "picture clip",
                     "a fade meets another clip or transition, so it is listed as metadata only.");
        }
        return edges;
    }
    Edges join(const Event& event, const Event* previous) {
        const auto& clip = *event.clip;
        if (!event.sound) {
            const auto span = pictureTransitionSpan(cut, clip);
            if (span.total() &&
                previous->part->range.end + span.post > previous->clip->available(cut.rate))
                note("dissolve", "the outgoing file ends too soon. Aureon holds the last frame.");
            return {span.pre, span.post};
        }
        const auto span = audioTransitionSpan(cut, clip);
        if (!span.total())
            return {};
        const auto* outgoing = clip.mix.crossfade ? cut.audioBefore(clip) : cut.before(clip);
        if (!span.overlap)
            note("sound clip", "fades out and in at the cut, which is listed as metadata only.");
        else if (!previous || previous->clip != outgoing)
            note("sound clip", "its crossfade runs between two tracks, so only the cut is included.");
        else
            return {span.pre, span.post};
        return {};
    }
    QJsonObject clip(const Event& event) {
        const auto& [clip, part, sound] = event;
        const auto& source = event.source();
        const int speed = sound ? clip->effectiveAudioSpeed() : clip->speed;
        auto fields = described(clipLabel(view, *clip, source), facts(event));
        fields["active_media_reference_key"] = "DEFAULT_MEDIA";
        fields["media_references"] = QJsonObject{{"DEFAULT_MEDIA", media(source)}};
        if (speed != 100) {
            auto warp = described("Speed");
            warp["effect_name"] = "LinearTimeWarp";
            warp["time_scalar"] = speed / 100.;
            fields["effects"] = QJsonArray{schema("LinearTimeWarp.1", warp)};
        }
        const double first = startIn(source) + part->range.first * speed / 100.;
        return item("Clip.2", fields, rangeOf(first, part->range.size(), cut.rate));
    }
    QJsonObject facts(const Event& event) {
        const auto& clip = *event.clip;
        QJsonObject list;
        const auto frames = [&](const char* name, int value) {
            if (value)
                list[name] = value;
        };
        if (clip.picture && clip.sound)
            list["link"] = QString::fromStdString(clip.id);
        frames("fade_in", event.sound ? clip.mix.fadeIn : clip.look.fadeIn);
        frames("fade_out", event.sound ? clip.mix.fadeOut : clip.look.fadeOut);
        if (!event.sound) {
            auto look = clip.look;
            look.fadeIn = look.fadeOut = 0;
            if (look != Look{})
                note("picture clip", "color, motion, blending or built-in graphics are not included.");
            return list;
        }
        frames("crossfade", clip.mix.crossfade);
        auto mix = clip.mix;
        mix.fadeIn = mix.fadeOut = mix.crossfade = 0;
        if (mix != Mix{}) {
            list["gain"] = mix.gain;
            list["pan"] = mix.pan;
            note("sound clip",
                 "level and pan are listed as metadata only. Level changes inside the clip, "
                 "EQ and noise reduction are not included.");
        }
        return list;
    }
    // The file's first timecode on the cut's clock.
    double startIn(const Source& source) {
        const Sample top = Sample(cut.rate.numerator()) * source.rate.denominator();
        const Sample bottom = Sample(cut.rate.denominator()) * source.rate.numerator();
        const auto shared = std::gcd(top, bottom);
        return double(mediaOf(source).start * (top / shared)) / double(bottom / shared);
    }
    struct Media {
        QJsonObject reference;
        Sample start = 0;
    };
    const QJsonObject& media(const Source& source) { return mediaOf(source).reference; }
    const Media& mediaOf(const Source& source) {
        if (const auto known = files.find(source.id); known != files.end())
            return known->second;
        return files.emplace(source.id, readMedia(source)).first->second;
    }
    Media readMedia(const Source& source) {
        const auto* file = fileFor(view, source);
        if (!file) {
            note("file", "missing from the project’s records.");
            return {reference(described("Missing file"), {}, 0, source)};
        }
        const auto details = detailsOf(*file);
        const auto start = details ? startCode(details->timecode, source.rate) : StartCode{};
        if (!details)
            note("file", "its stored details cannot be read, so its times start at zero.");
        else if (details->variable)
            note("file", "the frame rate varies, so another app may count its frames differently.");
        if (!start)
            note("file", "the start timecode cannot be read, so its times start at zero.");
        QJsonObject facts{{"stored_as", storedAs(*file)}, {"sha256", plain(file->digest)}};
        if (!source.audioOnly) {
            facts["frame_rate"] = exact(source.rate);
            facts["width"] = file->width;
            facts["height"] = file->height;
        }
        if (details && !details->timecode.isEmpty())
            facts["start_timecode"] = plain(details->timecode);
        const int first = start ? start->frame : 0;
        return {reference(described(fileName(*file), facts), location(*file), first, source), first};
    }
    // A relative address. Folders on this device stay private.
    QString location(const MediaFile& file) {
        auto path = projectFile(file);
        if (path.isEmpty()) {
            path = fileName(file);
            if (named[path.toCaseFolded()] > 1) {
                note("file", "another file has the same name, so choose this one by hand.");
                return {};
            }
        }
        return QString::fromUtf8(QUrl::toPercentEncoding(path, "/"));
    }
    static QJsonObject reference(QJsonObject fields, const QString& url, int first,
                                 const Source& source) {
        fields["available_range"] = rangeOf(first, source.frames, source.rate);
        fields["available_image_bounds"] = QJsonValue();
        if (url.isEmpty())
            return schema("MissingReference.1", fields);
        fields["target_url"] = url;
        return schema("ExternalReference.1", fields);
    }
    const ProjectView& view;
    const Sequence& cut;
    std::map<QString, int> named; // Linked files in this cut, by name.
    std::map<Id, Media> files;
    std::vector<std::pair<std::pair<QString, QString>, int>> notes;
};

QByteArray chapters(const ProjectView& view) {
    const auto& cut = view.sequence;
    constexpr int shortest = 10;
    const auto second = [&](int frame) {
        return int(Sample(frame) * cut.rate.denominator() / cut.rate.numerator());
    };
    const auto clock = [](int time) {
        const auto two = [](int value) { return QString("%1").arg(value, 2, 10, QChar('0')); };
        const auto rest = two(time % 60);
        return time < 3600 ? QString("%1:%2").arg(time / 60).arg(rest)
                           : QString("%1:%2:%3").arg(time / 3600).arg(two(time / 60 % 60), rest);
    };
    std::vector<int> starts{0};
    std::ranges::copy_if(cut.markers, std::back_inserter(starts),
                         [&](int frame) { return frame > 0 && frame < cut.length(); });
    ensure(starts.size() >= 3,
           "Video sites need at least three chapters. The first starts at 0:00, so add "
           "two or more markers after it.");
    QString text;
    QSet<QString> used;
    for (size_t i = 0; i < starts.size(); ++i) {
        const int at = second(starts[i]);
        const int next = second(i + 1 < starts.size() ? starts[i + 1] : cut.length());
        ensure(next - at >= shortest,
               QString("The chapter at %1 lasts less than 10 seconds, which video sites "
                       "ignore. Move or remove a marker near %2.")
                   .arg(clock(at), clock(i + 1 < starts.size() ? next : at)));
        const auto* clip = pictureAt(cut, starts[i]);
        const auto cue = plain(markerNote(cut, starts[i]).name);
        auto title = cue.isEmpty() && clip ? plain(clip->label) : cue;
        if (title.isEmpty() || (cue.isEmpty() && used.contains(title)))
            title = QString("Chapter %1").arg(i + 1);
        used.insert(title);
        text += clock(at) + " " + title + "\n";
    }
    return text.toUtf8();
}

QString html(const QString& text) {
    return text.toHtmlEscaped();
}
QString section(const QString& title, const Table& table, QStringList columns, bool notes = false) {
    if (table.rows.isEmpty())
        return {};
    QString out = "<h2>" + html(title) + "</h2>\n<div class=\"scroll\"><table>\n<tr>";
    QList<qsizetype> places;
    for (const auto& column : columns) {
        places << table.columns.indexOf(column);
        out += "<th>" + html(column) + "</th>";
    }
    out += notes ? "<th class=\"notes\">Notes</th></tr>\n" : "</tr>\n";
    for (const auto& row : table.rows) {
        out += "<tr>";
        for (const auto place : places)
            out += "<td>" + html(row[place]) + "</td>";
        out += notes ? "<td></td></tr>\n" : "</tr>\n";
    }
    return out + "</table></div>\n";
}
Table graphicTable(const Sequence& cut) {
    static const char* const kinds[]{"Title", "Box", "Picture", "Animated graphic"};
    Table table{{"Track", "Kind", "Starts", "Ends", "Words"}, {}};
    auto layers = cut.layers;
    std::ranges::stable_sort(layers, {}, [](const GraphicLayer& layer) { return layer.span.first; });
    for (const auto& layer : layers)
        table.rows << QStringList{"G" + QString::number(layer.track + 1), kinds[layer.kind],
                                  timecode(cut.rate, layer.span.first),
                                  timecode(cut.rate, layer.span.end),
                                  layer.kind == GraphicLayer::Text ? plain(layer.content) : ""};
    return table;
}
// Each track as a strip, drawn to scale.
QString map(const ProjectView& view) {
    const auto& cut = view.sequence;
    const double length = cut.length();
    std::map<std::pair<int, QString>, QString> strips; // Highest picture first, then sound.
    for (const auto& event : eventsOf(cut)) {
        const int lane = event.part->lane;
        const auto name = (event.sound ? "A" : "V") + QString::number(lane + 1);
        const bool live = event.sound ? cut.audible(lane) : cut.visible(lane);
        const auto label = html(clipLabel(view, *event.clip, event.source()));
        strips[{event.sound ? 1000 + lane : -lane, name}] +=
            QString("<i class=\"%1%2\" style=\"left:%3%;width:%4%\" title=\"%5\">%5</i>")
                .arg(event.sound ? "sound" : "picture", live ? "" : " off",
                     QString::number(100 * event.part->at / length, 'f', 4),
                     QString::number(100 * event.part->range.size() / length, 'f', 4), label);
    }
    QString out = "<div class=\"map\">\n";
    for (const auto& [key, clips] : strips)
        out += "<b>" + key.second + "</b><div>" + clips + "</div>\n";
    return out + "</div>\n";
}
QByteArray review(const ProjectView& view) {
    static const QString style =
        "body{font:14px/1.45 system-ui,sans-serif;color:#1b1d21;background:#fff;margin:32px auto;"
        "max-width:1100px;padding:0 20px}h1{font-size:24px;margin:0}h2{font-size:16px;margin:28px 0 8px}"
        "p{color:#555b66;margin:4px 0 "
        "20px}.scroll{overflow-x:auto}table{border-collapse:collapse;width:100%;"
        "font-size:12px}th,td{text-align:left;vertical-align:top;padding:5px 8px;border-bottom:1px "
        "solid "
        "#dfe2e7;overflow-wrap:break-word}th{color:#555b66;white-space:nowrap}td{font-variant-numeric:"
        "tabular-nums}.notes{min-width:160px}.map{display:grid;grid-template-columns:36px 1fr;gap:4px;"
        "align-items:center}.map b{font-size:11px;color:#555b66}.map div{position:relative;height:22px;"
        "background:#f1f3f5;border-radius:4px;overflow:hidden}.map i{position:absolute;top:0;bottom:0;"
        "box-sizing:border-box;border:1px solid #fff;border-radius:4px;padding:2px 5px;overflow:hidden;"
        "white-space:nowrap;font:11px/16px "
        "system-ui,sans-serif}.picture{background:#ecd096}.sound{background:"
        "#b4dfd5}.off{opacity:.4}@media print{body{margin:0;max-width:none}tr{break-inside:avoid}"
        "*{print-color-adjust:exact;-webkit-print-color-adjust:exact}}";
    const auto& cut = view.sequence;
    const auto title = html(heading(view));
    QString page =
        "<!doctype html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
        "<meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'; style-src "
        "'unsafe-inline'\">\n<title>" +
        title + "</title>\n<style>" + style + "</style>\n</head>\n<body>\n<h1>" + title + "</h1>\n<p>";
    page +=
        QString("%1 (%2 seconds) · %3 fps · version %4 · %5")
            .arg(timecode(cut.rate, cut.length()), seconds(cut.length(), cut.rate), speedOf(cut.rate))
            .arg(cut.revision)
            .arg(counted(qsizetype(cut.clips.size()), "clip"));
    page += "<br>Timecode is non-drop and starts at zero. Ends are the first frame after a clip.</p>\n" +
            map(view);
    page += section("Markers", markerTable(view),
                    {"Cue", "Name", "Color", "Timecode", "Track", "Picture", "File"}, true);
    page += section("Clips", clipTable(view),
                    {"Event", "Track", "Live", "Clip", "File", "Starts", "Ends", "Source in seconds",
                     "Speed %", "Transition"},
                    true);
    page += section("Graphics", graphicTable(cut), {"Track", "Kind", "Starts", "Ends", "Words"}, true);
    page += section(
        "Files", mediaTable(view),
        {"File", "Kind", "Used", "Seconds", "Fps", "Width", "Height", "Start timecode", "Stored as"});
    return (page + "</body>\n</html>\n").toUtf8();
}
QByteArray markers(const ProjectView& view) {
    ensure(!view.sequence.markers.empty(), "Add a marker first.");
    return csv(markerTable(view));
}
} // namespace

QByteArray handoff(const ProjectView& view, const QString& format) {
    static const std::map<QString, QByteArray (*)(const ProjectView&)> writers{
        {"edl", [](const ProjectView& v) { return Conform(v).write(); }},
        {"clips", [](const ProjectView& v) { return csv(clipTable(v)); }},
        {"markers", markers},
        {"chapters", chapters},
        {"media", [](const ProjectView& v) { return csv(mediaTable(v)); }},
        {"review", review},
        {"otio", [](const ProjectView& v) { return Interchange(v).write(); }},
    };
    const auto writer = writers.find(format);
    ensure(writer != writers.end(), "Choose a handoff format from the list.");
    ensure(!view.sequence.clips.empty(), "Add a clip to the timeline first.");
    return writer->second(view);
}
} // namespace aureon::creative
