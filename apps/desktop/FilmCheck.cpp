#include "creative/FilmCheck.hpp"
#include "Film.hpp"
#include "Studio.hpp"
#include "creative/Book.hpp"
#include "creative/ShotFix.hpp"
#include "media/Repair.hpp"
#include "media/Sound.hpp"
#include <cmath>

namespace aureon::desktop {
using creative::Finding;
using creative::onlineLoudness;
namespace {
QString kindName(Finding::Kind kind) {
    switch (kind) {
    case Finding::Kind::Motion:
        return "motion";
    case Finding::Kind::Black:
        return "black";
    case Finding::Kind::Blink:
        return "blink";
    case Finding::Kind::Clipping:
        return "clipping";
    case Finding::Kind::Loudness:
        return "loudness";
    default:
        return "other"; // Its fix, if any, says all the sheet needs to know.
    }
}
// Keep each proposed edit intact. A button carries a one-use key to the reviewed command,
// never a method name or a second reconstruction of a trim, mix, or timing calculation.
using Fixes = QMap<QString, Edit>;
QVariantList listed(QList<Finding> findings, const Sequence& cut, Fixes& fixes) {
    // Problems at a moment come first, in order. The whole mix comes last.
    std::ranges::stable_sort(
        findings, {}, [](const Finding& finding) { return std::pair(finding.whole(), finding.at); });
    QVariantList rows;
    for (const auto& finding : findings) {
        QVariantMap fix;
        if (finding.fix) {
            const auto token = QString::fromStdString(newId());
            fix = {{"token", token}, {"label", finding.fix->label}};
            fixes.insert(token, finding.fix->edit);
        }
        rows << QVariantMap{{"kind", kindName(finding.kind)},
                            {"whole", finding.whole()},
                            {"at", finding.at},
                            {"clip", QString::fromStdString(finding.clip)},
                            {"time", QString::fromStdString(cut.rate.timecode(finding.at))},
                            {"text", finding.text},
                            {"advice", finding.advice},
                            {"fix", fix}};
    }
    return rows;
}
using media::PreviewMap;
media::PreviewPtr previewOf(const PreviewMap& sources, const Id& source) {
    const auto found = sources.find(source);
    return found == sources.end() ? nullptr : found->second;
}
QList<Finding> listen(const Sequence& cut, const PreviewMap& sources, const QByteArray& mix,
                      const media::Work& work) {
    auto findings = creative::checkSound(mix, cut.rate) + creative::checkSoundEdits(cut, mix);
    std::map<Id, double> loudness;
    for (const auto& clip : cut.clips) {
        work.check();
        const auto source = clip.sound ? previewOf(sources, clip.audioSource().id) : nullptr;
        if (!source)
            continue;
        if (const auto level = creative::clipLoudness(clip, cut.rate, source->pcm))
            loudness[clip.id] = *level;
    }
    return findings + creative::checkLevels(cut, loudness);
}
// Decodes only the ends of a shot. The scan for broken motion reads what lies between.
QList<Finding> watchEnds(const Sequence& cut, const Clip& clip, const PreviewMap& sources,
                         const media::Work& work) {
    constexpr int joint = 12, opening = 24, endingSeconds = 5;
    const media::Work quiet{work.cancelled, {}};
    const auto shown = [&](const Clip& shot) { return creative::footageOf(shot, cut.rate).shown; };
    const auto strip = [&](const Clip& shot, Span frames) {
        const auto preview = previewOf(sources, shot.source.id);
        return preview ? media::previewStrip(*preview, frames, quiet) : media::Strip{};
    };
    const auto first = [&](const Clip& shot, int count) {
        const auto all = shown(shot);
        return strip(shot, {all.first, std::min(all.end, all.first + count)});
    };
    const auto last = [&](const Clip& shot, int count) {
        const auto all = shown(shot);
        return strip(shot, {std::max(all.first, all.end - count), all.end});
    };
    QList<Finding> findings;
    const auto head = first(clip, opening);
    const auto tail = last(clip, int(endingSeconds * clip.source.rate.fps()));
    if (auto finding = creative::checkOpening(cut, clip, head))
        findings.append(*finding);
    if (auto finding = creative::checkEnding(cut, clip, tail))
        findings.append(*finding);
    if (const auto* prior = creative::continuedFrom(cut, clip))
        findings += creative::checkJoin(cut, clip, last(*prior, joint), head);
    return findings;
}
} // namespace
QVariantMap Studio::filmCheck() const {
    // Advice about an earlier version of the cut would point to the wrong moments.
    return ready() && checkedCut == std::pair(sequenceId(), revision()) ? checkReport : QVariantMap{};
}
void Studio::applyFinding(const QString& token) {
    if (busy() || readOnly() || filmCheck().isEmpty() || !checkedFixes.contains(token))
        return;
    dispatch(Edits{checkedFixes.value(token)});
}
void Studio::invalidateFilmCheck() {
    checking.cancel();
    checkedFixes.clear();
    if (checkReport.isEmpty())
        return;
    checkReport.clear();
    emit filmChecked();
}
void Studio::stopFilmCheck() {
    checking.cancel();
    if (checkReport.value("running").toBool()) {
        checkReport.clear();
        emit filmChecked();
    }
}
void Studio::matchLoudness() {
    const auto measured = filmCheck().value("loudness", -96).toDouble();
    if (measured <= -70 || busy() || readOnly())
        return;
    // One change of volume for the whole mix keeps its balance. The limiter catches the peaks.
    const double change = std::pow(10, (onlineLoudness - measured) / 20);
    Edits edits;
    for (const auto& clip : state->view.sequence.clips) {
        if (!clip.sound)
            continue;
        auto mix = clip.mix;
        mix.gain = std::min(4., mix.gain * change);
        if (mix != clip.mix)
            edits.emplace_back(AdjustSound{clip.id, mix});
    }
    if (!limiting())
        edits.emplace_back(SetLimiter{true});
    dispatch(edits);
}
void Studio::checkFilm() {
    if (!ready() || !filmCheck().isEmpty())
        return;
    checking.cancel();
    checking = {};
    checkedCut = {sequenceId(), revision()};
    checkReport = {{"running", true}, {"percent", 0}};
    emit filmChecked();
    checkedFixes.clear();
    const auto publishReport = [this, work = checking](const QVariantMap& report,
                                                       const Fixes& fixes = {}) {
        QMetaObject::invokeMethod(this, [this, work, report, fixes] {
            if (work.cancelled->load())
                return;
            checkReport = report;
            checkedFixes = fixes;
            emit filmChecked();
        });
    };
    // The untouched preview of a single clip still holds all of its original sound.
    const Sample start = state->preview->virtualFrames ? 0 : rate().sampleAt(first());
    // The book and the transcripts can change while the scan runs, so they are read here.
    auto known =
        creative::checkCast(state->view.sequence, state->view.library, production->currentBook());
    if (const auto silent = creative::checkCaptions(state->view.sequence, state->speech))
        known.append(*silent);
    inspectors.start([work = checking, publishReport, cut = state->view.sequence,
                      preview = state->preview, sources = state->sources, files = state->view.library,
                      start, known] {
        QVariantMap report;
        Fixes fixes;
        try {
            auto findings =
                known + creative::checkPicture(cut) + creative::checkTimeline(cut) +
                creative::checkDelivery(cut, files, media::Timeline{{}, cut, files}.canvas());
            if (cut.hasAudio()) {
                // Borrow the bytes. A long mix takes hundreds of megabytes.
                const Sample kept = std::max<Sample>(0, preview->pcm.size() / 4 - start);
                const auto mix = QByteArray::fromRawData(
                    preview->pcm.constData() + 4 * std::min<Sample>(start, preview->pcm.size() / 4),
                    4 * std::min(kept, cut.rate.sampleAt(cut.length())));
                findings += listen(cut, sources, mix, work);
                report["loudness"] = media::integratedLoudness(mix, 0, mix.size() / 4);
            }
            const int total = int(cut.clips.size());
            for (int i = 0; i < total; ++i) {
                work.check();
                publishReport({{"running", true}, {"percent", 100 * i / total}});
                const auto& clip = cut.clips[size_t(i)];
                const auto source = previewOf(sources, clip.source.id);
                if (!clip.picture || !cut.visible(clip.picture->lane) || !source)
                    continue;
                const auto shown = creative::footageOf(clip, cut.rate).shown;
                if (auto finding = creative::checkMotion(clip, cut.rate,
                                                         creative::scanMotion(*source, shown, work)))
                    findings.append(*finding);
                findings += watchEnds(cut, clip, sources, work);
            }
            report["findings"] = listed(std::move(findings), cut, fixes);
        } catch (const std::exception& e) {
            report["issue"] = QString::fromUtf8(e.what());
        }
        report["running"] = false;
        publishReport(report, fixes);
    });
}
} // namespace aureon::desktop
