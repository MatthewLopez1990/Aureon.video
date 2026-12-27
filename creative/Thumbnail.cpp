#include "Thumbnail.hpp"
#include "media/Codec.hpp"
#include <QBuffer>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>

namespace aureon::creative {
using media::ensure;
QString thumbnailPrompt(const ThumbnailIdea& idea, int variation, int of) {
    const auto direction = idea.direction.simplified();
    ensure(direction.size() <= 2500, "Keep the thumbnail description under 2,500 characters.");
    ensure(!direction.isEmpty() || idea.guided, "Describe the thumbnail or start from a frame.");
    QStringList parts{"A YouTube thumbnail, widescreen 16:9, for the film “" +
                      idea.film.simplified().left(120) + "”."};
    if (!direction.isEmpty())
        parts << direction + (direction.back().isPunct() ? "" : ".");
    if (idea.guided)
        parts << "Start from the attached film frame. Keep the same characters, place and look, and "
                 "recompose it as a thumbnail.";
    if (!idea.look.isEmpty())
        parts << idea.look;
    parts << "One clear subject, large in the frame. Strong contrast. Easy to read at a small size.";
    if (!idea.side.isEmpty())
        parts << "Place the subject on the " + QString(idea.side == "left" ? "right" : "left") +
                     " and leave the " + idea.side + " side calm and uncluttered for a headline.";
    if (of > 1)
        parts << QString("This is version %1 of %2. Choose a clearly different composition from the "
                         "other versions.")
                     .arg(variation + 1)
                     .arg(of);
    parts << "Do not draw any text, letters, logos, borders or watermarks.";
    return parts.join(" ");
}
namespace {
// Lines of the headline at this size, or nothing when it does not fit.
QStringList wrap(const QString& text, const QFont& font, QSizeF area) {
    const QFontMetricsF size(font);
    const int most = int(area.height() / size.height());
    QStringList lines;
    QString line;
    for (const auto& word : text.simplified().split(' ')) {
        if (size.horizontalAdvance(word) > area.width())
            return {};
        const auto longer = line.isEmpty() ? word : line + " " + word;
        if (size.horizontalAdvance(longer) <= area.width())
            line = longer;
        else {
            lines << line;
            line = word;
        }
    }
    lines << line;
    return lines.size() <= std::min(most, 4) ? lines : QStringList{};
}
void drawHeadline(QImage& canvas, const QString& headline, bool left) {
    const double margin = 56;
    const QRectF area(left ? margin : canvas.width() * .5, margin, canvas.width() * .5 - margin,
                      canvas.height() - 2 * margin - 40); // YouTube covers the lower right corner.
    QFont font;
    font.setWeight(QFont::Black);
    QStringList lines;
    int pixels = 148;
    for (; pixels >= 40 && lines.isEmpty(); pixels -= 4) {
        font.setPixelSize(pixels);
        lines = wrap(headline, font, area.size());
    }
    ensure(!lines.isEmpty(), "Use a shorter headline.");
    QPainter p(&canvas);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    QLinearGradient shade(left ? 0 : canvas.width(), 0, left ? canvas.width() * .62 : canvas.width() * .38,
                          0);
    shade.setColorAt(0, QColor(4, 6, 10, 190));
    shade.setColorAt(1, Qt::transparent);
    p.fillRect(canvas.rect(), shade);
    const QFontMetricsF size(font);
    double y = area.top() + (area.height() - lines.size() * size.height()) / 2 + size.ascent();
    for (const auto& line : lines) {
        QPainterPath glyphs;
        glyphs.setFillRule(Qt::WindingFill); // Overlapping strokes in a letter stay solid.
        glyphs.addText(area.left(), y, font, line);
        p.strokePath(glyphs, QPen(QColor(4, 6, 10, 210), font.pixelSize() / 9., Qt::SolidLine,
                                  Qt::RoundCap, Qt::RoundJoin));
        p.fillPath(glyphs, Qt::white);
        y += size.height();
    }
}
} // namespace
QImage composeThumbnail(const QImage& picture, const QString& headline, const QString& side) {
    ensure(!picture.isNull(), "Choose a picture for the thumbnail.");
    QImage canvas(thumbnailSize, QImage::Format_RGB32);
    canvas.fill(Qt::black);
    {
        QPainter p(&canvas);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const auto place = [&](const QImage& image, Qt::AspectRatioMode mode) {
            QRectF at({}, QSizeF(image.size()).scaled(QSizeF(canvas.size()), mode));
            at.moveCenter(QRectF(canvas.rect()).center());
            p.drawImage(at, image);
        };
        // A tall film keeps its whole frame in front of a soft copy of itself.
        if (picture.width() < picture.height() * 1.2) {
            place(picture.scaled(32, 32, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                      .scaled(320, 320, Qt::KeepAspectRatio, Qt::SmoothTransformation),
                  Qt::KeepAspectRatioByExpanding);
            p.fillRect(canvas.rect(), QColor(4, 6, 10, 90));
            place(picture.scaled(canvas.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation),
                  Qt::KeepAspectRatio);
        } else
            place(picture.scaled(canvas.size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation),
                  Qt::KeepAspectRatioByExpanding);
    }
    if (!headline.simplified().isEmpty())
        drawHeadline(canvas, headline, side != "right");
    return canvas;
}
QByteArray thumbnailFile(const QImage& picture) {
    ensure(!picture.isNull(), "Choose a picture for the thumbnail.");
    for (int quality = 95; quality >= 40; quality -= 11) {
        QByteArray bytes;
        QBuffer out(&bytes);
        ensure(out.open(QIODevice::WriteOnly) && picture.save(&out, "JPEG", quality),
               "Could not prepare the thumbnail.");
        if (bytes.size() <= thumbnailLimit)
            return bytes;
    }
    throw std::runtime_error("This picture is too detailed for a 2 MB thumbnail.");
}
} // namespace aureon::creative
