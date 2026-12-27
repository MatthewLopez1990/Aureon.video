#pragma once
#include "Engine.hpp"
#include <QImage>
#include <QList>

namespace aureon::media {
// Representative frames spread evenly over a finished movie, in order. Black moments are left out
// when anything brighter exists.
QList<QImage> movieStills(const QString& movie, const Info& info, int count, const Work& work);
} // namespace aureon::media
