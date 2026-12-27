#pragma once
#include "Engine.hpp"
#include <QJsonObject>
#include <QStringList>

namespace aureon::media {
void ensure(bool success, const QString& explanation);
QString encoder();
QString prober();
void checkSpace(const QString& folder, qint64 needed);
QStringList inputArgs(const QString& path);
QJsonObject probe(const QString& path, bool decode, const Work&);
// Uneven footage is resampled, so a project keeps the rate it first chose for a file.
Info parseInfo(const QJsonObject&, const MediaFile* known = nullptr);
QStringList videoArgs(const Info&, Span, bool proxy);
QStringList audioArgs(const Info&, Sample start, Sample end);
void transcode(const QString& path, QStringList outputs, Sample length, const Work& work,
               double seek = 0);

std::string hashFile(const QString& path, const Work& work);
void verifySource(const MediaFile&, const QString& path, const Work&);
PreviewPtr preparePreview(const QString& cache, qint64 budget, const QString& path, const Info&,
                          const MediaFile&, const Work&);
void publish(const QString& staged, const QString& destination);
} // namespace aureon::media
