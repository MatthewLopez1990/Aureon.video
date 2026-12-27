#include "Checks.hpp"
#include "creative/Book.hpp"
#include "creative/FilmCheck.hpp"
#include <QtEndian>
#include <cmath>
#include <numbers>

using namespace aureon;
using namespace aureon::creative;
using Kind = Finding::Kind;
namespace {
Clip shot(const char* id, int at, int frames, int lane = 0) {
    Clip clip;
    clip.id = id;
    clip.source = {"source", Rate(24), 2400, false};
    clip.picture = Part{{0, frames}, at, lane};
    return clip;
}
QByteArray tone(double seconds, double level) {
    const int count = int(seconds * sampleRate);
    QByteArray pcm(count * 4, 0);
    for (int i = 0; i < count; ++i) {
        const double wave = std::clamp(level * std::sin(2 * std::numbers::pi * 997 * i / sampleRate), -1., 1.);
        for (int channel = 0; channel < 2; ++channel)
            qToLittleEndian<qint16>(qint16(std::lround(wave * 32767)), pcm.data() + 4 * i + 2 * channel);
    }
    return pcm;
}
void pictures() {
    Sequence cut("cut");
    check(checkPicture(cut).isEmpty(), "Nothing to say about an empty cut");
    cut.clips = {shot("a", 0, 48), shot("b", 48, 48)};
    check(checkPicture(cut).isEmpty(), "Shots side by side are fine");
    cut.clips = {shot("a", 0, 48), shot("b", 52, 48), shot("c", 100, 2)};
    auto found = checkPicture(cut);
    check(found.size() == 2 && found[0].kind == Kind::Black && found[0].at == 48 && found[0].frames == 4 &&
              found[0].text == "4 frames of black between shots" && found[1].kind == Kind::Blink &&
              found[1].at == 100 && found[1].clip == "c",
          "Point to a gap and a leftover sliver in order");
    cut.clips[2] = shot("c", 40, 60, 1);
    check(checkPicture(cut).isEmpty(), "Another lane covers the gap");
    cut.video[1].muted = true;
    check(checkPicture(cut).size() == 1, "A hidden lane covers nothing");
    cut.clips.pop_back();
    GraphicLayer title;
    title.span = {46, 54};
    cut.layers = {title};
    check(checkPicture(cut).isEmpty(), "A title over black is a choice");
    cut.layers.clear();
    cut.clips = {shot("a", 24, 48)};
    Clip music;
    music.id = "music";
    music.source = {"song", Rate(24), 2400, true, true};
    music.sound = Part{{0, 120}, 0, 0};
    cut.clips.push_back(music);
    found = checkPicture(cut);
    check(found.size() == 2 && found[0].text == "1.0 s of black at the start" &&
              found[1].text == "2.0 s of black at the end" && found[1].at == 72,
          "Sound that runs past the picture");
    cut.clips.erase(cut.clips.begin());
    check(checkPicture(cut).isEmpty(), "A sound-only cut has no black");
}
void sounds() {
    check(checkSound({}, Rate(24)).isEmpty() && checkSound(QByteArray(sampleRate * 4, 0), Rate(24)).isEmpty(),
          "Silence is not a fault");
    check(checkSound(tone(4, .16), Rate(24)).isEmpty(), "A healthy mix");
    auto found = checkSound(tone(4, .02), Rate(24));
    check(found.size() == 1 && found[0].kind == Kind::Loudness && found[0].text.contains("quiet"), "Too quiet");
    // Distort one second in and again two seconds later.
    auto mix = tone(1, .16) + tone(.1, 1.6) + tone(2, .16) + tone(.1, 1.6) + tone(1, .16);
    found = checkSound(mix, Rate(24));
    check(!found.isEmpty() && found[0].kind == Kind::Clipping && found[0].at == 24 &&
              found[0].text.contains("2 places"),
          "Point to the first distorted moment");
    check(std::ranges::any_of(checkSound(tone(3, 1), Rate(24)),
                              [](const auto& f) { return f.text.contains("loud"); }),
          "Too loud");
}
void motion() {
    using media::Glitch;
    using media::GlitchKind;
    const auto clip = shot("fox", 100, 120);
    check(!checkMotion(clip, Rate(24), {}), "Clean motion");
    const auto one = checkMotion(clip, Rate(24), {{GlitchKind::StepBack, 60, 4}});
    check(one && one->at == 160 && one->clip == "fox" && one->text.contains("steps back"), "Open the shot there");
    QList<Glitch> held;
    for (int i = 2; i < 118; i += 5)
        held.append({GlitchKind::Repeat, i, 1});
    check(!checkMotion(clip, Rate(24), held), "Footage that always holds frames is meant to look that way");
    held.append({GlitchKind::StepBack, 119, 1});
    check(checkMotion(clip, Rate(24), held)->at == 219, "Still find a real fault in it");
}
Clip heard(const char* id, int at, int frames, int lane = 0) {
    Clip clip;
    clip.id = id;
    clip.source = {std::string(id) + "-sound", Rate(24), 2400, true, true};
    clip.sound = Part{{0, frames}, at, lane};
    return clip;
}
Clip linked(const char* id, int at, int frames) {
    auto clip = shot(id, at, frames);
    clip.source.id = std::string(id) + "-source";
    clip.source.hasAudio = true;
    clip.sound = clip.picture;
    return clip;
}
int count(const QList<Finding>& found, Kind kind) {
    return int(std::ranges::count(found, kind, &Finding::kind));
}
const Finding& only(const QList<Finding>& found, Kind kind, const char* reason,
                    std::source_location where = std::source_location::current()) {
    check(found.size() == 1 && found[0].kind == kind, reason, where);
    return found[0];
}
// What the film looks like after the offered button is pressed.
Sequence repaired(const Sequence& cut, const Finding& finding,
                  std::source_location where = std::source_location::current()) {
    check(finding.fix && !finding.fix->label.isEmpty(), "Offer a fix", where);
    return applyEdits(cut, {finding.fix->edit});
}
void pictureFixes() {
    Sequence cut("cut");
    cut.clips = {shot("a", 0, 48), shot("b", 52, 48), shot("c", 100, 2)};
    const auto found = checkPicture(cut);
    const auto closed = repaired(cut, found[0]);
    check(closed.get("b").picture->at == 48 && closed.length() == 98, "Close the gap");
    check(repaired(cut, found[1]).clips.size() == 2, "Delete the sliver");
    cut.video[0].locked = true;
    check(!checkPicture(cut)[0].fix && !checkPicture(cut)[1].fix,
          "Never offer an edit a locked track refuses");
    cut.video[0].locked = false;
    // Closing a gap brings later pictures forward on every track, so another picture there forbids it.
    cut.clips[2] = shot("hidden", 40, 60, 1);
    cut.video[1].muted = true;
    check(checkPicture(cut).size() == 1 && !checkPicture(cut)[0].fix, "A hidden picture fills the gap");
}
void repeatedFrames() {
    Sequence cut("cut");
    cut.clips = {shot("a", 0, 48), shot("b", 48, 48)};
    cut.clips[1].picture->range = {48, 96};
    check(checkTimeline(cut).isEmpty(), "A plain split plays on");
    cut.clips[1].picture->range = {42, 90};
    const auto found = checkTimeline(cut);
    const auto& twice = only(found, Kind::Repeat, "Six frames play twice");
    check(twice.at == 48 && twice.frames == 6 && twice.clip == "b" && twice.text.contains("6 frames"),
          "Say where");
    const auto fixed = repaired(cut, twice);
    check(fixed.get("b").picture->range == Span{48, 90} && checkTimeline(fixed).isEmpty(),
          "Trim them away");
    cut.clips[1].picture->range = {0, 48};
    check(checkTimeline(cut).isEmpty(), "A loop is meant to start again");
    cut.clips[1].picture->range = {10, 58};
    check(checkTimeline(cut).isEmpty(), "A long replay is a choice");
    cut.clips[1].picture->range = {42, 90};
    cut.clips[1].speed = 50;
    check(checkTimeline(cut).isEmpty(), "Another speed shows other moments");
    cut.clips[1].speed = 100;
    cut.clips[1].source.id = "other";
    check(checkTimeline(cut).isEmpty(), "Another file repeats nothing");
}
void beneath() {
    Sequence cut("cut");
    cut.clips = {shot("base", 0, 200), shot("a", 20, 40, 1), shot("b", 62, 40, 1)};
    for (auto& clip : cut.clips)
        clip.source.id = clip.id;
    auto found = checkTimeline(cut);
    const auto& peek = only(found, Kind::Beneath, "The lower picture peeks through");
    check(peek.at == 60 && peek.frames == 2, "Two frames");
    const auto fixed = repaired(cut, peek);
    check(fixed.get("a").picture->end() == 62 && checkTimeline(fixed).isEmpty(),
          "Lengthen the shot before");
    cut.clips[1].picture->range = {2360, 2400};
    cut.clips[2].picture->range = {10, 50};
    found = checkTimeline(cut);
    const auto other = repaired(cut, only(found, Kind::Beneath, "Nothing left to lengthen"));
    check(other.get("b").picture->at == 60 && other.get("b").picture->range.first == 8,
          "Start the next earlier");
    cut.clips[2].picture->range = {0, 40};
    check(!checkTimeline(cut)[0].fix, "No spare footage on either side");
    cut.clips.push_back(shot("cover", 50, 30, 2));
    check(checkTimeline(cut).isEmpty(), "A picture on top hides it");
    cut.clips.back().picture->lane = 1;
    cut.clips.back().picture->at = 150;
    cut.clips[2].picture->at = 72;
    check(checkTimeline(cut).isEmpty(), "A longer look at the lower picture is a choice");
}
void outOfStep() {
    Sequence cut("cut");
    cut.clips = {linked("a", 10, 48)};
    check(checkTimeline(cut).isEmpty(), "In step");
    cut.clips[0].sound = Part{{6, 60}, 16, 0};
    check(checkTimeline(cut).isEmpty(), "Sound may start later and run longer");
    cut.clips[0].sound = Part{{0, 48}, 13, 0};
    const auto found = checkTimeline(cut);
    const auto& late = only(found, Kind::Sync, "Three frames late");
    check(late.frames == 3 && late.text.contains("3 frames behind"), late.text.toStdString());
    check(repaired(cut, late).get("a").sound->at == 10, "Put it back");
    cut.clips[0].sound->at = 8;
    check(only(checkTimeline(cut), Kind::Sync, "Early").text.contains("ahead"), "Early sound");
    cut.clips[0].sound->at = 11;
    check(checkTimeline(cut).isEmpty(), "Nobody hears one frame");
    cut.clips[0].sound->at = 40;
    check(checkTimeline(cut).isEmpty(), "So far away it was moved on purpose");
    // Sound on its own track still belongs to its picture.
    auto apart = linked("a", 10, 48);
    apart.sound.reset();
    auto sound = heard("voice", 14, 48);
    sound.source = apart.source;
    cut.clips = {apart, sound};
    check(only(checkTimeline(cut), Kind::Sync, "Separated sound").clip == "voice", "Name the sound");
    cut.audio[0].muted = true;
    check(checkTimeline(cut).isEmpty(), "Muted sound cannot be out of step");
}
void leftovers() {
    Sequence cut("cut");
    cut.clips = {shot("a", 0, 48), shot("b", 60, 48)};
    cut.clips[1].source.id = "b";
    cut.clips[1].dissolve = 12;
    auto found = checkTimeline(cut);
    const auto& dead = only(found, Kind::Dissolve, "Nothing to dissolve from");
    check(dead.at == 60 && repaired(cut, dead).get("b").dissolve == 0, "Take it off");
    cut.clips[1].picture->at = 48;
    check(checkTimeline(cut).isEmpty(), "A dissolve that works");

    GraphicLayer title;
    title.id = "title";
    title.content = "The end";
    title.span = {40, 90};
    cut.layers = {title};
    check(checkTimeline(cut).isEmpty(), "A title inside the film");
    cut.layers[0].span = {80, 130};
    found = checkTimeline(cut);
    check(only(found, Kind::Unseen, "Cut short").text.contains("The end") && found[0].at == 80,
          "Say which");
    cut.layers[0].span = {200, 260};
    found = checkTimeline(cut);
    check(only(found, Kind::Unseen, "Never seen").at == 95 && found[0].text.contains("after the film"),
          "Show the end");
    cut.layers[0].span = {10, 22};
    cut.layers[0].content = "Forty years later, in a village by the frozen sea";
    check(only(checkTimeline(cut), Kind::Hurried, "Half a second for a sentence").frames == 12,
          "Too short to read");
    cut.layers[0].kind = GraphicLayer::Logo;
    check(checkTimeline(cut).isEmpty(), "A logo has nothing to read");
}
void solo() {
    Sequence cut("cut");
    cut.clips = {linked("a", 0, 48), heard("music", 0, 48, 1)};
    cut.audio[1].solo = true;
    cut.audio[1].name = "Score";
    auto found = checkTimeline(cut);
    const auto& left = only(found, Kind::Solo, "Solo leaves the voice out");
    check(left.text.contains("Score") && left.clip == "a", left.text.toStdString());
    check(repaired(cut, left).audible(0), "Turn solo off");
    cut.audio[1].name.clear();
    check(checkTimeline(cut)[0].text.contains("A2"), "An unnamed track");
    cut.audio[0].muted = true;
    check(checkTimeline(cut).isEmpty(), "Muted anyway");
    cut.audio = {};
    cut.video.back().solo = true;
    cut.clips.push_back(shot("top", 0, 20, videoTracks - 1));
    check(count(checkTimeline(cut), Kind::Solo) == 1, "The highest picture track counts too");
}
QByteArray joined(std::initializer_list<QByteArray> parts) {
    QByteArray all;
    for (const auto& part : parts)
        all += part;
    return all;
}
void soundEdits() {
    Sequence cut("cut");
    cut.clips = {heard("a", 0, 48), heard("b", 48, 48)};
    // The second tone starts at its peak, far from where the first one ended.
    const auto quiet = tone(2, .1);
    auto peak = tone(2.1, .8);
    peak = peak.mid(4 * 12, 4 * 2 * sampleRate); // A quarter wave of 997 Hz is 12 samples.
    auto fading = QByteArray(sampleRate * 2 * 4, 0);
    check(checkSoundEdits(cut, joined({tone(4, .1)})).size() == 1, "Only its hard ending");
    // End in silence, so that nothing but the cut stands out.
    cut.clips[1].mix.fadeOut = 12;
    peak.replace(peak.size() - 4 * sampleRate / 10, 4 * sampleRate / 10,
                 QByteArray(4 * sampleRate / 10, 0));
    auto found = checkSoundEdits(cut, joined({quiet, peak}));
    const auto& click = only(found, Kind::Click, "A click at the cut");
    check(click.at == 48 && click.clip == "b", "Where it is");
    const auto smooth = repaired(cut, click);
    check(smooth.length() == cut.length() && smooth.get("b").mix.crossfade > 0,
          "A tiny crossfade moves nothing");
    // With no clip before it, the sound itself starts with a jump.
    cut.clips.erase(cut.clips.begin());
    const auto alone = joined({QByteArray(4 * 2 * sampleRate, 0), peak});
    check(repaired(cut, only(checkSoundEdits(cut, alone), Kind::Click, "It starts with a click"))
                  .get("b")
                  .mix.fadeIn == 1,
          "Fade in over one frame");
    // A sound that ends with a jump under a quieter one that plays on.
    cut.clips = {heard("a", 0, 48), heard("under", 0, 96, 1)};
    cut.clips[1].mix.fadeOut = 12;
    auto ends = tone(2.1, .8);
    ends = ends.mid(4 * 12, 4 * 2 * sampleRate) + QByteArray(4 * 2 * sampleRate, 0);
    qToLittleEndian<qint16>(26000, ends.data() + 4 * 2 * sampleRate - 4);
    check(repaired(cut, only(checkSoundEdits(cut, ends), Kind::Click, "It ends with a click"))
                  .get("a")
                  .mix.fadeOut == 1,
          "Fade out over one frame");
    check(checkSoundEdits(cut, joined({tone(4, .1)})).isEmpty(), "Sound that plays on through an edit");
    cut.audio[0].locked = true;
    check(!checkSoundEdits(cut, ends)[0].fix, "A locked track stays as it is");
    cut.audio[0].locked = false;

    // The first sound stops dead and nothing follows.
    cut.clips = {heard("a", 0, 48), shot("b", 48, 48)};
    found = checkSoundEdits(cut, joined({tone(2, .3), fading}));
    const auto& dead = only(found, Kind::Cutoff, "Stops dead");
    check(dead.at == 47 && dead.clip == "a" && repaired(cut, dead).get("a").mix.fadeOut == 12,
          "Fade it out");
    auto soft = tone(2, .3);
    soft.replace(soft.size() - 4 * sampleRate / 10, 4 * sampleRate / 10,
                 QByteArray(4 * sampleRate / 10, 0));
    check(checkSoundEdits(cut, joined({soft, fading})).isEmpty(), "Sound that ended by itself");
    check(checkSoundEdits(cut, joined({tone(2, .03), fading})).isEmpty(), "Faint air may simply stop");

    // A hole shorter than a second between two loud sounds.
    cut.clips = {heard("a", 0, 48), heard("b", 54, 42)};
    cut.clips[1].mix.fadeOut = 12;
    auto rest = tone(1.75, .3);
    rest.replace(rest.size() - 4 * sampleRate / 10, 4 * sampleRate / 10,
                 QByteArray(4 * sampleRate / 10, 0));
    const auto holed = joined({tone(2, .3), QByteArray(sampleRate, 0), rest});
    found = checkSoundEdits(cut, holed);
    const auto& hole = only(found, Kind::Dropout, "The sound drops out");
    check(hole.at == 48 && hole.frames == 6 && repaired(cut, hole).get("a").sound->end() == 54,
          "Carry it across");
    cut.clips[0].sound->range = {2352, 2400};
    check(!checkSoundEdits(cut, holed)[0].fix, "No more sound to carry across");
    cut.clips.push_back(heard("music", 0, 96, 1));
    cut.clips.back().mix.fadeOut = 12;
    check(count(checkSoundEdits(cut, holed), Kind::Dropout) == 0, "Music plays through the hole");
    cut.audio[1].muted = true;
    check(count(checkSoundEdits(cut, holed), Kind::Dropout) == 1, "Muted music does not");
    check(checkSoundEdits(cut, {}).isEmpty(), "No mix, nothing to hear");
}
void levels() {
    auto loud = heard("a", 0, 96), quiet = heard("b", 96, 96);
    const auto first = clipLoudness(loud, Rate(24), tone(10, .3));
    const auto second = clipLoudness(quiet, Rate(24), tone(10, .03));
    check(first && second && std::abs(*first - *second - 20) < .5, "Twenty LU apart");
    loud.mix.gain = .5;
    check(std::abs(*first - *clipLoudness(loud, Rate(24), tone(10, .3)) - 6) < .1, "Volume counts");
    loud.mix = {};
    quiet.mix.volume = {{0, 1}, {40, .2}};
    check(!clipLoudness(quiet, Rate(24), tone(10, .03)), "Volume shaped by hand is a choice");
    quiet.mix = {};
    quiet.sound->range = {0, 12};
    check(!clipLoudness(quiet, Rate(24), tone(10, .03)), "Too short to judge");
    check(!clipLoudness(loud, Rate(24), {}), "No sound to read");
    quiet.sound->range = {0, 96};

    Sequence cut("cut");
    cut.clips = {loud, quiet};
    const auto found = checkLevels(cut, {{"a", -16}, {"b", -28}});
    const auto& jump = only(found, Kind::Jump, "Twelve decibels down");
    check(jump.at == 96 && jump.text.contains("12 dB quieter"), jump.text.toStdString());
    check(std::abs(repaired(cut, jump).get("b").mix.gain - 3.98) < .011, "Bring it up");
    check(checkLevels(cut, {{"a", -16}, {"b", -22}}).isEmpty(), "Voices differ a little");
    check(checkLevels(cut, {{"a", -16}, {"b", -60}}).isEmpty(), "Nearly silent on purpose");
    check(!checkLevels(cut, {{"a", -10}, {"b", -40}})[0].fix, "Too far to raise cleanly");
    cut.clips[1].sound->at = 200;
    check(checkLevels(cut, {{"a", -16}, {"b", -28}}).isEmpty(), "Far apart, nobody compares them");
}
void speakers() {
    auto left = tone(4, .16);
    for (qsizetype i = 0; i < left.size(); i += 4)
        qToLittleEndian<qint16>(0, left.data() + i + 2);
    check(count(checkSound(left, Rate(24)), Kind::OneSided) == 1 &&
              checkSound(left, Rate(24)).last().text.contains("left"),
          "Sound on the left only");
    auto turned = tone(4, .16);
    for (qsizetype i = 0; i < turned.size(); i += 4)
        qToLittleEndian<qint16>(-qFromLittleEndian<qint16>(turned.constData() + i),
                                turned.data() + i + 2);
    check(count(checkSound(turned, Rate(24)), Kind::Phase) == 1 &&
              checkSound(turned, Rate(24)).last().whole(),
          "Vanishes on one speaker");
    auto right = tone(4, .16);
    for (qsizetype i = 0; i < right.size(); i += 4)
        qToLittleEndian<qint16>(0, right.data() + i);
    check(checkSound(right, Rate(24)).last().text.contains("right"), "Sound on the right only");
}
MediaFile file(const Clip& clip, int width, int height) {
    return {clip.source, "digest-" + clip.source.id, clip.source.id, {}, Origin::Copy, width, height,
            {}};
}
Library filed(const Sequence& cut, QSize size) {
    Library files;
    for (const auto& clip : cut.clips)
        files.insert_or_assign(clip.source.id, file(clip, size.width(), size.height()));
    return files;
}
void delivery() {
    const QSize hd(1920, 1080);
    Sequence cut("cut");
    cut.clips = {shot("a", 0, 48), shot("b", 48, 48), shot("c", 96, 48)};
    for (auto& clip : cut.clips)
        clip.source.id = clip.id;
    auto files = filed(cut, hd);
    check(checkDelivery(cut, files, hd).isEmpty(), "Everything fits");

    files.at("b") = file(cut.clips[1], 1080, 1080);
    auto found = checkDelivery(cut, files, hd);
    const auto& bars = only(found, Kind::Bars, "A square shot");
    check(bars.at == 48 && bars.text.contains("sides"), "Bars at the sides");
    const auto filled = repaired(cut, bars);
    check(filled.frame == Frame{16, 9, true} && checkDelivery(filled, files, hd).isEmpty(),
          "Fill the frame");
    files.at("b") = file(cut.clips[1], 1920, 800);
    check(checkDelivery(cut, files, hd)[0].text.contains("top and bottom"), "A wide shot");
    cut.frame = {16, 9, false};
    check(checkDelivery(cut, files, hd).isEmpty(), "Show it all was chosen in Frame shape");
    cut.frame = {};
    files.at("c") = file(cut.clips[2], 1080, 1080);
    found = checkDelivery(cut, files, hd);
    check(only(found, Kind::Bars, "Most shots are square").text.contains("2 shots") && !found[0].fix,
          "The film has the wrong shape, so cropping most of it is no fix");
    files = filed(cut, hd);

    files.at("b") = file(cut.clips[1], 1280, 720);
    check(checkDelivery(cut, files, hd).isEmpty(), "720p holds up in 1080p");
    files.at("b") = file(cut.clips[1], 848, 480);
    check(only(checkDelivery(cut, files, hd), Kind::Soft, "480p does not").text.contains("2.3"),
          "How much");
    files = filed(cut, hd);

    cut.clips[1].source.rate = Rate(30);
    check(only(checkDelivery(cut, files, hd), Kind::FrameRate, "30 in 24").text.contains("30"),
          "Name the rate");
    cut.clips[1].source.rate = Rate(24000, 1001);
    check(checkDelivery(cut, files, hd).isEmpty(), "Nobody sees 23.976 in 24");
    cut.clips[1].source.rate = Rate(12);
    check(checkDelivery(cut, files, hd).isEmpty(), "Every frame twice is even");
    cut.clips[1].source.rate = Rate(48);
    check(checkDelivery(cut, files, hd).isEmpty(), "Every other frame is even");
    cut.clips[1].source.rate = Rate(24);

    // A move that drifts too far uncovers the edge.
    auto& keys = cut.clips[1].look.motion;
    keys = {{0, .5, .5, 1.1, 1}, {40, .6, .5, 1.1, 1}};
    found = checkDelivery(cut, files, hd);
    const auto& edge = only(found, Kind::Edge, "The left edge shows");
    check(edge.at == 88 && checkDelivery(repaired(cut, edge), files, hd).isEmpty(),
          "Zoom in to cover it");
    keys = {{0, .5, .5, 1.1, 1}, {40, .54, .5, 1.1, 1}};
    check(checkDelivery(cut, files, hd).isEmpty(), "A move that stays inside");
    keys = {{0, .5, .5, .9, 1}};
    check(checkDelivery(cut, files, hd).isEmpty(), "A frame around the picture is a choice");
    keys = {{0, .75, .5, .5, 1}};
    check(checkDelivery(cut, files, hd).isEmpty(), "So is a small picture");
    keys = {{0, .55, .5, 1, 1}};
    cut.clips.push_back(shot("under", 40, 60, 1));
    files.insert({"source", file(cut.clips.back(), 1920, 1080)});
    check(checkDelivery(cut, files, hd).isEmpty(), "Another picture is behind it");
    files.erase("a");
    check(checkDelivery(cut, files, hd).isEmpty(), "A missing file is reported elsewhere");
}
void captions() {
    Sequence cut("cut");
    cut.clips = {linked("a", 0, 48), linked("b", 48, 48)};
    check(!checkCaptions(cut, {}), "Captions are off");
    cut.captions.on = true;
    const Speech known{{"a-source", {}}};
    const auto missing = checkCaptions(cut, known);
    check(missing && missing->kind == Kind::Captions && missing->at == 48 && missing->clip == "b",
          "One was not heard");
    cut.audio[0].muted = true;
    check(!checkCaptions(cut, known), "Muted sound needs no words");
}
void cast() {
    Book book;
    Asset fox{"fox", "character", "Fox", "fox", {}, {}};
    fox.versions = {{"v1", "front", "one", "test", 1, true}, {"v2", "front", "two", "test", 2, true}};
    book.assets = {fox};
    Sequence cut("cut");
    Library files;
    const QStringList versions{"v2", "v1", "v2"};
    for (int i = 0; i < 3; ++i) {
        auto clip = shot(("s" + std::to_string(i)).c_str(), 48 * i, 48);
        clip.source.id = clip.id;
        cut.clips.push_back(clip);
        files.insert({clip.id, file(clip, 1920, 1080)});
        Take take;
        take.id = QString("take%1").arg(i);
        take.digest = QString::fromStdString("digest-" + clip.id);
        take.references = {{"fox", versions[i], "front", versions[i] == "v1" ? "one" : "two"}};
        book.takes.append(take);
    }
    const auto found = checkCast(cut, files, book);
    const auto& other = only(found, Kind::Cast, "One shot uses the old fox");
    check(other.clip == "s1" && other.at == 48 && other.text.contains("Fox") &&
              other.text.contains("version 1") && other.advice.contains("version 2"),
          other.text.toStdString());
    book.takes[1].references[0].view = "profile";
    check(checkCast(cut, files, book).isEmpty(), "Another view is no contradiction");
    book.takes[1].references = book.takes[0].references;
    check(checkCast(cut, files, book).isEmpty(), "The same fox everywhere");
    check(checkCast(cut, {}, book).isEmpty(), "Footage that was not made here");
}
// A bright box on a textured ground, a step further to the right in each frame.
media::StripFrame drawing(int step, int lift = 0) {
    media::StripFrame frame(media::stripWidth * media::stripHeight * 3, 0);
    for (int y = 0; y < media::stripHeight; ++y)
        for (int x = 0; x < media::stripWidth; ++x) {
            const bool box = x >= 8 + 2 * step && x < 24 + 2 * step && y > 15 && y < 40;
            const int value = (box ? 210 : 60 + (x * 7 + y * 13) % 50) + lift;
            for (int c = 0; c < 3; ++c)
                frame[3 * (y * media::stripWidth + x) + c] = char(value);
        }
    return frame;
}
media::Strip moving(int first, int count, int lift = 0) {
    media::Strip strip;
    for (int i = 0; i < count; ++i)
        strip.append(drawing(first + i, lift));
    return strip;
}
media::Strip dark(int count) {
    return media::Strip(count, media::StripFrame(media::stripWidth * media::stripHeight * 3, 1));
}
void edges() {
    Sequence cut("cut");
    cut.clips = {shot("a", 0, 48), shot("b", 48, 48)};
    cut.clips[0].picture->range = {100, 148};
    const auto& clip = cut.clips[0];
    check(!checkOpening(cut, clip, moving(0, 24)) && !checkEnding(cut, clip, moving(0, 30)),
          "Clean ends");
    const auto black = checkOpening(cut, clip, dark(3) + moving(0, 21));
    check(black && black->kind == Kind::Dark && black->at == 0 && black->frames == 3,
          "Three black frames");
    check(repaired(cut, *black).get("a").picture->range == Span{103, 148}, "Trim them");
    check(!checkOpening(cut, clip, dark(24)), "All black is a choice");
    cut.clips[0].look.fadeIn = 6;
    check(!checkOpening(cut, clip, dark(3) + moving(0, 21)), "A fade starts in the dark");
    cut.clips[0].look = {};
    const auto ending = checkEnding(cut, clip, moving(0, 28) + dark(2));
    check(ending && ending->kind == Kind::Dark && ending->at == 46 &&
              repaired(cut, *ending).get("a").picture->range == Span{100, 146},
          "Black at the end");
    // Trims count timeline frames, whatever the speed of the footage.
    cut.clips[0].speed = 200;
    const auto fast = checkOpening(cut, clip, dark(4) + moving(0, 20));
    check(fast && fast->frames == 2 && repaired(cut, *fast).get("a").picture->range.first == 102,
          "Twice the speed");
    cut.clips[0].speed = 100;
    const auto held = checkEnding(cut, clip, moving(0, 12) + media::Strip(20, drawing(11)));
    check(held && held->kind == Kind::Freeze && held->frames == 20 && held->at == 28, "It stops moving");
    const auto trimmed = repaired(cut, *held);
    check(trimmed.get("a").picture->range == Span{100, 128} && trimmed.get("b").picture->at == 28,
          "Trim the rest");
    check(!checkEnding(cut, clip, moving(0, 24) + media::Strip(8, drawing(23))),
          "A short hold is acting");
    check(!checkEnding(cut, clip, media::Strip(30, drawing(3))), "A still picture never moved");
}
void joins() {
    Sequence cut("cut");
    cut.clips = {shot("a", 0, 48), shot("b", 48, 48)};
    check(!continuedFrom(cut, cut.clips[1]), "The same file is checked frame by frame elsewhere");
    cut.clips[1].source.id = "next";
    check(continuedFrom(cut, cut.clips[1]) == &cut.clips[0] && !continuedFrom(cut, cut.clips[0]),
          "Two files");
    const auto& next = cut.clips[1];
    const auto before = moving(0, 12);
    check(checkJoin(cut, next, before, moving(12, 24)).isEmpty(), "Carries on");
    const auto found = checkJoin(cut, next, before, moving(9, 24));
    const auto& again = only(found, Kind::Replay, "Goes back three frames");
    check(again.at == 48 && again.frames == 3, "How many");
    check(repaired(cut, again).get("b").picture->range.first == 3, "Start on the new moment");
    const auto colors = checkJoin(cut, next, before, moving(12, 24, -12));
    check(only(colors, Kind::Color, "Suddenly darker").text.contains("darker"), "Say which way");
    cut.clips[1].look.exposure = .2;
    check(checkJoin(cut, next, before, moving(12, 24, -12)).isEmpty(),
          "Graded apart, so the footage says nothing");
    cut.clips[1].look = {};
    media::Strip other;
    for (int i = 0; i < 24; ++i)
        other.append(
            media::StripFrame(media::stripWidth * media::stripHeight * 3, char(40 + 60 * (i % 2))));
    check(checkJoin(cut, next, before, other).isEmpty(), "Another scene has nothing to continue");
    check(checkJoin(cut, next, media::Strip(12, drawing(3)), media::Strip(24, drawing(3))).isEmpty(),
          "Still pictures have no motion to repeat");
    cut.clips[1].dissolve = 6;
    check(!continuedFrom(cut, cut.clips[1]), "A dissolve hides the join");
}
} // namespace
int main() {
    // Every group runs, so one failure does not hide the next.
    int failed = 0;
    for (auto* group :
         {pictures, sounds, motion, pictureFixes, repeatedFrames, beneath, outOfStep, leftovers, solo,
          soundEdits, levels, speakers, delivery, captions, cast, edges, joins})
        failed += runTests(group);
    return failed;
}
