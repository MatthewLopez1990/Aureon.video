#pragma once
#include <QImage>
#include <QJsonObject>
#include <QStringList>

namespace aureon::creative {
// The only instructions accepted from a writer. A picture is a one-based index into the
// approved images on this job (0 for no image). All timing is relative to the take.
struct MotionBeat {
    QString scene, accent, sky;
    QString headline = {}, detail = {};
    QString layout = "center", curve = "smooth", join = "dissolve";
    int weight = 2, energy = 100, picture = 0;
    bool operator==(const MotionBeat&) const = default;
};
using MotionRecipe = QList<MotionBeat>;
MotionRecipe directMotion(const QString& brief, int pictures = 0);
QJsonObject motionSchema(int pictures = 0);
QString motionInstruction();
QByteArray motionJson(const MotionRecipe& recipe);
MotionRecipe readMotion(const QByteArray& data, int pictures = 0);
QList<int> motionBoundaries(const MotionRecipe& recipe, int frames);
QImage motionFrame(const MotionRecipe& recipe, const QList<QImage>& pictures, int frame, int frames,
                   int seed, QSize size);
} // namespace aureon::creative
