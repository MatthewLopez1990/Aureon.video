#include "Composition.hpp"
#include "ClipAudio.hpp"
#include "Codec.hpp"
#include "Graphics.hpp"
#include "core/edit/Graphics.hpp"
#include <QBuffer>
#include <QDataStream>
#include <QDir>
#include <QIODevice>
#include <QPainter>
#include <QTemporaryFile>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

namespace aureon::media {
namespace {
int even(double value) {
    return std::max(2, 2 * int(std::lround(value / 2)));
}
QSize shaped(QSize source, const Frame& frame) {
    if (!frame.width)
        return source;
    const double side = std::min(source.width(), source.height());
    const double ratio = double(frame.width) / frame.height;
    return ratio >= 1 ? QSize(even(side * ratio), even(side)) : QSize(even(side), even(side / ratio));
}
} // namespace
QSize Timeline::canvas() const {
    QSize size(1280, 720);
    if (const auto id = sequence.canvasSource(); !id.empty()) {
        const auto& file = files.at(id);
        size = {file.width + file.width % 2, file.height + file.height % 2};
    }
    size = shaped(size, sequence.frame);
    const int side = std::min(size.width(), size.height());
    if (shortSide > 0 && shortSide < side)
        size = {even(double(size.width()) * shortSide / side),
                even(double(size.height()) * shortSide / side)};
    return size;
}

namespace {
double toneOffset(double x, const Tones& tones) {
    // Smooth half-range adjustments taper to zero at the midpoint and endpoints.
    const auto t = x < .5 ? x * 2 : x * 2 - 1;
    const auto zone = x < .5 ? tones.shadows : tones.highlights;
    const auto dark = (1 - x) * (1 - x);
    const auto light = x * x;
    return 480 * zone * t * t * (1 - t) * (1 - t) +
           48 * (tones.blacks * dark * dark + tones.whites * light * light);
}
void color(QImage& image, const Look& look) {
    if (look.exposure == 0 && look.contrast == 1 && look.warmth == 0 && look.saturation == 1 &&
        look.midtones == 0 && look.tones == Tones{})
        return;
    const auto bright = std::exp2(look.exposure);
    int red[256], green[256], blue[256];
    for (int i = 0; i < 256; ++i) {
        const double x = i / 255.;
        const double y = (255 * x * bright - 127.5) * look.contrast + 127.5 +
                         look.midtones * 180 * x * (1 - x) + toneOffset(x, look.tones);
        red[i] = qRound(y + look.warmth * 38 + look.tones.tint * 32);
        green[i] = qRound(y - look.tones.tint * 16);
        blue[i] = qRound(y - look.warmth * 38 + look.tones.tint * 32);
    }
    image.convertTo(QImage::Format_RGB32);
    const int w = image.width();
    const int h = image.height();
    if (look.saturation == 1.) {
        uchar rLut[256], gLut[256], bLut[256];
        for (int i = 0; i < 256; ++i) {
            rLut[i] = uchar(qBound(0, red[i], 255));
            gLut[i] = uchar(qBound(0, green[i], 255));
            bLut[i] = uchar(qBound(0, blue[i], 255));
        }
        for (int y = 0; y < h; ++y) {
            auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x = 0; x < w; ++x) {
                const auto pixel = line[x];
                line[x] = qRgb(rLut[qRed(pixel)], gLut[qGreen(pixel)], bLut[qBlue(pixel)]);
            }
        }
        return;
    }
    const int sat = qRound(look.saturation * 256.);
    const int invSat = 256 - sat;
    for (int y = 0; y < h; ++y) {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const auto pixel = line[x];
            const int r = red[qRed(pixel)], g = green[qGreen(pixel)], b = blue[qBlue(pixel)];
            const int l = (54 * r + 183 * g + 19 * b + 128) >> 8;
            const int rr = qBound(0, (l * invSat + r * sat + 128) >> 8, 255);
            const int gg = qBound(0, (l * invSat + g * sat + 128) >> 8, 255);
            const int bb = qBound(0, (l * invSat + b * sat + 128) >> 8, 255);
            line[x] = qRgb(rr, gg, bb);
        }
    }
}
double fade(Sample frame, Sample count, Sample in, Sample out) {
    if (in > 0 && frame < in)
        return double(frame) / in;
    if (out > 0 && frame >= count - out)
        return double(count - 1 - frame) / out;
    return 1;
}
void paint(QPainter& painter, QSize size, QImage image, const Clip& clip, int offset, bool fill,
           double amount) {
    ensure(!image.isNull(), "Preview could not decode a source frame.");
    const auto& look = clip.look;
    const auto motion = motionAt(look, offset);
    color(image, look);
    const int length = clip.picture->range.size();
    const auto alpha = fade(std::min(offset, length - 1), length, look.fadeIn, look.fadeOut);
    painter.setOpacity(motion.opacity * alpha * amount);
    auto mode = QPainter::CompositionMode_SourceOver;
    if (look.blend == Blend::Screen)
        mode = QPainter::CompositionMode_Screen;
    if (look.blend == Blend::Multiply)
        mode = QPainter::CompositionMode_Multiply;
    painter.setCompositionMode(mode);
    auto target = QRectF(
        {},
        QSizeF(image.size()).scaled(size, fill ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio) *
            motion.scale);
    target.moveCenter({motion.x * size.width(), motion.y * size.height()});
    painter.drawImage(target, image);
    if (look.graphic != Graphic{})
        drawGraphic(painter, size, look.graphic, offset, length);
}
} // namespace

