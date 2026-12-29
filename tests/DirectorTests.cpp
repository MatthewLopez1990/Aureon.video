#include "Checks.hpp"
#include "creative/Director.hpp"
#include "creative/GraphicLayers.hpp"
#include "creative/GraphicTemplates.hpp"
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtEndian>
#include <cmath>
#include <numbers>

using namespace aureon;
using namespace aureon::creative;
using Object = QJsonObject;
using Array = QJsonArray;
namespace {
const Rate rate(24);
QByteArray tone(double seconds, double level) {
    QByteArray pcm(int(seconds * sampleRate) * 4, Qt::Uninitialized);
    for (int i = 0; i < pcm.size() / 4; ++i)
        for (int c : {0, 2})
            qToLittleEndian<qint16>(
                qint16(32000 * level * std::sin(2 * std::numbers::pi * 440 * i / sampleRate)),
                pcm.data() + i * 4 + c);
    return pcm;
}
media::PreviewPtr footage(QColor color, double level, int frames = 240) {
    auto preview = std::make_shared<media::Preview>();
    preview->virtualFrames = frames;
    preview->pcm = tone(frames / 24., level);
    preview->renderFrame = [color](int f) {
        QImage image(160, 90, QImage::Format_RGB32);
        image.fill(color);
        for (int x = 0; x < 40; ++x)
            image.setPixelColor((x + f) % 160, 45, Qt::white);
        return image;
    };
    return preview;
}
struct Set {
    Sequence seq{"story"};
    media::PreviewMap previews;
    Speech speech;
    ShotNotes notes;
    void add(const Id& id, Span range, int at, QColor color = QColor(90, 80, 40), double level = .1) {
        previews[id] = footage(color, level);
        auto clip = clipFrom("clip-" + id, Source{id, rate, 240, true}, range, at);
        clip.sound->lane = int(seq.clips.size()) % 2;
        seq.clips.push_back(clip);
    }
};
Set story() {
    Set s;
    s.seq.rate = rate;
    s.add("field", {0, 240}, 0);
    s.add("gate", {24, 216}, 240, QColor(100, 90, 45), .4);
    s.add("barn", {0, 240}, 432, QColor(20, 70, 60), .02);
    s.speech["barn"] = {{sampleRate * 3 / 2, sampleRate * 2, "No"}, {sampleRate * 2, sampleRate * 5 / 2, "wind."}};
    s.notes["field"] = {"The Field", "Golden light on a still field", "Field"};
    return s;
}
Object cut(int clip, double in, double out, const char* sound, Object more = {}) {
    Object c{{"clip", clip}, {"in", in}, {"out", out}, {"join", "cut"}, {"joinSeconds", 0}, {"sound", sound},
             {"lead", 0}, {"tail", 0}, {"slip", false}, {"level", 0}, {"hush", Array{}}, {"keep", Array{}},
             {"title", ""}, {"logo", false}, {"why", ""}};
    for (auto it = more.begin(); it != more.end(); ++it)
        c[it.key()] = it.value();
    return c;
}
Object seen(int clip, Object more = {}) {
    Object c{{"clip", clip}, {"sees", "Water"}, {"hears", "Birds"}, {"speech", Array{}}, {"music", false},
             {"look", clip == 3 ? "indoors" : "field"}, {"flaws", ""}};
    for (auto it = more.begin(); it != more.end(); ++it)
        c[it.key()] = it.value();
    return c;
}
QByteArray plan(const Array& cuts, const Array& echoes = {}, const Array& log = {seen(1), seen(2), seen(3)}) {
    return QJsonDocument(Object{{"plan", "Open quietly."}, {"fadeUp", 2}, {"fadeDown", 1.5}, {"log", log},
                                {"cuts", cuts}, {"echoes", echoes}})
        .toJson();
}
Sequence finished(const Set& s, const Dailies& f, const EditPlan& p, const Assignment& a) {
    return applyEdits(blankFrom(s.seq), stage(f, p, a, s.seq));
}
std::vector<Clip> shots(const Sequence& seq) {
    std::vector<Clip> result;
    for (const auto& c : seq.clips)
        if (c.picture && c.picture->lane == 0)
            result.push_back(c);
    std::ranges::sort(result, {}, [](const Clip& c) { return c.picture->at; });
    return result;
}

void everythingIsShown() {
    const auto s = story();
    const auto f = gather(s.seq, s.speech, s.previews, s.notes, false, {});
    check(f.takes.size() == 3 && f.takes[0].name == "The Field" && f.takes[1].used == Span{24, 216} &&
              f.takes[1].shown == Span{0, 240},
          "Shots arrive in order, with the spare footage around a trim");
    const auto shown = showTakes(f, {});
    check(shown.size() == 3 && shown[0].label.contains("Shot 1") && shown[0].label.contains("The Field") &&
              shown[0].label.contains("Golden light"),
          "A shot is introduced by its name and what it was written to show");
    check(shown[1].label.contains("1.0–9.0"), "A trimmed shot says which part is in use");
    check(shown[2].label.contains("1.5–2.5 “No wind.”"), "Lines arrive with their exact times");
    const auto sheet = QImage::fromData(shown[0].image);
    check(sheet.width() == 4 * 384 && sheet.height() >= 3 * 216, "A dozen frames large enough to read");
    check(shown[0].wav.startsWith("RIFF") && shown[0].wav.size() == 44 + 10 * 24000 * 2,
          "The whole sound of a shot is heard");
}
void soundIsCutApartFromPicture() {
    const auto s = story();
    const auto f = gather(s.seq, s.speech, s.previews, s.notes, false, {});
    Assignment a;
    const auto p = readPlan(
        plan({cut(1, 0, 5, "bed", {{"tail", 1}}),
              cut(2, 2, 8, "effect", {{"lead", .5}, {"tail", .5}, {"hush", Array{Object{{"from", 2.4}, {"to", 2.6}}}}}),
              cut(3, 1, 9, "voice", {{"join", "dissolve"}, {"joinSeconds", .5}, {"lead", 1}})},
             {Object{{"clip", 2}, {"from", 1}, {"to", 4}, {"cut", 3}, {"offset", -1}, {"level", -6}, {"fadeIn", 1}, {"fadeOut", .5}}}),
        f, a);
    const auto seq = finished(s, f, p, a);
    const auto cuts = shots(seq);
    check(cuts.size() == 3 && cuts[1].picture->at == 120 && cuts[1].sound->at == 108 && cuts[0].sound->end() == 144,
          "Sound leads and trails the picture it belongs to");
    check(cuts[0].sound->lane != cuts[1].sound->lane, "Overlapping sounds sit on two tracks");
    check(cuts[2].dissolve == 12 && cuts[0].look.fadeIn == 48 && cuts[2].look.fadeOut == 36,
          "Transitions and the opening and closing fades are placed");
    check(!cuts[1].mix.volume.empty(), "A pop is ducked out");
    check(seq.clips.size() == 4 && seq.limiter, "A sound can return elsewhere, and peaks are held");
    // A quiet line, a loud splash and a medium bed land where a mixer would put them.
    const auto lufs = [&](const Clip& c) {
        return media::integratedLoudness(s.previews.at(c.source.id)->pcm, 0, 10 * sampleRate) +
               20 * std::log10(c.mix.gain);
    };
    check(std::abs(lufs(cuts[0]) + 24) < .5 && std::abs(lufs(cuts[1]) + 20) < .5,
          "Beds sit under events, whatever level they were recorded at");
    check(cuts[2].mix.gain > 1 && lufs(cuts[2]) > -24, "A quiet line is brought forward");
}
// The same narrator from three generated shots: one of them came out thin and hissing.
void voicesShareOneTone() {
    auto s = story();
    for (const auto* id : {"field", "gate", "barn"}) {
        s.speech[id] = {{sampleRate, sampleRate * 3, "No"}, {sampleRate * 3, sampleRate * 5, "wind."}};
        auto voice = std::make_shared<media::Preview>(*s.previews[id]);
        voice->pcm = tone(10, .1);
        const double hiss = QByteArray(id) == "gate" ? .06 : .01;
        for (int i = 0; i < voice->pcm.size() / 4; ++i)
            for (int c : {0, 2}) {
                auto* at = voice->pcm.data() + i * 4 + c;
                qToLittleEndian<qint16>(qint16(qFromLittleEndian<qint16>(at) +
                                               32000 * hiss * std::sin(2 * std::numbers::pi * 9000 * i / sampleRate)), at);
            }
        s.previews[id] = voice;
    }
    const auto edit = [&] {
        const auto f = gather(s.seq, s.speech, s.previews, s.notes, false, {});
        Assignment a;
        const auto p = readPlan(plan({cut(1, 0, 9, "voice"), cut(2, 1, 8, "voice"), cut(3, 0, 9, "voice")}), f, a);
        return shots(finished(s, f, p, a));
    };
    auto cuts = edit();
    check(cuts[1].mix.eq[2] < -2 && cuts[1].mix.eq[2] >= -5 && std::abs(cuts[0].mix.eq[2]) < 1 && std::abs(cuts[2].mix.eq[2]) < 1,
          "A thin, sharp voice is brought toward the others: " + std::to_string(cuts[1].mix.eq[2]));
    s.seq.clips[1].mix.eq = {-4, 3, 1};
    cuts = edit();
    check(cuts[1].mix.eq == std::array{-4., 3., 1.}, "A tone set by hand stays");
}
void noSoundEndsOnACut() {
    const auto s = story();
    const auto f = gather(s.seq, s.speech, s.previews, s.notes, false, {});
    Assignment a;
    const auto p = readPlan(plan({cut(1, 0, 5, "bed"), cut(2, 2, 8, "bed"), cut(3, 1, 9, "voice")}), f, a);
    const auto cuts = shots(finished(s, f, p, a));
    check(cuts[1].sound->at < cuts[0].sound->end() - 8 && cuts[2].sound->at < cuts[1].sound->end() - 8,
          "Even when a plan forgets, neighbouring sounds are blended");
}
void plansAreMadeSafe() {
    const auto s = story();
    const auto f = gather(s.seq, s.speech, s.previews, s.notes, false, {});
    Assignment a;
    auto p = readPlan(plan({cut(1, -3, 99, "bed", {{"lead", 50}, {"joinSeconds", 9}, {"level", 60}}), cut(2, 4, 4.1, "bed"),
                            cut(2, 0, 9.8, "bed"), cut(2, 3, 6, "bed"), cut(3, 2.2, 8, "voice")}),
                      f, a);
    check(p.cuts.size() == 3 && p.cuts[0].in == 0 && p.cuts[0].out == 10 && p.cuts[0].level <= 9 &&
              p.cuts[1].in == 1 && p.cuts[1].out == 9,
          "Times stay inside the footage in use, and nothing plays twice");
    const auto cuts = shots(finished(s, f, p, a));
    check(cuts[2].sound->range.first <= 36, "A line is heard from its first word");
    rejects([&] { readPlan("{}", f, a); }, "usable");
    rejects([&] { readPlan(plan({cut(9, 0, 4, "bed")}), f, a); }, "usable");
    a.seconds = 12;
    p = readPlan(plan({cut(1, 0, 10, "bed"), cut(2, 1, 9, "effect"), cut(3, 1, 9, "voice")}), f, a);
    double total = 0;
    for (const auto& c : p.cuts)
        total += c.out - c.in;
    check(total <= 12.01 && p.cuts.size() == 3 && p.cuts[2].in <= 1.5 && p.cuts[2].out >= 2.5,
          "A running time is met without cutting a line");
}
void picksCanBeKept() {
    auto s = story();
    s.seq.clips[1].dissolve = 10;
    s.seq.clips[2].picture->at += 20;
    s.seq.clips[2].sound->at += 20;
    Assignment a;
    a.keepShots = true;
    const auto f = gather(s.seq, s.speech, s.previews, s.notes, true, {});
    const auto p = readPlan(plan({cut(3, 4, 5, "voice", {{"lead", .5}}), cut(1, 2, 3, "bed", {{"tail", 1}})}), f, a);
    const auto cuts = shots(finished(s, f, p, a));
    check(cuts.size() == 3 && cuts[0].source.id == "field" && cuts[1].source.id == "gate" &&
              cuts[1].picture->range.size() >= 180 && cuts[1].dissolve == 10,
          "Every chosen shot, its order and its transition stay");
    check(cuts[2].picture->at - cuts[1].picture->end() == 20, "A pause the editor left is kept");
    check(cuts[0].sound->end() > cuts[0].picture->end(), "Its sound may still run on");
}
void otherTracksTravelAlong() {
    auto s = story();
    s.previews["music"] = footage(Qt::black, .1, 2400);
    s.previews["voice"] = footage(Qt::black, .1);
    auto music = clipFrom("music", Source{"music", rate, 2400, true, true}, {0, 672}, 0, -1, 3);
    auto line = clipFrom("line", Source{"voice", rate, 240, true, true}, {0, 48}, 480, -1, 4);
    s.seq.audio[3].gain = .5;
    s.seq.clips.push_back(music);
    s.seq.clips.push_back(line);
    s.seq.layers.push_back(placedScene(filledTemplate("title", {"The Keeper"}), {444, 500}, {}));
    s.seq.layers.back().id = "title";
    Assignment a;
    const auto f = gather(s.seq, s.speech, s.previews, s.notes, false, {});
    const auto p = readPlan(plan({cut(1, 0, 5, "bed"), cut(3, 1, 9, "voice")}), f, a);
    const auto seq = finished(s, f, p, a);
    const auto find = [&](const Id& source) {
        return *std::ranges::find_if(seq.clips, [&](const Clip& c) { return c.source.id == source; });
    };
    check(find("music").sound->at == 0 && find("music").end() == seq.length() && find("music").mix.gain == .5 &&
              find("music").mix.fadeOut > 0,
          "Music runs under the new cut and fades where the film ends");
    // The line began 48 frames into its shot, which now begins 24 frames later.
    check(find("voice").sound->at == 120 + 24, "Narration stays with the picture it was laid on");
    check(seq.layers.size() == 1 && seq.layers[0].span.first == 120, "A title stays on its shot");
}
void separatedSoundIsFound() {
    auto s = story();
    auto& gate = s.seq.clips[1];
    auto apart = gate;
    apart.id = "apart";
    apart.picture.reset();
    apart.sound->at -= 12;
    apart.sound->range = {12, 200};
    gate.sound.reset();
    s.seq.clips.push_back(apart);
    const auto f = gather(s.seq, s.speech, s.previews, s.notes, true, {});
    check(f.riders.empty() && f.takes[1].clip.sound && soundDrift(f.takes[1].clip) == 0,
          "Sound that was separated by hand still belongs to its shot");
}
void oneScoreReplacesMany() {
    const auto s = story();
    const auto f = gather(s.seq, s.speech, s.previews, s.notes, false, {});
    Assignment a;
    a.score = true;
    const auto p = readPlan(plan({cut(1, 0, 9, "bed"), cut(2, 1, 8, "bed"), cut(3, 0, 9, "voice")}, {},
                                 {seen(1), seen(2, {{"music", true}}), seen(3, {{"music", true}})}),
                            f, a);
    const auto cuts = shots(finished(s, f, p, a));
    check(cuts[0].sound && !cuts[1].sound, "A shot that is only music makes way for the score");
    const auto& keys = cuts[2].mix.volume;
    check(cuts[2].sound && keys.size() >= 4 && keys.front().gain < .1 && keys.back().gain < .1,
          "Music inside a spoken shot is heard only under its line");
}
void looksMatchWithinAPlace() {
    auto s = story();
    std::map<Id, QString> looks{{"clip-field", "field"}, {"clip-gate", "field"}, {"clip-barn", "indoors"}};
    const auto edits = matchLooks(s.seq, looks, s.previews, {});
    check(!edits.empty() && std::ranges::none_of(edits, [](const Edit& e) {
              return std::get<AdjustLook>(e).clip == "clip-barn";
          }),
          "A lone indoor shot is never pulled toward the golden field");
}
void aPlanWithoutConnection() {
    auto s = story();
    s.notes["gate"] = {"The Gate", "", "Field"};
    s.notes["barn"] = {"The Barn", "", "Barn"};
    const auto f = gather(s.seq, s.speech, s.previews, s.notes, false, {});
    Assignment a;
    const auto p = localPlan(f, a, {});
    check(p.cuts.size() == 3 && p.cuts[1].join == Join::Cut && p.cuts[2].join == Join::Dissolve &&
              p.cuts[2].role == Role::Voice && p.cuts[0].tail > 0 && p.fadeUp > 0,
          "Without a connection, places still dissolve and sounds still overlap");
    double total = 0;
    for (const auto& c : p.cuts)
        total += c.out - c.in;
    check(total > 22, "Dailies is not thrown away");
    finished(s, f, p, a);
}
void aSecondLook() {
    const auto s = story();
    const auto f = gather(s.seq, s.speech, s.previews, s.notes, false, {});
    Assignment a;
    const auto first = readPlan(plan({cut(1, 0, 5, "bed"), cut(2, 2, 8, "effect"), cut(3, 1, 9, "voice")}), f, a);
    const auto seq = finished(s, f, first, a);
    const auto shown = showCut(f, first, seq, s.previews, {});
    check(shown.size() == 2 && shown[0].wav.size() > seq.length() * 24000 / 24 * 2 - 9000 && !shown[1].image.isEmpty(),
          "The finished sound and the pictures around each join are checked");
    check(describePlan(first, f).contains("Water"), "It remembers what it saw");
    const auto good = revisePlan(R"({"verdict":"good","notes":"","fadeUp":2,"fadeDown":1,"cuts":[],"echoes":[]})", first, f, a);
    check(good.cuts.size() == 3 && good.fadeDown == first.fadeDown, "A cut that works is left alone");
    const auto better = revisePlan(
        QJsonDocument(Object{{"verdict", "revise"}, {"notes", "The splash arrives late."}, {"fadeUp", 1}, {"fadeDown", 1},
                             {"cuts", Array{cut(1, 0, 4, "bed"), cut(3, 1, 9, "voice")}}, {"echoes", Array{}}})
            .toJson(),
        first, f, a);
    check(better.cuts.size() == 2 && better.log.size() == 3 && better.fadeUp == 1, "A revision replaces the cut");
}
void aComposerKnowsTheFilm() {
    auto s = story();
    const auto f = gather(s.seq, s.speech, s.previews, s.notes, false, {});
    const Assignment a;
    const auto p = readPlan(plan({cut(1, 0, 6, "bed"), cut(3, 1, 9, "voice"), cut(2, 1, 5, "effect")}, {},
                                 {seen(1), seen(2, {{"speech", Array{Object{{"from", 2}, {"to", 3}}}}}), seen(3)}),
                            f, a);
    const auto film = finished(s, f, p, a);
    const auto pictures = shotsOf(film);
    const auto c = commissionFor(f, p, pictures, film, s.speech);
    check(c.scenes.size() == 3 && std::abs(c.seconds - film.length() / 24.) < .001 && c.scenes[1].from == pictures[1].picture->at / 24. &&
              c.scenes[1].place == "indoors" && c.scenes[0].shows.contains("Water"),
          "Every shot is known by its second in the film, what it shows and where it is");
    check(c.lines.size() == 2 && std::abs(c.lines[0].first - (c.scenes[1].from + .5)) < .1 && c.lines[1].first > c.scenes[2].from,
          "Measured words and lines only heard by the editor both leave room in the music");
    check(QImage::fromData(showFilm(f, p, pictures, {})).width() > 300, "One frame from every shot");
    check(hearFilm(film, s.previews, {}).startsWith("RIFF"), "The finished sound can be sent");
    // The filmmaker's own cut, exactly as it stands.
    const auto own = gather(s.seq, s.speech, s.previews, s.notes, true, {});
    Assignment keep;
    keep.keepShots = true;
    std::vector<Clip> clips;
    for (const auto& take : own.takes)
        clips.push_back(take.clip);
    const auto d = commissionFor(own, localPlan(own, keep, {}), clips, s.seq, s.speech);
    check(d.scenes.size() == 3 && d.scenes[2].from == 18 && d.scenes[0].shows.contains("Golden light"), "A cut made by hand can be scored too");
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    return runTests([] {
        aComposerKnowsTheFilm();
        everythingIsShown();
        soundIsCutApartFromPicture();
        noSoundEndsOnACut();
        voicesShareOneTone();
        plansAreMadeSafe();
        picksCanBeKept();
        otherTracksTravelAlong();
        separatedSoundIsFound();
        oneScoreReplacesMany();
        looksMatchWithinAPlace();
        aPlanWithoutConnection();
        aSecondLook();
    });
}
