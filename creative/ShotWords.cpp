#include "ShotWords.hpp"
#include <QHash>
#include <QSet>
#include <algorithm>

namespace aureon::creative {
using namespace providers;
namespace {
constexpr auto caseless = QRegularExpression::CaseInsensitiveOption;
QString lead(const Asset& asset) {
    return asset.name + " — ";
}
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
// How much of `traits` the text repeats from its first letter on.
qsizetype repeated(QStringView text, const QString& traits) {
    const auto end = std::ranges::mismatch(text, traits).in1;
    return end - text.begin();
}
// Takes out the lines that only describe these assets, whole or cut short, so they can be written again.
// A description someone has reworded stays.
QString undescribed(const QString& text, const QList<const Asset*>& assets) {
    QStringList kept;
    for (const auto& line : text.split('\n')) {
        QStringView rest(line);
        bool found = true;
        while (!rest.isEmpty() && found) {
            found = false;
            for (const auto* asset : assets) {
                const auto traits = referenceTraits(asset->notes);
                if (traits.isEmpty() || !rest.startsWith(lead(*asset)))
                    continue;
                const auto after = rest.mid(lead(*asset).size());
                const auto same = repeated(after, traits);
                if (same < std::min<qsizetype>(traits.size(), 30))
                    continue;
                rest = after.mid(same);
                while (!rest.isEmpty() && (rest.front() == '.' || rest.front().isSpace()))
                    rest = rest.mid(1);
                found = true;
                break;
            }
        }
        if (!rest.isEmpty() || line.isEmpty())
            kept << line;
    }
    return kept.join('\n');
}
QString soundLine(const SharedDirection& shared, const QString& prompt) {
    static const QRegularExpression played(
        R"((?<!no )\b(?:music|musicians?|songs?|sings?|singing|sang|choir|band|orchestra|piano|guitar|violin|drums?|drummer|waltz)\b)",
        caseless);
    QStringList parts;
    if (!shared.music)
        parts << (played.match(prompt).hasMatch()
                      ? "Sound: the natural sound of this scene and what is played in it, at a steady level. "
                        "No background score."
                      : "Sound: only the natural sound of this scene, at a steady level. No music, no score.");
    if (narrated(prompt))
        parts << "Narrator, the same voice in every shot: " +
                     (shared.narrator.isEmpty() ? QStringLiteral("calm, measured, close to the microphone")
                                                : shared.narrator) +
                     ".";
    else if (!shared.music)
        parts << "No narration.";
    return parts.join(' ').replace("..", ".");
}
QStringList sharedLines(const Request& q, const SharedDirection& shared) {
    QStringList lines;
    if (makesSound(q))
        lines << soundLine(shared, q.prompt);
    if (!shared.look.isEmpty())
        lines << "The look of every shot in this film: " + shared.look;
    lines.removeAll(QString());
    return lines;
}
} // namespace

QList<NamedAsset> assetNames(const Book& book) {
    static const QSet<QString> stopwords{
        "the", "and", "for", "with", "from", "into", "onto", "over", "under", "old", "new",
        "young", "little", "big", "red", "blue", "dark", "dr", "mr", "mrs", "ms", "sir", "lady",
        "captain", "king", "queen", "prof", "professor"};
    QHash<QString, int> tokenCounts;
    for (const auto& asset : book.assets)
        for (const auto& token : nameTokens(asset.name))
            ++tokenCounts[token];

    QList<NamedAsset> subjects;
    for (const auto& asset : book.assets) {
        const bool approved = std::ranges::any_of(
            asset.versions, [](const View& v) { return v.approved && !v.removed; });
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
        // Any part of a person's name can stand for them. A place or an object goes by its last word:
        // "the lantern" is the Signal Lantern, while "signal fire" is only a fire.
        auto parts = nameTokens(asset.name);
        if (asset.kind != "Character")
            parts = asset.kind == "Style" ? QStringList{} : parts.mid(parts.size() - 1);
        for (const auto& token : std::as_const(parts))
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

bool ruledOut(const QString& text, const QRegularExpressionMatch& match) {
    static const QRegularExpression before(
        R"(\b(?:without|omit|excluding|exclude|avoid|remove|no|not|do not (?:include|show))\s+(?:(?:the|any)\s+)?$)",
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression after(
        R"(^\s+(?:is\s+)?(?:off[- ]?screen|absent|not (?:present|visible|shown|in frame))\b)",
        QRegularExpression::CaseInsensitiveOption);
    return before.match(text.left(match.capturedStart())).hasMatch() ||
           after.match(text.mid(match.capturedEnd())).hasMatch();
}

int importance(const Asset& asset) {
    static const QStringList order{"Character", "Set", "Prop"};
    const auto place = order.indexOf(asset.kind);
    return place < 0 ? int(order.size()) : int(place);
}
QList<const Asset*> byImportance(QList<const Asset*> assets) {
    std::ranges::stable_sort(assets, {}, [](const Asset* asset) { return importance(*asset); });
    return assets;
}
QList<const Asset*> namedIn(const QString& text, const Book& book) {
    QList<const Asset*> found;
    for (const auto& name : assetNames(book)) {
        auto mentions = name.mention.globalMatch(text);
        while (mentions.hasNext())
            if (!ruledOut(text, mentions.next())) {
                found << name.asset;
                break;
            }
    }
    return byImportance(found);
}
QString described(QString text, const QList<const Asset*>& assets, int limit) {
    text = undescribed(text, assets);
    const auto with = [&](int longest, bool partly) {
        auto result = text;
        for (const auto* asset : assets) {
            const auto traits = shortened(referenceTraits(asset->notes), longest);
            if (traits.isEmpty() || text.contains(lead(*asset)))
                continue;
            const auto line = "\n" + lead(*asset) + traits + (QStringLiteral(".!?").contains(traits.back()) ? "" : ".");
            if (!partly || result.size() + line.size() <= limit)
                result += line;
        }
        return result;
    };
    for (int longest : {1200, 600, 360, 220, 130})
        if (const auto result = with(longest, false); result.size() <= limit)
            return result;
    return with(130, true);
}
bool narrated(const QString& prompt) {
    static const QRegularExpression voice(R"((?<!no )\b(?:narrat(?:ion|or|es|ed|ing)|voice[- ]?over)\b)", caseless);
    return voice.match(prompt).hasMatch();
}
bool spoken(const QString& prompt) {
    static const QRegularExpression talk(
        R"([“"][^”"]*\s[^”"]*[”"]|(?<!no )\b(?:says?|asks?|whispers?|shouts?|speaks?|talks?|dialogue|monologue)\b)",
        caseless);
    return narrated(prompt) || talk.match(prompt).hasMatch();
}
bool makesSound(const Request& q) {
    const auto& r = route(q.route);
    return r.audioToggle() ? q.nativeAudio : r.format.contains("native sound");
}
double takeLoudness(const Request& q) {
    return route(q.route).task == Task::Motion && !spoken(q.prompt) ? -24 : -16;
}
QString wordsFor(const Request& q, const Book& book) {
    const auto& r = route(q.route);
    if (!r.remote() || r.task != Task::Motion)
        return q.prompt;
    const bool scene = r.referenceMode == ReferenceMode::None || r.referenceMode == ReferenceMode::References;
    QList<const Asset*> assets;
    if (scene) // A start frame already shows everyone.
        for (const auto* asset : namedIn(q.prompt, book))
            if (std::ranges::none_of(q.references, [&](const Reference& ref) { return ref.asset == asset->id; }))
                assets << asset;
    // A change to a finished shot leaves the rest of it alone.
    const auto extra = r.referenceMode == ReferenceMode::VideoEdit ? QStringList{} : sharedLines(q, book.shared);
    auto lines = undescribed(q.prompt, assets).split('\n');
    lines.removeIf([&](const QString& line) { return extra.contains(line); });
    auto text = lines.join('\n');
    const auto limit = r.promptLimit();
    qsizetype room = limit - text.size();
    QString shared;
    for (const auto& line : extra)
        if (line.size() < room) {
            shared += "\n" + line;
            room -= line.size() + 1;
        }
    if (!q.references.isEmpty()) {
        auto fitted = r;
        fitted.maximumPrompt = std::max<int>(1, limit - int(shared.size()));
        text = expand(text, book, q.references, fitted);
    }
    return described(text, assets, limit - int(shared.size())) + shared;
}
} // namespace aureon::creative
