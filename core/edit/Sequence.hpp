#pragma once
#include <array>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace aureon {
using Id = std::string;
using Sample = std::int64_t;
using Revision = std::int64_t;
constexpr int sampleRate = 48000;
constexpr int maxFrames = 100'000'000;
constexpr int videoTracks = 16;
constexpr int audioTracks = 32;
constexpr int graphicTracks = 8;
constexpr int maxLayers = 128;
constexpr int maxClips = 5000;
constexpr int maxProgramSeconds = 2160;
constexpr int minSpeed = 25, maxSpeed = 400;

class Rate {
  public:
    explicit Rate(int numerator = 24, int denominator = 1);
    int numerator() const { return n; }
    int denominator() const { return d; }
    double fps() const { return double(n) / d; }
    Sample sampleAt(int frame) const;
    int frameAt(Sample sample) const;
    std::string timecode(int frame) const;
    bool operator==(const Rate&) const = default;

  private:
    int n, d;
};

struct Span {
    int first = 0, end = 0;
    int size() const { return end - first; }
    bool operator==(const Span&) const = default;
};
struct Source {
    Id id;
    Rate rate;
    int frames;
    bool hasAudio;
    bool audioOnly = false;
    int available(Rate project) const;
    int frameAt(int position, Rate project) const;
    bool operator==(const Source&) const = default;
};