Compositor::Compositor(Sequence input, QSize output, const Speech& speech)
    : sequence(std::move(input)), size(output) {
    validateSequence(sequence);
    for (size_t i = 0; i < sequence.clips.size(); ++i) {
        const auto& c = sequence.clips[i];
        if (c.picture && sequence.visible(c.picture->lane))
            lanes[c.picture->lane].push_back(int(i));
    }
    for (auto& row : lanes)
        std::ranges::sort(row, {}, [this](int i) { return sequence.clips[i].picture->at; });
    if (sequence.captions.on)
        cues = captionCues(spokenWords(sequence, speech), sequence.rate);
}
std::vector<Compositor::Layer> Compositor::layersAt(int position) const {
    std::vector<Layer> layers;
    for (const auto& row : lanes) {
        const auto upper = std::ranges::upper_bound(
            row, position, {}, [this](int i) { return sequence.clips[i].picture->at; });
        if (upper == row.begin())
            continue;
        const auto current = std::prev(upper);
        const auto& clip = sequence.clips[*current];
        if (!clip.picture->covers(position))
            continue;
        Layer layer{&clip, nullptr, 1};
        const int offset = position - clip.picture->at;
        bool transitioning = false;
        if (current != row.begin()) {
            const auto span = pictureTransitionSpan(sequence, clip);
            if (span.total() > 0 && offset < span.post) {
                layer.outgoing = &sequence.clips[*std::prev(current)];
                layer.amount = double(span.pre + offset + 1) / (span.total() + 1);
                transitioning = true;
            }
        }
        if (!transitioning && std::next(current) != row.end()) {
            const auto& nextClip = sequence.clips[*std::next(current)];
            const auto span = pictureTransitionSpan(sequence, nextClip);
            const int untilCut = nextClip.picture->at - position;
            if (span.pre > 0 && untilCut <= span.pre) {
                layer.outgoing = &clip;
                layer.clip = &nextClip;
                layer.amount = double(span.pre - untilCut + 1) / (span.total() + 1);
            }
        }
        layers.push_back(layer);
    }
    return layers;
}
const Cue* Compositor::cueAt(int position) const {
    const auto next =
        std::ranges::upper_bound(cues, position, {}, [](const Cue& c) { return c.frames.first; });
    if (next == cues.begin() || std::prev(next)->frames.end <= position)
        return nullptr;
    return &*std::prev(next);
}
// A single opaque, centered picture needs no canvas or layering.
bool Compositor::untouched(const Layer& layer, int position) const {
    const auto& clip = *layer.clip;
    const auto& look = clip.look;
    const int offset = position - clip.picture->at;
    const auto motion = motionAt(look, offset);
    const auto alpha = fade(offset, clip.picture->range.size(), look.fadeIn, look.fadeOut);
    return !layer.outgoing && look.graphic == Graphic{} && look.blend == Blend::Normal &&
           motion.opacity * alpha >= 0.9999 && motion.x == 0.5 && motion.y == 0.5 && motion.scale == 1.0;
}
QImage Compositor::frame(int position, const ImageSource& read) const {
    const auto layers = layersAt(position);
    const auto* cue = cueAt(position);
    const auto load = [&](const Clip& clip) {
        auto image = read(clip, clip.frameAt(clip.picture->sourceFrame(position), sequence.rate));
        ensure(!image.isNull(), "Preview could not decode a source frame.");
        return image;
    };
    QImage picture;
    if (layers.size() == 1 && untouched(layers[0], position)) {
        picture = load(*layers[0].clip);
        if (picture.size() == size) {
            color(picture, layers[0].clip->look);
            if (!cue && sequence.layers.empty())
                return picture;
            picture.convertTo(QImage::Format_RGB32);
        } else
            picture = {};
    }
    const bool ready = !picture.isNull();
    if (!ready) {
        picture = QImage(size, QImage::Format_RGB32);
        ensure(!picture.isNull(), "The frame is too large to display.");
        picture.fill(Qt::black);
    }
    QPainter painter(&picture);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const bool fill = sequence.frame.width && sequence.frame.fill;
    if (!ready)
        for (const auto& layer : layers) {
            if (layer.outgoing) {
                const int outOffset = std::clamp(position - layer.outgoing->picture->at, 0,
                                                 layer.outgoing->picture->range.size() - 1);
                paint(painter, size, load(*layer.outgoing), *layer.outgoing, outOffset, fill, 1);
            }
            const int inOffset =
                std::clamp(position - layer.clip->picture->at, 0, layer.clip->picture->range.size() - 1);
            paint(painter, size, load(*layer.clip), *layer.clip, inOffset, fill, layer.amount);
        }
    for (const auto* graphic : drawnLayers(sequence.layers))
        drawLayer(painter, size, *graphic, position, sequence.rate.fps());
    if (cue)
        drawCaption(painter, size, *cue, position, sequence.captions);
    painter.end();
    return picture;
}

