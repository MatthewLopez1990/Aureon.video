// Use the mark from the original transparent lockup without changing the design kit.
#include <QDir>
#include <QPainter>

int main(int argc, char** argv) {
    if (argc != 3)
        return 1;
    const QImage logo(QString::fromLocal8Bit(argv[1]));
    const QDir folder(QString::fromLocal8Bit(argv[2]));
    if (logo.size() != QSize(2172, 724) || !QDir().mkpath(folder.path()))
        return 1;
    QImage tile(1024, 1024, QImage::Format_ARGB32_Premultiplied);
    tile.fill(Qt::transparent);
    QPainter painter(&tile);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QLinearGradient shade(0, 100, 0, 924);
    shade.setColorAt(0, QColor("#282b31"));
    shade.setColorAt(1, QColor("#090a0c"));
    painter.setPen(QPen(QColor("#34373c"), 3));
    painter.setBrush(shade);
    painter.drawRoundedRect(QRectF(99, 99, 826, 826), 186, 186);
    painter.drawImage(QRectF(184, 224, 656, 558), logo, QRectF(53, 144, 494, 420));
    painter.end();
    for (int base : {16, 32, 128, 256, 512}) {
        for (int scale : {1, 2}) {
            auto side = base * scale;
            const auto file = QString("icon_%1x%1%2.png").arg(base).arg(scale == 2 ? "@2x" : "");
            if (!tile.scaled(side, side, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                     .save(folder.filePath(file)))
                return 1;
        }
    }
    return 0;
}
