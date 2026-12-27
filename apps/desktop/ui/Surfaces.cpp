#include "Surfaces.hpp"
#include "media/Scene.hpp"
#include <QPainter>
#include <QPainterPath>
#include <QSvgRenderer>
#include <algorithm>
#include <cmath>

namespace {
void draw(QPainter* p, const QImage& image, const QRectF& bounds, bool fill) {
    if (image.isNull() || bounds.isEmpty())
        return;
    auto size = QSizeF(image.size());
    size.scale(bounds.size(), fill ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio);
    auto target = QRectF({}, size);
    target.moveCenter(bounds.center());
    p->save();
    p->setClipRect(bounds, Qt::IntersectClip);
    p->drawImage(target, image);
    p->restore();
}
} // namespace

GlyphStroke::GlyphStroke() {
    connect(this, &GlyphStroke::styleChanged, this, [this] { update(); });
}
void GlyphStroke::paint(QPainter* painter) {
    if (pathData.isEmpty() || !stroke.isValid() || boundingRect().isEmpty())
        return;
    static const auto shape = QStringLiteral(
        "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 24 24\" width=\"24\" height=\"24\">"
        "<path stroke=\"%1\" fill=\"%2\" stroke-width=\"1.8\" stroke-linecap=\"round\" "
        "stroke-linejoin=\"round\" d=\"%3\"/></svg>");
    const auto color = stroke.name();
    QSvgRenderer icon(
        shape.arg(color, filled ? color : QStringLiteral("none"), pathData.toHtmlEscaped()).toUtf8());
    painter->save();
    painter->setOpacity(stroke.alphaF());
    icon.render(painter, boundingRect());
    painter->restore();
}

Picture::Picture() {
    connect(this, &Picture::styleChanged, this, [this] { update(); });
}
void Picture::setFrame(const QImage& frame) {
    if (still.cacheKey() == frame.cacheKey())
        return;
    still = frame;
    emit frameChanged();
    update();
}
void Picture::paint(QPainter* painter) {
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    if (radius) {
        QPainterPath path;
        path.addRoundedRect(boundingRect(), radius, radius);
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setClipPath(path);
    }
    draw(painter, still, boundingRect(), crop);
}

SceneView::SceneView() {
    connect(this, &SceneView::sceneChanged, this, [this] { update(); });
}
void SceneView::paint(QPainter* painter) {
    if (scene.isEmpty() || length <= 0)
        return;
    try {
        auto shown = *aureon::media::sceneOf(scene.toStdString());
        if (!palette.isEmpty())
            shown.palette = palette;
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setClipRect(boundingRect());
        aureon::media::paintScene(*painter, size(), shown, seconds, length);
    } catch (const std::exception&) {
        // A graphic that cannot be read shows nothing.
    }
}

