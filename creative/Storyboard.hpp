#pragma once
#include <QImage>
#include <QString>

namespace aureon::creative {
QImage titleBackground(const QString& identity, int seed, double progress, QSize size = {1280, 720});
QImage winterScene(int angle, double progress);
} // namespace aureon::creative
