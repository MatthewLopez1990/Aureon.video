#include "Book.hpp"
#include <QRegularExpression>
#include <stdexcept>

namespace aureon::creative {
namespace {
using Regex = QRegularExpression;
const auto ignoreCase = Regex::CaseInsensitiveOption;
const Regex closeup(R"(\b(?:close[- ]?ups?|head[- ]?shots?|face portraits?)\b)", ignoreCase);
const Regex wide(R"(\b(?:wide|long|establishing)[- ]+(?:shots?|views?)\b)", ignoreCase);

QString withoutExclusions(QString notes) {
    static const QString angle = "(?:" + closeup.pattern() + "|" + wide.pattern() + ")";
    static const QString article = R"((?:(?:an?|any|the|extra|more)\s+)*)";
    static const Regex excluded(
        R"(\b(?:no|without|skip|omit|exclude|avoid|not|(?:do not|don['’]t)\s+(?:want|need|add|include|show|make|generate))\s+)" +
            article + angle + R"((?:\s*(?:,|and|or|/)\s*)" + article + angle + ")*",
        ignoreCase);
    return notes.replace(excluded, " ");
}
} // namespace
QString referenceTraits(QString notes) {
    // Consume a list only when two or more angle words are joined. A front pocket, a side
    // part or a mark on someone's back are identity details, not framing directions.
    static const auto angle = QStringLiteral(
        R"((?:front|back|rear|side|profile|three[- ]quarter|3/4|close[- ]?up|wide|long|from behind)(?:[- ]+(?:views?|shots?|angles?|poses?))?)");
    static const Regex list("\\b" + angle + "(?:(?:\\s*[,/&+|]\\s*|\\s+)(?:(?:and|or|also)\\s+)*" +
                                angle + ")+\\b",
                            ignoreCase);
    static const Regex format(
        R"(\b(?:(?:character|model|reference|pose|turnaround|contact)[- ]+sheets?|(?:model |character )?turn[- ]?arounds?|(?:\d+\s*[x×]\s*\d+\s*)?(?:grids?|collages?|montages?|storyboards?|triptychs?|diptychs?)|(?:multiple|different|every|all|several|three|four|five|360°?)[- ]+(?:camera )?(?:angles?|views?|poses?)|(?:front|side|back|rear|profile|three[- ]quarter)[- ]+(?:views?|shots?|angles?)|from behind|(?:all )?in (?:one|a single) (?:image|picture|frame))\b)",
        ignoreCase);
    static const Regex filler(
        R"((?:^|(?<=[.!?]))\s*(?:(?:please|i|need|give|me|show|want|create|make|draw|include|render|provide|with|to|see|in|a|the|an|it|and|as|also|of|from|each|all|views?|shots?|images?|separate|angles?)\b|[,;:\s&+/-])+(?:[.!?]|$))",
        ignoreCase);
    notes = withoutExclusions(notes);
    notes.replace(list, " ").replace(format, " ").replace(closeup, " ").replace(wide, " ");
    notes.replace(filler, " ");
    static const Regex joint(R"(^\s*(?:of|showing)\s+)", ignoreCase); // "Three views of a bird"
    notes.remove(joint);
    return notes.simplified();
}
QString shortened(const QString& text, int limit) {
    if (text.size() <= limit)
        return text;
    static const Regex sentence(R"([.!?](?=\s))");
    const auto start = text.left(limit + 1);
    const auto end = start.lastIndexOf(sentence);
    if (end >= limit / 2)
        return start.left(end + 1);
    auto words = start.left(std::max<qsizetype>(0, start.lastIndexOf(' ')));
    while (!words.isEmpty() && QStringLiteral(",;:—- ").contains(words.back()))
        words.chop(1);
    return words;
}
namespace {
QString framing(const QString& view, const QString& direction) {
    if (view == "Front")
        return "Full body, facing the camera squarely. Keep head and feet in frame.";
    static const Regex right(
        R"(\b(?:(?:fac(?:e|ing)|look(?:s|ing)?|turn(?:s|ing)?)\s+(?:(?:to|toward)\s+)?(?:the\s+)?right|right[ -](?:facing|profile))\b)",
        ignoreCase);
    if (view == "Profile")
        return right.match(direction).hasMatch()
                   ? "Full body in strict side profile, facing right. Keep head and feet in frame."
                   : "Full body in strict side profile, facing left. Keep head and feet in frame.";
    if (view == "Back")
        return "Full body seen directly from behind, facing away. Keep head and feet in frame.";
    if (view == "Closeup")
        return "Tight portrait of the face and shoulders, eyes in focus.";
    if (view == "Wide")
        return "Wide establishing view with room around the subject and clear spatial scale.";
    if (view == "Detail")
        return "Focus tightly on a distinctive material or construction detail.";
    if (view == "Lighting")
        return "Emphasize the direction, contrast and quality of the light in this location.";
    if (view == "Look")
        return "Show the palette, texture, contrast and lighting in a single coherent scene.";
    return "Show the complete object centered.";
}
QString backdropAndFrame(const QString& kind, const QString& view, const QString& aspectRatio) {
    if (kind == "Character" && (view == "Front" || view == "Profile" || view == "Back" ||
                                view == "Closeup"))
        return "Plain neutral studio backdrop with even lighting and no scenery, walls or room props.";
    if (kind == "Prop" && (view == "Main" || view == "Detail"))
        return "Isolated against a plain neutral studio backdrop with no scenery.";
    const QString frame =
        aspectRatio.isEmpty() ? QString() : QString("Compose for a %1 frame.").arg(aspectRatio);
    if (kind == "Set" && (view == "Wide" || view == "Detail" || view == "Lighting"))
        return ("Empty environment reference with no people or characters present. " + frame).trimmed();
    if (kind == "Style" && view == "Look")
        return frame;
    return {};
}
} // namespace

QStringList requestedViews(const QString& kind, const QString& notes) {
    auto views = viewsFor(kind);
    if (kind == "Character") {
        const auto included = withoutExclusions(notes);
        if (closeup.match(included).hasMatch())
            views << "Closeup";
        if (wide.match(included).hasMatch())
            views << "Wide";
    }
    return views;
}
QStringList Asset::views() const {
    auto result = requestedViews(kind, notes);
    // Editing notes must not strand an existing optional picture.
    for (const auto& v : versions)
        if (!v.removed && !result.contains(v.view))
            result.append(v.view);
    return result;
}
QString referencePrompt(const Asset& asset, const QString& view, const QString& aspectRatio) {
    if (!asset.views().contains(view))
        throw std::invalid_argument("Choose a reference view.");
    const auto traits = referenceTraits(asset.notes);
    const auto direction = asset.directions.value(view);
    const auto setting = backdropAndFrame(asset.kind, view, aspectRatio);
    return QString(
               "Create one clean film reference still for %1 %2. %3 %4 %5 %6 "
               "Use only this framing. One continuous image, one angle, no duplicate subject, "
               "panels, labels, borders or text. Preserve identity, proportions, colors and wardrobe.")
        .arg(asset.kind.toLower(), asset.name, traits, framing(view, direction), setting, direction)
        .simplified();
}
} // namespace aureon::creative