// Parts use the sequence clock, with source and timeline out-points both exclusive.
struct Part {
    Span range;
    int at = 0;
    int lane = 0;
    int end() const { return at + range.size(); }
    bool covers(int position) const { return at <= position && position < end(); }
    int sourceFrame(int position) const { return range.first + position - at; }
    bool operator==(const Part&) const = default;
};
struct Motion {
    int frame = 0;
    double x = .5, y = .5, scale = 1, opacity = 1;
    bool operator==(const Motion&) const = default;
};
enum class Blend { Normal, Screen, Multiply };
struct Tones {
    double shadows = 0, highlights = 0, tint = 0, blacks = 0, whites = 0;
    bool operator==(const Tones&) const = default;
};
struct Graphic {
    std::string title, logoPng;
    bool centered = false;
    int animation = 0, edge = 12, palette = 0, size = 100;
    bool operator==(const Graphic&) const = default;
};
struct Look {
    double exposure = 0, contrast = 1, warmth = 0, saturation = 1, midtones = 0;
    int fadeIn = 0, fadeOut = 0;
    Blend blend = Blend::Normal;
    std::vector<Motion> motion;
    Tones tones = {};
    Graphic graphic = {};
    bool operator==(const Look&) const = default;
};
struct VolumeKey {
    int frame;
    double gain;
    bool operator==(const VolumeKey&) const = default;
};
struct GraphicLayer {
    enum Kind { Text, Box, Logo, Scene };
    Span span;
    int kind = Text;
    // Text, a PNG, or the animated scene drawn by media/Scene. A scene is placed as a whole: x and y
    // move its center and width is its scale.
    std::string content;
    double x = .5, y = .8, width = .45, height = .1;
    unsigned rgb = 0xefc470;
    int edge = 0;
    double easeIn = .2, easeOut = .8, travel = .08;
    Id id = {};
    int track = 0; // Zero is the lowest graphics track.
    int skip = 0, rest = 0; // Frames of the animation cut off before and after, by a split.
    bool operator==(const GraphicLayer&) const = default;
};
struct Mix {
    double gain = 1, pan = 0;
    int fadeIn = 0, fadeOut = 0;
    std::vector<VolumeKey> volume = {};
    std::array<double, 3> eq = {}; // Low shelf, mid bell, high shelf in dB.
    bool bypass = false, reduceNoise = false;
    int crossfade = 0; // Frames crossfaded with the audio clip ending where this one starts.
    bool operator==(const Mix&) const = default;
};
struct Clip {
    Id id;
    Source source;
    std::optional<Part> picture, sound;
    Look look;
    Mix mix;
    std::string label;
    // Percent of the source clock. Part ranges count frames of the retimed clip, so every
    // trim, split and snap works the same way at any speed.
    int speed = 100;
    // Frames blended with the picture that ends where this one starts.
    int dissolve = 0;
    // Optional linked audio from a different source or speed than the picture.
    std::optional<Source> soundSource = {};
    int soundSpeed = 0; // 0 means follow `speed`.
    const Part& lead() const { return picture ? *picture : sound.value(); }
    const Source& audioSource() const { return soundSource ? *soundSource : source; }
    int effectiveAudioSpeed() const { return soundSpeed ? soundSpeed : speed; }
    int end() const;
    int available(Rate project) const;
    int audioAvailable(Rate project) const;
    int frameAt(int position, Rate project) const;
    bool operator==(const Clip&) const = default;
};
enum class Lane { Video, Audio };
struct Track {
    bool locked = false, muted = false, solo = false;
    double gain = 1, pan = 0;
    double duck = 0; // How far this track dips while the other tracks are heard.
    std::string name = {};
    int color = 0;     // Zero follows the media type. 1–6 are the editor's label colors.
    bool keep = false; // An explicitly created track stays visible when its last clip leaves.
    bool operator==(const Track&) const = default;
};
// The shape of the finished picture. Zero follows the first source.
struct Frame {
    int width = 0, height = 0;
    bool fill = true;
    bool operator==(const Frame&) const = default;
};
enum class CaptionPlace { Bottom, Center, Top };
struct Captions {
    bool on = false;
    CaptionPlace place = CaptionPlace::Bottom;
    int size = 100;
    bool boxed = true;
    bool highlight = false; // Color the word being spoken.
    bool operator==(const Captions&) const = default;
};
struct MarkerNote {
    std::string name;
    int color = 0;
    bool operator==(const MarkerNote&) const = default;
};
struct Sequence {
    explicit Sequence(Id sequenceId) : id(std::move(sequenceId)) {}
    Id id;
    Revision revision = 0;
    Rate rate;
    std::vector<Clip> clips;
    std::array<Track, videoTracks> video{};
    std::array<Track, audioTracks> audio{};
    std::vector<int> markers;
    std::map<int, MarkerNote> markerNotes;
    Frame frame{};
    Captions captions{};
    std::vector<GraphicLayer> layers;
    bool limiter = false;
    int length() const;
    bool hasAudio() const;
    // Layout-only edits do not choose a timebase. Once the last clip leaves, keep the
    // established rate for bin placements and alternate edits on that same timeline.
    bool retainedClock = false;
    bool followsSource() const {
        return clips.empty() && !retainedClock && markerNotes.empty() && markers.empty() &&
               layers.empty();
    }
    Rate rateFor(const Source& source) const { return followsSource() ? source.rate : rate; }
    Id canvasAnchor = {}; // An explicit layer reorder keeps the earlier raster until that source leaves.
    Id canvasSource() const;
    int trackCount(Lane type) const;
    bool audible(int lane) const;
    bool locked(const Clip&) const;
    bool visible(int lane) const;
    const Clip& get(const Id& clip) const;
    const Clip* find(const Id& clip) const;
    const Clip* at(int lane, int frame) const;
    // The picture that ends exactly where this one starts on the same lane.
    const Clip* before(const Clip& clip) const;
    // The picture that starts exactly where this one ends on the same lane.
    const Clip* after(const Clip& clip) const;
    // The sound that ends exactly where this one starts on the same audio lane.
    const Clip* audioBefore(const Clip& clip) const;
    // The sound that starts exactly where this one ends on the same audio lane.
    const Clip* audioAfter(const Clip& clip) const;
    bool operator==(const Sequence&) const = default;
};
struct TransitionSpan {
    int pre = 0;  // frames before cut (inside outgoing clip)
    int post = 0; // frames after cut (inside incoming clip)
    int total() const { return pre + post; }
    bool operator==(const TransitionSpan&) const = default;
};
struct AudioJoinSpan {
    int pre = 0;
    int post = 0;
    bool overlap = false;
    int total() const { return pre + post; }
    bool operator==(const AudioJoinSpan&) const = default;
};
TransitionSpan pictureTransitionSpan(const Sequence& seq, const Clip& incoming);
AudioJoinSpan audioTransitionSpan(const Sequence& seq, const Clip& incoming);
Clip clipFrom(Id, Source, Span, int at = 0, int videoLane = 0, int audioLane = 0);
Clip excerpt(Clip clip, int start, int end);
Motion motionAt(const Look&, int frame);
double volumeAt(const std::vector<VolumeKey>&, double frame); // Even between two keys, and 1 without any.
int freeAudioLane(const Sequence&, int start, int end, int preferred = 0, const Id& omit = {});
int independentAudioLane(const Sequence&, int start, int end);
int nearestSnap(const Sequence&, int candidate, int tolerance, int playhead, const Id& omit = {});

