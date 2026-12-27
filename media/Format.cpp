#include "Codec.hpp"
#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>
#include <numeric>

namespace aureon::media {
namespace {
using Object = QJsonObject;
int indexOf(const Object& stream) {
    const auto index = stream.value("index").toInt(-1);
    ensure(index >= 0 && index < 1024, "Invalid stream index.");
    return index;
}
Object streamFor(const Object& doc, const QString& type) {
    for (const auto& entry : doc["streams"].toArray()) {
        auto stream = entry.toObject();
        if (stream["codec_type"] == type &&
            stream["disposition"].toObject()["attached_pic"].toInt() == 0)
            return stream;
    }
    return {};
}
std::pair<int, int> rational(QString value) {
    auto parts = value.split('/');
    if (parts.size() != 2)
        return {0, 0};
    return {parts[0].toInt(), parts[1].toInt()};
}
bool supported(std::pair<int, int> rate) {
    const auto [n, d] = rate;
    return n > 0 && d > 0 && n >= d && qint64(n) <= 120LL * d && d / std::gcd(n, d) <= 10000;
}
Rate chooseRate(const Object& video, bool& variable) {
    auto nominal = rational(video["r_frame_rate"].toString());
    auto average = rational(video["avg_frame_rate"].toString());
    variable = nominal != average || !supported(nominal);
    if (supported(nominal))
        return Rate(nominal.first, nominal.second);
    if (supported(average) && average.second <= 1001)
        return Rate(average.first, average.second);
    if (!supported(average))
        return Rate();
    const double fps = double(average.first) / average.second;
    const Rate standard[]{Rate(24000, 1001), Rate(24, 1), Rate(25, 1), Rate(30000, 1001),
                          Rate(30, 1),       Rate(48, 1), Rate(50, 1), Rate(60000, 1001),
                          Rate(60, 1),       Rate(120, 1)};
    return *std::ranges::min_element(standard, {},
                                     [&](const Rate& r) { return std::abs(r.fps() - fps); });
}

double videoDuration(const Object& video, const Object& doc) {
    const auto [n, d] = rational(video["time_base"].toString());
    const auto ticks = video["duration_ts"].toInteger();
    if (n > 0 && d > 0 && ticks > 0)
        return double(ticks) * n / d;
    const auto duration = video["duration"].toString().toDouble();
    if (duration > 0)
        return duration;
    // Matroska/WebM often store durations as stream tags. The container may include Opus padding.
    const auto fields = video["tags"].toObject()["DURATION"].toString().split(':');
    if (fields.size() == 3) {
        const auto end = fields[0].toDouble() * 3600 + fields[1].toDouble() * 60 + fields[2].toDouble();
        const auto start = video["start_time"].toString().toDouble();
        if (end > start)
            return end - start;
    }
    return doc["format"].toObject()["duration"].toString().toDouble();
}

int countFrames(const Object& video, const Object& doc, Rate rate, bool variable) {
    const double seconds = videoDuration(video, doc);
    ensure(std::isfinite(seconds) && seconds > 0 && seconds <= maxProgramSeconds + .01,
           "Choose a clip with a known duration of up to 36 minutes.");
    const auto stored = video["nb_frames"].toString().toInt();
    const auto positions = seconds * rate.fps();
    if (!variable && stored > 0 && std::abs(positions - stored) < 0.1)
        return stored;
    return qMax(1, int(variable ? std::ceil(positions - .0001) : std::round(positions)));
}

QSize canvas(const Object& video) {
    const int w = video["width"].toInt(), h = video["height"].toInt();
    ensure(w >= 16 && h >= 16 && w <= 8192 && h <= 8192 && w * h <= 34000000,
           "Choose a video between 16 pixels and 8K.");
    const auto aspect = video["sample_aspect_ratio"].toString();
    ensure(aspect.isEmpty() || aspect == "1:1" || aspect == "N/A",
           "Convert this video to square pixels first.");
    const auto field = video["field_order"].toString();
    ensure(field.isEmpty() || field == "progressive" || field == "unknown",
           "Convert interlaced media to progressive first.");
    const int angle = video["side_data_list"].toArray().first().toObject()["rotation"].toInt();
    ensure(angle % 90 == 0, "Rotate this movie to a multiple of 90 degrees first.");
    return angle % 180 == 0 ? QSize(w, h) : QSize(h, w);
}

bool uses601Matrix(const Object& video) {
    const auto tag = video["color_space"].toString();
    return tag == "smpte170m" || tag == "bt470bg";
}

bool colorAssumption(const Object& video) {
    bool unspecified = false;
    for (auto field : {"color_space", "color_transfer", "color_primaries"}) {
        auto tag = video[field].toString();
        if (tag.isEmpty() || tag == "unknown")
            unspecified = true;
        else if (QStringView(u"color_space") != QLatin1StringView(field) || !uses601Matrix(video))
            ensure(tag == "bt709", QString("Unsupported video color tag %1 (%2). Convert the original "
                                           "to SDR Rec. 709 and import it as a take.")
                                       .arg(QString::fromLatin1(field), tag.left(32)));
    }
    const auto range = video["color_range"].toString();
    ensure(!unspecified || !video["pix_fmt"].toString().contains("10"),
           "This 10-bit video has no complete color tags. Convert to tagged SDR Rec. 709 first.");
    return unspecified || range.isEmpty() || range == "unknown";
}

QString firstTimestamp(const Object& video) {
    const auto [n, d] = rational(video["time_base"].toString());
    const auto start = video["start_pts"].toInteger();
    ensure(n > 0 && d > 0 && std::abs(double(start) * n / d) < 86400., "Unsupported video start time.");
    return QString("(%1*%2/%3)").arg(start).arg(n).arg(d);
}
} // namespace

Info parseInfo(const QJsonObject& doc, const MediaFile* known) {
    const auto video = streamFor(doc, "video"), audio = streamFor(doc, "audio");
    if (video.isEmpty()) {
        ensure(!audio.isEmpty(), "Choose a file with a video or audio stream.");
        const Rate rate;
        return {rate,
                countFrames(audio, doc, rate, true),
                0,
                0,
                true,
                false,
                false,
                false,
                -1,
                indexOf(audio),
                firstTimestamp(audio),
                {},
                audio["codec_name"].toString(),
                QJsonDocument(doc).toJson(QJsonDocument::Compact).toStdString(),
                true};
    }
    const auto size = canvas(video);
    const auto transfer = video["color_transfer"].toString();
    const bool hdr = video["color_primaries"] == "bt2020" && video["color_space"] == "bt2020nc" &&
                     (transfer == "smpte2084" || transfer == "arib-std-b67");
    bool variable = false;
    auto rate = chooseRate(video, variable);
    if (variable && known)
        rate = known->source.rate;
    return {rate,
            countFrames(video, doc, rate, variable),
            size.width(),
            size.height(),
            !audio.isEmpty(),
            variable,
            hdr ? false : colorAssumption(video),
            video["color_range"] == "pc",
            indexOf(video),
            audio.isEmpty() ? -1 : indexOf(audio),
            firstTimestamp(video),
            video["codec_name"].toString(),
            audio["codec_name"].toString(),
            QJsonDocument(doc).toJson(QJsonDocument::Compact).toStdString(),
            false,
            hdr ? transfer : QString(),
            video["tags"].toObject()["timecode"].toString(),
            uses601Matrix(video) ? "bt601" : "bt709"};
}
Info Engine::inspect(const QString& path, const Work& work, const MediaFile* known) const {
    return parseInfo(probe(path, false, work), known);
}

QStringList videoArgs(const Info& info, Span range, bool proxy) {
    const auto rate = QString("%1/%2").arg(info.rate.numerator()).arg(info.rate.denominator());
    const auto rounding = info.variable ? "up" : "near";
    // A held picture belongs to [PTS_i, PTS_i+1). Never show a future VFR picture early.
    QStringList filters{"setpts=PTS-STARTPTS", "fps=" + rate + ":start_time=0:round=" + rounding,
                        QString("trim=start_frame=%1:end_frame=%2").arg(range.first).arg(range.end),
                        "setpts=PTS-STARTPTS"};
    auto size = QSize(info.width, info.height);
    if (proxy && (size.width() > 1280 || size.height() > 720))
        size.scale(1280, 720, Qt::KeepAspectRatio);
    if (!proxy && (size.width() % 2 || size.height() % 2)) {
        filters << "pad=ceil(iw/2)*2:ceil(ih/2)*2";
    }
    if (!info.transfer.isEmpty()) {
        // Decode ST 2084 or HLG to relative light, roll off highlights, map
        // BT.2020 primaries to BT.709 and apply the SDR transfer function.
        const auto linear =
            info.transfer == "smpte2084"
                ? QString("100*pow(max(pow(val/maxval,1/78.84375)-0.8359375,0)/"
                          "(18.8515625-18.6875*pow(val/maxval,1/78.84375)),1/0.1593017578125)")
                : QString("10*pow(if(lte(val/maxval,0.5),pow(val/maxval,2)/3,(exp((val/"
                          "maxval-0.55991073)/0.17883277)+0.28466892)/12),1.2)");
        const auto lut = [](const QString& expression) {
            return QString("lutrgb=r='%1':g='%1':b='%1'").arg(expression);
        };
        filters
            << QString("scale=in_color_matrix=bt2020:in_range=%1:out_range=full")
                   .arg(info.fullRange ? "full" : "limited")
            << "format=gbrp16le" << lut("maxval*(" + linear + ")/(1+(" + linear + "))")
            << "colorchannelmixer=rr=1.6605:rg=-0.5876:rb=-0.0728:gr=-0.1246:gg=1.1329:gb=-0.0083:br=-0."
               "0182:bg=-0.1006:bb=1.1187"
            << lut("maxval*if(lt(val/maxval,0.018),4.5*val/maxval,1.099*pow(val/maxval,0.45)-0.099)");
    }
    filters << QString("scale=%1:%2:in_color_matrix=%3:in_range=%4:out_color_matrix=%5:out_range=%6")
                   .arg(size.width() + size.width() % 2)
                   .arg(size.height() + size.height() % 2)
                   .arg(info.inputMatrix,
                        info.fullRange || !info.transfer.isEmpty() ? "full" : "limited",
                        proxy ? "bt601" : "bt709", proxy ? "full" : "limited")
            << "setsar=1" << (proxy ? "format=yuvj420p" : "format=yuv420p");
    if (!proxy)
        filters << "setparams=color_primaries=bt709:color_trc=bt709:colorspace=bt709:range=tv";
    // The fps filter has already mapped variable timestamps to the project clock. State the
    // resulting rate for the muxer too. FFmpeg 7 otherwise drops the last fractional-frame duration.
    return {
        "-map", QString("0:%1").arg(info.videoIndex), "-vf", filters.join(','), "-r", rate, "-fps_mode",
        "cfr"};
}

QStringList audioArgs(const Info& info, Sample start, Sample end) {
    if (!info.hasAudio)
        return {};
    const auto filter =
        QString("asetpts=PTS-%1/TB,aresample=48000:async=1:first_pts=0,apad=whole_len=%2,"
                "atrim=start_sample=%3:end_sample=%2,asetpts=N/SR/TB")
            .arg(info.videoStart)
            .arg(end)
            .arg(start);
    return {"-map", QString("0:%1").arg(info.audioIndex), "-af", filter, "-ac", "2", "-ar", "48000"};
}
} // namespace aureon::media
