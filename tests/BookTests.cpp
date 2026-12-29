#include "Checks.hpp"
#include "creative/Artwork.hpp"
#include "creative/Book.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QTemporaryDir>
using namespace aureon;
using namespace aureon::creative;

namespace {
void referencesForMotion() {
    check(requestedViews("Character", "No close-ups or wide shots. A blue coat.") ==
                  viewsFor("Character") &&
              requestedViews("Character", "A red scarf, without a headshot. No long shot.") ==
                  viewsFor("Character"),
          "Negated optional views must not add charges");
    check(requestedViews("Character", "No hat. Include a close-up but skip the wide shot.") ==
              QStringList{"Front", "Profile", "Back", "Closeup"},
          "A negative trait cannot suppress a separately requested shot size");
    Book book;
    const auto actor =
        book.addAsset("Character", "River",
                      "A traveler with side-swept hair, a back tattoo and a blue front pocket. "
                      "Give me front, back, side, close-up and long shot in a 3x2 grid.");
    const auto& subject = book.asset(actor);
    check(subject.views() == QStringList{"Front", "Profile", "Back", "Closeup", "Wide"},
          "Extra camera distances requested by the user become individual views");
    check(subject.notes.endsWith("3x2 grid."), "Do not rewrite the user's own notes");
    for (const auto& view : subject.views()) {
        const auto direction = referencePrompt(subject, view);
        check(direction.contains("side-swept hair") && direction.contains("back tattoo") &&
                  direction.contains("blue front pocket") && !direction.contains("3x2") &&
                  !direction.contains("front, back") && direction.contains("one", Qt::CaseInsensitive),
              "Single-view direction preserves traits but strips collage instructions");
    }
    check(referencePrompt(subject, "Profile").contains("profile") &&
              referencePrompt(subject, "Back").contains("behind") &&
              referencePrompt(subject, "Closeup").contains("face"),
          "Each view gives the model a specific camera position");
    rejects([&] { referencePrompt(subject, "Invalid"); }, "view");
    check(!book.hasPictures(), "Text-only assets do not satisfy the story gate");
    book.directView(actor, "Profile", "Face right, silver earring.");
    auto separate = Book::parse(book.encode());
    const auto& edited = separate.asset(actor);
    check(referencePrompt(edited, "Profile").contains("silver earring") &&
              !referencePrompt(edited, "Profile").contains("facing left") &&
              !referencePrompt(edited, "Back").contains("earring") &&
              !referencePrompt(edited, "Front").contains("earring"),
          "Per-view instructions persist and never leak between angles");
    book.directView(actor, "Profile", "Bright light, facing left, head upright.");
    check(referencePrompt(book.asset(actor), "Profile").contains("facing left") &&
              !referencePrompt(book.asset(actor), "Profile").contains("facing right"),
          "Bright and upright are not camera directions");
    rejects([&] { book.directView(actor, "Main", "Wrong type"); }, "view");
    rejects([&] { book.directView(actor, "Profile", QString(1001, 'x')); }, "1,000");
    const auto hash = QString(64, 'd');
    const auto front = book.offer(actor, "Front", hash, "Generated");
    check(!book.hasPictures(), "An unselected import cannot silently become a video reference");
    book.approve(front);
    check(book.hasPictures(), "A usable frame unlocks planning");
    const auto id = book.saveShot({}, "Intro", "Follow @River.front", 4);
    book.removeView(front);
    auto reopened = Book::parse(book.encode());
    check(!reopened.hasPictures() && !reopened.asset(actor).latest("Front", false) &&
              reopened.shot(id).current().references.first().version == front &&
              reopened.outdated(reopened.shot(id)),
          "Deleting a view removes it from new work without breaking existing pins");
    rejects([&] { reopened.approve(front); }, "view");
    rejects([&] { reopened.resolve("@River.front"); }, "approve");
    auto replacement = reopened.offer(actor, "Front", hash, "New");
    reopened.approve(replacement);
    check(reopened.version(replacement).number == 2 && !reopened.encode().isEmpty(),
          "Replacement versions never reuse deleted version numbers");
    reopened.describeAsset(actor, "River", "Blue coat. Turnaround sheet: front back and side views.");
    const auto clean = referencePrompt(reopened.asset(actor), "Front");
    check(clean.contains("Blue coat") && !clean.contains("Turnaround") &&
              !clean.contains("front back") && reopened.asset(actor).views().size() == 3,
          "A standard turnaround uses three clean separate views");
}
void longStory(const QString& root) {
    Book book;
    book.script("The original story.");
    QString page = QString(4000, 'a');
    for (int i = 0; i < 300; ++i)
        book.draft(page += "One more sentence here. ");
    check(book.scriptText() == page && book.scripts.first() == "The original story.",
          "Typing keeps the newest text and the version before it");
    check(book.scripts.size() < 30, "Pauses while typing do not each become a version");
    book.script("A suggestion.");
    book.draft("A suggestion, edited.");
    check(book.scripts.contains("A suggestion."), "Typing never replaces a version saved on purpose");

    auto project = Project::create(root + "/Long.aureon", "Long");
    auto saved = Book::open(*project);
    for (int i = 0; i < 1200; ++i)
        saved.script(QString(30000, QChar(0x4e00 + i)));
    const auto newest = saved.scriptText();
    saved.addAsset("Character", "Mika", "");
    saved.store(*project);
    auto reopened = Book::open(*project);
    check(reopened.scriptText() == newest && reopened.scripts.size() > 20 && reopened.assets.size() == 1,
          "A long history gives up its oldest versions instead of blocking every save");
}
void names() {
    Book book;
    const auto noa = book.addAsset("Character", "Ноа", ""), forest = book.addAsset("Set", "Лес", "");
    const auto jose = book.addAsset("Character", "José", ""),
               jos = book.addAsset("Character", "Jos", "");
    check(book.asset(noa).alias != book.asset(forest).alias &&
              book.asset(jose).alias != book.asset(jos).alias,
          "Names in any alphabet get their own mention");
    book.validate();
    book.describeAsset(forest, "森", "");
    rejects([&] { book.addAsset("Prop", "ноа", ""); }, "already used");
    rejects([&] { book.describeAsset(forest, "Jos", ""); }, "already used");
}
void exercise(const QString& root) {
    auto project = Project::create(root + "/Noah.aureon", "Before the Rain");
    auto picture = study("Set", "Detail", "Deck", 2);
    check(picture.save(root + "/test.webp", "WEBP") &&
              loadPicture(root + "/test.webp").size() == picture.size(),
          "Import a WebP offered by the reference picker");
    auto book = Book::open(*project);
    book.script("Noah carries a hammer across the deck.");
    const auto actor = book.addAsset("Character", "Noah", "Linen and a gray beard.");
    const auto set = book.addAsset("Set", "Ark Deck", "Wet timber");
    const auto prop = book.addAsset("Prop", "Hammer", "Right hand");
    const auto style = book.addAsset("Style", "Light", "Dusk");
    rejects([&] { book.resolve("Meet @Noah."); }, "approve");
    rejects([&] { book.resolve("Meet @Nobody"); }, "Unknown");
    rejects([&] { book.addAsset("Character", "NOAH", ""); }, "already");
    rejects([&] { book.addAsset("Unsupported", "Bad", ""); }, "type");
    for (auto& asset : book.assets)
        for (auto view : viewsFor(asset.kind)) {
            const auto hash = storeReference(project->folder(), study(asset.kind, view, asset.name, 1));
            auto offered = book.offer(asset.id, view, hash, "Sample");
            check(!book.version(offered).approved, "Candidate must be explicitly approved");
            book.approve(offered);
            check(book.version(offered).approved, "Approve exact view");
            check(QFile::exists(referencePath(project->folder(), hash)), "Managed PNG reference");
        }
    check(book.resolve("@Noah @ArkDeck @Hammer @Noah.profile").size() == 8,
          "Whole assets include every approved view exactly once");
    const auto line = QString("Follow @Noah on @ArkDeck.wide with @Hammer.main. Hold @Noah.profile.");
    auto refs = book.resolve(line);
    check(refs.size() == 5 && book.resolve("@Noah.front @Light").size() == 2,
          "Named views and duplicate mentions resolved");
    auto shot = book.saveShot({}, "Follow", line, 5);
    auto revision = book.shot(shot).current();
    check(revision.references == refs, "Pin all five references");
    auto changed = book.offer(
        actor, "Profile", storeReference(project->folder(), study("Character", "Profile", "Noah", 2)),
        "Replacement");
    check(!book.outdated(book.shot(shot)), "Unapproved replacement does not change references");
    book.approve(changed);
    check(book.outdated(book.shot(shot)) && book.shot(shot).current().references == refs,
          "Replacement leaves prior shot immutable");
    book.saveShot(shot, "Follow", line, 5);
    check(book.shot(shot).history.size() == 2 && !book.outdated(book.shot(shot)) &&
              book.shot(shot).current().references[1].version == changed,
          "Repin explicitly");
    Take earlier;
    earlier.id = fresh();
    earlier.operation = fresh();
    earlier.shot = shot;
    earlier.revision = 1;
    earlier.route = "local.motion";
    earlier.digest = QString(64, 'a');
    earlier.suffix = "mov";
    earlier.label = "Earlier";
    earlier.prompt = line;
    earlier.references = refs;
    check(book.attach(earlier) && !book.attach(earlier),
          "Completion keyed by operation and output index");
    check(book.takes.front().late && book.shot(shot).choice.isEmpty(),
          "Late takes have no automatic selection");
    auto alternate = earlier;
    alternate.id = fresh();
    alternate.operation = fresh();
    alternate.revision = 2;
    alternate.references = book.shot(shot).current().references;
    check(book.attach(alternate), "Two immutable takes");
    book.choose(shot, alternate.id);
    book.describeAsset(actor, "Noah at dawn", "Keep the same linen robe.");
    check(book.asset(actor).alias == "Noah" && book.resolve(line) == alternate.references,
          "Display name and notes can change without renaming an existing mention");
    rejects([&] { book.describeAsset(actor, "Hammer", ""); }, "already");
    book.restoreShot(shot, 1);
    check(book.shot(shot).number() == 3 && book.shot(shot).current().references == refs &&
              book.outdated(book.shot(shot)) && book.shot(shot).choice == alternate.id,
          "Restore a prior version with pinned references as a new draft without changing the selected "
          "take");
    rejects([&] { book.restoreShot(shot, 7); }, "version");
    book.restoreShot(shot, 2);
    check(book.shot(shot).number() == 4 && !book.outdated(book.shot(shot)),
          "Previous versions survive a restore");

    auto next = book.saveShot({}, "Strike", "The strike", 3);
    book.reorder(next, -1);
    check(book.shots.first().id == next, "Shot order can change");
    book.archive(shot);
    auto lost = alternate;
    lost.operation = fresh();
    lost.id = fresh();
    check(book.attach(lost) && book.takes.last().late, "A late result does not revive a removed card");
    book.store(*project);
    const auto original = project->read().sequence;
    auto restored = Book::open(*project);
    check(restored.takes.size() == 3 && restored.shot(shot).archived &&
              restored.takes.first().references == refs,
          "Shot history and takes survive restart");
    check(restored.assets.size() == 4 &&
              restored.scriptText() == "Noah carries a hammer across the deck.",
          "Script and assets persist");
    check(project->read().sequence == original && original.revision == 0,
          "Production data never mutates a cut");
    rejects([&] { referencePath(project->folder(), "../../oops"); }, "reference");
    rejects([&] { Book::parse("{\"version\":99}"); }, "version");
    check(restored.asset(actor).name == "Noah at dawn" && restored.asset(actor).alias == "Noah",
          "Renamed asset survives a restart");
    Q_UNUSED(set);
    Q_UNUSED(prop);
    Q_UNUSED(style);
}
void aspectAndScenePersistence(const QString& root) {
    check(aspectRatios().size() == 5 && validAspectRatio("16:9") && validAspectRatio("21:9") &&
              validAspectRatio("4:3") && validAspectRatio("1:1") && validAspectRatio("9:16") &&
              !validAspectRatio("3:2") && !validAspectRatio("auto"),
          "Canonical aspect ratio set");
    check(normalizeAspectRatio("") == "16:9" && normalizeAspectRatio("9:16") == "9:16" &&
              aspectSpec("9:16").frame720 == QSize(720, 1280) &&
              aspectSpec("16:9").frame720 == QSize(1280, 720) &&
              aspectSpec("1:1").frame720 == QSize(720, 720) &&
              aspectSpec("4:3").frame720 == QSize(960, 720) &&
              aspectSpec("21:9").frame720 == QSize(1280, 548),
          "Aspect spec normalization and 720p dimensions");
    rejects([] { normalizeAspectRatio("3:2"); }, "aspect");

    Book legacy = Book::parse(R"({"version":1,"assets":[],"shots":[],"takes":[],"scripts":[]})");
    check(legacy.aspectRatio == "16:9", "Legacy book defaults to widescreen 16:9");

    auto project = Project::create(root + "/Aspect.aureon", "Aspect");
    auto book = Book::open(*project);
    check(book.aspectRatio == "16:9", "New book defaults to 16:9");
    rejects([&] { book.setAspectRatio("5:4"); }, "aspect");
    book.setAspectRatio("9:16");
    const auto shotId = book.saveShot({}, "Opening", "Rain falls on the pier.", 6, "Scene 1 · Pier");
    check(book.shot(shotId).current().scene == "Scene 1 · Pier", "Scene label saved on shot");
    book.saveShot(shotId, "Opening", "Rain falls harder.", 6, "Scene 1 · Harbor");
    check(book.shot(shotId).number() == 2 && book.shot(shotId).current().scene == "Scene 1 · Harbor",
          "Updating scene creates a new revision");
    book.restoreShot(shotId, 1);
    check(book.shot(shotId).current().scene == "Scene 1 · Pier", "Restoring preserves scene label");
    rejects([&] { book.saveShot({}, "Bad", "Prompt", 5, QString(101, 's')); }, "scene");
    book.store(*project);

    auto reopened = Book::open(*project);
    book.share({"  Soft amber light,\n fine grain ", "A calm woman, close and dry", true});
    const auto together = Book::parse(book.encode()).shared;
    check(together == SharedDirection{"Soft amber light, fine grain", "A calm woman, close and dry", true} &&
              Book::parse(legacy.encode()).shared == SharedDirection{} && !legacy.encode().contains("shared"),
          "What every shot shares stays with the project, and older projects stay as they were");
    rejects([&] { book.share({QString(321, 'x'), {}, false}); }, "320");
    rejects([&] { book.share({"Like @River.front", {}, false}); }, "images");
    check(reopened.aspectRatio == "9:16" &&
              reopened.shot(shotId).current().scene == "Scene 1 · Pier",
          "Aspect ratio and scene labels survive round-trip");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([] {
        QTemporaryDir temp;
        check(temp.isValid(), "Test area");
        referencesForMotion();
        exercise(temp.path());
        longStory(temp.path());
        names();
        aspectAndScenePersistence(temp.path());
    });
}