Strip::Strip() {
    connect(this, &Strip::stripChanged, this, [this] { update(); });
}
void Strip::setStudio(aureon::desktop::Studio* studio) {
    if (editor == studio)
        return;
    if (editor)
        disconnect(editor, nullptr, this, nullptr);
    editor = studio;
    if (editor)
        connect(editor, &aureon::desktop::Studio::timelineChanged, this, &Strip::refresh);
    refresh();
}
void Strip::refresh() {
    auto next = editor ? editor->preview(sourceId) : nullptr;
    if (next == media)
        return;
    media = std::move(next);
    emit stripChanged();
}
double Strip::proportion(double x) const {
    const double frame = first + qBound(0., (x + scroll) / fullWidth, 1.) * (end - first);
    return frame / (available > 0 ? available : media->frameCount());
}
void Strip::drawFilm(QPainter* p) {
    const auto& images = media->thumbnails;
    if (images.empty())
        return;
    const auto tile = qMax(42., std::round(height() * 16. / 9.));
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    for (double x = -std::fmod(scroll, tile); x < width(); x += tile) {
        const auto index =
            qBound(0, int(proportion(x + tile * .5) * images.size()), int(images.size()) - 1);
        draw(p, images[index], {x, 0., tile - 1, height()}, true);
    }
}
void Strip::setVolumeKeys(const QVariantList& keys) {
    if (rawVolumeKeys == keys)
        return;
    rawVolumeKeys = keys;
    parsedKeys.clear();
    parsedKeys.reserve(keys.size());
    for (const auto& entry : keys) {
        const auto m = entry.toMap();
        parsedKeys.emplace_back(m["frame"].toDouble(),
                                std::max(0.0, m.contains("gain") ? m["gain"].toDouble() : 1.0));
    }
    std::ranges::sort(parsedKeys, {}, &std::pair<double, double>::first);
    emit stripChanged();
}
double Strip::effectiveGain(double localFrame, double clipFrames, double baseGain,
                            const std::vector<std::pair<double, double>>& keys, int fadeIn, int fadeOut,
                            int crossfadeIn, int crossfadeOut) {
    double g = std::max(0.0, baseGain);
    if (!keys.empty()) {
        if (localFrame <= keys.front().first) {
            g = keys.front().second;
        } else if (localFrame >= keys.back().first) {
            g = keys.back().second;
        } else {
            for (size_t i = 1; i < keys.size(); ++i) {
                if (localFrame <= keys[i].first) {
                    const auto& a = keys[i - 1];
                    const auto& b = keys[i];
                    const double span = b.first - a.first;
                    g = span > 0.0 ? a.second + (b.second - a.second) * (localFrame - a.first) / span
                                   : b.second;
                    break;
                }
            }
        }
    }
    double ramp = 1.0;
    if (fadeIn > 0)
        ramp = std::min(ramp, std::clamp(localFrame / double(fadeIn), 0.0, 1.0));
    if (fadeOut > 0)
        ramp = std::min(ramp, std::clamp((clipFrames - localFrame) / double(fadeOut), 0.0, 1.0));
    if (crossfadeIn > 0)
        ramp = std::min(ramp, std::clamp(localFrame / double(crossfadeIn), 0.0, 1.0));
    if (crossfadeOut > 0)
        ramp = std::min(ramp, std::clamp((clipFrames - localFrame) / double(crossfadeOut), 0.0, 1.0));
    return std::max(0.0, g * ramp);
}
void Strip::drawWave(QPainter* p) {
    const auto& peaks = media->peaks;
    if (peaks.empty())
        return;
    const double center = height() * .5;
    const double clipLen = double(end - first);
    auto baseline = waveColor;
    baseline.setAlpha(112);
    const QColor overload("#FF947E");
    p->fillRect(QRectF(0, center, width(), 1), baseline);
    for (int x = 0; x < width(); x += 2) {
        const double localFrame = qBound(0., (x + scroll) / fullWidth, 1.) * clipLen;
        const double g = effectiveGain(localFrame, clipLen, double(gain), parsedKeys, fadeIn, fadeOut,
                                       crossfadeIn, crossfadeOut);
        if (g <= 0.001)
            continue;
        const int from = qBound(0, int(proportion(x) * peaks.size()), int(peaks.size()) - 1);
        const int to =
            qBound(from + 1, int(std::ceil(proportion(x + 2) * peaks.size())), int(peaks.size()));
        const float peak = *std::max_element(peaks.begin() + from, peaks.begin() + to);
        const double rawH = std::sqrt(double(peak)) * center * 1.12 * g;
        if (rawH < 0.35)
            continue;
        const double h = qBound(.6, rawH, center);
        const bool hot = double(peak) * g > 1.0;
        p->fillRect(QRectF(x, center - h, 1.55, h * 2), hot ? overload : waveColor);
    }
}
void Strip::paint(QPainter* p) {
    if (!media || fullWidth <= 0 || end <= first)
        return;
    if (waveform)
        drawWave(p);
    else
        drawFilm(p);
}

CutOverview::CutOverview() {
    connect(this, &CutOverview::geometryUpdated, this, [this] { update(); });
    connect(this, &CutOverview::rangesChanged, this, [this] {
        ranges.clear();
        ranges.reserve(parts.size());
        for (const auto& item : parts) {
            auto value = item.toMap();
            const auto row =
                (value["audio"].toBool() ? "A" : "V") + QString::number(value["lane"].toInt());
            ranges.push_back({value["id"].toString(), row, value["at"].toInt(),
                              value["end"].toInt() - value["first"].toInt()});
        }
        update();
    });
}
QRectF CutOverview::bounds(const Range& part, const QVariantMap& row) const {
    return {offset + part.at * frameWidth, row["top"].toReal() - rowsTop, part.frames * frameWidth,
            row["height"].toReal() - 5};
}
QString CutOverview::clipAt(qreal x, qreal y) const {
    for (const auto& part : ranges) {
        const auto rect = bounds(part, rows.value(part.row).toMap());
        if (rect.left() <= x && rect.right() > x && rect.top() <= y && rect.bottom() > y)
            return part.id;
    }
    return {};
}
void CutOverview::paint(QPainter* p) {
    std::vector<QRectF> selected;
    for (const auto& part : ranges) {
        const auto row = rows.value(part.row).toMap();
        QRectF r = bounds(part, row);
        if (!r.intersects(boundingRect()))
            continue;
        if (selectedClips.isEmpty() ? part.id == selectedClip : selectedClips.contains(part.id))
            selected.push_back(r);
        const auto gap = r.width() >= 3 ? 1. : 0.;
        r.setWidth(std::max(1., r.width() - gap));
        p->fillRect(r, row.value("fill").value<QColor>());
        p->fillRect(QRectF(r.left(), r.top(), r.width(), 3), row.value("edge").value<QColor>());
    }
    for (auto& r : selected) {
        r.setWidth(std::max(3., r.width()));
        p->setPen(QPen(highlight, 2));
        p->drawRect(r.adjusted(1, 1, -1, -1));
    }
}
