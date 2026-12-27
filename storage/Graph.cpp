#include "Graph.hpp"
#include "core/edit/Graphics.hpp"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cmath>

namespace aureon::sql {
namespace {
using Object = QJsonObject;
using Array = QJsonArray;
void require(bool valid) {
    if (!valid)
        throw std::runtime_error("Invalid project timeline data.");
}
// Older editors check every array length. Newer settings extend an array they already read, so
// an older version refuses the cut instead of silently saving it without those settings.
Array encode(const std::optional<Part>& p, int speed, const std::optional<Source>& soundSource = {}) {
    if (!p)
        return {};
    Array row{p->range.first, p->range.end, p->at, p->lane};
    if (speed != 100 || soundSource)
        row.append(speed);
    if (soundSource)
        row.append(QString::fromStdString(soundSource->id));
    return row;
}
Object encode(const Clip& c) {
    Object obj{{"id", QString::fromStdString(c.id)},
               {"file", QString::fromStdString(c.source.id)},
               {"v", encode(c.picture, c.speed)},
               {"a", encode(c.sound, c.effectiveAudioSpeed(), c.soundSource)}};
    if (!c.label.empty())
        obj["label"] = QString::fromStdString(c.label);
    if (c.look != Look{} || c.dissolve) {
        const auto& l = c.look;
        Array color{l.exposure, l.contrast, l.warmth,  l.saturation,
                    l.midtones, l.fadeIn,   l.fadeOut, int(l.blend)};
        // Keep the original eight values for older cuts. An extended grade must
        // never be silently stripped by an older editor.
        const auto& t = l.tones;
        if (t != Tones{} || l.graphic != Graphic{} || c.dissolve)
            color.append(Array{t.shadows, t.highlights, t.tint, t.blacks, t.whites});
        if (l.graphic != Graphic{} || c.dissolve) {
            Array graphic{QString::fromStdString(l.graphic.title),
                          QString::fromLatin1(QByteArray::fromStdString(l.graphic.logoPng).toBase64()),
                          l.graphic.centered};
            const auto& g = l.graphic;
            if (g.animation || g.edge != 12 || g.palette || g.size != 100)
                graphic.append(Array{g.animation, g.edge, g.palette, g.size});
            color.append(graphic);
        }
        if (c.dissolve)
            color.append(c.dissolve);
        obj["color"] = color;
        Array keys;
        for (const auto& k : l.motion)
            keys.append(Array{k.frame, k.x, k.y, k.scale, k.opacity});
        obj["keys"] = keys;
    }
    if (c.mix != Mix{}) {
        Array mix{c.mix.gain, c.mix.pan, c.mix.fadeIn, c.mix.fadeOut};
        if (!c.mix.volume.empty() || c.mix.eq != Mix{}.eq) {
            Array keys;
            for (auto k : c.mix.volume)
                keys.append(Array{k.frame, k.gain});
            mix.append(Array{c.mix.eq[0], c.mix.eq[1], c.mix.eq[2], keys});
        }
        if (c.mix.bypass || c.mix.reduceNoise || c.mix.crossfade) {
            if (mix.size() == 4)
                mix.append(Array{0, 0, 0, Array{}});
            mix.append(Array{c.mix.bypass, c.mix.reduceNoise});
        }
        if (c.mix.crossfade)
            mix.append(c.mix.crossfade);
        obj["mix"] = mix;
    }
    return obj;
}
// Keep the previous on-disk dimensions until a cut actually needs higher lanes.
constexpr int previousVideo = 3, previousAudio = 8;
Array tracks(const auto& values, int count, int previous) {
    Array result;
    const int rows = count > previous ? int(values.size()) : previous;
    for (int i = 0; i < rows; ++i) {
        const auto& t = values[i];
        Array row{t.locked, t.muted, t.solo, t.gain, t.pan};
        const bool label = t.keep || !t.name.empty() || t.color;
        if (t.duck != 0 || label)
            row.append(t.duck);
        if (label)
            row.append(Array{QString::fromStdString(t.name), t.color, t.keep});
        result.append(row);
    }
    return result;
}
std::string serialize(const Sequence& seq) {
    Array items, markers;
    for (const auto& c : seq.clips)
        items.append(encode(c));
    for (auto m : seq.markers) {
        const auto note = seq.markerNotes.find(m);
        if (note == seq.markerNotes.end())
            markers.append(m);
        else
            markers.append(Array{m, QString::fromStdString(note->second.name), note->second.color});
    }
    Array rate{seq.rate.numerator(), seq.rate.denominator()};
    if (seq.frame != Frame{} || seq.captions != Captions{} || seq.limiter || !seq.layers.empty()) {
        const auto& text = seq.captions;
        rate.append(Array{seq.frame.width, seq.frame.height, seq.frame.fill});
        rate.append(Array{text.on, int(text.place), text.size, text.boxed, text.highlight});
    }
    if (seq.limiter || !seq.layers.empty()) {
        Array layers;
        for (const auto& l : seq.layers)
            layers.append(Array{l.span.first, l.span.end, l.kind,
                                QString::fromLatin1(QByteArray::fromStdString(l.content).toBase64()),
                                l.x, l.y, l.width, l.height, int(l.rgb), l.edge, l.easeIn, l.easeOut,
                                l.travel, QString::fromStdString(l.id), l.track, l.skip, l.rest});
        rate.append(Array{seq.limiter, layers});
    }
    Object root{{"clips", items},
                {"rate", rate},
                {"video", tracks(seq.video, seq.trackCount(Lane::Video), previousVideo)},
                {"audio", tracks(seq.audio, seq.trackCount(Lane::Audio), previousAudio)},
                {"markers", markers}};
    if (seq.retainedClock)
        root["retainedClock"] = true;
    if (!seq.canvasAnchor.empty())
        root["canvasAnchor"] = QString::fromStdString(seq.canvasAnchor);
    return QJsonDocument(root).toJson(QJsonDocument::Compact).toStdString();
}
Array list(QJsonValue v, int n = -1) {
    require(v.isArray());
    auto a = v.toArray();
    require(n < 0 || n == a.size());
    return a;
}
int integer(QJsonValue v) {
    require(v.isDouble() && v.toDouble() == double(v.toInt()));
    return v.toInt();
}
double number(QJsonValue v) {
    require(v.isDouble() && std::isfinite(v.toDouble()));
    return v.toDouble();
}
bool flag(QJsonValue v) {
    require(v.isBool());
    return v.toBool();
}
std::optional<Part> decodePart(QJsonValue v, int& speed, std::string* soundFile = nullptr) {
    auto p = list(v);
    if (p.empty())
        return {};
    require(p.size() == 4 || p.size() == 5 || (soundFile && p.size() == 6));
    speed = p.size() >= 5 ? integer(p[4]) : 100;
    if (soundFile && p.size() == 6) {
        require(p[5].isString());
        *soundFile = p[5].toString().toStdString();
    }
    return Part{{integer(p[0]), integer(p[1])}, integer(p[2]), integer(p[3])};
}
void decodeTracks(QJsonValue v, auto& values, int count, int previous) {
    const auto rows = list(v);
    require((rows.size() == previous || rows.size() == int(values.size())) && rows.size() >= count);
    int i = 0;
    for (auto entry : rows) {
        auto t = list(entry);
        require(t.size() >= 5 && t.size() <= 7);
        auto& track = values[i++];
        track = {flag(t[0]),   flag(t[1]),   flag(t[2]),
                 number(t[3]), number(t[4]), t.size() >= 6 ? number(t[5]) : 0};
        if (t.size() == 7) {
            const auto label = list(t[6], 3);
            require(label[0].isString() && label[0].toString().size() <= 160);
            track.name = label[0].toString().toStdString();
            track.color = integer(label[1]);
            track.keep = flag(label[2]);
        }
    }
}
Look readLook(const Object& obj) {
    auto a = list(obj["color"]);
    require(a.size() >= 8 && a.size() <= 11);
    Look look{number(a[0]),  number(a[1]),         number(a[2]),
              number(a[3]),  number(a[4]),         integer(a[5]),
              integer(a[6]), Blend(integer(a[7])), {}};
    if (a.size() >= 9) {
        const auto t = list(a[8], 5);
        look.tones = {number(t[0]), number(t[1]), number(t[2]), number(t[3]), number(t[4])};
    }
    if (a.size() >= 10) {
        const auto g = list(a[9]);
        require(g.size() == 3 || g.size() == 4);
        require(g[0].isString() && g[1].isString() && g[1].toString().size() < 350000);
        const auto png = QByteArray::fromBase64Encoding(g[1].toString().toLatin1(),
                                                        QByteArray::AbortOnBase64DecodingErrors);
        require(bool(png));
        look.graphic = {g[0].toString().toStdString(), png.decoded.toStdString(), flag(g[2])};
        if (g.size() == 4) {
            const auto style = list(g[3], 4);
            look.graphic.animation = integer(style[0]);
            look.graphic.edge = integer(style[1]);
            look.graphic.palette = integer(style[2]);
            look.graphic.size = integer(style[3]);
        }
    }
    auto keys = list(obj["keys"]);
    require(keys.size() <= 2048);
    for (auto item : keys) {
        auto k = list(item, 5);
        look.motion.push_back({integer(k[0]), number(k[1]), number(k[2]), number(k[3]), number(k[4])});
    }
    return look;
}
Clip decodeClip(const Object& obj, const Library& library) {
    auto it = library.find(obj["file"].toString().toStdString());
    require(it != library.end());
    int pictureSpeed = 0, soundSpeed = 0;
    std::string soundFileId;
    Clip clip{obj["id"].toString().toStdString(),
              it->second.source,
              decodePart(obj["v"], pictureSpeed),
              decodePart(obj["a"], soundSpeed, &soundFileId),
              {},
              {},
              obj["label"].toString().toStdString()};
    if (!soundFileId.empty()) {
        auto sit = library.find(soundFileId);
        require(sit != library.end());
        clip.soundSource = sit->second.source;
    }
    clip.speed = pictureSpeed ? pictureSpeed : soundSpeed;
    clip.soundSpeed = (clip.picture && clip.sound && soundSpeed != pictureSpeed) ? soundSpeed : 0;
    if (obj.contains("color")) {
        clip.look = readLook(obj);
        const auto color = obj["color"].toArray();
        clip.dissolve = color.size() == 11 ? integer(color[10]) : 0;
    }
    if (obj.contains("mix")) {
        auto a = list(obj["mix"]);
        require(a.size() >= 4 && a.size() <= 7);
        clip.mix = {number(a[0]), number(a[1]), integer(a[2]), integer(a[3])};
        clip.mix.crossfade = a.size() == 7 ? integer(a[6]) : 0;
        if (a.size() >= 6) {
            const auto opts = list(a[5], 2);
            clip.mix.bypass = flag(opts[0]);
            clip.mix.reduceNoise = flag(opts[1]);
        }
        if (a.size() >= 5) {
            const auto fx = list(a[4], 4);
            clip.mix.eq = {number(fx[0]), number(fx[1]), number(fx[2])};
            auto keys = list(fx[3]);
            require(keys.size() <= 2048);
            for (auto entry : keys) {
                const auto k = list(entry, 2);
                clip.mix.volume.push_back({integer(k[0]), number(k[1])});
            }
        }
    }
    return clip;
}
GraphicLayer decodeLayer(const QJsonValue& value) {
    const auto l = list(value);
    require(l.size() == 13 || l.size() == 17);
    require(l[3].isString() && l[3].toString().size() <= 350000);
    const auto bytes = QByteArray::fromBase64Encoding(l[3].toString().toLatin1(),
                                                      QByteArray::AbortOnBase64DecodingErrors);
    require(bool(bytes));
    GraphicLayer layer{{integer(l[0]), integer(l[1])},
                       integer(l[2]),
                       bytes.decoded.toStdString(),
                       number(l[4]),
                       number(l[5]),
                       number(l[6]),
                       number(l[7]),
                       unsigned(integer(l[8])),
                       integer(l[9]),
                       number(l[10]),
                       number(l[11]),
                       number(l[12])};
    if (l.size() == 17) {
        require(l[13].isString());
        layer.id = l[13].toString().toStdString();
        layer.track = integer(l[14]);
        layer.skip = integer(l[15]);
        layer.rest = integer(l[16]);
    }
    return layer;
}
void deserialize(const std::string& doc, Sequence& seq, const Library& library) {
    const auto obj = QJsonDocument::fromJson(QByteArray::fromStdString(doc)).object();
    const auto rate = list(obj["rate"]);
    require(rate.size() == 2 || rate.size() == 4 || rate.size() == 5);
    seq.rate = Rate(integer(rate[0]), integer(rate[1]));
    if (rate.size() == 5) {
        const auto data = list(rate[4], 2);
        seq.limiter = flag(data[0]);
        const auto layers = list(data[1]);
        require(layers.size() <= maxLayers);
        for (auto v : layers)
            seq.layers.push_back(decodeLayer(v));
        // Graphics had no tracks before version 0.24. The first one was the lowest.
        if (!layers.isEmpty() && layers.first().toArray().size() == 13)
            packLayers(seq.layers);
        nameLayers(seq.layers);
    }
    if (rate.size() >= 4) {
        const auto shape = list(rate[2], 3), text = list(rate[3], 5);
        seq.frame = {integer(shape[0]), integer(shape[1]), flag(shape[2])};
        seq.captions = {flag(text[0]), CaptionPlace(integer(text[1])), integer(text[2]), flag(text[3]),
                        flag(text[4])};
    }
    const auto items = list(obj["clips"]);
    require(items.size() <= maxClips);
    for (auto item : items)
        seq.clips.push_back(decodeClip(item.toObject(), library));
    if (obj.contains("canvasAnchor")) {
        seq.canvasAnchor = obj["canvasAnchor"].toString().toStdString();
        require(!seq.canvasAnchor.empty() && seq.canvasSource() == seq.canvasAnchor);
    }
    if (obj.contains("retainedClock")) {
        require(seq.clips.empty());
        seq.retainedClock = flag(obj["retainedClock"]);
    } else if (seq.clips.empty() && seq.rate != Rate())
        seq.retainedClock = true; // Older empty cuts with a non-default timebase.
    decodeTracks(obj["video"], seq.video, seq.trackCount(Lane::Video), previousVideo);
    decodeTracks(obj["audio"], seq.audio, seq.trackCount(Lane::Audio), previousAudio);
    const auto markers = list(obj["markers"]);
    require(markers.size() <= maxClips);
    for (auto marker : markers) {
        if (marker.isArray()) {
            const auto entry = list(marker, 3);
            require(entry[1].isString() && entry[1].toString().size() <= 320);
            const int frame = integer(entry[0]);
            seq.markers.push_back(frame);
            seq.markerNotes.emplace(frame,
                                    MarkerNote{entry[1].toString().toStdString(), integer(entry[2])});
        } else
            seq.markers.push_back(integer(marker));
    }
}
} // namespace
void writeGraph(const Database& db, int64_t state, const Sequence& sequence) {
    Statement row(db, "INSERT INTO graphs VALUES(?,?)");
    row.bind(1, state);
    row.bind(2, serialize(sequence));
    row.run();
}
bool readGraph(const Database& db, int64_t state, Sequence& seq, const Library& files) {
    Statement get(db, "SELECT data FROM graphs WHERE state=?");
    get.bind(1, state);
    if (!get.row())
        return false;
    deserialize(get.text(0), seq, files);
    return true;
}
} // namespace aureon::sql
