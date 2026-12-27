#include "Graphics.hpp"
#include "Codec.hpp"
#include "Scene.hpp"
#include "core/edit/Graphics.hpp"
#include <QBuffer>
#include <QFileInfo>
#include <QImageReader>
#include <QTextLayout>
#include <algorithm>

namespace aureon::media {
std::string readLogo(const QUrl& url) {
    const QFileInfo file(url.toLocalFile());
    ensure(url.isLocalFile() && file.isFile() && file.size() <= 16 * 1024 * 1024,
           "Choose a local PNG or JPEG up to 16 MB.");
    QImageReader reader(file.filePath());
    const auto size = reader.size();
    ensure((reader.format() == "png" || reader.format() == "jpeg") && size.isValid() &&
               size.width() <= 4096 && size.height() <= 4096,
           "Choose a PNG or JPEG up to 4096 × 4096.");
    reader.setAutoTransform(true);
    auto image = reader.read();
    if (image.width() > 320 || image.height() > 180)
        image = image.scaled(320, 180, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QBuffer out;
    out.open(QIODevice::WriteOnly);
    ensure(!image.isNull() && image.convertToFormat(QImage::Format_ARGB32).save(&out, "PNG") &&
               out.size() <= 256 * 1024,
           "Could not prepare this logo. Try a smaller PNG.");
    return out.data().toStdString();
}
namespace {
QImage logoImage(const std::string& bytes) {
    // Limit decoding even when the project came from another machine.
    thread_local std::string previous;
    thread_local QImage cached;
    if (previous != bytes) {
        QBuffer buffer;
        buffer.setData(QByteArray::fromStdString(bytes));
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer, "png");
        auto size = reader.size();
        ensure(size.isValid() && size.width() <= 320 && size.height() <= 180,
               "This clip has an invalid logo.");
        const auto image = reader.read();
        ensure(!image.isNull(), "This clip has an unreadable logo.");
        cached = image;
        previous = bytes;
    }
    return cached;
}
void drawTitle(QPainter& painter, QSize size, const Graphic& graphic) {
    const int w = size.width(), h = size.height();
    const auto title = QString::fromStdString(graphic.title);
    QFont font;
    font.setWeight(QFont::DemiBold);
    font.setPixelSize(
        std::max(1, int(std::min(h, w) * (graphic.centered ? .08 : .052) * graphic.size / 100.)));
    const int padding = std::max(1, w / 50);
    const int flags = int(Qt::AlignCenter) | Qt::TextWordWrap | Qt::TextWrapAnywhere;
    const QRect bounds(0, 0, w * 83 / 100, h / 2);
    QRect text;
    for (;;) {
        painter.setFont(font);
        text = painter.boundingRect(bounds, flags, title);
        if (text.height() <= bounds.height() || font.pixelSize() <= 1)
            break;
        font.setPixelSize(std::max(1, font.pixelSize() * 9 / 10));
    }
    QRect box(0, 0, text.width() + padding * 2, text.height() + h / 24);
    if (graphic.centered)
        box.moveCenter({w / 2, h / 2});
    else
        box.moveBottomLeft({w / 16, h * 9 / 10});
    const QColor accents[] = {QColor("#efc470"), QColor("#83e2cc"), QColor("#ff916e"),
                              QColor("#14161a")};
    const auto accent = accents[graphic.palette];
    painter.fillRect(box, graphic.palette == 3 ? QColor(249, 247, 241, 237) : QColor(8, 12, 18, 198));
    if (graphic.centered && graphic.palette)
        painter.fillRect(box.center().x() - box.width() / 6, box.bottom(), box.width() / 3,
                         std::max(2, h / 190), accent);
    if (!graphic.centered)
        painter.fillRect(box.left(), box.top(), std::max(2, w / 220), box.height(), accent);
    painter.setPen(graphic.palette == 3 ? QColor("#14161a") : QColor(Qt::white));
    painter.drawText(box, flags, title);
}
struct CaptionText {
    QString text;
    int start = 0, length = 0; // The word being spoken.
};
CaptionText captionText(const Cue& cue, int position) {
    CaptionText result;
    for (const auto& word : cue.words) {
        if (!result.text.isEmpty())
            result.text += ' ';
        const auto part = QString::fromStdString(word.text);
        if (word.frames.first <= position) {
            result.start = int(result.text.size());
            result.length = int(part.size());
        }
        result.text += part;
    }
    return result;
}
// Breaks a caption into centered lines and returns their combined height.
double arrange(QTextLayout& layout, double width) {
    double y = 0;
    layout.beginLayout();
    for (auto line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(width);
        line.setPosition({(width - line.naturalTextWidth()) / 2, y});
        y += line.height() * 1.08;
    }
    layout.endLayout();
    return y;
}
double widest(const QTextLayout& layout) {
    double width = 0;
    for (int i = 0; i < layout.lineCount(); ++i)
        width = std::max(width, layout.lineAt(i).naturalTextWidth());
    return width;
}
void drawOutline(QPainter& painter, const QTextLayout& layout, QPointF at, double radius) {
    painter.setPen(QColor(0, 0, 0, 190));
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            if (x || y)
                layout.draw(&painter, at + QPointF(x * radius, y * radius));
}
} // namespace
void drawCaption(QPainter& painter, QSize size, const Cue& cue, int position, const Captions& style) {
    const auto caption = captionText(cue, position);
    if (caption.text.isEmpty())
        return;
    const double w = size.width(), h = size.height();
    painter.save();
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    painter.setOpacity(1);
    painter.setRenderHint(QPainter::Antialiasing);
    QFont font;
    font.setWeight(QFont::DemiBold);
    font.setPixelSize(std::max(6, qRound(std::min(w, h) * .056 * style.size / 100)));
    QTextLayout layout(caption.text, font);
    QTextOption wrap;
    wrap.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(wrap);
    const double width = w * .84, height = arrange(layout, width);
    const double margin = h * .07;
    double top = h - margin - height;
    if (style.place == CaptionPlace::Top)
        top = margin;
    if (style.place == CaptionPlace::Center)
        top = (h - height) / 2;
    const QPointF at((w - width) / 2, top);
    if (style.boxed) {
        const double pad = font.pixelSize() * .42, wide = widest(layout);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(8, 10, 14, 186));
        painter.drawRoundedRect(
            QRectF((w - wide) / 2 - pad, top - pad * .5, wide + 2 * pad, height + pad), pad * .6,
            pad * .6);
    } else
        drawOutline(painter, layout, at, std::max(1., font.pixelSize() * .055));
    QList<QTextLayout::FormatRange> ranges;
    if (style.highlight && caption.length) {
        QTextCharFormat spoken;
        spoken.setForeground(QColor("#ffd166"));
        ranges.append({caption.start, caption.length, spoken});
    }
    painter.setPen(Qt::white);
    layout.draw(&painter, at, ranges);
    painter.restore();
}
namespace {
void drawScene(QPainter& painter, QSizeF size, const GraphicLayer& l, int position, double fps) {
    const auto clock = layerClock(l, position);
    painter.save();
    painter.translate(l.x * size.width(), l.y * size.height());
    painter.scale(l.width, l.width);
    painter.translate(-size.width() / 2, -size.height() / 2);
    paintScene(painter, size, *sceneOf(l.content), clock.at / fps, clock.length / fps);
    painter.restore();
}
} // namespace
void drawLayer(QPainter& painter, QSize size, const GraphicLayer& l, int position, double fps) {
    if (position < l.span.first || position >= l.span.end)
        return;
    if (l.kind == GraphicLayer::Scene)
        return drawScene(painter, size, l, position, fps);
    const auto [at, length] = layerClock(l, position);
    const int edge = std::min(l.edge, (length - 1) / 2);
    const double t =
        edge ? std::min(1., double(std::min(at, length - 1 - at)) / edge) : 1.;
    const double u = 1 - t, amount = 3 * u * u * t * l.easeIn + 3 * u * t * t * l.easeOut + t * t * t;
    QRectF box(0, 0, l.width * size.width(), l.height * size.height());
    box.moveCenter({l.x * size.width(), (l.y + (1 - amount) * l.travel) * size.height()});
    painter.save();
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    painter.setOpacity(amount);
    if (l.kind == 1)
        painter.fillRect(box, QColor::fromRgb(l.rgb));
    else if (l.kind == 2) {
        const auto logo = logoImage(l.content);
        QRectF fit({}, QSizeF(logo.size()).scaled(box.size(), Qt::KeepAspectRatio));
        fit.moveCenter(box.center());
        painter.drawImage(fit, logo);
    } else {
        auto font = painter.font();
        font.setWeight(QFont::DemiBold);
        const auto text = QString::fromStdString(l.content);
        const int flags = int(Qt::AlignCenter) | Qt::TextWordWrap | Qt::TextWrapAnywhere;
        int px = std::max(1, int(box.height() * .8));
        do {
            font.setPixelSize(px);
            painter.setFont(font);
            if (painter.boundingRect(box, flags, text).height() <= box.height())
                break;
            px = int(px * .9);
        } while (px > 0);
        painter.setPen(QColor::fromRgb(l.rgb));
        painter.drawText(box, flags, text);
    }
    painter.restore();
}
void drawGraphic(QPainter& painter, QSize size, const Graphic& graphic, int offset, int length) {
    painter.save();
    if (graphic.animation && length >= 3) {
        const int edge = std::min(graphic.edge, (length - 1) / 2);
        const double t = std::clamp(double(std::min(offset, length - 1 - offset)) / edge, 0., 1.);
        const double ease = t * t * (3 - 2 * t);
        painter.setOpacity(painter.opacity() * ease);
        if (graphic.animation == 2)
            painter.translate(0, (1 - ease) * size.height() * .09);
        if (graphic.animation == 3)
            painter.translate((ease - 1) * size.width() * .14, 0);
        if (graphic.animation == 4) {
            const double zoom = .8 + .2 * ease;
            painter.translate(size.width() * (1 - zoom) / 2, size.height() * (1 - zoom) / 2);
            painter.scale(zoom, zoom);
        }
    }
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    if (!graphic.logoPng.empty()) {
        auto image = logoImage(graphic.logoPng);
        auto fit = image.size().scaled(size.width() / 6, size.height() / 8, Qt::KeepAspectRatio);
        painter.drawImage(QRect(QPoint(size.width() * 95 / 100 - fit.width(), size.height() / 20), fit),
                          image);
    }
    if (!graphic.title.empty())
        drawTitle(painter, size, graphic);
    painter.restore();
}
} // namespace aureon::media
