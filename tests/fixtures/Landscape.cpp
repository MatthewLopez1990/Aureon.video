// Golden Hour uses separate sky and balloon layers. Keep the lower timing strip exact.
#include "Landscape.hpp"
#include "creative/SampleArt.hpp"
#include <QPainter>
#include <cmath>

namespace {
using Ink = QColor;
void slate(QPainter& p, int frame) {
    QLinearGradient vignette(0, 555, 0, 720);
    vignette.setColorAt(0, Ink(5, 12, 22, 0));
    vignette.setColorAt(1, Ink(5, 12, 22, 212));
    p.fillRect(0, 555, 1280, 165, vignette);
    p.setPen(Qt::NoPen);
    int x = 50;
    for (Ink color : {Ink(235, 166, 74), Ink(58, 165, 161), Ink(196, 96, 83)}) {
        p.fillRect(x, 666, 16, 16, color);
        x += 20;
    }
    for (int bit = 0; bit < 8; ++bit)
        p.fillRect(1076 + bit * 20, 666, 16, 16, frame & (128 >> bit) ? Ink("#ffefcc") : Ink("#222b37"));
    QFont mono("Menlo");
    mono.setPixelSize(19);
    mono.setWeight(QFont::DemiBold);
    mono.setLetterSpacing(QFont::AbsoluteSpacing, 2);
    p.setFont(mono);
    p.setPen(Ink("#fff2d9"));
    p.drawText(125, 681, QString("FRAME  %1").arg(frame, 3, 10, QChar('0')));
    p.fillRect(50, 694, int(1186. * (frame + 1) / 240), 2, Ink(255, 212, 136, 195));
    if (frame % 24 < 2)
        p.fillRect(1052, 666, 5, 16, Ink("#ffcc72"));
}
} // namespace

QImage landscape(int frame, bool withMarkers) {
    const double t = frame / 239.;
    using namespace aureon::creative::sample;
    // The picker uses the whole desktop. Sample the original plates separately
    // for that still, keeping the movie and its timing marks at 1280 by 720.
    const QSize output = withMarkers ? QSize(1280, 720) : QSize(1600, 900);
    auto image = camera("golden-valley", 1.064 - .06 * t, {.97, .6}, output);
    const auto balloon = plate("golden-balloon");
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    p.scale(output.width() / 1280., output.height() / 720.);
    // Travel with the prevailing wind as a nearer balloon rises above the far shoreline.
    const double height = 317 + 52 * t;
    const double width = height * balloon.width() / balloon.height();
    p.translate(276 + 231 * t, 338 - 107 * t + 5 * std::sin(5 * t));
    p.rotate(.9 * std::sin(t * 6.28));
    p.drawImage(QRectF(-width * .5, -height * .6, width, height), balloon);
    p.resetTransform();
    if (withMarkers)
        slate(p, frame);
    p.end();
    return image;
}