namespace {
constexpr int block = 8 * (sampleRate / levelsPerSecond);
using Stereo = std::array<float, block * 2>;
struct Voice {
    QByteArray pcm;
    Sample begin, end, offset, bodyOffset, fadeIn, fadeOut;
    float left, right;
    Sample joinIn = 0, joinOut = 0, fadeOutTotal = 0; // Equal-power crossfade overlap.
    Sample buttIn = 0, buttOut = 0; // Equal-power fade inside bounds when no spare handle exists.
    float duck = 0;
    ClipAudio effects;
    float weight(Sample local, const std::vector<float>& lead) const {
        const auto totalLen = end - begin;
        const auto bodyLen = std::max<Sample>(0, totalLen - joinOut - bodyOffset);
        const auto bodyLocal = local - bodyOffset;
        double value =
            (bodyLocal >= 0 && bodyLocal < bodyLen) ? fade(bodyLocal, bodyLen, fadeIn, fadeOut) : 1;
        constexpr double quarter = std::numbers::pi / 2;
        if (joinIn > 0 && local < joinIn)
            value *= std::sin(quarter * double(local) / double(joinIn));
        const Sample outSpan = fadeOutTotal > 0 ? fadeOutTotal : joinOut;
        if (outSpan > 0 && local >= totalLen - outSpan)
            value *= std::cos(quarter * double(local - (totalLen - outSpan)) / double(outSpan));
        if (buttIn > 0 && bodyLocal >= 0 && bodyLocal < buttIn)
            value *= std::sin(quarter * double(bodyLocal) / double(buttIn));
        if (buttOut > 0 && bodyLocal >= bodyLen - buttOut && bodyLocal < bodyLen)
            value *= std::cos(quarter * double(bodyLocal - (bodyLen - buttOut)) / double(buttOut));
        if (duck > 0 && !lead.empty()) {
            constexpr Sample step = sampleRate / levelsPerSecond;
            const auto time = begin + local;
            const auto i = std::min(size_t(time / step), lead.size() - 1);
            const auto next = lead[std::min(i + 1, lead.size() - 1)];
            value *= 1 - duck * std::lerp(lead[i], next, float(time % step) / step);
        }
        return float(value);
    }
    void add(Stereo& buffer, Sample start, const std::vector<float>& lead) {
        const auto last = std::min(start + block, end);
        const auto* input = pcm.constData();
        for (auto time = std::max(start, begin); time < last; ++time) {
            const auto local = time - begin;
            const auto src = 4 * (offset + local);
            if (src + 4 > pcm.size())
                break;
            const float level = weight(local, lead) * effects.gain(std::max<Sample>(0, local - bodyOffset));
            auto i = 2 * (time - start);
            buffer[i] += level * left * effects.filter(0, qFromLittleEndian<qint16>(input + src));
            buffer[i + 1] +=
                level * right * effects.filter(1, qFromLittleEndian<qint16>(input + src + 2));
        }
    }
};
struct SoundJoin {
    int overlapBefore = 0, overlapIn = 0, overlapOut = 0, fadeOutTotal = 0;
    int buttIn = 0, buttOut = 0;
    bool operator==(const SoundJoin&) const = default;
};
// Explicit audio crossfades use spare handle overlap when available (centered across the cut),
// or an equal-power butt crossfade at the cut otherwise. Linked sound also follows a picture
// dissolve when no explicit audio crossfade is set.
std::map<Id, SoundJoin> soundJoins(const Sequence& seq) {
    std::map<Id, SoundJoin> joins;
    for (const auto& c : seq.clips) {
        if (!c.sound)
            continue;
        const auto plan = audioTransitionSpan(seq, c);
        if (plan.total() <= 0)
            continue;
        const auto* previous = c.mix.crossfade > 0 ? seq.audioBefore(c) : seq.before(c);
        if (!previous || !previous->sound)
            continue;
        if (plan.overlap) {
            joins[previous->id].overlapOut = plan.post;
            joins[previous->id].fadeOutTotal = plan.total();
            joins[c.id].overlapBefore = plan.pre;
            joins[c.id].overlapIn = plan.total();
        } else if (plan.pre > 0) {
            joins[previous->id].buttOut = plan.pre;
            joins[c.id].buttIn = plan.post;
        }
    }
    return joins;
}
std::vector<Voice> voices(const Sequence& seq, const AudioSource& read) {
    const auto joins = soundJoins(seq);
    std::vector<Voice> all;
    for (const auto& c : seq.clips)
        if (c.sound && seq.audible(c.sound->lane)) {
            const auto& part = *c.sound;
            const auto& track = seq.audio[part.lane];
            const auto gain = track.gain * c.mix.gain;
            const auto pan = qBound(-1., c.mix.pan + track.pan, 1.);
            const auto join = joins.contains(c.id) ? joins.at(c.id) : SoundJoin{};
            auto pcm = read(c.audioSource().id);
            ensure(!pcm.isEmpty(), "A source audio stream is unavailable.");
            const auto time = [&](int frame) { return seq.rate.sampleAt(frame); };
            const auto begin = time(part.at - join.overlapBefore);
            const auto end = time(part.end() + join.overlapOut);
            auto offset = time(part.range.first - join.overlapBefore);
            const auto bodyOffset = time(part.at) - begin;
            const int audioSpeed = c.effectiveAudioSpeed();
            if (audioSpeed != 100) {
                pcm = stretch(pcm, audioSpeed, offset, end - begin);
                offset = 0;
            }
            all.push_back({pcm, begin, end, offset, bodyOffset, time(c.mix.fadeIn), time(c.mix.fadeOut),
                           float(gain * (1 - std::max(0., pan))), float(gain * (1 + std::min(0., pan))),
                           time(join.overlapIn), end - time(part.end()), time(join.fadeOutTotal),
                           time(join.buttIn), time(join.buttOut), float(track.duck),
                           ClipAudio(c.mix, seq.rate, part.at)});
        }
    std::ranges::sort(all, {}, &Voice::begin);
    return all;
}
template <typename Sink>
void blend(std::vector<Voice> all, Sample total, const std::vector<float>& lead, const Work& work,
           bool limit, Sink sink) {
    QByteArray out(block * 4, Qt::Uninitialized);
    auto* output = out.data();
    double gain = 1;
    auto first = all.begin();
    for (Sample start = 0; start < total; start += block) {
        work.check();
        Stereo buffer{};
        while (first != all.end() && first->end <= start)
            ++first;
        for (auto voice = first; voice != all.end() && voice->begin < start + block; ++voice)
            if (voice->end > start)
                voice->add(buffer, start, lead);
        const auto count = std::min<Sample>(block, total - start);
        for (int i = 0; i < count; ++i) {
            if (limit) {
                const double peak = std::max(std::abs(buffer[2 * i]), std::abs(buffer[2 * i + 1]));
                gain = std::min(gain + (1 - gain) * .0004, 29204. / std::max(1., peak));
            }
            for (int j = 2 * i; j < 2 * i + 2; ++j)
                qToLittleEndian(qint16(std::clamp(qRound(buffer[j] * gain), -32768, 32767)),
                                output + j * 2);
        }
        sink(QByteArray::fromRawData(output, count * 4));
    }
}
} // namespace
void streamMix(const Sequence& seq, const AudioSource& read, const Work& work, QIODevice& destination) {
    if (!seq.hasAudio())
        return;
    auto all = voices(seq, read);
    const auto total = seq.rate.sampleAt(seq.length());
    std::vector<Voice> leading;
    std::ranges::copy_if(all, std::back_inserter(leading), [](const Voice& v) { return v.duck == 0; });
    std::vector<float> lead;
    if (leading.size() < all.size()) {
        blend(std::move(leading), total, {}, work, false, [&](const QByteArray& bytes) {
            auto chunk = soundLevels(bytes);
            lead.insert(lead.end(), chunk.begin(), chunk.end());
        });
        lead = presence(lead);
    }
    blend(std::move(all), total, lead, work, seq.limiter, [&](const QByteArray& bytes) {
        ensure(destination.write(bytes) == bytes.size(), "Cannot write the mix. Check free disk space.");
    });
}
QByteArray mixSamples(const Sequence& seq, const AudioSource& read, const Work& work) {
    QByteArray out;
    QBuffer buffer(&out);
    buffer.open(QIODevice::WriteOnly);
    streamMix(seq, read, work, buffer);
    return out;
}
std::string audioSignature(const Sequence& seq) {
    QByteArray raw;
    QDataStream out(&raw, QIODevice::WriteOnly);
    out << seq.rate.numerator() << seq.rate.denominator() << seq.length() << seq.hasAudio()
        << seq.limiter;
    for (int i = 0; i < audioTracks; ++i) {
        const auto& t = seq.audio[i];
        out << t.muted << t.solo << t.gain << t.pan << t.duck;
    }
    for (const auto& c : seq.clips) {
        if (!c.sound)
            continue;
        out << QByteArray::fromStdString(c.audioSource().id) << c.sound->lane << c.sound->at
            << c.sound->range.first << c.sound->range.end << c.mix.gain << c.mix.pan << c.mix.fadeIn
            << c.mix.fadeOut << c.mix.crossfade << c.effectiveAudioSpeed() << c.mix.bypass
            << c.mix.reduceNoise << quint32(c.mix.volume.size());
        for (auto k : c.mix.volume)
            out << k.frame << k.gain;
        for (auto db : c.mix.eq)
            out << db;
    }
    for (const auto& [id, join] : soundJoins(seq))
        out << QByteArray::fromStdString(id) << join.overlapBefore << join.overlapIn << join.overlapOut
            << join.fadeOutTotal << join.buttIn << join.buttOut;
    return raw.toStdString();
}
PreviewPtr compose(const Timeline& timeline, const PreviewMap& sources, const Work& work,
                   const QByteArray* reusePcm) {
    const auto& sequence = timeline.sequence;
    const auto plan = compile(sequence);
    if (!plan.composite)
        return sources.at(plan.source.id);
    auto canvas = timeline.canvas();
    if (canvas.width() > 1280 || canvas.height() > 720)
        canvas.scale(1280, 720, Qt::KeepAspectRatio);
    auto result = std::make_shared<Preview>();
    result->virtualFrames = plan.frames.size();
    const auto expectedBytes = sequence.hasAudio() ? sequence.rate.sampleAt(sequence.length()) * 4 : 0;
    if (expectedBytes > 64 * 1024 * 1024) {
        checkSpace(QDir::tempPath(), expectedBytes);
        auto disk = std::make_shared<QTemporaryFile>();
        ensure(disk->open(), "Cannot stage the audio preview.");
        streamMix(sequence, [&](const Id& id) { return sources.at(id)->pcm; }, work, *disk);
        ensure(disk->flush() && disk->size() == expectedBytes, "Incomplete preview mix.");
        auto memory = disk->map(0, expectedBytes);
        ensure(memory, "Cannot map the preview mix.");
        result->audioFile = disk;
        result->pcm = QByteArray::fromRawData(reinterpret_cast<const char*>(memory), expectedBytes);
    } else if (reusePcm && reusePcm->size() == expectedBytes)
        result->pcm = *reusePcm;
    else
        result->pcm = mixSamples(sequence, [&](const Id& id) { return sources.at(id)->pcm; }, work);
    result->renderFrame = [graph = Compositor(sequence, canvas, timeline.speech),
                           sources](int position) {
        return graph.frame(
            position, [&](const Clip& c, int frame) { return sources.at(c.source.id)->frame(frame); });
    };
    return result;
}
} // namespace aureon::media
