#pragma once
#include <QImage>
namespace aureon::creative {
enum class Scene { Wide, Follow, Strike };
QImage deck(Scene scene, double seconds, int variation = 0);
QImage study(const QString& type, const QString& view, const QString& name, int version);
} // namespace aureon::creative
