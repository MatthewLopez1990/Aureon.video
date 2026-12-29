#include "ClipReports.hpp"
#include "EditRequest.hpp"
#include "media/Codec.hpp"
#include "media/Sound.hpp"
#include <algorithm>
#include <cmath>

namespace aureon::creative {
namespace {
using media::ensure;
// Only remove almost perfectly black or white leaders. A low-key night
// scene or a bright sky with visible texture is still usable footage.
bool blank(const QImage& picture) {
    const auto frame = picture.scaled(32, 18, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
    int low = 255, high = 0;
    for (int y = 0; y < frame.height(); ++y) {
        auto* row = reinterpret_cast<const QRgb*>(frame.constScanLine(y));
        for (int x = 0; x < frame.width(); ++x) {
            const int v = qGray(row[x]);
            low = std::min(low, v);
            high = std::max(high, v);
            if (high > 7 && low < 248)
                return false;
        }
    }
    return true;
}
double medianValue(std::vector<double> levels) {
    std::ranges::sort(levels);
    const auto n = levels.size();
    return (levels[(n - 1) / 2] + levels[n / 2]) * .5;
}
int clipNumber(const std::vector<Id>& order, const Id& id) {
    const auto it = std::ranges::find(order, id);
    return it == order.end() ? 0 : int(it - order.begin()) + 1;
}
} // namespace
Span usableIn(const Clip& clip, const media::PreviewPtr& preview, Rate rate, const media::Work& work) {
    ensure(preview != nullptr, "A video preview is unavailable. Locate the missing file first.");
    const auto range = clip.picture->range;
    const auto empty = [&](int offset) {
        work.check();
        const auto image = preview->frame(clip.frameAt(range.first + offset, rate));
        ensure(!image.isNull(), "Could not read a frame of the footage.");
        return blank(image);
    };
    const int frames = range.size(), n = std::min(frames, std::clamp(qRound(frames * 4 / rate.fps()), 8, 64));
    const auto place = [&](int i) { return n == 1 ? 0 : int(qint64(i) * (frames - 1) / (n - 1)); };
    int first = 0, last = n - 1;
    while (first < n && empty(place(first)))
        ++first;
    if (first == n)
        return {range.first, range.first};
    while (last > first && empty(place(last)))
        --last;
    // The exact frame where the picture begins or ends lies between two looks.
    const auto edge = [&](int dark, int visible) {
        while (std::abs(visible - dark) > 1) {
            const int middle = (dark + visible) / 2;
            (empty(middle) ? dark : visible) = middle;
        }
        return visible;
    };
    const int from = first == 0 ? 0 : edge(place(first - 1), place(first));
    const int to = last == n - 1 ? frames : edge(place(last + 1), place(last)) + 1;
    return {range.first + from, range.first + to};
}
std::vector<ClipAudioReport> analyzeAudio(const Sequence& seq, const media::PreviewMap& sources,
                                          const media::Work& work) {
    std::vector<ClipAudioReport> reports;
    const auto order = numberedClips(seq);
    for (const auto& id : order) {
        work.check();
        const auto& c = seq.get(id);
        if (!c.sound || !seq.audible(c.sound->lane))
            continue;
        const auto srcIt = sources.find(c.audioSource().id);
        if (srcIt == sources.end() || !srcIt->second || srcIt->second->pcm.isEmpty())
            continue;
        const auto& pcm = srcIt->second->pcm;
        const int audioSpeed = c.effectiveAudioSpeed();
        const Sample first = seq.rate.sampleAt(c.sound->range.first) * audioSpeed / 100;
        const Sample end = seq.rate.sampleAt(c.sound->range.end) * audioSpeed / 100;
        if (end <= first)
            continue;
        ClipAudioReport r;
        r.clip = clipNumber(order, c.id);
        r.id = c.id;
        r.lufs = media::integratedLoudness(pcm, first, end);
        const Sample win = sampleRate / 2;
        double minDb = 0.0, maxDb = -96.0;
        int active = 0;
        for (Sample pos = first; pos < end; pos += win) {
            work.check();
            const Sample stop = std::min(end, pos + win);
            if (stop - pos < sampleRate / 10)
                continue;
            const double db = media::momentary(pcm, pos, stop);
            if (db > -45.0) {
                minDb = active == 0 ? db : std::min(minDb, db);
                maxDb = active == 0 ? db : std::max(maxDb, db);
                ++active;
            }
        }
        if (active > 0) {
            r.minWindowDb = minDb;
            r.maxWindowDb = maxDb;
            r.dropOffDb = std::max(0.0, maxDb - minDb);
            r.hasDropOff = r.dropOffDb >= 4.5;
        }
        const Sample edge = std::min<Sample>(end - first, sampleRate * 15 / 100);
        r.startDb = media::momentary(pcm, first, first + edge);
        r.endDb = media::momentary(pcm, end - edge, end);
        r.harshStart = r.startDb > -32.0 && c.mix.fadeIn == 0 && c.mix.crossfade == 0 &&
                       seq.audioBefore(c) != nullptr;
        r.harshEnd = r.endDb > -32.0 && c.mix.fadeOut == 0 && seq.audioAfter(c) != nullptr;
        reports.push_back(std::move(r));
    }
    return reports;
}
std::vector<ClipVisualReport> analyzeVisuals(const Sequence& seq, const media::PreviewMap& sources,
                                             const media::Work& work) {
    std::vector<ClipVisualReport> reports;
    const auto order = numberedClips(seq);
    for (const auto& id : order) {
        work.check();
        const auto& c = seq.get(id);
        if (!c.picture || c.picture->lane != 0)
            continue;
        const auto srcIt = sources.find(c.source.id);
        if (srcIt == sources.end() || !srcIt->second)
            continue;
        const auto& src = *srcIt->second;
        const auto span = c.picture->range;
        double light = 0.0, warmth = 0.0, chroma = 0.0;
        int pixels = 0;
        for (int point : {1, 3, 5}) {
            const int pos = span.first + span.size() * point / 6;
            const auto picture = src.frame(c.frameAt(pos, seq.rate))
                                     .scaled(48, 32, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            ensure(!picture.isNull(), "A picture is unavailable. Relink it before matching shots.");
            for (int y = 0; y < picture.height(); ++y)
                for (int x = 0; x < picture.width(); ++x) {
                    const auto rgb = picture.pixel(x, y);
                    const int r = qRed(rgb), g = qGreen(rgb), b = qBlue(rgb);
                    const double luma = .2126 * r + .7152 * g + .0722 * b;
                    if (luma < 12 || luma > 245)
                        continue;
                    light += luma;
                    warmth += r - b;
                    chroma += std::max({r, g, b}) - std::min({r, g, b});
                    ++pixels;
                }
        }
        if (pixels > 0)
            reports.push_back({clipNumber(order, c.id), c.id, light / pixels, warmth / pixels,
                               chroma / pixels});
    }
    return reports;
}
Edits matchSequenceColor(const Sequence& seq, const media::PreviewMap& sources, const media::Work& work) {
    ensure(!seq.video[0].locked, "Unlock V1 before matching color.");
    const auto reports = analyzeVisuals(seq, sources, work);
    if (reports.size() < 2)
        return {};
    std::vector<double> light, warmth, chroma;
    for (const auto& r : reports) {
        if (r.luma <= 0)
            continue;
        light.push_back(r.luma);
        warmth.push_back(r.warmth);
        chroma.push_back(r.chroma);
    }
    if (light.size() < 2)
        return {};
    const double tLight = medianValue(light), tWarmth = medianValue(warmth),
                 tChroma = medianValue(chroma);
    Edits edits;
    for (const auto& r : reports) {
        if (r.luma <= 0)
            continue;
        const auto& c = seq.get(r.id);
        auto look = c.look;
        // Keep deliberate grades, motion, graphics and fades.
        if (look.exposure == 0)
            look.exposure = std::clamp(.6 * std::log2(tLight / r.luma), -.45, .45);
        if (look.warmth == 0)
            look.warmth = std::clamp(.55 * (tWarmth - r.warmth) / 76., -.22, .22);
        if (look.saturation == 1 && r.chroma > 5)
            look.saturation = std::clamp(1 + .45 * (tChroma / r.chroma - 1), .8, 1.2);
        if (look != c.look)
            edits.emplace_back(AdjustLook{c.id, look});
    }
    return edits;
}
QString formatAudioSummary(const std::vector<ClipAudioReport>& reports) {
    QStringList lines;
    for (const auto& r : reports) {
        QString s = QString("%1: %2 LUFS").arg(r.clip).arg(r.lufs, 0, 'f', 1);
        if (r.hasDropOff)
            s += QString(", drop-off %1 dB").arg(r.dropOffDb, 0, 'f', 1);
        if (r.harshStart || r.harshEnd)
            s += QString(", harsh %1").arg(r.harshStart && r.harshEnd ? "in/out"
                                           : r.harshStart             ? "in"
                                                                      : "out");
        lines << s;
    }
    return lines.join('\n');
}
QString formatVisualSummary(const std::vector<ClipVisualReport>& reports) {
    QStringList lines;
    for (const auto& r : reports)
        lines << QString("%1: luma %2, warmth %3, chroma %4")
                     .arg(r.clip)
                     .arg(r.luma, 0, 'f', 0)
                     .arg(r.warmth, 0, 'f', 0)
                     .arg(r.chroma, 0, 'f', 0);
    return lines.join('\n');
}
} // namespace aureon::creative
