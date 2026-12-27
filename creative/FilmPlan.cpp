#include "FilmPlan.hpp"
#include "media/Codec.hpp"
#include <QHash>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace aureon::creative {
using namespace providers;
namespace {
Money cost(const Route& r, int seconds) {
    Request request;
    request.route = r.id;
    request.seconds = seconds;
    return quote(request);
}

// All catalog lengths form arithmetic progressions (including two-value choices).
// Prefer about five seconds per beat, then distribute the permitted increments evenly.
QList<int> lengths(int goal, const Route& r) {
    const int step = r.durationStep();
    for (int seconds = goal; seconds >= r.minSeconds; --seconds) {
        const int preferred = seconds <= 5 ? 1 : seconds < 9 ? 2 : std::max(3, (seconds + 2) / 5);
        int count = 0;
        const int least = (seconds + r.maxSeconds - 1) / r.maxSeconds;
        for (int n = least; n <= seconds / r.minSeconds; ++n) {
            if ((seconds - n * r.minSeconds) % step)
                continue;
            if (!count || std::abs(preferred - n) < std::abs(preferred - count))
                count = n;
        }
        if (count) {
            int units = (seconds - count * r.minSeconds) / step;
            QList<int> clips;
            for (int i = 0; i < count; ++i)
                clips << r.minSeconds + step * (units / count + (i < units % count ? 1 : 0));
            return clips;
        }
    }
    return {};
}

QString localClause(const QString& text, qsizetype matchStart) {
    if (matchStart < 0 || matchStart >= text.size())
        return text;
    static const QRegularExpression boundary(R"((?:[.!?;]\s+|,?\s+as\s+|,?\s+while\s+))",
                                             QRegularExpression::CaseInsensitiveOption);
    qsizetype start = 0;
    qsizetype end = text.size();
    auto matches = boundary.globalMatch(text);
    while (matches.hasNext()) {
        const auto m = matches.next();
        if (m.capturedEnd() <= matchStart) {
            start = m.capturedEnd();
        } else if (m.capturedStart() >= matchStart) {
            end = m.capturedStart();
            break;
        }
    }
    return text.mid(start, end - start);
}

QString bestFrame(const Asset& asset, const QString& text, qsizetype matchStart, ReferenceMode mode) {
    const auto scope = localClause(text, matchStart);
    static const QRegularExpression back(
        R"(\b(?:from behind|back view|back to (?:the )?camera|facing away)\b)",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression profile(R"(\b(?:side view|in profile|profile)\b)",
                                            QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression close(
        R"(\b(?:close[- ]?up|tight shot|close on|detail shot|portrait)\b)",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression wide(R"(\b(?:wide|long shot|establishing)\b)",
                                         QRegularExpression::CaseInsensitiveOption);
    QStringList order;
    if (back.match(scope).hasMatch())
        order << "Back";
    if (profile.match(scope).hasMatch())
        order << "Profile";
    if (close.match(scope).hasMatch())
        order << "Closeup" << "Detail";
    if (wide.match(scope).hasMatch())
        order << "Wide";
    if (mode == ReferenceMode::References && asset.kind == "Character")
        order << "Front";
    order << asset.views();
    for (const auto& view : order)
        if (asset.latest(view))
            return "@" + asset.alias + "." + view.toLower();
    return {};
}

QString cueFor(const Asset& asset, const Route& model, const QString& direction,
               qsizetype matchStart) {
    auto pin = bestFrame(asset, direction, matchStart, model.referenceMode);
    if (pin.isEmpty() || model.maxRefs > 0)
        return pin;
    const auto detail = referenceTraits(asset.notes).left(180);
    return detail.isEmpty() ? asset.name : asset.name + " — " + detail;
}

struct Subject {
    const Asset* asset;
    QRegularExpression mention;
    bool approved;
};
QStringList nameTokens(const QString& name) {
    static const QRegularExpression splitter(R"([^\p{L}\p{N}_]+)");
    QStringList unique;
    for (const auto& raw : name.split(splitter, Qt::SkipEmptyParts)) {
        const auto token = raw.toLower();
        if (!unique.contains(token))
            unique << token;
    }
    return unique;
}
QList<Subject> buildSubjects(const Book& book) {
    static const QSet<QString> stopwords{
        "the", "and", "for", "with", "from", "into", "onto", "over", "under", "old", "new",
        "young", "little", "big", "red", "blue", "dark", "dr", "mr", "mrs", "ms", "sir", "lady",
        "captain", "king", "queen", "prof", "professor"};
    QHash<QString, int> tokenCounts;
    for (const auto& asset : book.assets)
        for (const auto& token : nameTokens(asset.name))
            ++tokenCounts[token];

    QList<Subject> subjects;
    for (const auto& asset : book.assets) {
        const bool approved = std::ranges::any_of(
            asset.versions, [](const View& v) { return v.approved && !v.removed; });
        if (!approved && asset.kind != "Character")
            continue;
        QStringList forms;
        QSet<QString> seen;
        const auto addForm = [&](const QString& candidate) {
            const auto trimmed = candidate.trimmed();
            const auto key = trimmed.toLower();
            if (!trimmed.isEmpty() && !seen.contains(key)) {
                seen.insert(key);
                forms << trimmed;
            }
        };
        addForm(asset.name);
        addForm(asset.alias);
        for (const auto& token : nameTokens(asset.name))
            if (token.size() >= 3 && !stopwords.contains(token) && tokenCounts.value(token) == 1)
                addForm(token);
        std::ranges::sort(forms, [](const QString& a, const QString& b) {
            return a.size() > b.size();
        });
        QStringList escaped;
        for (const auto& form : forms)
            escaped << QRegularExpression::escape(form);
        subjects.append(
            {&asset,
             QRegularExpression("(?<![\\p{L}\\p{N}_])(?:" + escaped.join('|') + ")(?![\\p{L}\\p{N}_])",
                                QRegularExpression::CaseInsensitiveOption),
             approved});
    }
    return subjects;
}

bool excludedSubject(const QString& text, const QRegularExpressionMatch& match) {
    static const QRegularExpression before(
        R"(\b(?:without|omit|excluding|exclude|avoid|remove|no|not|do not (?:include|show))\s+(?:(?:the|any)\s+)?$)",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression after(
        R"(^\s+(?:is\s+)?(?:off[- ]?screen|absent|not (?:present|visible|shown|in frame))\b)",
        QRegularExpression::CaseInsensitiveOption);
    return before.match(text.left(match.capturedStart())).hasMatch() ||
           after.match(text.mid(match.capturedEnd())).hasMatch();
}

int kindPriority(const QString& kind) {
    if (kind == "Character")
        return 0;
    if (kind == "Set")
        return 1;
    if (kind == "Prop")
        return 2;
    return 3;
}

QString withReferences(QString text, const QList<Subject>& subjects, const Route& model,
                       const Asset*& previous) {
    // Only bind subjects that appear in this action. A personal singular pronoun can continue
    // a single unambiguous character, never replacing another named character or firing on "it"/"they".
    if (text.contains('@')) {
        previous = nullptr;
        return text;
    }
    struct Mention {
        qsizetype pos;
        const Asset* asset;
        bool approved;
    };
    QList<Mention> matched;
    for (const auto& subject : subjects) {
        auto mentions = subject.mention.globalMatch(text);
        while (mentions.hasNext()) {
            const auto match = mentions.next();
            if (excludedSubject(text, match)) {
                if (subject.asset == previous)
                    previous = nullptr;
                continue;
            }
            matched.append({match.capturedStart(), subject.asset, subject.approved});
            break;
        }
    }
    std::ranges::stable_sort(matched, {}, &Mention::pos);

    const bool hasCharacter =
        std::ranges::any_of(matched, [](const Mention& m) { return m.asset->kind == "Character"; });
    static const QRegularExpression pronoun(R"(\b(?:he|she|him|her|his|hers)\b)",
                                            QRegularExpression::CaseInsensitiveOption);
    qsizetype pronounPos = -1;
    if (previous && !hasCharacter) {
        const auto pm = pronoun.match(text);
        if (pm.hasMatch()) {
            pronounPos = pm.capturedStart();
            matched.prepend({-1, previous, true});
        }
    }

    int totalActors = 0;
    const Asset* soleApprovedActor = nullptr;
    QList<Mention> approved;
    for (const auto& m : matched) {
        if (m.asset->kind == "Character") {
            ++totalActors;
            if (m.approved)
                soleApprovedActor = m.asset;
        }
        if (m.approved)
            approved.append(m);
    }
    previous = (totalActors == 1 && soleApprovedActor) ? soleApprovedActor : nullptr;

    // Keep exact mention order when everything fits; only prioritize by kind when maxRefs
    // truncation would otherwise drop a character behind a set or prop.
    if (model.maxRefs > 0 && approved.size() > model.maxRefs) {
        std::ranges::stable_sort(approved, [](const Mention& a, const Mention& b) {
            return kindPriority(a.asset->kind) < kindPriority(b.asset->kind);
        });
        approved = approved.mid(0, model.maxRefs);
    }

    QStringList cues;
    for (const auto& m : approved) {
        const auto cue = cueFor(*m.asset, model, text, m.pos >= 0 ? m.pos : pronounPos);
        if (!cue.isEmpty() && cue != m.asset->name)
            cues << cue;
    }
    if (!cues.empty()) {
        if (model.maxRefs)
            text += "\n" + cues.join(" ");
        else
            text += "\n" + cues.mid(0, 2).join(". ");
    }
    return text;
}

bool isDirection(const QString& sentence) {
    static const QRegularExpression directions(
        R"(^(?:no (?:camera |cuts?|zoom|pan|music|titles?|subtitles?|text |movement|dialogue|sound|voice[- ]?over|special effects|close[- ]?ups?)|(?:avoid|without) (?:cuts?|zoom|pan|camera|movement)|(?:hold|keep) (?:the )?(?:camera|frame|shot) (?:still|fixed|steady|locked)|(?:locked[- ]off|static|fixed|stationary|steady) (?:tripod|camera|shot)[.!?]?$|(?:camera|framing) (?:is |stays |remains )?(?:locked|still|static|fixed|steady)))",
        QRegularExpression::CaseInsensitiveOption);
    return directions.match(sentence.trimmed()).hasMatch();
}
} // namespace

QStringList constraintsFor(const QString& story) {
    QStringList constraints;
    for (const auto& sentence :
         story.split(QRegularExpression("(?<=[.!?])\\s+|[\\n\\r]+"), Qt::SkipEmptyParts))
        if (isDirection(sentence))
            constraints << sentence.simplified();
    constraints.removeDuplicates();
    return constraints;
}

QString continueAction(const QString& action, int part, int parts, bool keepFraming) {
    static const QRegularExpression directed(
        R"(\b(?:camera|cuts?|shots?|zoom|tripod|locked[- ]?off|static|pan|dolly|tracking|close[- ]?up|wide|framing|angle|lens|profile|handheld|hold|steady|still|avoid|without)\b)",
        QRegularExpression::CaseInsensitiveOption);
    if (parts < 2 || directed.match(action).hasMatch())
        return action;

    // Each continuation stays with the same event. Phase and framing advance separately so a
    // sparse outline can sustain longer timings without inventing new people, scenery or plot.
    static const QStringList phases{"Begin just as this action starts.",
                                    "Show the early movement, continuing without a restart.",
                                    "Stay with the movement as it develops.",
                                    "Pick up the action at its midpoint.",
                                    "Continue the motion toward its stated outcome.",
                                    "Show the final movement and let the result settle."};
    static const QStringList coverage{"Use a wide composition to establish the space.",
                                      "Keep the subject centered at a natural distance.",
                                      "Frame the action from the side, preserving screen direction.",
                                      "Use a restrained push in on the main action.",
                                      "Hold a steady medium composition.",
                                      "Frame a close detail of the described motion.",
                                      "Ease back to include the immediate surroundings."};
    const auto phase = (phases.size() - 1) * part / (parts - 1);
    const QString view = keepFraming ? QString() : " " + coverage[part % coverage.size()];
    return action + " " + phases[phase] + view;
}

QString shotCue(const Asset& asset, const Route& model, const QString& direction) {
    return cueFor(asset, model, direction, -1);
}

int fitDurationToRoute(int seconds, const Route& video) {
    const int lo = video.minSeconds;
    const int hi = video.maxSeconds;
    if (hi < lo)
        return seconds;
    const int step = std::max(1, video.durationStep());
    const int clamped = std::clamp(seconds, lo, hi);
    const int lower = lo + ((clamped - lo) / step) * step;
    const int maxValid = lo + ((hi - lo) / step) * step;
    const int upper = std::min(maxValid, lower + step);
    return (clamped - lower <= upper - clamped) ? lower : upper;
}

namespace {
ShotVersion finalizeShot(ShotVersion shot, const QStringList& constraints,
                         const QList<Subject>& subjects, const Book& book, const Route& video,
                         const Asset*& previous, QString& prevScene) {
    if (shot.scene != prevScene)
        previous = nullptr;
    prevScene = shot.scene;
    for (const auto& constraint : constraints)
        if (!shot.prompt.contains(constraint, Qt::CaseInsensitive))
            shot.prompt += " " + constraint;
    shot.prompt = withReferences(shot.prompt, subjects, video, previous);
    media::ensure(shot.prompt.size() <= 3500, "One shot exceeds 3,500 characters. Choose a shorter "
                                              "passage or allow more time for this section.");
    shot.references = book.resolve(shot.prompt);
    return shot;
}
} // namespace

QString withoutPictures(const Book& book, const QString& text, const QString& alias) {
    static const QRegularExpression mention(mentionPattern);
    QStringList output;
    for (const auto& line : text.split('\n')) {
        const bool pinsOnly =
            line.contains(mention) && QString(line).remove(mention).trimmed().isEmpty();
        QString result;
        qsizetype offset = 0;
        auto matches = mention.globalMatch(line);
        while (matches.hasNext()) {
            const auto match = matches.next();
            const auto name = match.captured(1);
            if (!alias.isEmpty() && alias.compare(name, Qt::CaseInsensitive))
                continue;
            const auto asset = std::ranges::find_if(book.assets, [&](const Asset& a) {
                return a.alias.compare(name, Qt::CaseInsensitive) == 0;
            });
            result += line.mid(offset, match.capturedStart() - offset);
            const auto label = asset == book.assets.end() ? name : asset->name;
            // An inline mention is a grammatical subject. The planner also appends
            // separate lines of image pins, which can be removed as a unit.
            if (!pinsOnly ||
                (alias.isEmpty() && !output.join('\n').contains(label, Qt::CaseInsensitive) &&
                 !result.contains(label, Qt::CaseInsensitive)))
                result += label;
            offset = match.capturedEnd();
        }
        result += line.mid(offset);
        if (!pinsOnly || !result.trimmed().isEmpty())
            output << (pinsOnly ? result.simplified() : result);
    }
    return output.join('\n').trimmed();
}
QList<ShotVersion> bindShots(const QList<ShotVersion>& beats, const Book& book, const Route& video,
                             const QString& story, const QSet<int>& directed, bool textOnly) {
    media::ensure(!beats.empty(), "Choose a playable film length.");
    QList<ShotVersion> output;
    const auto subjects = textOnly ? QList<Subject>{} : buildSubjects(book);
    const auto constraints = constraintsFor(story);
    const Asset* previous = nullptr;
    QString prevScene;
    for (auto shot : beats) {
        shot.seconds = std::clamp(shot.seconds, 1, 30);
        if (directed.contains(int(output.size()))) {
            shot.references = book.resolve(shot.prompt);
            output << shot;
            previous = nullptr;
            continue;
        }
        if (textOnly || !video.maxRefs)
            shot.prompt = withoutPictures(book, shot.prompt);
        output << finalizeShot(std::move(shot), constraints, subjects, book, video, previous,
                               prevScene);
    }
    return output;
}

FilmPlan planFilm(int seconds, const QString& video, const QString& image, int count, Money limit,
                  Exposure held) {
    const auto& motion = route(video);
    const auto& still = route(image);
    media::ensure(motion.task == Task::Motion && still.task == Task::Image && seconds >= 1 &&
                      seconds <= 1800 && count >= 0 && count <= 2500,
                  "Choose a film length from one second to thirty minutes and valid models.");
    FilmPlan result;
    const auto perImage = cost(still, 0);
    result.images = count && perImage < 0 ? -1 : count * perImage;
    int target = std::max(seconds, motion.minSeconds);
    if (limit >= 0 && (motion.api() || (count && still.api()))) {
        if (held.unknown || result.images < 0 || motion.unitCost < 0) {
            result.issue = "A price is unknown. Choose a priced model or a local storyboard.";
            return result;
        }
        auto balance = limit - held.settled - held.reserved - result.images;
        if (balance < cost(motion, motion.minSeconds)) {
            result.issue = "The remaining budget cannot cover this plan. Choose a lower rate or a local "
                           "storyboard.";
            return result;
        }
        if (motion.unitCost > 0 && motion.unit == "second")
            target = int(std::min<Money>(target, balance / motion.unitCost));
    }
    result.clips = lengths(target, motion);
    for (int length : result.clips) {
        result.seconds += length;
        if (result.video >= 0)
            result.video += cost(motion, length);
    }
    return result;
}

QList<ShotVersion> fitShots(const QList<ShotVersion>& beats, const QList<int>& clips, const Book& book,
                            const Route& video, const QString& story) {
    media::ensure(!beats.empty() && !clips.empty(), "Choose a playable film length.");
    QList<ShotVersion> output;
    const int count = int(clips.size());
    const auto subjects = buildSubjects(book);
    const Asset* previous = nullptr;
    QString prevScene;
    const auto constraints = constraintsFor(story);
    auto actions = beats;
    if (!constraints.isEmpty()) {
        actions.removeIf(
            [&](const ShotVersion& beat) { return constraints.contains(beat.prompt.simplified()); });
        if (actions.isEmpty())
            actions = beats;
    }
    for (int i = 0; i < count; ++i) {
        const auto start = i * actions.size() / count;
        const auto end = (i + 1) * actions.size() / count;
        auto shot = actions.at(start);
        shot.seconds = clips[i];
        if (count > actions.size()) {
            const auto first = (start * count + actions.size() - 1) / actions.size();
            const auto last = ((start + 1) * count + actions.size() - 1) / actions.size();
            shot.title = QString::number(i + 1) + " · " + shot.title.left(88);
            if (constraints.isEmpty())
                shot.prompt = continueAction(shot.prompt, int(i - first), int(last - first));
        } else if (end - start > 1) {
            QStringList combined;
            for (auto n = start; n < end; ++n)
                combined << actions.at(n).prompt;
            shot.prompt = combined.join(" ");
        }
        output << finalizeShot(std::move(shot), constraints, subjects, book, video, previous,
                               prevScene);
    }
    return output;
}
} // namespace aureon::creative
