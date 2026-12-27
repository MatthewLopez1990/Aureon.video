#include "Stills.hpp"
#include "Codec.hpp"
#include "Filters.hpp"
#include <QTemporaryDir>
#include <algorithm>

namespace aureon::media {
namespace {
double brightness(const QImage& picture) {
    const auto dot = picture.scaled(16, 9, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    double total = 0;
    for (int y = 0; y < dot.height(); ++y)
        for (int x = 0; x < dot.width(); ++x)
            total += qGray(dot.pixel(x, y));
    return total / (dot.width() * dot.height());
}
} // namespace
QList<QImage> movieStills(const QString& movie, const Info& info, int count, const Work& work) {
    ensure(!info.audioOnly && info.frames > 0, "Choose a movie with a picture.");
    count = std::clamp(count, 1, 12);
    QTemporaryDir folder;
    ensure(folder.isValid(), "Cannot prepare frames from this movie.");
    const double seconds = info.frames / info.rate.fps();
    const double window = std::min(1., seconds / count);
    QStringList inputs, outputs;
    for (int i = 0; i < count; ++i) {
        const double start = std::max(0., seconds * (i + .5) / count - window / 2);
        inputs << "-ss" << QString::number(start, 'f', 3) << "-t" << QString::number(window, 'f', 3)
               << "-i" << movie;
        // The filter picks the most typical frame of each window, so a flash or blur rarely wins.
        outputs << "-map" << QString("%1:v:0").arg(i) << "-vf"
                << "thumbnail=n=24,scale=w='min(1920,iw)':h=-2:in_color_matrix=bt709" << "-frames:v"
                << "1" << folder.filePath(QString("%1.png").arg(i));
    }
    runFfmpeg(inputs + outputs, work, "Could not read frames from this movie.");
    QList<QImage> stills, dark;
    for (int i = 0; i < count; ++i) {
        const QImage picture(folder.filePath(QString("%1.png").arg(i)));
        if (!picture.isNull())
            (brightness(picture) < 12 ? dark : stills) << picture;
    }
    return stills.isEmpty() ? dark : stills;
}
} // namespace aureon::media
