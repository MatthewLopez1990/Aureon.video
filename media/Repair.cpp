#include "Repair.hpp"
#include "Codec.hpp"
#include "Filters.hpp"
#include <QFileInfo>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>

namespace aureon::media {
namespace {
struct Patch {
    QString path;
    Span at;
    bool softStart = false, softEnd = false;
};
// Good frames are spread evenly over the window, which hides the missing ones.
struct Mend {
    Span window;
    QList<Span> bad;
    int missing() const {
        int total = 0;
        for (const auto& span : bad)
            total += span.size();
        return total;
    }
};

QString rateText(const Rate& rate) {
    return QString("%1/%2").arg(rate.numerator()).arg(rate.denominator());
}
QSize evenSize(const Info& info) {
    return {info.width + info.width % 2, info.height + info.height % 2};
}
void checkSpans(const Info& info, Span clip, Span written) {
    ensure(!info.audioOnly, "Choose a shot with a picture to repair.");
    ensure(clip.first >= written.first && clip.end <= written.end && clip.size() > 0 &&
               written.first >= 0 && written.end <= info.frames,
           "The shot changed. Select it again.");
}

QList<Mend> planMends(const QList<Glitch>& glitches, Span clip) {
    QList<Mend> mends;
    for (const auto& glitch : glitches) {
        const Span bad{glitch.first, glitch.first + glitch.count};
        ensure(glitch.count > 0 && bad.first > clip.first && bad.end < clip.end,
               "A frame to remove lies outside this shot.");
        // A flash only hides its own moment. Repeated time has to be absorbed by the motion around.
        const int spread = glitch.kind == GlitchKind::Flash ? 1 : std::clamp(3 * glitch.count, 6, 18);
        const Span window{std::max(clip.first, bad.first - spread),
                          std::min(clip.end, bad.end + spread)};
        if (!mends.isEmpty() && window.first < mends.last().window.end) {
            ensure(bad.first >= mends.last().bad.last().end, "The frames to remove overlap.");
            mends.last().window.end = std::max(mends.last().window.end, window.end);
            mends.last().bad.append(bad);
        } else {
            mends.append({window, {bad}});
        }
    }
    for (const auto& mend : mends)
        ensure(mend.window.size() - mend.missing() >= 2, "Too much of this shot would be removed.");
    return mends;
}

void drawMend(const QString& path, const Info& info, Span clip, const Mend& mend,
              const QString& destination, const Work& work) {
    constexpr int context = 3;
    const int first = std::max(clip.first, mend.window.first - context);
    const int end = std::min(clip.end, mend.window.end + context);
    const int before = mend.window.first - first;
    const int length = mend.window.size(), good = length - mend.missing();
    QStringList dropped;
    for (const auto& span : mend.bad)
        dropped << QString("between(n,%1,%2)").arg(span.first - first).arg(span.end - 1 - first);
    const auto when = QString("if(lt(N,%1),N,if(lt(N,%2),%1+(N-%1)*%3,N+%4))/(%5)/TB")
                          .arg(before)
                          .arg(before + good)
                          .arg(double(length - 1) / (good - 1), 0, 'f', 9)
                          .arg(length - good)
                          .arg(rateText(info.rate));
    const auto size = evenSize(info);
    const auto filter =
        QString("%1,trim=start_frame=%2:end_frame=%3,setpts=PTS-STARTPTS,select='not(%4)',"
                "settb=1/720000,setpts='%5',format=yuv444p,"
                "minterpolate=fps=%6:mi_mode=mci:mc_mode=aobmc:me_mode=bidir:vsbmc=1:scd=none,"
                "tpad=stop_mode=clone:stop=%7,trim=start_frame=%8:end_frame=%9,setpts=PTS-STARTPTS")
            .arg(normVideoFilter(info, size.width(), size.height()))
            .arg(first)
            .arg(end)
            .arg(dropped.join('+'), when, rateText(info.rate))
            .arg(context + 3)
            .arg(before)
            .arg(before + length);
    runFfmpeg(inputArgs(path) + QStringList{"-an", "-vf", filter, "-frames:v", QString::number(length)} +
                  draftArgs() + QStringList{destination},
              work, "Could not redraw the motion in this shot.");
}

void layPatches(const QString& path, const Info& info, Span written, const QList<Patch>& patches,
                const QString& destination, const Work& work) {
    constexpr int soft = 4;
    const auto size = evenSize(info);
    const auto rate = rateText(info.rate);
    const auto moment = [&](int frame) { return QString("%1/(%2)").arg(frame).arg(rate); };
    QStringList args = inputArgs(path);
    QStringList graph{QString("[0:v]%1,trim=start_frame=%2:end_frame=%3,setpts=PTS-STARTPTS[v0]")
                          .arg(normVideoFilter(info, size.width(), size.height()))
                          .arg(written.first)
                          .arg(written.end)};
    for (int i = 0; i < patches.size(); ++i) {
        const auto& patch = patches[i];
        args += inputArgs(patch.path);
        QString layer = QString("[%1:v]setpts=PTS-STARTPTS,fps=%2,scale=in_color_matrix=bt709:"
                                "out_range=full,format=bgra")
                            .arg(i + 1)
                            .arg(rate);
        const auto seconds = [&](int frames) {
            return QString::number(frames / info.rate.fps(), 'f', 6);
        };
        if (patch.softStart)
            layer += QString(",fade=t=in:st=0:d=%1:alpha=1").arg(seconds(soft));
        if (patch.softEnd)
            layer += QString(",fade=t=out:st=%1:d=%2:alpha=1")
                         .arg(seconds(patch.at.size() - soft), seconds(soft));
        graph << QString("%1,setpts=PTS+%2/TB[p%3]")
                     .arg(layer, moment(patch.at.first - written.first))
                     .arg(i + 1)
              << QString("[v%1][p%2]overlay=eof_action=pass:format=gbrp[v%2]").arg(i).arg(i + 1);
    }
    graph << QString("[v%1]%2[vout]").arg(patches.size()).arg(finishFilter(info.rate));
    QTemporaryDir stage(QFileInfo(destination).absolutePath() + "/repair-XXXXXX");
    ensure(stage.isValid(), "Cannot stage the repaired shot.");
    const auto staged = stage.filePath("repaired.mov");
    runFfmpeg(args + QStringList{"-filter_complex", graph.join(';'), "-map", "[vout]", "-an"} +
                  finishArgs(written.size()) + QStringList{staged},
              work, "Could not write the repaired shot.");
    work.check();
    publish(staged, destination);
}
} // namespace

Strip previewStrip(const Preview& preview, Span frames, const Work& work) {
    Strip strip;
    for (int i = std::max(0, frames.first); i < std::min(frames.end, preview.frameCount()); ++i) {
        work.check();
        const auto image = preview.frame(i)
                               .scaled(stripWidth, stripHeight, Qt::IgnoreAspectRatio,
                                       Qt::SmoothTransformation)
                               .convertToFormat(QImage::Format_RGB888);
        StripFrame frame;
        frame.reserve(stripWidth * stripHeight * 3);
        for (int y = 0; y < image.height(); ++y)
            frame.append(reinterpret_cast<const char*>(image.constScanLine(y)), stripWidth * 3);
        strip.append(frame);
        if (work.progress)
            work.progress((i - frames.first + 1) * 100 / std::max(1, frames.size()));
    }
    return strip;
}

namespace {
using Grid = std::vector<double>;
double middle(std::vector<double> values) {
    const auto half = values.begin() + qsizetype(values.size() / 2);
    std::ranges::nth_element(values, half);
    return *half;
}
// Each value of a few neighboring frames settled to its median.
Grid settled(const Strip& frames) {
    Grid grid(size_t(frames.first().size()));
    std::vector<double> values(size_t(frames.size()));
    for (size_t i = 0; i < grid.size(); ++i) {
        for (qsizetype f = 0; f < frames.size(); ++f)
            values[size_t(f)] = uchar(frames[f][qsizetype(i)]);
        grid[i] = middle(values);
    }
    return grid;
}
// The largest lasting change at each place, averaged with its surroundings.
Grid lastingChange(const QList<Strip>& moments) {
    Grid change(size_t(stripWidth * stripHeight));
    auto before = settled(moments.first());
    for (const auto& moment : moments.sliced(1)) {
        const auto now = settled(moment);
        for (size_t i = 0; i < change.size(); ++i) {
            double total = 0;
            for (size_t c = i * 3; c < i * 3 + 3; ++c)
                total += std::abs(now[c] - before[c]);
            change[i] = std::max(change[i], total / 3);
        }
        before = now;
    }
    Grid smooth(change.size());
    for (int y = 0; y < stripHeight; ++y)
        for (int x = 0; x < stripWidth; ++x)
            for (int j = -2; j <= 2; ++j)
                for (int i = -2; i <= 2; ++i)
                    smooth[size_t(y * stripWidth + x)] +=
                        change[size_t(std::clamp(y + j, 0, stripHeight - 1) * stripWidth +
                                      std::clamp(x + i, 0, stripWidth - 1))] /
                        25;
    return smooth;
}
} // namespace
QRectF movingArea(const QList<Strip>& moments) {
    constexpr double still = 3, closest = .25, room = 1.25, useful = .75;
    const QRectF whole(0, 0, 1, 1);
    if (moments.size() < 2 || std::ranges::any_of(moments, &Strip::isEmpty))
        return whole;
    const auto change = lastingChange(moments);
    const double most = std::ranges::max(change), line = .35 * most;
    if (most < still || 2 * middle(change) > line)
        return whole;
    int left = stripWidth, right = 0, top = stripHeight, bottom = 0;
    for (int i = 0; i < int(change.size()); ++i)
        if (change[size_t(i)] >= line) {
            left = std::min(left, i % stripWidth);
            right = std::max(right, i % stripWidth + 1);
            top = std::min(top, i / stripWidth);
            bottom = std::max(bottom, i / stripWidth + 1);
        }
    const double side = std::max(
        closest, room * std::max(double(right - left) / stripWidth, double(bottom - top) / stripHeight));
    if (side > useful)
        return whole;
    const auto start = [&](int from, int to, int size) {
        return std::clamp((from + to) / 2. / size - side / 2, 0., 1 - side);
    };
    return {start(left, right, stripWidth), start(top, bottom, stripHeight), side, side};
}

void repairMotion(const QString& sourcePath, const MediaFile& file, Span clip, Span written,
                  const QList<Glitch>& glitches, const QString& destination, const Work& work) {
    const Info info = parseInfo(probe(sourcePath, false, work), &file);
    checkSpans(info, clip, written);
    auto ordered = glitches;
    std::ranges::sort(ordered, {}, &Glitch::first);
    const auto mends = planMends(ordered, clip);
    ensure(!mends.isEmpty(), "There is nothing to repair in this shot.");
    QTemporaryDir scratch(QFileInfo(destination).absolutePath() + "/mend-XXXXXX");
    ensure(scratch.isValid(), "Cannot create temporary storage for this repair.");
    QList<Patch> patches;
    for (const auto& mend : mends) {
        const auto path = scratch.filePath(QString("mend-%1.mov").arg(patches.size()));
        drawMend(sourcePath, info, clip, mend, path, work);
        patches.append({path, mend.window});
    }
    layPatches(sourcePath, info, written, patches, destination, work);
}

void applyEditedFootage(const QString& sourcePath, const MediaFile& file, Span clip, Span written,
                        Span edited, const QString& takePath, const QString& destination,
                        const Work& work) {
    const Info info = parseInfo(probe(sourcePath, false, work), &file);
    const Info take = parseInfo(probe(takePath, false, work));
    checkSpans(info, clip, written);
    ensure(!take.audioOnly, "Choose an edited video.");
    ensure(edited.first >= written.first && edited.end <= written.end && edited.size() >= 12,
           "The shot changed. Select it again.");
    QTemporaryDir scratch(QFileInfo(destination).absolutePath() + "/edited-XXXXXX");
    ensure(scratch.isValid(), "Cannot create temporary storage for this edit.");
    // A model may return a few frames more or less. Fit them to the moment they replace.
    const double wanted = edited.size() / info.rate.fps(), found = take.frames / take.rate.fps();
    ensure(found > wanted * .5, "The edited video is much shorter than the shot. Try a shorter range.");
    const double fit = found < wanted * 1.15 ? wanted / found : 1;
    const auto size = evenSize(info);
    const auto conformed = scratch.filePath("edited.mov");
    const auto filter = QString("%1,setpts=PTS*%2,fps=%3,tpad=stop_mode=clone:stop=2,"
                                "trim=start_frame=0:end_frame=%4,setpts=PTS-STARTPTS")
                            .arg(normVideoFilter(take, size.width(), size.height()))
                            .arg(fit, 0, 'f', 8)
                            .arg(rateText(info.rate))
                            .arg(edited.size());
    runFfmpeg(inputArgs(takePath) + QStringList{"-an", "-vf", filter, "-frames:v",
                                                QString::number(edited.size())} +
                  draftArgs() + QStringList{conformed},
              work, "Could not fit the edited video to this shot.");
    layPatches(sourcePath, info, written,
               {{conformed, edited, edited.first > clip.first, edited.end < clip.end}}, destination,
               work);
}

void writeExcerpt(const QString& sourcePath, const MediaFile& file, Span frames, int shortSide,
                  const QString& destination, const Work& work) {
    const Info info = parseInfo(probe(sourcePath, false, work), &file);
    checkSpans(info, frames, frames);
    const double scale = double(shortSide) / std::min(info.width, info.height);
    const auto even = [&](int side) { return std::max(2, 2 * int(std::lround(side * scale / 2))); };
    // Editing models accept 24 to 60 frames per second.
    const auto rate = info.rate.fps() < 23.9 ? QString("24") : rateText(info.rate);
    const auto filter = QString("%1,trim=start_frame=%2:end_frame=%3,setpts=PTS-STARTPTS,fps=%4,%5")
                            .arg(normVideoFilter(info, even(info.width), even(info.height)))
                            .arg(frames.first)
                            .arg(frames.end)
                            .arg(rate, colorTags());
    runFfmpeg(inputArgs(sourcePath) +
                  QStringList{"-an", "-map_metadata", "-1", "-vf", filter, "-c:v", "libx264", "-crf", "17",
                              "-maxrate", "24M", "-bufsize", "48M", "-preset", "veryfast", "-pix_fmt",
                              "yuv420p", "-movflags", "+faststart", destination},
              work, "Could not prepare this shot for editing.");
}
} // namespace aureon::media
