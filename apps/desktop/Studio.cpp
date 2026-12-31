#include "Studio.hpp"
#include "Dialogue.hpp"
#include "Film.hpp"
#include "creative/Portable.hpp"
#include "media/Cache.hpp"
#include <QDir>
#include <QFileInfo>

namespace aureon::desktop {
namespace {
constexpr qint64 gibibyte = 1024LL * 1024 * 1024;
bool validLimit(int size) {
    return size >= 1 && size <= 32 && (size & (size - 1)) == 0;
}
QString text(const std::string& s) {
    return QString::fromStdString(s);
}
QString rateLabel(double fps) {
    return QString::number(fps, 'g', 5) + " fps";
}
QString geometry(int w, int h) {
    return QString("%1 × %2").arg(w).arg(h);
}
QString mediaLabel(int w, int h, double fps) {
    return geometry(w, h) + "  ·  " + rateLabel(fps);
}
QString newFolder(const QString& parent, const QString& name) {
    const QDir base(parent);
    if (parent.isEmpty() || !base.isAbsolute() || !base.exists())
        throw std::runtime_error("Choose a local folder.");
    for (int i = 1; i <= 1000; ++i) {
        const auto file = base.filePath(name + (i == 1 ? QString() : QString(" %1").arg(i)) + ".aureon");
        if (!QFileInfo::exists(file) && !QFileInfo(file).isSymLink())
            return file;
    }
    throw std::runtime_error("Choose another location.");
}
QString receiptKey(const State& state) {
    return "exports/" + text(state.view.id);
}
// These leave every frame where it is, so playback can carry on through them.
bool keepsTime(const Operation& action) {
    const auto* edits = std::get_if<Edits>(&action);
    return edits && std::ranges::all_of(*edits, [](const Edit& e) {
               return std::holds_alternative<AddTrack>(e) || std::holds_alternative<LabelTrack>(e) ||
                      std::holds_alternative<RemoveTrack>(e) || std::holds_alternative<ShiftTrack>(e) ||
                      std::holds_alternative<Marker>(e) || std::holds_alternative<NoteMarker>(e) ||
                      std::holds_alternative<AddMarkers>(e) || std::holds_alternative<TrackMix>(e) ||
                      std::holds_alternative<Lock>(e) || std::holds_alternative<AdjustLook>(e) ||
                      std::holds_alternative<AdjustSound>(e) || std::holds_alternative<SetCaptions>(e) ||
                      std::holds_alternative<SetLayers>(e);
           });
}
QString revisionKey(const State& state) {
    return "guide/v1/" + text(state.view.id) + "/exported";
}
// Remember the source at the center of each fifth of the cut. These are references
// to disposable filmstrip tiles. Browsing never opens an original or saves new pixels.
QStringList recentFrames(const ProjectView& view) {
    const auto& sequence = view.sequence;
    const int length = sequence.length();
    if (length == 0)
        return {};
    QStringList frames;
    for (int step : {1, 3, 5, 7, 9}) {
        const int at = int(qint64(length) * step / 10);
        const Clip* visible = nullptr;
        for (const auto& clip : sequence.clips)
            if (clip.picture && clip.picture->covers(at) && sequence.visible(clip.picture->lane) &&
                (!visible || visible->picture->lane < clip.picture->lane))
                visible = &clip;
        if (!visible)
            continue;
        const auto& source = view.library.at(visible->source.id);
        const auto frame = visible->frameAt(visible->picture->sourceFrame(at), sequence.rate);
        frames.append(text(source.digest) + "/" + QString::number(frame));
    }
    return frames;
}
} // namespace

Studio::Studio(Paths config, QObject* parent)
    : QObject(parent), paths(std::move(config)), settings(paths.preferences, QSettings::IniFormat),
      projects(settings.value("projects").toList()), workspace(paths) {
    const auto setting = settings.value("previews/diskGiB", 4).toInt();
    if (validLimit(setting))
        limitGiB = setting;
    workspace.setEngine(mediaEngine());
    production = std::make_unique<Film>(*this);
    speech = std::make_unique<Dialogue>(*this);
    desk = std::make_unique<GraphicDesk>(*this);
    connect(this, &Studio::changed, this, &Studio::splitChanged);
    connect(&transport, &Transport::moved, this, &Studio::splitChanged);
    writer.setMaxThreadCount(1);
    writer.setExpiryTimeout(-1);
    renders.setMaxThreadCount(1);
    inspectors.setMaxThreadCount(2);
    // Cast and caption checks can change even when an edit keeps the same sequence revision.
    connect(this, &Studio::timelineChanged, this, &Studio::invalidateFilmCheck);
    connect(production.get(), &Film::updated, this, &Studio::invalidateFilmCheck);
    connect(this, &Studio::timelineChanged, production.get(), &Film::scoreChanged);
    connect(this, &Studio::timelineChanged, production.get(), &Film::scoringChanged);
    connect(production.get(), &Film::jobsChanged, production.get(), &Film::scoringChanged);
    connect(this, &Studio::timelineChanged, production.get(), &Film::narrationChanged);
    connect(production.get(), &Film::jobsChanged, production.get(), &Film::narrationChanged);
    connect(&transport, &Transport::warning, this, &Studio::notice);
}
Studio::~Studio() {
    operation.cancel();
    renderWork.cancel();
    inspection.cancel();
    checking.cancel();
    production->stopStills();
    transport.pause();
    writer.start([this] { workspace.close(); });
    writer.waitForDone();
    renders.waitForDone();
    inspectors.waitForDone();
    desk.reset();
    speech.reset();
    production.reset();
}
QVariantMap Studio::lastExport() const {
    return state ? settings.value(receiptKey(*state)).toMap() : QVariantMap{};
}
QUrl Studio::movieFolder(const QUrl& file) const {
    const auto path = localPath(file);
    return path.isEmpty() ? QUrl() : QUrl::fromLocalFile(QFileInfo(path).absolutePath());
}
QUrl Studio::movieFormat(const QUrl& file, const QString& extension) const {
    const auto path = localPath(file);
    if (path.isEmpty() || (extension != "mp4" && extension != "mov"))
        return {};
    const QFileInfo info(path);
    return QUrl::fromLocalFile(info.dir().filePath(info.completeBaseName() + "." + extension));
}
QString Studio::title() const {
    return state ? text(state->view.name) : "Projects";
}
QString Studio::sourceName() const {
    return occupied() ? text(clip().label.empty() ? file().name : clip().label) : QString();
}
bool Studio::writableClip() const {
    return occupied() && !readOnly() && !videoLocked() && !audioLocked();
}
Rate Studio::rate() const {
    return state ? state->view.sequence.rate : Rate();
}
QString Studio::timecode(int position) const {
    return text(rate().timecode(qBound(0, position, maxFrames)));
}
QString Studio::seconds(int frames) const {
    const auto value = double(frames) / fps();
    QString out = QString::number(value, 'f', 3);
    if (out.contains(QLatin1Char('.'))) {
        while (out.endsWith(QLatin1Char('0')))
            out.chop(1);
        if (out.endsWith(QLatin1Char('.')))
            out.chop(1);
    }
    return out;
}
QString Studio::format() const {
    if (!occupied())
        return {};
    const auto size = media::Timeline{state->folder, state->view.sequence, state->view.library}.canvas();
    return mediaLabel(size.width(), size.height(), fps());
}
QString Studio::sourceInfo() const {
    if (!occupied())
        return {};
    const auto type = file().origin;
    const auto storage = type == Origin::Sample ? "Sample" : type == Origin::Link ? "Linked" : "Copied";
    return QString(storage) + "  ·  " + seconds(total()) + " s";
}
QString Studio::sourceLocation() const {
    if (!occupied())
        return {};
    const auto& file = this->file();
    const auto path = text(file.locator);
    return file.origin == Origin::Link ? path : QDir(state->folder).filePath(path);
}
QImage Studio::poster() const {
    if (!occupied())
        return {};
    auto poster = state->posters.find(clip().source.id);
    return poster == state->posters.end() ? QImage{} : poster->second;
}
QString Studio::localPath(const QUrl& url) const {
    return url.isLocalFile() && url.host().isEmpty() ? url.toLocalFile() : QString();
}
QUrl Studio::suggestedMovie() const {
    if (!state)
        return {};
    return QUrl::fromLocalFile(QFileInfo(state->folder).absolutePath() + "/" + title() + " - r" +
                               QString::number(revision()) + ".mov");
}
QUrl Studio::availableMovie(const QString& extension) const {
    const auto base = movieFormat(suggestedMovie(), extension);
    const auto name = localPath(base);
    if (name.isEmpty())
        return {};
    QFileInfo target(name);
    const auto prefix = target.absolutePath() + "/" + target.completeBaseName() + " (";
    for (int copy = 2; copy <= 10000; ++copy) {
        if (!target.exists() && !target.isSymLink())
            return QUrl::fromLocalFile(target.absoluteFilePath());
        target.setFile(prefix + QString::number(copy) + ")." + extension);
    }
    return base;
}
QString Studio::importName() const {
    return pending ? QFileInfo(pending->path).fileName() : QString();
}
QString Studio::importSummary() const {
    if (!pending)
        return {};
    const auto& info = pending->info;
    QString summary = info.audioOnly ? "Sound file  ·  " + info.audioCodec.toUpper()
                                     : mediaLabel(info.width, info.height, info.rate.fps()) + "  ·  " +
                                           QString::number(info.frames) + " frames";
    summary += "\n" + (info.audioOnly ? QString() : info.videoCodec.toUpper() + "  ·  ") +
               (info.hasAudio ? "Stereo preview at 48 kHz" : "No audio track");
    if (occupied() && !pending->locate) {
        if (info.audioOnly)
            summary += "\nAdded on a sound track at " + timecode(pending->soundAt) + ".";
        else
            summary += "\nAdded after the last shot on the main video track.";
        if (!info.audioOnly && info.rate != rate())
            summary += "\nFrame timing will match the project at " + rateLabel(fps()) + ".";
    }
    if (!pending->duplicate.isEmpty())
        summary += "\nIdentical content already in the bin · " + pending->duplicate;
    if (!info.timecode.isEmpty())
        summary += "\nSource timecode · " + info.timecode;
    if (hdr())
        summary += "\n" + QString(info.transfer == "smpte2084" ? "PQ" : "HLG") +
                   " · Import as a tone-mapped SDR working copy. The original is preserved.";
    if (info.variable)
        summary += "\nVariable frame timing will follow the source timestamps.";
    if (info.assumeColor)
        summary += "\nIncomplete color tags. Importing assumes SDR Rec. 709.";
    if (info.width % 2 || info.height % 2)
        summary += "\nExport pads odd dimensions to even pixels.";
    if (pending->locate)
        summary += "\nThe file must match the original content exactly.";
    if (const auto more = queuedImports.size())
        summary += more == 1 ? "\n1 more file will follow it."
                             : QString("\n%1 more files will follow it.").arg(more);
    return summary;
}

void Studio::remember() {
    const auto path = folder();
    const QVariantMap entry{
        {"folder", path},
        {"title", title()},
        {"detail", occupied() ? seconds(duration()) + " s  ·  " + rateLabel(fps()) : "Empty timeline"},
        {"clips", clipCount()},
        {"cuts", int(state->view.sequences.size())},
        {"covers", ready() ? recentFrames(state->view) : QStringList{}},
        {"sample", isSample()}};
    if (!projects.isEmpty() && projects.first().toMap() == entry)
        return;
    projects.removeIf([&](const QVariant& v) { return v.toMap()["folder"].toUrl() == path; });
    projects.prepend(entry);
    while (projects.size() > 8)
        projects.removeLast();
    settings.setValue("projects", projects);
    emit recentChanged();
}
void Studio::forget(const QUrl& location) {
    projects.removeIf([&](const QVariant& v) { return v.toMap()["folder"].toUrl() == location; });
    settings.setValue("projects", projects);
    emit recentChanged();
}
void Studio::fail(const QString& message, const QString& jobId) {
    errorJob = jobId;
    problem = message;
    emit errorChanged();
}
void Studio::clearError() {
    recoveryFolder.clear();
    fail({});
}

void Studio::run(QString label, bool canCancel, Task task, bool pause, Finish failed) {
    if (processing)
        return;
    if (pause)
        transport.pause();
    operation = {};
    operation.progress = [this](int value) {
        QMetaObject::invokeMethod(this, [this, value] {
            percent = value;
            emit jobsChanged();
        });
    };
    processing = true;
    percent = 0;
    activity = std::move(label);
    mayStop = canCancel;
    emit jobsChanged();
    writer.start(
        [this, task = std::move(task), work = operation, opening = !state, failed = std::move(failed)] {
            Finish finish;
            try {
                finish = task(workspace, work);
            } catch (const std::exception& e) {
                if (opening)
                    workspace.close();
                finish = [this, message = QString::fromUtf8(e.what()),
                          cancelled = work.cancelled->load(), failed] {
                    if (failed)
                        failed();
                    if (cancelled)
                        emit notice("Cancelled");
                    else
                        fail(message);
                };
            }
            QMetaObject::invokeMethod(this, [this, finish = std::move(finish)] {
                processing = false;
                activity.clear();
                mayStop = false;
                finish();
                emit jobsChanged();
            });
        });
}
void Studio::cancel() {
    if (mayStop)
        operation.cancel();
}

void Studio::publish(State next) {
    const bool same = state && state->view.id == next.view.id;
    const bool sameCut = same && state->view.sequence.id == next.view.sequence.id;
    const int prior = sameCut ? transport.position() : 0;
    const bool jump = next.jump, resume = sameCut && transport.playing();
    const int stop = transport.rangeEnd();
    const bool fresh = !sameCut || state->view.sequence.clips.empty() || !next.focus.empty();
    const auto& seq = next.view.sequence;
    std::erase_if(selection, [&](const Id& id) { return !seq.find(id); });
    if (!next.focus.empty() && seq.find(next.focus)) {
        active = next.focus;
        selection = {active};
    }
    bool found = seq.find(active) != nullptr;
    if (!found && !selection.empty()) {
        active = selection.back();
        found = true;
    }
    if (!found)
        active = seq.clips.empty() ? Id{} : seq.clips.front().id;
    state = std::move(next);
    // An edit never picks a clip the filmmaker did not. A second Delete must not take another one.
    chosen = occupied() && (fresh || (chosen && found));
    if (!chosen)
        selection.clear();
    else if (selection.empty())
        selection = {active};
    if (ready()) {
        transport.setClip(compile(state->view.sequence), state->preview,
                          jump ? clip().lead().at : prior);
        if (resume && stop > prior && !jump)
            transport.playRange(prior, std::min(stop, duration()));
        else if (resume)
            transport.toggle();
    } else
        transport.clear();
    if (!same) {
        production->reset(&*state);
        guided = !settings.value("guide/v1/skip", false).toBool();
        emit receiptChanged();
    }
    remember();
    syncGuide();
    emit timelineChanged();
    emit changed();
}
void Studio::createProject(const QString& name, const QUrl& parent) {
    if (editing() || busy())
        return;
    run("Creating project", false,
        [this, name, folder = localPath(parent)](Workspace& worker, const media::Work&) {
            return [this, created = worker.create(name, folder)] {
                publish(created);
                emit projectCreated();
            };
        });
}
void Studio::example() {
    if (editing() || busy())
        return;
    run("Preparing Before the Rain", true, [this](Workspace& w, const media::Work& work) {
        return [this, loaded = w.example(work)] { publish(loaded); };
    });
}
void Studio::trySample() {
    if (occupied() || readOnly())
        return;
    run("Preparing Golden Hour", true, [this](Workspace& worker, const media::Work& work) {
        return [this, created = worker.sample(work)] { publish(created); };
    });
}
void Studio::openProject(const QUrl& location) {
    if (editing() || busy())
        return;
    const auto path = localPath(location);
    if (path.isEmpty())
        return fail("Choose a local project folder.");
    run("Opening project", true, [this, path](Workspace& worker, const media::Work& work) -> Finish {
        try {
            return [this, opened = worker.open(path, work)] { publish(opened); };
        } catch (const std::exception& e) {
            const QFileInfo input(path);
            const auto root = input.isDir() ? input.canonicalFilePath() : input.canonicalPath();
            if (work.cancelled->load() || root.isEmpty() ||
                (!QFileInfo(root + "/project.backup.sqlite").isFile() &&
                 !QFileInfo(root + "/project.v1.sqlite").isFile()))
                throw;
            worker.close();
            return [this, root, reason = QString::fromUtf8(e.what())] {
                recoveryFolder = root;
                fail(reason);
            };
        }
    });
}
void Studio::closeProject() {
    if (!editing() || busy())
        return;
    if (rendering)
        return fail("Wait for the export to finish or cancel it before closing the project.");
    run({}, false, [this](Workspace& worker, const media::Work&) {
        worker.close();
        return [this] {
            transport.clear();
            discardImport();
            state.reset();
            production->reset(nullptr);
            emit receiptChanged();
            chosen = false;
            active.clear();
            selection.clear();
            copiedClips.clear();
            emit clipboardChanged();
            emit timelineChanged();
            emit changed();
            emit guideChanged();
        };
    });
}
void Studio::reviewImport(const QUrl& location, bool locate, int soundAt) {
    if (readOnly() || busy() || (locate && !occupied()))
        return;
    const auto path = localPath(location);
    if (path.isEmpty())
        return fail("Choose a local movie.");
    queuedImports.clear();
    const auto start = std::clamp(soundAt < 0 ? transport.position() : soundAt, 0, duration());
    run("Checking media", true,
        [this, path, locate, soundAt, start](Workspace& worker, const media::Work& work) {
            auto candidate = worker.review(path, locate, work);
            if (soundAt >= 0 && !candidate.info.audioOnly)
                throw std::runtime_error("Choose a sound file. You can add movies in Edit.");
            candidate.soundAt = start;
            return [this, review = std::move(candidate)] {
                pending = review;
                emit reviewChanged();
            };
        });
}
void Studio::drop(const QUrl& url) {
    const auto path = QDir::cleanPath(localPath(url));
    if (!editing() &&
        (path.endsWith(".aureon", Qt::CaseInsensitive) || path.endsWith("/project.sqlite")))
        return openProject(url);
    reviewImport(url);
}
void Studio::dropAll(const QList<QUrl>& files) {
    if (files.isEmpty() || busy())
        return;
    drop(files.first());
    if (!busy())
        return;
    for (const auto& file : files.mid(1))
        if (const auto path = localPath(file); !path.isEmpty())
            queuedImports << path;
}
void Studio::acceptImport(bool copy) {
    if (!pending || busy())
        return;
    const auto reviewed = *pending;
    const auto others = reviewed.locate ? QStringList{} : queuedImports;
    discardImport();
    run(reviewed.locate ? "Checking original" : "Preparing preview", true,
        [this, reviewed, copy, others](Workspace& worker, const media::Work& work) {
            auto opened = worker.accept(reviewed, copy, work);
            // Every accepted file is already saved. One that cannot be read must not hide the rest.
            QStringList skipped;
            for (const auto& path : others)
                try {
                    opened = worker.accept(worker.review(path, false, work), copy, work);
                } catch (const std::exception&) {
                    skipped << QFileInfo(path).fileName();
                }
            return [this, opened, skipped] {
                const bool created = !editing();
                publish(opened);
                if (created)
                    emit projectCreated();
                if (!skipped.isEmpty())
                    emit notice("Skipped " + skipped.join(", "));
            };
        });
}
void Studio::discardImport() {
    pending.reset();
    queuedImports.clear();
    emit reviewChanged();
}

void Studio::select(bool on) {
    if (!on || !occupied()) {
        chosen = false;
        selection.clear();
    } else {
        chosen = true;
        if (selection.empty() && !active.empty())
            selection = {active};
    }
    emit changed();
}
void Studio::dispatch(Operation action, Id focus, bool jump, Finish after) {
    if (!state || readOnly() || busy())
        return;
    const bool pause = !keepsTime(action);
    run(
        {}, false,
        [this, cmd = state->view.command(std::move(action)), focus, jump,
         after = std::move(after)](Workspace& worker, const media::Work& work) {
            auto next = worker.edit(cmd, work);
            if (next.unavailable.isEmpty()) {
                next.focus = focus;
                next.jump = jump;
            }
            return [this, next = std::move(next), after]() mutable {
                publish(std::move(next));
                if (after && ready())
                    after();
            };
        },
        pause);
}
void Studio::trim(int in, int out, qint64 expected) {
    trimRange(in, out, true, expected);
}
void Studio::trimRange(int in, int out, bool ripple, qint64 expected) {
    if (!canTrim() || busy())
        return fail("Select an unlocked clip before trimming.");
    if (expected != revision())
        return fail("The timeline changed. Check this trim again.");
    if (in == first() && out == end())
        return transport.seek(transport.position());
    dispatch(Edits{Trim{active, {in, out}, ripple}}, active, false,
             [this] { emit notice("Trim saved · " + seconds(end() - first()) + " seconds"); });
}
void Studio::lockLane(bool audio, bool locked) {
    dispatch(Edits{Lock{audio ? Lane::Audio : Lane::Video, locked}});
}
void Studio::removeClip() {
    removeSelected(true);
}
void Studio::undo() {
    if (canUndo())
        dispatch(Undo{});
}
void Studio::redo() {
    if (canRedo())
        dispatch(Redo{});
}
media::Engine Studio::mediaEngine() const {
    return media::Engine(paths.cache, limitGiB * gibibyte);
}
void Studio::inspectStorage() {
    reviewCache(-1, limitGiB);
}
void Studio::clearUnused() {
    reviewCache(0, limitGiB);
}
void Studio::setCacheLimit(int size) {
    if (!validLimit(size))
        return fail("Choose a preview storage limit from 1 to 32 GiB.");
    reviewCache(size * gibibyte, size);
}
void Studio::reviewCache(qint64 limit, int choice) {
    run(
        {}, false,
        [this, root = paths.cache, limit, choice](Workspace& worker, const media::Work&) {
            if (limit >= 0)
                media::trimCache(root, limit);
            auto usage = media::cachedBytes(root);
            worker.setEngine(media::Engine(root, choice * gibibyte));
            return [this, choice, usage] {
                limitGiB = choice;
                previewBytes = usage;
                settings.setValue("previews/diskGiB", limitGiB);
                emit cacheChanged();
            };
        },
        false);
}
void Studio::save() {
    if (!state || readOnly() || busy())
        return;
    run("Saving recovery copy", false, [this](Workspace& worker, const media::Work&) {
        worker.save();
        return [this] { emit notice("Project and recovery copy saved"); };
    });
}

void Studio::collectAt(const QUrl& parent) {
    if (!state || busy())
        return;
    run("Copying your project", true,
        [this, base = localPath(parent), name = title()](Workspace& worker, const media::Work& work) {
            auto destination = newFolder(base, name + " - Portable");
            creative::collectProject(worker.current(), destination, work);
            return [this, destination] { emit copyReady(QUrl::fromLocalFile(destination)); };
        });
}
void Studio::recoverBackup() {
    if (!canRecover() || busy())
        return;
    const auto root = recoveryFolder;
    clearError();
    run("Restoring a copy", true, [this, root](Workspace& worker, const media::Work& work) {
        const QFileInfo src(root);
        auto destination = newFolder(src.absolutePath(), src.completeBaseName() + " - Recovered");
        creative::recoverProject(root, destination, work);
        return [this, opened = worker.open(destination, work)] {
            publish(opened);
            emit notice("Opened a recovered copy. Your original is unchanged.");
        };
    });
}

void Studio::exportMovie(const QUrl& destination, int shortSide) {
    if (!ready() || busy() || rendering)
        return;
    transport.pause();
    stopFilmCheck(); // The export needs the whole computer.
    const media::Timeline request{state->folder, state->view.sequence, state->view.library,
                                  state->speech, shortSide};
    const auto path = localPath(destination);
    renderWork = {};
    renderWork.progress = [this](int value) {
        QMetaObject::invokeMethod(this, [this, value] {
            renderPercent = value;
            emit jobsChanged();
        });
    };
    pinned = revision();
    rendering = true;
    renderPercent = 0;
    emit jobsChanged();
    renders.start([this, request, path, work = renderWork, engine = mediaEngine()] {
        try {
            const auto receipt = engine.renderCut(request, path, work);
            QMetaObject::invokeMethod(this, [this, receipt] {
                rendering = false;
                renderPercent = 100;
                emit jobsChanged();
                if (state) {
                    settings.setValue(receiptKey(*state),
                                      QVariantMap{{"revision", qlonglong(receipt.revision)},
                                                  {"movie", QUrl::fromLocalFile(receipt.destination)},
                                                  {"frames", receipt.frames},
                                                  {"samples", qlonglong(receipt.samples)}});
                    emit receiptChanged();
                }
                if (state && receipt.revision == revision()) {
                    settings.setValue(revisionKey(*state), revision());
                    guided = false;
                    emit guideChanged();
                }
                emit exportReady(QUrl::fromLocalFile(receipt.destination), receipt.revision,
                                 receipt.frames);
            });
        } catch (const media::SourceUnavailable& ex) {
            QMetaObject::invokeMethod(this, [this, id = ex.id, message = QString::fromUtf8(ex.what())] {
                rendering = false;
                emit jobsChanged();
                if (occupied() && state->sources.contains(id)) {
                    for (const auto& c : state->view.sequence.clips)
                        if (c.source.id == id) {
                            active = c.id;
                            break;
                        }
                    transport.clear();
                    state->preview.reset();
                    state->unavailable = message;
                    writer.start([this, id, clip = active] { workspace.invalidate(id, clip); });
                    emit changed();
                    emit guideChanged();
                }
                fail(message);
            });
        } catch (const std::exception& ex) {
            QMetaObject::invokeMethod(this, [this, message = QString::fromUtf8(ex.what()),
                                             cancelled = work.cancelled->load()] {
                rendering = false;
                emit jobsChanged();
                if (cancelled)
                    emit notice("Export cancelled");
                else
                    fail(message);
            });
        }
    });
}
void Studio::cancelExport() {
    if (rendering)
        renderWork.cancel();
}

void Studio::syncGuide() {
    step = !occupied() ? 0 : clipCount() == 1 && duration() == total() ? 1 : 2;
    if (state && settings.value(revisionKey(*state), -1).toLongLong() == revision())
        guided = false;
    emit guideChanged();
}
void Studio::skipGuide() {
    settings.setValue("guide/v1/skip", true);
    guided = false;
    emit guideChanged();
}
void Studio::resumeGuide() {
    guided = true;
    settings.setValue("guide/v1/skip", false);
    if (state)
        settings.remove(revisionKey(*state));
    syncGuide();
}
void Studio::replayGuide() {
    resumeGuide();
    step = 0;
    emit guideChanged();
}
void Studio::guideBack() {
    if (step > 0)
        --step;
    emit guideChanged();
}
void Studio::nextHint() {
    if (step == 0 && occupied())
        ++step;
    else if (step == 1 && (duration() < total() || clipCount() > 1))
        ++step;
    emit guideChanged();
}
} // namespace aureon::desktop
