#include "Assembly.hpp"
#include "LocalMedia.hpp"
#include "LocalProvider.hpp"
#include "Storyboard.hpp"
#include "media/Codec.hpp"
#include <QRegularExpression>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
namespace aureon::creative {
namespace {
using media::ensure;
int frameCount(double seconds, Rate rate) {
    return std::max(1, int(std::round(seconds * rate.fps())));
}
Beat planShot(const ProjectView& view, const Book& book, const Shot& card, Rate rate) {
    const auto& task = card.current();
    const int desired = frameCount(task.seconds, rate);
    Beat beat{card.id, task.title, card.choice, card.number(), 0, desired, false, false};
    if (card.choice.isEmpty())
        return beat;
    const auto it = view.library.find(card.choice.toStdString());
    ensure(it != view.library.end(), "Keep a take in the bin first.");
    const auto& src = it->second.source;
    ensure(!src.audioOnly, "A sound cannot replace a picture.");
    const auto& chosen = book.take(card.choice);
    beat.earlier = chosen.shot != card.id || chosen.revision != card.number() || book.outdated(card);
    // A take that was trimmed or retimed on the shot board runs exactly as long as it was made there.
    if (chosen.shape.timed()) {
        const auto range = shapedClip("beat", src, chosen.shape, rate).picture->range;
        beat.first = range.first;
        beat.frames = range.size();
        return beat;
    }
    const auto available = src.available(rate);
    beat.frames = std::min(available, desired);
    beat.shortened = beat.frames < desired;
    for (const auto& clip : view.sequence.clips)
        if (clip.picture && clip.source.id == src.id &&
            clip.picture->range.first + beat.frames <= available) {
            beat.first = clip.picture->range.first;
            break;
        }
    return beat;
}
bool winterSample(const Book& book, const Assembly& plan) {
    if (plan.shots.size() != 3)
        return false;
    QString text;
    for (const auto& item : plan.shots) {
        const auto& shot = book.shot(item.shot);
        if (!item.take.isEmpty() || !shot.current().references.isEmpty())
            return false;
        text += shot.current().prompt + " ";
    }
    const auto words = text.toLower().split(QRegularExpression("[^a-z]+"), Qt::SkipEmptyParts);
    return words.contains("fox") && (words.contains("snow") || words.contains("winter") ||
                                     words.contains("snowy") || words.contains("snowflakes"));
}
MediaFile caption(Project& project, const Shot& card, int winterAngle, const QString& aspectRatio,
                  const media::Engine& engine, const media::Work& work) {
    QTemporaryDir stage;
    ensure(stage.isValid(), "Cannot prepare the storyboard folder.");
    const auto path = stage.filePath("preview.mov");
    if (winterAngle >= 0) {
        const int count = card.current().seconds * 24;
        writeMotion(
            path, count, Rate(),
            [=](int frame) { return winterScene(winterAngle, double(frame) / (count - 1)); }, work);
    } else
        renderTitle(project.folder(), card, path, work, aspectRatio);
    auto asset = engine.ingest(project.folder(), path, Origin::Sample, {}, work);
    asset.file.name =
        (card.current().title + (winterAngle >= 0 ? " • First Snow.mov" : " • Preview.mov"))
            .toStdString();
    return asset.file;
}
} // namespace
Assembly planAssembly(const ProjectView& view, const Book& book) {
    const auto& seq = view.sequence;
    Assembly plan{seq.id, seq.revision, book.versionStamp, seq.rate, {}};
    for (const auto& c : seq.clips) {
        if (c.picture)
            ensure(!seq.video[c.picture->lane].locked,
                   "A picture track is locked. Unlock it to make an alternate cut.");
        if (c.sound)
            ensure(!seq.audio[c.sound->lane].locked,
                   "A sound track is locked. Unlock it to make an alternate cut.");
    }
    for (const auto& card : book.shots)
        if (!card.archived) {
            if (plan.shots.empty() && !card.choice.isEmpty())
                plan.rate = seq.rateFor(view.library.at(card.choice.toStdString()).source);
            auto beat = planShot(view, book, card, plan.rate);
            plan.shots.append(beat);
            plan.length += beat.frames;
            ensure(plan.rate.sampleAt(plan.length) <= Sample(maxProgramSeconds) * sampleRate,
                   "This assembly exceeds the 36-minute timeline.");
        }
    ensure(!plan.shots.empty(), "Add a shot to the board first.");
    plan.winterAvailable = winterSample(book, plan);
    return plan;
}
Command buildAssembly(Project& project, const Assembly& plan, const media::Engine& engine,
                      const media::Work& work) {
    const auto view = project.read();
    validateBase(view.sequence, plan.sequence, plan.base);
    const auto book = Book::open(project);
    ensure(book.versionStamp == plan.book, "The shot list changed. Review the order again.");
    ensure(!plan.illustrateWinter || winterSample(book, plan),
           "The sample requires three unfilled shots without references.");
    Edits changes;
    std::vector<MediaFile> incoming;
    int at = 0;
    int index = 0;
    for (const auto& beat : plan.shots) {
        work.check();
        const auto& shot = book.shot(beat.shot);
        ensure(!shot.archived && shot.number() == beat.revision && shot.choice == beat.take,
               "This shot changed. Refresh the preview.");
        auto part = media::Work{work.cancelled, [&](int value) {
                                    if (work.progress)
                                        work.progress((index * 100 + value) / int(plan.shots.size()));
                                }};
        MediaFile file = beat.take.isEmpty()
                             ? caption(project, shot, plan.illustrateWinter ? index : -1,
                                       book.aspectRatio, engine, part)
                             : view.library.at(beat.take.toStdString());
        if (beat.take.isEmpty())
            incoming.push_back(file);
        else
            media::verifySource(file, engine.sourcePath(project.folder(), file), work);
        auto c = shapedClip(newId(), file.source, beat.take.isEmpty() ? Shape{} : book.take(beat.take).shape,
                            plan.rate, at);
        for (auto* part : {&c.picture, &c.sound})
            if (*part)
                (*part)->range = {beat.first, beat.first + beat.frames};
        c.label = beat.name.toStdString();
        changes.emplace_back(Place{std::move(c)});
        at += beat.frames;
        ++index;
    }
    work.check();
    auto name = "Storyboard " + std::to_string(view.sequences.size());
    return {plan.sequence, plan.base, Draft{newId(), name, std::move(changes), true},
            std::move(incoming)};
}
} // namespace aureon::creative
