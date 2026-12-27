#include "Example.hpp"
#include <QDir>

namespace aureon::creative {
ProjectView insertExample(Project& project, const media::Engine& engine, const QString& root,
                          const media::Work& work) {
    struct PartSpec {
        const char* id;
        const char* name;
        int at;
        int in;
        int length;
        int lane;
    };
    const PartSpec scene[] = {
        {"wide", "Wide", 0, 0, 96, -1},       {"follow", "Follow", 96, 12, 120, -1},
        {"strike", "Strike", 216, 0, 72, -1}, {"steps", "Footsteps", 84, 0, 144, 0},
        {"hit", "Impact", 240, 0, 48, 0},     {"wind", "Wind", 0, 0, 288, 1}};
    auto view = project.read();
    if (!view.sequence.clips.empty())
        throw std::runtime_error("Open the example as a new project.");
    auto group = view.command(Edits{});
    auto& edits = std::get<Edits>(group.operation);
    int count = 0;
    for (auto spec : scene) {
        const bool sound = spec.lane >= 0;
        const QString name = QString::fromLatin1(spec.name);
        const auto path = QDir(root).filePath(name + (sound ? ".wav" : ".mov"));
        auto asset =
            engine.ingest(project.folder(), path, Origin::Sample, {}, media::Work{work.cancelled, {}});
        auto clip = clipFrom(spec.id, asset.file.source, {spec.in, spec.in + spec.length}, spec.at,
                             sound ? -1 : 0, spec.lane);
        clip.label = name.toStdString();
        edits.emplace_back(Place{std::move(clip)});
        group.incoming.push_back(std::move(asset.file));
        if (work.progress)
            work.progress(++count * 12);
    }
    edits.emplace_back(Marker{240, true});
    work.check();
    return project.dispatch(group);
}
} // namespace aureon::creative
