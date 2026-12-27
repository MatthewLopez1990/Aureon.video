#include "Film.hpp"
#include "GraphicDesk.hpp"
#include "Studio.hpp"
#include "creative/GraphicLayers.hpp"
#include "creative/GraphicTemplates.hpp"
#include "media/Codec.hpp"
#include "media/Composition.hpp"
#include <QDateTime>
#include <QRegularExpression>
#include <algorithm>

// Graphics designed by ChatGPT, which sees the film, draws, looks at the result and corrects it.
namespace aureon::desktop {
using creative::DesignedGraphic;
using creative::GraphicBrief;
using creative::GraphicJob;
using creative::GraphicSet;
namespace {
constexpr int sheetFrames = 12;
// The film at small size, for looking at. Safe to read away from the editor.
struct Screening {
    media::Compositor picture;
    media::PreviewMap sources;
    double fps;
    int length;
    creative::FilmFrame at(double seconds) const {
        const int frame = std::clamp(qRound(seconds * fps), 0, length - 1);
        return {frame / fps, picture.frame(frame, [&](const Clip& c, int n) {
                    return sources.at(c.source.id)->frame(n);
                })};
    }
    QList<creative::FilmFrame> at(const QList<double>& moments) const {
        QList<creative::FilmFrame> frames;
        for (const double moment : moments)
            frames << at(moment);
        return frames;
    }
};
QList<double> spread(double from, double to, int count) {
    QList<double> moments;
    for (int i = 0; i < count; ++i)
        moments << from + (to - from) * (i + .5) / count;
    return moments;
}
QList<double> momentsFor(const GraphicBrief& brief) {
    switch (brief.job) {
    case GraphicJob::Package:
        return spread(0, brief.film, brief.film < 12 ? 6 : sheetFrames);
    case GraphicJob::One: // The stretch it will cover, then the rest of the film for its style.
        return spread(brief.from, std::min(brief.film, brief.from + std::min(6., brief.room)), 6) +
               spread(0, brief.film, 3);
    default:
        return creative::tellingMoments({brief.scene, brief.from, brief.seconds});
    }
}
// Words someone put in quotes are the words of the graphic.
QStringList quoted(const QString& request) {
    static const QRegularExpression marks("[\"“”]([^\"“”]{1,120})[\"“”]");
    QStringList words;
    for (const auto& match : marks.globalMatch(request))
        words << match.captured(1).trimmed();
    return words;
}
} // namespace

GraphicDesk::~GraphicDesk() {
    task.cancel();
    studio.waitForDone();
}
bool GraphicDesk::canDesign() const {
    const auto* film = editor.production.get();
    return film && film->online() && !film->savedPlan("chatgpt")["binding"].toString().isEmpty();
}
bool GraphicDesk::mayDesign(const QString& request) {
    if (!editor.ready())
        editor.fail("Add a clip to the timeline first.");
    else if (editor.readOnly() || !work.isEmpty())
        return false;
    else if (request.isEmpty())
        editor.fail("Describe the graphic you want.");
    else if (request.size() > 1500)
        editor.fail("Describe the graphic in up to 1,500 characters.");
    else
        return true;
    return false;
}
GraphicBrief GraphicDesk::brief(GraphicJob job, const QString& request) const {
    const auto& view = editor.state->view;
    const auto& seq = view.sequence;
    const double fps = editor.fps();
    GraphicBrief brief;
    brief.job = job;
    brief.request = request;
    brief.film = seq.length() / fps;
    brief.ratio = editor.canvasRatio();
    brief.story = editor.production->book.scriptText();
    auto clips = seq.clips;
    std::erase_if(clips, [](const Clip& c) { return !c.picture; });
    std::ranges::stable_sort(clips, {}, [](const Clip& c) { return c.picture->at; });
    for (const auto& clip : clips)
        brief.clips << creative::FilmMoment{clip.picture->at / fps, clip.picture->end() / fps,
                                            clipName(clip, view.library)};
    for (const auto& cue : captionCues(spokenWords(seq, editor.state->speech), seq.rate))
        brief.words << creative::FilmMoment{cue.frames.first / fps, cue.frames.end / fps,
                                            QString::fromStdString(cue.text())};
    for (const auto& layer : seq.layers) {
        brief.existing << QString::number(layer.span.first / fps, 'f', 1) + "–" +
                              QString::number(layer.span.end / fps, 'f', 1) + " s " +
                              creative::graphicTitle(layer);
        if (brief.palette.isEmpty() && layer.kind == GraphicLayer::Scene)
            brief.palette = creative::sceneFrom(layer, fps, brief.ratio).palette;
    }
    return brief;
}
void GraphicDesk::design(const QString& request, bool polish) {
    const auto wanted = request.trimmed();
    if (!mayDesign(wanted))
        return;
    if (!canDesign()) {
        // Still useful without a connection: the closest ready-made graphic.
        add(creative::templateFor(wanted), quoted(wanted));
        remark = "Placed the closest template. Connect ChatGPT in Connections for a custom design.";
        emit designingChanged();
        return;
    }
    auto next = brief(GraphicJob::One, wanted);
    next.from = editor.transport.position() / editor.fps();
    if (next.film - next.from < 2) // Too late to read anything. Start where it still can be.
        next.from = std::max(0., next.film - 4);
    next.room = next.film - next.from;
    order(std::move(next), {}, polish);
}
void GraphicDesk::redesign(const QString& id, const QString& request) {
    const auto wanted = request.trimmed();
    if (!mayDesign(wanted))
        return;
    const auto* layer = find(id);
    if (!layer)
        return editor.fail("Select a graphic first.");
    if (!canDesign())
        return editor.fail("Enable online connections and connect ChatGPT in Connections first.");
    try {
        const double fps = editor.fps();
        auto next = brief(GraphicJob::Change, wanted);
        next.scene = creative::sceneFrom(*layer, fps, next.ratio);
        next.palette = next.scene.palette;
        next.from = layer->span.first / fps;
        next.seconds = layerClock(*layer, layer->span.first).length / fps;
        order(std::move(next), layer->id, true);
    } catch (const std::exception& e) {
        editor.fail(QString::fromUtf8(e.what()));
    }
}
void GraphicDesk::designFilm(const QString& request) {
    const auto wanted = request.trimmed().isEmpty()
                            ? QStringLiteral("Design the graphics this film needs.")
                            : request.trimmed();
    if (!mayDesign(wanted))
        return;
    if (!canDesign())
        return editor.fail("Enable online connections and connect ChatGPT in Connections first.");
    order(brief(GraphicJob::Package, wanted), {}, false);
}
void GraphicDesk::stopDesign() {
    task.cancel();
}
void GraphicDesk::report(const QString& phase) {
    if (work.isEmpty())
        return;
    work["phase"] = phase;
    emit designingChanged();
}
void GraphicDesk::order(GraphicBrief wanted, const Id& replaced, bool polish) {
    const double fps = editor.fps();
    const double end = wanted.job == GraphicJob::Package ? wanted.film
                       : wanted.seconds > 0              ? wanted.from + wanted.seconds
                                                         : std::min(wanted.film, wanted.from + 4);
    task = {};
    remark.clear();
    const Span covers{qRound(wanted.from * fps), std::max(qRound(wanted.from * fps) + 1, qRound(end * fps))};
    const auto* old = findLayer(layers(), replaced);
    work = {{"from", covers.first},
            {"to", covers.end},
            {"track", old ? old->track : freeGraphicTrack(layers(), covers)},
            {"id", text(replaced)},
            {"whole", wanted.job == GraphicJob::Package},
            {"request", wanted.request},
            {"started", QDateTime::currentMSecsSinceEpoch()},
            {"phase", "Looking at the film"}};
    emit designingChanged();

    // The designer sees the film without the graphic it is working on.
    auto cut = editor.state->view.sequence;
    std::erase_if(cut.layers, [&](const GraphicLayer& l) { return l.id == replaced; });
    const auto shape = media::Timeline{editor.state->folder, cut, editor.state->view.library}.canvas().scaled(
        640, 640, Qt::KeepAspectRatio);
    const auto place = std::pair{editor.state->view.id, cut.id};
    const Screening screen{media::Compositor(cut, shape, editor.state->speech), editor.state->sources, fps,
                           cut.length()};
    const auto binding = editor.production->savedPlan("chatgpt")["binding"].toString();
    studio.start([=, this, work = task, backend = editor.production->runtime]() mutable {
        const auto tell = [this, work](const QString& phase) {
            QMetaObject::invokeMethod(this, [this, work, phase] {
                if (!work.cancelled->load())
                    report(phase);
            });
        };
        const auto ask = [&](const GraphicBrief& brief, const QByteArray& sheet) {
            providers::SdkRequest request{"chatgpt",
                                          providers::SdkAction::Write,
                                          binding,
                                          creative::graphicMaterial(brief),
                                          creative::graphicInstructions(brief),
                                          creative::graphicSchema(brief.job),
                                          sheet,
                                          "gpt-6.3-astra"};
            request.highEffort = brief.job == GraphicJob::Package;
            const auto reply = backend->clients.run(request, backend->gate, work).output;
            work.check();
            return creative::parseGraphics(reply, brief);
        };
        GraphicSet made;
        QString problem;
        try {
            auto frames = screen.at(momentsFor(wanted));
            if (wanted.job == GraphicJob::Change)
                frames = creative::shownOver(frames, {wanted.scene, wanted.from, wanted.seconds});
            work.check();
            tell(wanted.job == GraphicJob::Package ? "Designing the set" : "Designing");
            made = ask(wanted, creative::frameSheet(frames, 3));
            if (polish) {
                tell("Checking its own work");
                const auto first = made.graphics.first();
                auto second = wanted;
                second.job = GraphicJob::Polish;
                second.scene = first.scene;
                second.seconds = first.seconds;
                second.from = first.start;
                try {
                    auto better = ask(second, creative::frameSheet(
                                                  creative::shownOver(screen.at(creative::tellingMoments(first)), first), 3));
                    better.note = made.note; // The filmmaker asked for the graphic, not for its corrections.
                    made = better;
                } catch (const std::exception&) {
                    work.check(); // The first version is finished work. Keep it.
                }
            }
        } catch (const std::exception& e) {
            problem = QString::fromUtf8(e.what());
        }
        QMetaObject::invokeMethod(this, [=, this] {
            this->work.clear();
            if (work.cancelled->load())
                emit editor.notice("Cancelled");
            else if (!problem.isEmpty())
                editor.fail(problem);
            else if (!editor.state || std::pair{editor.state->view.id, editor.state->view.sequence.id} != place)
                emit editor.notice("The graphic was designed for another cut and was not placed");
            else
                deliver(made, replaced);
            emit designingChanged();
        });
    });
}
void GraphicDesk::deliver(const GraphicSet& set, const Id& replaced) {
    remark = set.note;
    noted = replaced;
    if (!replaced.empty())
        return changeScene(text(replaced),
                           [scene = set.graphics.first().scene](media::Scene& current) { current = scene; });
    QStringList ids;
    for (qsizetype i = 0; i < set.graphics.size(); ++i)
        ids << text(newId());
    noted = ids.first().toStdString();
    change(
        [=, this](Layers& values) {
            const int most = editor.duration();
            for (qsizetype i = 0; i < set.graphics.size(); ++i) {
                const auto& made = set.graphics[i];
                const int length = std::clamp(qRound(made.seconds * editor.fps()), 1, most);
                const int start = std::clamp(qRound(made.start * editor.fps()), 0, most - length);
                insert(values, made.scene, {start, start + length});
                values.back().id = ids[i].toStdString();
            }
        },
        ids.first().toStdString(), true);
    emit designed(ids);
}
} // namespace aureon::desktop
