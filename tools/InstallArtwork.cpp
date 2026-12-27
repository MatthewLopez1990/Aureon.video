// Finder paints the two real file icons. The walkthrough overlays an illustrated drag
// on the same canvas so the recorded directions always match the mounted disk.
#include <QDir>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace {
const QColor ivory("#f7f3ea"), muted("#b3b7bf"), gold("#f4c86d");
const QPointF from(164, 202), to(516, 202);
constexpr int width = 680, height = 410;

void caption(QPainter& p, QPointF at, const QString& text, int size, QFont::Weight weight,
             QColor color) {
    QFont face;
    face.setPixelSize(size);
    face.setWeight(weight);
    p.setFont(face);
    p.setPen(color);
    p.drawText(QRectF(at.x() - 340, at.y() - 22, 680, 44), Qt::AlignCenter, text);
}

QPen stroke(QColor ink, double w) {
    return {ink, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin};
}

void trace(QPainter& p, QPolygonF line, QPen pen) {
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawPolyline(line);
}

void paintBase(QPainter& p, const QImage& brand) {
    p.fillRect(0, 0, width, height, QColor("#101116"));
    QRadialGradient glow(QPointF(340, -125), 480);
    glow.setColorAt(0, QColor("#54402a"));
    glow.setColorAt(.76, QColor("#121317"));
    glow.setColorAt(1, QColor("#101116"));
    p.fillRect(0, 0, width, height, glow);
    p.drawImage(QRectF(246, 12, 188, 62.67), brand);
    caption(p, {340, 96}, "Drag Aureon.video to Applications", 26, QFont::DemiBold, ivory);
    for (int x = 258; x < 402; x += 10) {
        p.setPen(stroke(QColor(247, 193, 94, 48 + x - 258), 3));
        p.drawPoint(QPoint(x, 202));
    }
    trace(p, {{399, 187}, {416, 202}, {399, 217}}, stroke(gold, 4));
    // A short timeline divides the draggable area from the instructions below.
    for (int i = -28; i <= 28; ++i) {
        const int x = 340 + 10 * i;
        p.setPen(QColor(194, 197, 209, (29 - std::abs(i)) * (i % 5 ? 2 : 4)));
        p.drawLine(x, 319, x, i % 5 ? 316 : 312);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(gold);
    p.drawPolygon(QPolygonF{{336, 308}, {344, 308}, {344, 313}, {340, 317}, {336, 313}});
    p.setPen(stroke(gold, 1));
    p.drawLine(340, 314, 340, 326);
    caption(p, {340, 352}, "Once the copy finishes, eject this disk.", 15, QFont::Medium, ivory);
    caption(p, {340, 376}, "Open Aureon.video from your Applications folder.", 14, QFont::Normal, muted);
}

void folder(QPainter& p, qreal highlight) {
    p.save();
    p.translate(to);
    p.scale(1 + .06 * highlight, 1 + .06 * highlight);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#4183e1"));
    p.drawRoundedRect(QRectF(-54, -42, 108, 84), 8, 8);
    p.drawRoundedRect(QRectF(-54, -49, 45, 18), 7, 7);
    p.fillRect(QRectF(-45, -38, 90, 22), ivory);
    QLinearGradient blue(0, -34, 0, 46);
    blue.setColorAt(0, QColor("#90dfff"));
    blue.setColorAt(1, QColor("#45a5ef"));
    p.setBrush(blue);
    p.setPen(stroke(QColor("#80cdfd"), 1.25));
    p.drawRoundedRect(QRectF(-56, -33, 112, 79), 8, 8);
    const auto mark = stroke(QColor("#307ac6"), 6);
    trace(p, {{-20, 26}, {4, -16}}, mark);
    trace(p, {{-4, -16}, {20, 26}}, mark);
    trace(p, {{-22, 15}, {22, 15}}, mark);
    p.restore();
}

double smooth(double t, double start, double end) {
    t = std::clamp((t - start) / (end - start), 0., 1.);
    return t * t * (3 - 2 * t);
}

void cursor(QPainter& p, QPointF at, bool holding) {
    p.save();
    p.translate(at);
    p.setPen(stroke(Qt::white, 2));
    p.setBrush(QColor("#141417"));
    p.drawPolygon(QPolygonF{{0, 0}, {0, 26}, {7, 20}, {12, 31}, {17, 29}, {12, 18}, {23, 18}});
    if (holding) {
        p.setBrush(QColor("#248c48"));
        p.drawEllipse(QPointF(23, 27), 9, 9);
        p.drawLine(19, 27, 27, 27);
        p.drawLine(23, 23, 23, 31);
    }
    p.restore();
}

void frame(QPainter& p, const QImage& tile, int n) {
    const auto progress = smooth(n, 18, 50);
    const auto lift = std::sin(progress * 3.14159265);
    const auto landing = smooth(n, 43, 51) - smooth(n, 52, 58);
    const auto done = smooth(n, 52, 57) - smooth(n, 68, 77);
    const auto center = from + (to - from) * progress - QPointF(0, 38 * lift);
    auto drawTile = [&](QPointF pos, double side, double alpha) {
        p.setOpacity(alpha);
        p.drawImage(QRectF(pos - QPointF(side / 2, side / 2), QSizeF(side, side)), tile);
        p.setOpacity(1);
    };
    folder(p, landing);
    caption(p, {from.x(), 280}, "Aureon.video", 14, QFont::Medium, ivory);
    caption(p, {to.x(), 280}, "Applications", 14, QFont::Medium, ivory);
    drawTile(from, 120, 1 - .7 * (smooth(n, 13, 21) - smooth(n, 52, 58)));
    if (n >= 14 && n < 56)
        drawTile(center, 120 - 21 * lift - 56 * smooth(n, 49, 56), .92 * (1 - smooth(n, 49, 56)));
    p.setOpacity(smooth(n, 1, 8) - smooth(n, 53, 63));
    cursor(p, center + QPointF(15, 16) + QPointF(31, 27) * (1 - smooth(n, 3, 14) + smooth(n, 52, 63)),
           n >= 15 && n < 52);
    p.setOpacity(done);
    p.setPen(stroke(ivory, 2));
    p.setBrush(QColor("#248c48"));
    p.drawEllipse(to + QPointF(43, 34), 16, 16);
    trace(p, {to + QPointF(35, 34), to + QPointF(41, 40), to + QPointF(51, 28)}, stroke(Qt::white, 3.5));
}

QImage backdrop(const QImage& brand, int scale) {
    QImage image(width * scale, height * scale, QImage::Format_RGB32);
    QPainter paint(&image);
    paint.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    paint.scale(scale, scale);
    paintBase(paint, brand);
    paint.end();
    return image;
}
} // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    if (argc != 4)
        return 1;
    const QImage brand(QString::fromLocal8Bit(argv[1])), tile(QString::fromLocal8Bit(argv[2]));
    const QDir dest(QString::fromLocal8Bit(argv[3]));
    if (brand.isNull() || tile.isNull() || !dest.mkpath("frames"))
        return 1;
    const QImage base = backdrop(brand, 2);
    if (!base.save(dest.filePath("background@2x.png")) ||
        !backdrop(brand, 1).save(dest.filePath("background.png")))
        return 1;
    for (int i = 0; i < 80; ++i) {
        QImage scene = base;
        QPainter p(&scene);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        p.scale(2, 2);
        frame(p, tile, i);
        p.end();
        const auto name = dest.filePath(QString("frames/%1.png").arg(i, 3, 10, QChar('0')));
        if (!scene.scaled(width, height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).save(name))
            return 1;
    }
    return 0;
}
