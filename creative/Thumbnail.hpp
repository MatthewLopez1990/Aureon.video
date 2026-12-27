#pragma once
#include <QImage>
#include <QString>

// A picture for the finished film's page: what to ask an image model for, and the file to upload.
namespace aureon::creative {
inline constexpr QSize thumbnailSize{1280, 720};
inline constexpr int thumbnailLimit = 2 * 1024 * 1024; // The largest file YouTube accepts.

struct ThumbnailIdea {
    QString film, direction, look;
    QString side;       // Where the headline goes: "left", "right", or empty without one.
    bool guided = false; // A frame from the film is attached.
};
QString thumbnailPrompt(const ThumbnailIdea& idea, int variation = 0, int of = 1);
// Fills 16:9. The headline is drawn here, so it is always spelled as typed.
QImage composeThumbnail(const QImage& picture, const QString& headline, const QString& side);
// The best quality JPEG that fits the limit.
QByteArray thumbnailFile(const QImage& picture);
} // namespace aureon::creative
