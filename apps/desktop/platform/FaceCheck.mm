#include <QImage>
#include <QRectF>
#import <Vision/Vision.h>

namespace aureon::desktop {
QList<QRectF> faceBounds(const QImage& frame) {
    @autoreleasepool {
        QList<QRectF> faces;
        auto image = frame.convertToFormat(QImage::Format_ARGB32).toCGImage();
        if (!image)
            return {QRectF(0, 0, 1, 1)};
        auto* detect = [[[VNDetectFaceRectanglesRequest alloc] init] autorelease];
        auto* handler = [[[VNImageRequestHandler alloc] initWithCGImage:image options:@{}] autorelease];
        CGImageRelease(image);
        if (![handler performRequests:@[ detect ] error:nil])
            return {QRectF(0, 0, 1, 1)};
        for (VNFaceObservation* face in detect.results) {
            CGRect rect = face.boundingBox;
            faces.append(
                QRectF(rect.origin.x, 1 - CGRectGetMaxY(rect), rect.size.width, rect.size.height));
        }
        return faces;
    }
}
} // namespace aureon::desktop
