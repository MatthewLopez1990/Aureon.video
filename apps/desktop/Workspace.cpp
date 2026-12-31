#include "Workspace.hpp"
#include "creative/Example.hpp"
#include "creative/LocalProvider.hpp"
#include "media/Codec.hpp"
#include <QDir>
#include <QJsonDocument>
#include <QTemporaryDir>

namespace aureon::desktop {
namespace {
QString projectPath(const QString& parent, const QString& title) {
    if (parent.isEmpty() || !QDir::isAbsolutePath(parent))
        throw std::runtime_error("Choose a local project folder.");
    return QDir(parent).filePath(title + ".aureon");
}
} // namespace
Project& Workspace::current() {
    if (!project)
        throw std::runtime_error("Open a project first.");
    return *project;
}
State Workspace::refresh(const media::Work& work) {
    return load(current().read(), work);
}
void Workspace::invalidate(const Id& id, const Id& clip) {
    loaded.erase(id);
    cachedAudioSig.clear();
    cachedAudioPcm.clear();
    failed = clip;
}
void Workspace::close() {
    failed.clear();
    loaded.clear();
    posters.clear();
    cachedAudioSig.clear();
    cachedAudioPcm.clear();
    speech.clear();
    speechVersion = 0;
    project.reset();
}
void Workspace::save() {
    project->save();
}

State Workspace::create(const QString& name, const QString& parent) {
    const auto title = name.trimmed();
    auto created = Project::create(projectPath(parent, title), title);
    close();
    project = std::move(created);
    return load(project->read(), {});
}

State Workspace::firstImport(const QString& name, const QString& file, Origin origin,
                             const media::Work& work) {
    return populate(name, [&] { return add(file, origin, false, work); }, work);
}
State Workspace::example(const media::Work& work) {
    return populate(
        "Before the Rain",
        [&] {
            const auto location = QFileInfo(paths.sample).absolutePath() + "/Rain";
            auto view = creative::insertExample(*project, engine, location, work);
            auto book = creative::exampleBook(project->folder(), view, location);
            book.store(*project);
            project->save();
            auto loaded = load(std::move(view), work);
            loaded.production = std::make_shared<creative::Book>(book);
            return loaded;
        },
        work);
}
State Workspace::populate(const QString& name, const std::function<State()>& prepare,
                          const media::Work& work) {
    work.check();
    QString title = name;
    for (int suffix = 2; QFileInfo::exists(projectPath(paths.home, title)); ++suffix)
        title = name + " " + QString::number(suffix);
    if (!QDir().mkpath(paths.home))
        throw std::runtime_error("Choose a writable project location.");
    QTemporaryDir temp(paths.home + "/Aureon-starting-XXXXXX");
    if (!temp.isValid())
        throw std::runtime_error("Cannot stage the new project.");
    const auto draft = temp.filePath("film.aureon");
    const auto destination = projectPath(paths.home, title);
    project = Project::create(draft, title);
    try {
        auto state = prepare();
        work.check();
        project.reset();
        if (!QDir().rename(draft, destination))
            throw std::runtime_error("Could not finish the new project.");
        project = Project::open(destination);
        state.folder = project->folder();
        return state;
    } catch (...) {
        close();
        throw;
    }
}

State Workspace::open(const QString& path, const media::Work& work) {
    auto opened = Project::open(path);
    close();
    project = std::move(opened);
    auto result = load(project->read(), work);
    result.production = std::make_shared<creative::Book>(creative::Book::open(*project));
    const auto drafts = project->document("motion-drafts");
    result.motionDrafts = QJsonDocument::fromJson(QByteArray::fromStdString(drafts.body)).array();
    result.narration = creative::readNarration(project->document(creative::narrationKey).body);
    result.clearing = creative::readClearing(project->document(creative::clearingKey).body);
    result.placedScore = QString::fromStdString(project->document(placedScoreKey).body);
    try {
        result.operations = std::make_shared<providers::Jobs>(providers::Jobs::open(*project));
    } catch (const std::exception&) {
        result.operations = std::make_shared<providers::Jobs>();
        result.operations->issue = "Generation history could not be verified. Editing and export still "
                                   "work. Restore a saved copy to make new takes.";
    }
    work.check();
    return result;
}

void Workspace::readSpeech() {
    const auto saved = project->document(creative::speechKey);
    if (saved.version == speechVersion)
        return;
    speechVersion = saved.version;
    try {
        speech = creative::decodeSpeech(saved.body);
    } catch (const std::exception&) {
        // Words can always be heard again. They must never keep a film from opening.
        speech.clear();
    }
}
void Workspace::writeSpeech(const Speech& changes, const std::vector<Id>& forget) {
    readSpeech();
    auto next = speech;
    for (const auto& id : forget)
        next.erase(id);
    for (const auto& [id, words] : changes)
        next.insert_or_assign(id, words);
    project->put({{creative::speechKey, speechVersion, creative::encodeSpeech(next)}});
    readSpeech();
}
State Workspace::keepSpeech(const Speech& changes, const media::Work& work,
                            const std::vector<Id>& forget) {
    writeSpeech(changes, forget);
    return refresh(work);
}
State Workspace::hear(const creative::Listener& listener, bool again, const media::Work& work) {
    readSpeech();
    const auto waiting = unheardSources(current().read().sequence, again ? Speech{} : speech);
    for (size_t done = 0; done < waiting.size(); ++done) {
        const auto& id = waiting[done];
        if (!loaded.contains(id))
            throw std::runtime_error("Locate the missing file before listening to it.");
        auto step = work;
        step.progress = [&](int percent) {
            if (work.progress)
                work.progress(int((done * 100 + size_t(percent)) / waiting.size()));
        };
        writeSpeech({{id, listener.hear(loaded.at(id)->pcm, step)}});
    }
    return refresh(work);
}

State Workspace::load(ProjectView view, const media::Work& work) {
    readSpeech();
    media::PreviewMap active;
    media::PreviewPtr preview;
    QString issue;
    Id missing;
    auto openSource = [&](const Id& id, const Id& clipId) {
        if (active.contains(id))
            return true;
        try {
            auto old = loaded.find(id);
            auto source = old == loaded.end() ? engine.open(project->folder(), view.library.at(id), work)
                                              : old->second;
            active.emplace(id, source);
            if (!source->thumbnails.isEmpty())
                posters[id] = source->thumbnails.first();
            return true;
        } catch (const std::exception& e) {
            work.check();
            issue = QString::fromUtf8(e.what());
            missing = clipId;
            return false;
        }
    };
    for (const auto& clip : view.sequence.clips) {
        work.check();
        if (!openSource(clip.source.id, clip.id))
            break;
        if (clip.soundSource && !openSource(clip.soundSource->id, clip.id))
            break;
    }
    if (!view.sequence.clips.empty() && issue.isEmpty()) {
        try {
            const auto sig = media::audioSignature(view.sequence);
            const QByteArray* reuse =
                (!cachedAudioSig.empty() && cachedAudioSig == sig) ? &cachedAudioPcm : nullptr;
            preview = media::compose({project->folder(), view.sequence, view.library, speech}, active,
                                     work, reuse);
            if (preview && preview->virtualFrames > 0 && !preview->audioFile) {
                cachedAudioSig = sig;
                cachedAudioPcm = preview->pcm;
            } else {
                cachedAudioSig.clear();
                cachedAudioPcm.clear();
            }
        } catch (const std::exception& e) {
            work.check();
            issue = QString::fromUtf8(e.what());
        }
    } else {
        cachedAudioSig.clear();
        cachedAudioPcm.clear();
    }
    loaded = active;
    failed = missing;
    return {project->folder(),
            std::move(view),
            preview,
            issue,
            std::move(active),
            posters,
            missing,
            false,
            {},
            {},
            speech,
            QJsonDocument::fromJson(QByteArray::fromStdString(project->document("bins").body))
                .toVariant()
                .toMap()};
}
State Workspace::keep(const creative::Take& take, const creative::Book& book, const media::Work& work) {
    auto view = project->read();
    const auto id = take.id.toStdString();
    if (!view.library.contains(id)) {
        const auto output = creative::materialize(project->folder(), take, engine, work);
        work.check();
        view = project->registerFile(output.file, {book.document()});
        if (!output.preview->thumbnails.isEmpty())
            posters[id] = output.preview->thumbnails.first();
    } else
        project->put({book.document()});
    return load(std::move(view), work);
}
State Workspace::edit(const Command& command, const media::Work& work) {
    return load(project->dispatch(command), work);
}
// A file located for one cut is just as good for the others.
Edits Workspace::located(const ProjectView& view) const {
    const auto exists = [&](const MediaFile& file) {
        return QFileInfo::exists(engine.sourcePath(project->folder(), file));
    };
    std::map<Id, Relink> links;
    auto findLink = [&](const Id& clipId, const Source& src) {
        const auto& lost = view.library.at(src.id);
        if (links.contains(src.id) || exists(lost))
            return;
        for (const auto& [id, other] : view.library) {
            auto twin = other.source;
            twin.id = src.id;
            if (id != src.id && other.digest == lost.digest && twin == src && exists(other)) {
                links.emplace(src.id, Relink{clipId, other.source});
                break;
            }
        }
    };
    for (const auto& clip : view.sequence.clips) {
        findLink(clip.id, clip.source);
        if (clip.soundSource)
            findLink(clip.id, *clip.soundSource);
    }
    Edits changes;
    for (const auto& [id, link] : links)
        changes.emplace_back(link);
    return changes;
}
State Workspace::switchCut(const Id& id, const media::Work& work) {
    auto view = project->switchSequence(id);
    if (auto found = located(view); !found.empty())
        view = project->dispatch(view.command(std::move(found)));
    return load(std::move(view), work);
}
Review Workspace::review(const QString& file, bool locate, const media::Work& work) const {
    Review review{file, engine.inspect(file, work), locate};
    if (project && !locate) {
        const auto files = project->read().library;
        if (!files.empty()) {
            const auto hash = media::hashFile(file, work);
            for (const auto& [id, other] : files)
                if (other.digest == hash) {
                    review.duplicate = QString::fromStdString(other.name);
                    break;
                }
        }
    }
    if (!review.info.transfer.isEmpty()) {
        QTemporaryDir stage;
        media::ensure(stage.isValid(), "Cannot stage the HDR comparison.");
        auto still = [&](bool mapped) {
            auto info = review.info;
            if (!mapped)
                info.transfer.clear();
            auto args = media::videoArgs(info, {0, 1}, true);
            auto name = stage.filePath(mapped ? "mapped.jpg" : "raw.jpg");
            args << "-an" << "-frames:v" << "1" << "-c:v" << "mjpeg" << "-f" << "mjpeg" << name;
            media::transcode(file, args, info.rate.sampleAt(1), work);
            return QImage(name);
        };
        review.untreated = still(false);
        review.mapped = still(true);
        media::ensure(!review.untreated.isNull() && !review.mapped.isNull(),
                      "Unable to preview HDR conversion.");
    }
    return review;
}
State Workspace::add(const QString& file, Origin origin, bool locate, const media::Work& work,
                     int soundAt) {
    const auto view = project->read();
    if (locate && !view.media)
        throw std::runtime_error("No missing clip is selected.");
    const auto& sequence = view.sequence;
    const auto clipId = locate ? (failed.empty() ? sequence.clips.front().id : failed) : newId();
    const auto* known = locate ? &view.library.at(sequence.get(clipId).source.id) : nullptr;
    auto asset = engine.ingest(project->folder(), file, origin, known ? known->digest : std::string(),
                               work, known);
    const auto& source = asset.file.source;
    Edits changes;
    if (locate)
        changes.emplace_back(Relink{clipId, source});
    else if (sequence.clips.empty())
        changes.emplace_back(Insert{clipId, source});
    else {
        int at = 0;
        for (const auto& c : sequence.clips)
            if (c.picture && c.picture->lane == 0)
                at = std::max(at, c.picture->end());
        const auto available = source.available(sequence.rate);
        if (source.audioOnly)
            at = soundAt;
        const int lane = source.audioOnly  ? independentAudioLane(sequence, at, at + available)
                         : source.hasAudio ? freeAudioLane(sequence, at, at + available)
                                           : -1;
        changes.emplace_back(Place{clipFrom(clipId, source, {0, available}, at, 0, lane)});
    }
    work.check();
    auto updated = project->dispatch(view.command(std::move(changes), asset.file));
    loaded[source.id] = std::move(asset.preview);
    auto result = load(std::move(updated), {});
    result.focus = clipId;
    result.jump = !locate;
    return result;
}
State Workspace::sample(const media::Work& work) {
    if (!project)
        return firstImport("Golden Hour", paths.sample, Origin::Sample, work);
    return add(paths.sample, Origin::Sample, false, work);
}
State Workspace::accept(const Review& review, bool copy, const media::Work& work) {
    if (!project)
        return firstImport("New film", review.path, copy ? Origin::Copy : Origin::Link, work);
    return add(review.path, copy ? Origin::Copy : Origin::Link, review.locate, work, review.soundAt);
}
} // namespace aureon::desktop
