#include "Orchestra.hpp"
#include "Codec.hpp"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <future>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <random>

namespace aureon::media {
namespace {
constexpr double rate = sampleRate, tau = 2 * std::numbers::pi;
double hertz(double pitch) { return 440 * std::pow(2, (pitch - 69) / 12); }
// The factor each sample is multiplied by to fall 60 dB in this many seconds.
double decay(double seconds) { return std::pow(10., -3. / (std::max(.004, seconds) * rate)); }

struct Stereo {
    std::vector<float> l, r;
    explicit Stereo(size_t n = 0) : l(n), r(n) {}
};
struct Seat {
    float l, r;
};
Seat seat(double pan, double gain) {
    const double a = (std::clamp(pan, -1., 1.) + 1) * std::numbers::pi / 4;
    return {float(std::cos(a) * gain * std::numbers::sqrt2), float(std::sin(a) * gain * std::numbers::sqrt2)};
}
// Each player has the same small imperfections every time the score is played.
class Hand {
  public:
    explicit Hand(unsigned seed) : engine(seed) {}
    double around(double spread) { return spread * (double(engine()) / double(engine.max()) * 2 - 1); }
    double noise() { return double(engine()) / double(engine.max()) * 2 - 1; }

  private:
    std::minstd_rand engine;
};

// ---- Struck and plucked: a set of partials that ring and fade.
struct Partial {
    double hz, level, ring;
};
struct Struck {
    double level, released; // Seconds to fade once the note is let go.
    double knock, knockHz;  // The hammer or the finger.
    std::vector<Partial> partials;
};
Struck struck(const QString& id, double hz, double loud) {
    Struck s{1, 1, 0, 0, {}};
    if (id == "glass") {
        s.partials = {{hz, 1, 6}, {hz * 1.003, .7, 5.4}, {hz * 2.76, .16, 3}, {hz * 5.4, .07 * loud, 1.6}};
        s.level = .62;
        s.released = 4;
    } else if (id == "tick") {
        s.partials = {{hz * 4, .5, .06}, {hz * 6.7, .3, .04}};
        s.level = .8;
        s.released = .1;
        s.knock = .3;
        s.knockHz = 4200;
    }
    return s;
}
void strike(Stereo& out, const QString& id, const Tone& tone, Seat place, Hand& hand) {
    const double hz = hertz(tone.pitch), loud = tone.loud;
    const auto body = struck(id, hz, loud);
    const Sample start = Sample(tone.at * rate), let = start + Sample(tone.length * rate);
    const double force = std::pow(loud, 1.35) * body.level * .24;
    double total = 0;
    for (const auto& p : body.partials)
        total += p.level;
    for (size_t k = 0; k < body.partials.size(); ++k) {
        const auto& p = body.partials[k];
        // Two strings a hair apart give a note its slow bloom.
        const double apart = 1 + hand.around(.00035);
        const float wide = float(hand.around(.12));
        const double ring = decay(p.ring), quick = decay(std::min(p.ring, body.released));
        std::complex<double> z = std::polar(p.level / total * 1.9 * force, hand.around(.3)), turn = std::polar(ring, tau * p.hz * apart / rate);
        const auto damped = std::polar(quick, tau * p.hz * apart / rate);
        const int soften = int(rate * (.0012 + .004 * (1 - loud)));
        for (Sample i = start; i < Sample(out.l.size()); ++i) {
            const Sample age = i - start;
            const float v = float(z.imag() * (age < soften ? double(age) / soften : 1));
            out.l[size_t(i)] += v * place.l * (1 - wide);
            out.r[size_t(i)] += v * place.r * (1 + wide);
            z *= i < let ? turn : damped;
            if ((age & 255) == 0 && std::norm(z) < 1e-11)
                break;
        }
    }
    if (body.knock > 0) {
        const double cut = 1 - std::exp(-tau * body.knockHz / rate), fall = decay(.055);
        double low = 0, lower = 0, level = body.knock * loud * loud * 3;
        for (Sample i = start; i < std::min<Sample>(Sample(out.l.size()), start + Sample(rate * .12)); ++i, level *= fall) {
            low += (hand.noise() - low) * cut;
            lower += (low - lower) * cut;
            const float v = float(lower * level * std::min(1., double(i - start) / 40));
            out.l[size_t(i)] += v * place.l;
            out.r[size_t(i)] += v * place.r;
        }
    }
}

// ---- Recordings of real players, from the softest layer to the loudest.
struct Recording {
    double pitch;
    int layer;
    Sample start, frames;
    Sample spoken = 0; // When a bow or a breath has reached its full sound.
};
struct Section {
    bool held = false;
    int layers = 1;
    std::vector<Recording> notes;
    QByteArray pcm;
    float at(Sample i, int channel) const {
        return qFromLittleEndian<qint16>(pcm.constData() + i * 4 + channel * 2) / 32768.f;
    }
};
Sample spokenAt(const Section& section, const Recording& note) {
    constexpr Sample block = rate / 40;
    const Sample blocks = std::min<Sample>(note.frames / block, 60);
    std::vector<double> level;
    double usual = 0;
    for (Sample b = 0; b < blocks; ++b) {
        double sum = 0;
        for (Sample i = b * block; i < (b + 1) * block; ++i)
            sum += std::pow(section.at(note.start + i, 0), 2) + std::pow(section.at(note.start + i, 1), 2);
        level.push_back(std::sqrt(sum));
        usual += level.back() / double(blocks);
    }
    const auto full = std::ranges::find_if(level, [&](double x) { return x >= usual; });
    return std::min<Sample>(full - level.begin(), blocks / 2) * block;
}
using SectionPtr = std::shared_ptr<const Section>;
SectionPtr load(const QString& name, const Work& work) {
    QFile list(":/orchestra/orchestra.json");
    ensure(list.open(QIODevice::ReadOnly), "The orchestra is missing. Reinstall Aureon.video.");
    const auto entry = QJsonDocument::fromJson(list.readAll()).object()[name].toObject();
    auto section = std::make_shared<Section>();
    section->held = entry["held"].toBool();
    section->layers = std::max(1, entry["layers"].toInt());
    for (const auto& value : entry["notes"].toArray()) {
        const auto note = value.toArray();
        section->notes.push_back({note[0].toDouble(), note[1].toInt(), Sample(note[2].toInteger()), Sample(note[3].toInteger())});
    }
    QTemporaryDir folder;
    const auto packed = folder.filePath(name + ".m4a"), open = folder.filePath(name + ".pcm");
    ensure(folder.isValid() && QFile::copy(":/orchestra/" + name + ".m4a", packed), "Could not open the orchestra.");
    transcode(packed, {"-map", "0:a:0", "-ac", "2", "-ar", QString::number(sampleRate), "-f", "s16le", open}, 0, work);
    QFile sound(open);
    ensure(sound.open(QIODevice::ReadOnly), "Could not open the orchestra.");
    section->pcm = sound.readAll();
    const Sample samples = section->pcm.size() / 4;
    std::erase_if(section->notes, [&](const Recording& r) { return r.start + r.frames > samples; });
    ensure(!section->notes.empty(), "The orchestra is damaged. Reinstall Aureon.video.");
    if (section->held)
        for (auto& note : section->notes)
            note.spoken = spokenAt(*section, note);
    return section;
}
struct Playing {
    QString section, lower = {}; // `lower` plays what is written below `split`.
    int split = 0;
    double level = 1, release = .35, early = 0; // Seconds; `early` gives a slow bow time to speak.
    bool felt = false;
    int desks = 1;    // Groups of players that share the part, each in its own way.
    double lend = 3.5; // Semitones to the neighbor whose recording it can borrow. A trembling bow has no clear pitch to match.
};
std::optional<Playing> recorded(const QString& id) {
    static const std::map<QString, Playing> all{
        {"piano", {"piano", {}, 0, 1, .4}},          {"felt", {"piano", {}, 0, 1.5, .6, 0, true}},
        {"harp", {"harp", {}, 0, .95, 1.6}},         {"pluck", {"pluck", "lowpluck", 57, .62, .45}},
        {"strings", {"strings", "violas", 57, .8, .95, .05, false, 2}}, {"tremolo", {"tremolo", "lowtremolo", 57, .55, .7, .03, false, 1, 0}},
        {"cello", {"cello", {}, 0, .95, .85, .05}},   {"bass", {"bass", {}, 0, 1.15, .4, .04}},
        {"horn", {"horn", {}, 0, .8, .3, .03}},      {"flute", {"flute", {}, 0, .62, .22, .02}},
        {"clarinet", {"clarinet", {}, 0, .66, .22, .02}}, {"oboe", {"oboe", {}, 0, .5, .2, .02}},
        {"marimba", {"marimba", {}, 0, .9, .8}},     {"bells", {"bells", {}, 0, .2, 1.4}},
        {"timpani", {"timpani", {}, 0, 1.25, 1.4}},  {"drum", {"drum", {}, 0, 1.3, 1.2}}};
    const auto found = all.find(id);
    return found == all.end() ? std::nullopt : std::optional(found->second);
}
// Notes that follow each other in a line share one bow or one breath.
struct Slur {
    bool from = false, into = false; // It goes on from the note before, and leads into the next.
};
std::vector<Slur> slursIn(const std::vector<Tone>& tones) {
    constexpr double overlap = .25, gap = .07, leap = 7;
    std::vector<Slur> slurs(tones.size());
    for (size_t i = 0; i < tones.size(); ++i)
        for (size_t j = 0; j < tones.size(); ++j) {
            const double rest = tones[j].at - tones[i].at - tones[i].length, step = std::abs(tones[j].pitch - tones[i].pitch);
            if (tones[j].at > tones[i].at && rest > -overlap && rest < gap && step > 0 && step <= leap)
                slurs[i].into = slurs[j].from = true;
        }
    return slurs;
}
void sound(Stereo& out, const Section& section, const Playing& how, const Tone& tone, Slur slur, double pan, double gain, int turn, Hand& hand) {
    const int layer = how.felt || section.layers < 2 ? 0 : std::min(section.layers - 1, int(tone.loud * section.layers * .999 + (section.held ? -.12 : .1)));
    const auto far = [&](const Recording& r) { return std::abs(r.pitch - tone.pitch) + 40 * std::abs(r.layer - layer); };
    const Recording *best = nullptr, *next = nullptr;
    for (const auto& note : section.notes)
        if (!best || far(note) < far(*best)) {
            next = best;
            best = &note;
        } else if (!next || far(note) < far(*next))
            next = &note;
    // A repeated note borrows its neighbor's recording every other time, so it never sounds like a machine.
    if (turn % 2 && next && far(*next) < (section.held ? how.lend : 5))
        best = next;
    const bool unpitched = how.section == "drum";
    const double ratio = unpitched ? 1 + hand.around(.02) : std::pow(2, (tone.pitch - best->pitch + hand.around(.03)) / 12);
    const double force = std::pow(tone.loud, 1.25) * how.level * gain * 1.15;
    const auto place = seat(pan, force);
    const bool from = section.held && slur.from, into = section.held && slur.into;
    const Sample start = std::max<Sample>(0, Sample((tone.at - (from ? .06 : how.early)) * rate));
    const Sample let = Sample((tone.at + tone.length) * rate), done = let + Sample((into ? std::min(.3, how.release) : how.release) * rate);
    const double attack = !section.held ? 24 : from ? (.11 + hand.around(.04)) * rate : std::min((.05 + .3 * (1 - tone.loud)) * rate, tone.length * .4 * rate);
    // Soft notes are darker as well as quieter. Felt between hammer and string darkens every note.
    const double open = how.felt ? 900 + 2200 * tone.loud : 1800 + (section.held ? 10500 : 16000) * tone.loud;
    const float pass = float(1 - std::exp(-tau * std::min(open, 20000.) / rate));
    std::array<float, 2> low{}, lower{};
    // A long note is played on by joining the middle of the recording to itself.
    const double middle = .9 * rate, last = double(best->frames) - 4, blend = std::min(.8 * rate, (last - middle) * .4);
    const bool joins = section.held && last - middle > .8 * rate;
    // No bow or breath is ever perfectly level.
    const double swell = section.held ? .1 + .05 * hand.around(1) : 0, slow = tau * (.13 + .04 * hand.around(1)) / rate, lean = hand.around(1.2);
    double head = from ? double(best->spoken) + (.06 + hand.around(.05)) * rate : 0, tail = -1; // A slurred note has no attack of its own.
    for (Sample i = start; i < std::min<Sample>(done, Sample(out.l.size())); ++i) {
        const auto read = [&](double position, int channel) {
            const Sample k = Sample(position);
            const float t = float(position - double(k));
            const auto v = [&](Sample j) { return section.at(best->start + std::clamp<Sample>(j, 0, best->frames - 1), channel); };
            const float a = v(k - 1), b = v(k), c = v(k + 1), d = v(k + 2);
            return b + .5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
        };
        double level = std::min(1., double(i - start) / attack) * (1 + swell * std::sin(slow * double(i - start) + lean));
        if (i > let) {
            const double left = double(done - i) / double(done - let);
            level *= left * left;
        }
        if (head >= last && tail < 0)
            break;
        double fresh = 1;
        if (joins && head > last - blend) {
            if (tail < 0)
                tail = middle;
            fresh = std::clamp((last - head) / blend, 0., 1.);
        }
        for (int channel = 0; channel < 2; ++channel) {
            float v = read(std::min(head, last), channel) * float(std::sqrt(fresh));
            if (tail >= 0)
                v += read(tail, channel) * float(std::sqrt(1 - fresh));
            low[size_t(channel)] += (v - low[size_t(channel)]) * pass;
            lower[size_t(channel)] += (low[size_t(channel)] - lower[size_t(channel)]) * (how.felt ? pass : 1);
            (channel ? out.r : out.l)[size_t(i)] += lower[size_t(channel)] * float(level) * (channel ? place.r : place.l);
        }
        head += ratio;
        if (tail >= 0) {
            tail += ratio;
            if (head >= last) {
                head = tail;
                tail = -1;
            }
        }
    }
}

// Warm air underneath: five soft voices that drift against each other.
constexpr int wave = 4096;
void breathe(Stereo& out, const Tone& tone, double pan, double gain, Hand& hand) {
    constexpr int voices = 5;
    constexpr double release = 1.8;
    const double hz = hertz(tone.pitch), attack = std::min(1.2, tone.length * .5);
    std::vector<float> table(wave + 1);
    for (int n = 1; n <= 40 && hz * n < 6000; ++n) {
        const double level = std::pow(n, -1.6) / (1 + std::pow(hz * n / 700, 2)), turn = n == 1 ? 0 : hand.around(std::numbers::pi);
        for (int i = 0; i <= wave; ++i)
            table[size_t(i)] += float(level * std::sin(tau * n * i / wave + turn));
    }
    const Sample start = Sample(tone.at * rate), end = std::min<Sample>(Sample(out.l.size()), Sample((tone.at + tone.length + release) * rate));
    for (int k = 0; k < voices; ++k) {
        const auto place = seat(std::clamp(pan + (k - 2) * .42, -1., 1.), std::pow(tone.loud, 1.2) * gain * .13);
        const double tune = std::pow(2, hand.around(7) / 1200), drift = .11 + hand.around(.05), turn = hand.around(std::numbers::pi);
        double phase = (hand.around(.5) + .5) * wave;
        for (Sample i = start; i < end; ++i) {
            const double t = double(i - start) / rate, left = tone.length + release - t;
            const double level = (t < attack ? .5 - .5 * std::cos(std::numbers::pi * t / attack) : 1) * std::pow(std::clamp(left / release, 0., 1.), 2) *
                                 (1 + .22 * std::sin(tau * drift * t + turn));
            const int whole = int(phase);
            const float v = std::lerp(table[size_t(whole)], table[size_t(whole) + 1], float(phase - whole)) * float(level);
            out.l[size_t(i)] += v * place.l;
            out.r[size_t(i)] += v * place.r;
            phase += hz * tune * wave / rate;
            if (phase >= wave)
                phase -= wave;
        }
    }
}
// Air that gathers and breaks off, for the moment before something happens.
void gather(Stereo& out, const Tone& tone, Seat place, Hand& hand) {
    const Sample start = Sample(tone.at * rate), peak = Sample(tone.length * rate), length = peak + Sample(rate * .7);
    double lowL = 0, bandL = 0, lowR = 0, bandR = 0;
    const double top = hertz(tone.pitch) * 4;
    for (Sample i = 0; i < length && start + i < Sample(out.l.size()); ++i) {
        const double part = std::min(1., double(i) / double(peak));
        const double level = i < peak ? part * part * part : std::pow(1 - double(i - peak) / double(length - peak), 3);
        const double f = 2 * std::sin(std::numbers::pi * std::min(9000., 300 + top * part) / rate);
        const auto filter = [&](double& low, double& band) {
            low += f * band;
            band += f * (hand.noise() - low - .8 * band);
            return band;
        };
        const double gain = level * tone.loud * .16;
        out.l[size_t(start + i)] += float(filter(lowL, bandL) * gain) * place.l;
        out.r[size_t(start + i)] += float(filter(lowR, bandR) * gain) * place.r;
    }
}

using Sections = std::map<QString, SectionPtr>;
Stereo playPart(const Player& player, const Sections& sections, size_t samples, unsigned seed, const Work& work) {
    Stereo out(samples);
    Hand hand(seed);
    const auto how = recorded(player.instrument);
    std::map<int, int> turns;
    const auto slurs = slursIn(player.tones);
    for (size_t i = 0; i < player.tones.size(); ++i) {
        auto tone = player.tones[i];
        work.check();
        tone.at = std::max(0., tone.at + (tone.at > 0 ? hand.around(.011) : 0));
        tone.loud = std::clamp(tone.loud * (1 + hand.around(.1)), .02, 1.);
        tone.length = std::max(.03, tone.length);
        if (tone.at * rate >= double(samples))
            continue;
        if (how) {
            const auto& section = *sections.at(!how->lower.isEmpty() && tone.pitch < how->split ? how->lower : how->section);
            int& turn = turns[int(std::lround(tone.pitch))];
            for (int desk = 0; desk < how->desks; ++desk) {
                auto own = tone;
                double pan = player.pan, level = player.level;
                if (how->desks > 1) {
                    own.at = std::max(0., tone.at + hand.around(.02));
                    own.pitch += hand.around(.05);
                    pan += desk ? .22 : -.22;
                    level *= .74;
                }
                sound(out, section, *how, own, slurs[i], pan, level, turn + desk, hand);
            }
            ++turn;
        } else if (player.instrument == "swell")
            gather(out, tone, seat(player.pan, player.level), hand);
        else if (player.instrument == "pad")
            breathe(out, tone, player.pan, player.level, hand);
        else
            strike(out, player.instrument, tone, seat(player.pan, player.level), hand);
    }
    return out;
}

// ---- The hall: eight echoes that feed each other, each losing its brilliance a little faster.
void addHall(Stereo& mix, double room, const Work& work) {
    if (room <= 0)
        return;
    constexpr std::array sizes{1709, 2039, 2447, 2851, 3257, 3559, 4019, 4519};
    constexpr size_t n = sizes.size();
    std::array<std::vector<float>, n> lines;
    std::array<size_t, n> at{};
    std::array<float, n> keep{}, dark{};
    const double time = .6 + 2.7 * room;
    for (size_t i = 0; i < n; ++i) {
        lines[i].resize(size_t(sizes[i]));
        keep[i] = float(std::pow(10., -3. * sizes[i] / (time * rate)));
    }
    const size_t before = size_t(rate * (.008 + .022 * room));
    const float wet = float(.31 * std::sqrt(room)), soft = .42f;
    std::vector<float> delayL(before), delayR(before);
    size_t d = 0;
    float rumble = 0, rumbleR = 0;
    // Short echoes blur each note before it reaches the hall, so no single echo can be heard.
    struct Blur {
        std::vector<float> line;
        size_t at = 0;
        float operator()(float in) {
            const float held = line[at], next = in + held * .62f;
            line[at] = next;
            at = (at + 1) % line.size();
            return held - next * .62f;
        }
    };
    std::array<Blur, 4> blurL{Blur{std::vector<float>(229)}, {std::vector<float>(347)}, {std::vector<float>(613)}, {std::vector<float>(887)}};
    std::array<Blur, 4> blurR{Blur{std::vector<float>(241)}, {std::vector<float>(367)}, {std::vector<float>(587)}, {std::vector<float>(911)}};
    for (size_t i = 0; i < mix.l.size(); ++i) {
        if ((i & 65535) == 0)
            work.check();
        float inL = std::exchange(delayL[d], mix.l[i]), inR = std::exchange(delayR[d], mix.r[i]);
        for (auto& blur : blurL)
            inL = blur(inL);
        for (auto& blur : blurR)
            inR = blur(inR);
        d = (d + 1) % before;
        // Low notes stay clear when they do not fill the hall.
        rumble += (inL - rumble) * .024f;
        rumbleR += (inR - rumbleR) * .024f;
        std::array<float, n> v;
        float sum = 0;
        for (size_t k = 0; k < n; ++k) {
            const float raw = lines[k][at[k]];
            dark[k] += (raw - dark[k]) * (1 - soft);
            v[k] = dark[k] * keep[k];
            sum += v[k];
        }
        sum *= 2.f / n;
        float l = 0, r = 0;
        for (size_t k = 0; k < n; ++k) {
            lines[k][at[k]] = v[k] - sum + ((k & 1) ? inR - rumbleR * .85f : inL - rumble * .85f) * .5f;
            at[k] = (at[k] + 1) % lines[k].size();
            ((k & 1) ? r : l) += (k & 2) ? -v[k] : v[k];
        }
        mix.l[i] += l * wet;
        mix.r[i] += r * wet;
    }
}
// ---- The desk: a slow hand on the fader. Accents come down to where they still stand out without making
// anyone jump, and thin passages come up a little, so the music stays one piece under the film.
void settle(Stereo& mix, const Work& work) {
    constexpr size_t block = rate / 100;
    const size_t count = (mix.l.size() + block - 1) / block;
    std::vector<double> power(count), level(count);
    float lowL = 0, lowR = 0;
    for (size_t i = 0; i < mix.l.size(); ++i) {
        lowL += (mix.l[i] - lowL) * .008f; // Below 60 Hz more is felt than heard.
        lowR += (mix.r[i] - lowR) * .008f;
        const double l = mix.l[i] - lowL, r = mix.r[i] - lowR;
        power[i / block] += (l * l + r * r) / block;
    }
    work.check();
    std::vector<double> heard;
    for (size_t k = 0; k < count; ++k) {
        const size_t from = k > 4 ? k - 4 : 0, to = std::min(count, k + 12); // Looks ahead, so attacks are not missed.
        double sum = 0;
        for (size_t j = from; j < to; ++j)
            sum += power[j];
        level[k] = 10 * std::log10(sum / double(to - from) + 1e-9);
        if (level[k] > -58)
            heard.push_back(level[k]);
    }
    if (heard.empty())
        return;
    const auto usual = heard.begin() + ptrdiff_t(heard.size() * 6 / 10);
    std::nth_element(heard.begin(), usual, heard.end());
    double hand = 0, before = 1;
    for (size_t k = 0; k < count; ++k) {
        const double over = level[k] - *usual;
        double wanted = 0;
        if (over > 3)
            wanted = -(over - 3) * .65;
        else if (over < -5) // Silence and the last of an echo are left alone.
            wanted = std::min(4., (-5 - over) * .5) * std::clamp((over + 26) / 10, 0., 1.);
        hand += (wanted - hand) * (wanted < hand ? .4 : .02);
        const double gain = std::pow(10, hand / 20);
        const size_t start = k * block, end = std::min(mix.l.size(), start + block);
        for (size_t i = start; i < end; ++i) {
            const auto now = float(before + (gain - before) * double(i - start) / block);
            mix.l[i] *= now;
            mix.r[i] *= now;
        }
        before = gain;
    }
}
} // namespace

const std::vector<InstrumentInfo>& instruments() {
    static const std::vector<InstrumentInfo> all{
        {"piano", "upright piano, natural", 29, 101},
        {"felt", "the same piano with felt on the strings, close and intimate", 33, 93},
        {"harp", "harp", 28, 100},
        {"pluck", "string section, plucked and short; light and a little comic, so only for play", 36, 88},
        {"strings", "violins and violas, sustained with vibrato", 48, 88},
        {"tremolo", "strings trembling with the bow, for tension", 36, 88},
        {"cello", "cellos, sustained and warm", 36, 77},
        {"bass", "double bass, sustained", 28, 52},
        {"horn", "French horn, sustained", 36, 77},
        {"flute", "flute, sustained", 60, 96},
        {"clarinet", "clarinet, sustained and dark", 50, 90},
        {"oboe", "oboe, sustained and plaintive", 58, 89},
        {"marimba", "marimba", 41, 96},
        {"bells", "glockenspiel, small bright bells", 67, 108},
        {"timpani", "timpani, tuned", 40, 58},
        {"drum", "large, low concert drum", 30, 42},
        {"pad", "very soft, slow warm air underneath", 36, 79},
        {"glass", "glass bowls that ring for long", 60, 93},
        {"tick", "a dry, small tick for tension", 60, 84},
        {"swell", "air that rises through its length and breaks off at its end", 48, 84}};
    return all;
}

QByteArray perform(const std::vector<Player>& players, double seconds, double room, const Work& work) {
    ensure(seconds > 0 && seconds <= 3600, "Choose a length for the music.");
    for (const auto& player : players)
        ensure(std::ranges::any_of(instruments(), [&](const auto& i) { return i.id == player.instrument; }),
               "There is no " + player.instrument + " in this orchestra.");
    const size_t samples = size_t(std::llround(seconds * rate));
    Stereo mix(samples);
    std::map<QString, std::future<SectionPtr>> opening;
    for (const auto& player : players)
        if (const auto how = recorded(player.instrument))
            for (const auto& name : {how->section, how->lower})
                if (!name.isEmpty() && !opening.contains(name))
                    opening.emplace(name, std::async(std::launch::async, [name, work] { return load(name, work); }));
    Sections sections;
    for (auto& [name, section] : opening)
        section.wait();
    for (auto& [name, section] : opening)
        sections.emplace(name, section.get());
    // A few players at a time, so a long film never fills the memory.
    constexpr size_t together = 4;
    for (size_t first = 0; first < players.size(); first += together) {
        std::vector<std::future<Stereo>> parts;
        for (size_t i = first; i < std::min(players.size(), first + together); ++i)
            parts.push_back(std::async(std::launch::async, [&, i] { return playPart(players[i], sections, samples, unsigned(i) * 7919 + 17, work); }));
        std::exception_ptr failed;
        for (auto& part : parts)
            try {
                const auto played = part.get();
                for (size_t k = 0; k < samples; ++k) {
                    mix.l[k] += played.l[k];
                    mix.r[k] += played.r[k];
                }
            } catch (...) {
                failed = std::current_exception();
            }
        if (failed)
            std::rethrow_exception(failed);
    }
    addHall(mix, std::clamp(room, 0., 1.), work);
    settle(mix, work);
    float peak = 0;
    for (size_t i = 0; i < samples; ++i)
        peak = std::max({peak, std::abs(mix.l[i]), std::abs(mix.r[i])});
    const float gain = peak > .89f ? .89f / peak : 1;
    const size_t close = std::min(samples / 4, size_t(rate * 1.2)); // Whatever still rings at the end fades with the film.
    QByteArray pcm(qsizetype(samples) * 4, Qt::Uninitialized);
    for (size_t i = 0; i < samples; ++i) {
        const float left = std::min(1.f, float(samples - 1 - i) / float(std::max<size_t>(1, close)));
        const float out = gain * left * left * (3 - 2 * left);
        qToLittleEndian<qint16>(qint16(std::lround(mix.l[i] * out * 32767)), pcm.data() + i * 4);
        qToLittleEndian<qint16>(qint16(std::lround(mix.r[i] * out * 32767)), pcm.data() + i * 4 + 2);
    }
    return pcm;
}
} // namespace aureon::media
