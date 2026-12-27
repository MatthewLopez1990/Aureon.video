#include "creative/Artwork.hpp"
#include "creative/LocalMedia.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QSaveFile>
#include <QTemporaryDir>

using namespace aureon;
using namespace aureon::creative;
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    if (!temp.isValid() || !QDir().mkpath(EXAMPLE_DIR))
        return 1;
    try {
        for (auto scene : {Scene::Wide, Scene::Follow, Scene::Strike}) {
            const int index = int(scene);
            auto name = QStringList{"Wide", "Follow", "Strike"}[index];
            const int frames = std::array{96, 144, 72}[index];
            writeMotion(temp.filePath(name + ".mov"), frames, Rate(),
                        [scene](int i) { return deck(scene, i / 24.); });
            if (!deck(scene, scene == Scene::Strike ? 1. : 2.)
                     .save(temp.filePath(name + ".jpg"), "JPG", 94))
                return 1;
        }
        writeSound(temp.filePath("Wind.wav"), "Wind", 576000, 14);
        writeSound(temp.filePath("Footsteps.wav"), "Footsteps", 288000, 15);
        writeSound(temp.filePath("Impact.wav"), "Impact", 96000, 16);
        for (const auto& path : QDir(temp.path()).entryList(QDir::Files)) {
            QFile source(temp.filePath(path));
            QSaveFile out(QDir(EXAMPLE_DIR).filePath(path));
            if (!source.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly) ||
                out.write(source.readAll()) != source.size() || !out.commit())
                return 1;
        }
        return 0;
    } catch (const std::exception& e) {
        qCritical("%s", e.what());
        return 1;
    }
}