enum class Placement { Gap, Insert, Overwrite };
struct Insert {
    Id clip;
    Source source;
};
struct Place {
    Clip value;
    Placement mode = Placement::Gap;
};
struct Trim {
    Id clip;
    Span range;
    bool ripple = true;
};
struct Remove {
    Id clip;
    bool ripple = false;
};
struct Split {
    Id clip;
    int frame;
    Id right;
};
struct Move {
    Id clip;
    int at, videoLane, audioLane;
};
// A different picture or sound in the same place, such as another take.
struct Replace {
    Clip value;
};
// Take a picture clip to another place in its lane's running order. The clips it passes slide
// over to make room, so nothing outside that stretch moves.
struct Reorder {
    Id clip;
    int at; // Where its first frame was dropped.
};
struct SoundRange {
    Id clip;
    Part sound;
};
struct PictureRange {
    Id clip;
    Part picture;
};
struct SeparateAudio {
    Id clip;
    Id newId;
};
struct LinkClips {
    Id video;
    Id audio;
};
struct AdjustLook {
    Id clip;
    Look look;
};
struct AdjustSound {
    Id clip;
    Mix mix;
};
struct TrackMix {
    int lane;
    Track track;
    Lane type = Lane::Audio;
};
struct AddTrack {
    Lane type;
};
struct LabelTrack {
    Lane type;
    int index;
    std::string name;
    int color;
};
struct RemoveTrack {
    Lane type;
    int index;
};
struct ShiftTrack {
    Lane type;
    int from, to;
};
struct Marker {
    int frame;
    bool add;
};
struct AddMarkers {
    std::vector<int> frames;
};
struct NoteMarker {
    int frame;
    MarkerNote note;
};
struct Relink {
    Id clip;
    Source source;
};
struct Lock {
    Lane lane;
    bool locked;
    int index = 0;
};
struct Retime {
    Id clip;
    int speed;
    bool ripple = true;
    int fittedFrames = 0; // Zero preserves the normal full-span speed command.
    static Retime fit(const Clip& clip, int frames, bool ripple);
    int edgeTrim(const Clip& before) const;
};
struct Dissolve {
    Id clip;
    int frames;
};
// Remove stretches of program time and close the gaps on every track. Clips named in
// continuous, such as music, keep playing across the joins.
struct CutTime {
    std::vector<Span> spans;
    Id base; // Prefix for the new right-hand pieces.
    std::vector<Id> continuous = {};
};
struct SetFrame {
    Frame frame;
};
struct SetCaptions {
    Captions captions;
};
struct SetLayers {
    std::vector<GraphicLayer> values;
};
struct SetLimiter {
    bool on;
};
using Edit =
    std::variant<SetLayers, SetLimiter, Insert, Place, Trim, Remove, Split, Move, SoundRange,
                 PictureRange, SeparateAudio, LinkClips, AdjustLook, AdjustSound, TrackMix, Marker,
                 Relink, Lock, Retime, Dissolve, CutTime, SetFrame, SetCaptions, Reorder, Replace,
                 AddTrack, LabelTrack, RemoveTrack, ShiftTrack, AddMarkers, NoteMarker>;
using Edits = std::vector<Edit>;

struct TransitionPlan {
    bool ok = false;
    Edits edits;
    int appliedFrames = 0;
    int trimmedFrames = 0;
    std::string notice;
    std::string error;
};
TransitionPlan planTransition(const Sequence& seq, const Id& videoClipId, const Id& audioClipId,
                              bool wantVideo, bool wantAudio, int requestedFrames);

// A direct source range or a virtual, composited stream starting at frame zero.
struct Plan {
    Id sequence;
    Revision revision;
    Source source;
    Span frames;
    bool composite = false;
    Sample audioStart() const { return source.rate.sampleAt(frames.first); }
    Sample audioEnd() const { return source.rate.sampleAt(frames.end); }
    Sample audioSize() const { return audioEnd() - audioStart(); }
};
void validateBase(const Sequence&, const Id&, Revision);
void validateSequence(const Sequence&);
Sequence applyEdits(const Sequence&, const Edits&);
Plan compile(const Sequence&, bool composite = false);
} // namespace aureon
