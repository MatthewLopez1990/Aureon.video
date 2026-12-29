#include "Checks.hpp"
#include "creative/Assistant.hpp"
#include "creative/FilmPlan.hpp"
#include "creative/ShotWords.hpp"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QSet>
#include <QTemporaryDir>
using namespace aureon;
using namespace aureon::creative;
namespace {
void planning() {
    const auto simple = templateSuggestion("outline", "Mara repairs her boat.");
    const auto cast = templateSuggestion("assets", simple.text);
    check(cast.assets.first().name == "Mara" && cast.assets.first().notes.contains("boat"),
          "Outline headings are not mistaken for characters");
    const auto outline = templateSuggestion(
        "outline", "Rain falls. A traveler hears a bell. She finds shelter. The sun returns.");
    check(outline.kind == "outline" && outline.shots.isEmpty() &&
              outline.text.contains("hears a bell") && outline.text.contains("finds shelter") &&
              !outline.text.contains("camera") && !outline.text.contains("shot"),
          "An outline keeps story beats without camera instructions");
    check(writingPrompt("outline", "Fog").instruction.contains("outline") &&
              pastedSuggestion("outline", "A light returns.").text == "A light returns.",
          "An outline can come from either a connected or manual writer");
    using namespace providers;
    const auto plan = planFilm(300, "runway.gen45", "fal.flux", 3, 30000000, {1000000, 2000000, 0});
    check(plan.images == 3 * 6000 && plan.seconds == 224 && plan.video == 224 * 120000 &&
              plan.total() <= 27000000 && plan.seconds < 300,
          "A thirty-dollar cap includes images and existing held and settled charges");
    for (const auto& route : catalog()) {
        if (route.task != Task::Motion)
            continue;
        for (int goal : {1, 9, 11, 15, 32, 1800}) {
            const auto estimate = planFilm(goal, route.id, "local.study", 0, -1, {});
            int sum = 0;
            for (int duration : estimate.clips) {
                check(validDuration(route, duration), "Each shot length is supported by its route");
                sum += duration;
            }
            check(sum > 0 && sum == estimate.seconds && sum <= std::max(goal, route.minSeconds),
                  "Use the longest feasible runtime without inventing partial clips");
        }
    }
    check(planFilm(16, "wavespeed.wan", "local.study", 0, -1, {}).seconds == 16 &&
              planFilm(13, "fal.ltx", "local.study", 0, -1, {}).seconds == 12,
          "Respect discrete clip lengths and even steps");
    check(!planFilm(12, "luma.ray", "local.study", 0, 30000000, {}).issue.isEmpty() &&
              !planFilm(12, "fal.kling", "local.study", 0, 0, {}).issue.isEmpty() &&
              !planFilm(12, "fal.kling", "local.study", 0, 30000000, {0, 0, 1}).issue.isEmpty(),
          "Unknown prices, unknown liabilities and zero dollars fail closed");
    check(planFilm(15, "local.story", "chatgpt.image", 3, 0, {0, 0, 1}).seconds == 15,
          "Local and plan usage work without an API allowance");
    Book book;
    auto id = book.addAsset("Character", "River", "Blue traveler");
    book.approve(book.offer(id, "Front", QString(64, 'a'), "Import"));
    auto draft = templateSuggestion("shots", "River arrives. Rain falls. The fog lifts.");
    const auto timing = planFilm(35, "fal.animate", "local.study", 0, -1, {});
    const auto shots = fitShots(draft.shots, timing.clips, book, route("fal.animate"));
    check(shots.size() == timing.clips.size() && shots.size() > 3 &&
              shots.first().prompt.contains("River arrives") &&
              shots.last().prompt.contains("fog lifts") && shots.first().prompt != shots.at(1).prompt,
          "Longer plans retain the opening and ending with varied framing");
    check(shots.first().references.size() == 1 && shots.last().references.empty(),
          "Do not silently attach the first character image to an unrelated landscape");
    check(shotCue(book.asset(id), route("fal.animate"), "Move closer") == "@River.front" &&
              shotCue(book.asset(id), route("fal.kling"), "") == "River — Blue traveler",
          "A manual mention chooses a clean frame or plain description for the active route");
    const auto words = fitShots(draft.shots, {4, 5, 3}, book, route("fal.kling"));
    check(!words.first().prompt.contains('@') && words.first().prompt.contains("Blue traveler"),
          "Text-only video uses the related character description without sending images");
}
void faithfulShots() {
    using namespace providers;
    Book book;
    auto add = [&](const QString& name) {
        const auto id = book.addAsset("Character", name, "Teal coat");
        book.approve(book.offer(id, "Front", QString(64, 'a'), "Sample"));
        book.approve(book.offer(id, "Back", QString(64, 'b'), "Sample"));
        return id;
    };
    add("Al");
    const auto mira = add("Mira");
    const auto draft = templateSuggestion(
        "shots", "Mira walks into the gallery. She turns away. An empty hall at dawn.");
    const auto pinned = fitShots(draft.shots, {4, 4, 4}, book, route("fal.animate"));
    check(pinned[0].references.size() == 1 && pinned[0].references[0].asset == mira &&
              pinned[1].references.size() == 1 && pinned[1].references[0].asset == mira &&
              pinned[2].references.isEmpty(),
          "Word-level matches and pronouns follow the named subject, not the first item or a substring");
    const auto plain = fitShots(draft.shots, {4, 4, 4}, book, route("fal.kling"));
    check(plain[0].prompt.contains("Mira — Teal coat") && !plain[0].prompt.contains("Al —") &&
              plain[1].prompt.contains("Mira — Teal coat") && !plain[2].prompt.contains("Teal coat"),
          "Add only the applicable subject’s visual details to text-only video");
    const QString emptyScene = "A wide shot of the harbor without Mira.";
    const auto excluded =
        fitShots(templateSuggestion("shots", emptyScene).shots, {4}, book, route("local.story"));
    check(excluded[0].references.isEmpty() && excluded[0].prompt == emptyScene,
          "Excluding a person never adds their picture");
    const QString precise = "A child follows a kite. No zoom or panning. Hold the camera still.";
    auto precisePlan = fitShots(templateSuggestion("shots", precise).shots, {5, 5}, book,
                                route("local.story"), precise);
    for (const auto& item : precisePlan)
        check(item.prompt.contains("follows a kite") && item.prompt.contains("No zoom") &&
                  item.prompt.contains("Hold the camera still."),
              "Camera instructions remain constraints on the action, never disconnected shots");
    const QString locked = "Locked-off tripod, one wide shot of the shore, no cuts or zoom.";
    const auto fixed = fitShots(templateSuggestion("shots", locked).shots, {4, 4, 4, 4, 4}, book,
                                route("local.story"), locked);
    for (const auto& shot : fixed)
        check(shot.prompt == locked && shot.references.isEmpty(),
              "Preserve explicit camera and negative directions");
    auto longStory = QString(
        "Mira opens a gate. A cyclist stops nearby. The bell rings. The rider waves. They leave.");
    auto compressed = fitShots(templateSuggestion("shots", longStory).shots, {5, 5}, book,
                               route("fal.kling"), longStory);
    const auto both = compressed[0].prompt + compressed[1].prompt;
    for (const auto& fragment : longStory.split(". ", Qt::SkipEmptyParts))
        check(both.contains(fragment), "Timing changes must retain every requested action");
    const auto longDescription = QString(1400, 'm') + " keep the blue boat.";
    const auto original = templateSuggestion("shots", longDescription);
    const auto retained = fitShots(original.shots, {8}, book, route("local.story"));
    check(retained[0].prompt.endsWith("keep the blue boat."),
          "Never silently truncate the end of a description");
    check(templateSuggestion("scene", "Mira waits. She hears steps. The door opens.")
                  .text.contains("hears steps") &&
              !templateSuggestion("scene", "Mira waits.").text.contains("camera", Qt::CaseInsensitive),
          "Story expansion does not insert invented camera work or omit plot points");
    const QString sketch = "Mira crosses a bridge. She raises the lantern. The fog clears.";
    for (int length : {60, 180}) {
        const auto target = planFilm(length, "fal.kling", "local.study", 0, -1, {});
        auto plan = fitShots(templateSuggestion("shots", sketch).shots, target.clips, book,
                             route("fal.kling"), sketch);
        QSet<QString> prompts;
        int runtime = 0;
        for (const auto& shot : plan) {
            runtime += shot.seconds;
            prompts.insert(shot.prompt);
            check(shot.prompt.contains("bridge") || shot.prompt.contains("lantern") ||
                      shot.prompt.contains("fog"),
                  "Each long-plan card keeps a concrete action from the story");
        }
        check(runtime == length && plan.size() == target.clips.size() && prompts.size() == plan.size(),
              "One- and three-minute sketches produce distinct camera directions throughout");
    }
}
void bindingAndScenes() {
    using namespace providers;
    Book book;
    auto addApproved = [&](const QString& kind, const QString& name, const QStringList& views,
                           const QString& notes = "Distinct look") {
        const auto id = book.addAsset(kind, name, notes);
        for (const auto& view : views)
            book.approve(book.offer(id, view, QString(64, 'a'), "Sample"));
        return id;
    };
    const auto alice = addApproved("Character", "Alice", {"Front", "Back"});
    const auto elena = addApproved("Character", "Dr. Elena Vance", {"Front", "Back"});
    book.addAsset("Character", "Bob", "Green jacket");

    const auto& refRoute = route("fal.wan-reference");
    const auto plain =
        bindShots({{"Enter", "@Alice.front steps onto the pier.", 4, {}, {}}}, book, route("fal.kling"));
    check(plain.first().references.empty() && plain.first().prompt.contains("Alice") &&
              !plain.first().prompt.contains('@'),
          "Text routes turn explicit image cues into words");
    check(withoutPictures(book, "Hold on the water.\n@Alice.back", "Alice") == "Hold on the water." &&
              withoutPictures(book, "Alice watches.\n@Alice.front turns.") ==
                  "Alice watches.\nAlice turns." &&
              withoutPictures(book, "Alice runs.\n@Alice.front @Alice.back") == "Alice runs.",
          "Detach standalone pins without inserting extra words or breaking inline directions");
    const auto lantern = bindShots(
        {{"Enter", "Alice steps onto the pier.", 4, {}, {}},
         {"Lantern", "A lantern flickers. It casts shadows.", 5, {}, {}}},
        book, refRoute);
    check(lantern[0].references.size() == 1 && lantern[0].references[0].asset == alice &&
              lantern[1].references.isEmpty(),
          "Inanimate 'it' never carries over a character");

    const auto elenaSwap = bindShots(
        {{"Alice", "Alice opens the chart.", 4, {}, {}},
         {"Elena", "Elena steps forward and checks the compass.", 5, {}, {}},
         {"Follow", "She glances toward the fog.", 4, {}, {}}},
        book, refRoute);
    check(elenaSwap[1].references.size() == 1 && elenaSwap[1].references[0].asset == elena &&
              elenaSwap[2].references.size() == 1 && elenaSwap[2].references[0].asset == elena,
          "Unique first-name token binds Elena and carries her forward without swapping Alice");

    const auto unapproved = bindShots(
        {{"Alice", "Alice waits by the door.", 4, {}, {}},
         {"Bob", "Bob knocks softly.", 4, {}, {}},
         {"He", "He steps back into the rain.", 4, {}, {}}},
        book, refRoute);
    check(unapproved[0].references.size() == 1 && unapproved[0].references[0].asset == alice &&
              unapproved[1].references.isEmpty() && unapproved[2].references.isEmpty(),
          "Unapproved character suppresses carryover of the previous character");

    Book family;
    const auto elenaV = family.addAsset("Character", "Elena Vance", "Silver coat");
    const auto marcusV = family.addAsset("Character", "Marcus Vance", "Black coat");
    family.approve(family.offer(elenaV, "Front", QString(64, 'c'), "Sample"));
    family.approve(family.offer(marcusV, "Front", QString(64, 'd'), "Sample"));
    const auto surname = bindShots(
        {{"Ambiguous", "Vance crosses the courtyard.", 4, {}, {}},
         {"Elena", "Elena unlocks the door.", 4, {}, {}},
         {"Marcus", "Marcus waits by the gate.", 4, {}, {}}},
        family, refRoute);
    check(surname[0].references.isEmpty() && surname[1].references.size() == 1 &&
              surname[1].references[0].asset == elenaV && surname[2].references.size() == 1 &&
              surname[2].references[0].asset == marcusV,
          "Shared surnames do not cross-match while unique first names match cleanly");

    const auto splitViews = bindShots(
        {{"Split", "Close-up of Alice as Elena walks away from behind.", 5, {}, {}}}, book, refRoute);
    check(splitViews[0].prompt.contains("@Alice.front") &&
              !splitViews[0].prompt.contains("@Alice.back") &&
              splitViews[0].prompt.contains("@DrElenaVance.back"),
          "Clause-local framing picks Alice front and Elena back instead of bleeding across clauses");

    const auto preserved = bindShots(
        {{"S1A", "Alice enters the hall.", 3, {}, "Scene 1 · Hall"},
         {"S1B", "She pauses by the stair.", 8, {}, "Scene 1 · Hall"},
         {"S2A", "She looks out over the harbor.", 6, {}, "Scene 2 · Harbor"},
         {"S2B", "Waves break against stone.", 4, {}, "Scene 2 · Harbor"}},
        book, refRoute);
    check(preserved.size() == 4 && preserved[0].seconds == 3 && preserved[1].seconds == 8 &&
              preserved[2].seconds == 6 && preserved[3].seconds == 4 &&
              preserved[0].scene == "Scene 1 · Hall" && preserved[2].scene == "Scene 2 · Harbor" &&
              preserved[0].references.size() == 1 && preserved[1].references.size() == 1 &&
              preserved[2].references.isEmpty() && preserved[3].references.isEmpty(),
          "bindShots preserves exact count, scenes and durations while resetting carryover per scene");

    check(fitDurationToRoute(5, route("fal.ltx")) == 6 &&
              fitDurationToRoute(7, route("fal.ltx")) == 6 &&
              fitDurationToRoute(8, route("fal.ltx")) == 8 &&
              fitDurationToRoute(7, route("replicate.seedance")) == 5 &&
              fitDurationToRoute(8, route("replicate.seedance")) == 10 &&
              fitDurationToRoute(6, route("wavespeed.wan")) == 5 &&
              fitDurationToRoute(7, route("wavespeed.wan")) == 8 &&
              fitDurationToRoute(7, route("luma.ray")) == 5 &&
              fitDurationToRoute(1, route("fal.kling")) == 3 &&
              fitDurationToRoute(30, route("fal.kling")) == 15,
          "fitDurationToRoute rounds to nearest valid duration and tie-breaks shorter");

    // Mention order preserved when all fit; maxRefs truncation prioritizes Character over Set/Prop.
    Book crowded;
    const auto pier = crowded.addAsset("Set", "Pier", "Weathered wood");
    const auto lamp = crowded.addAsset("Prop", "Lamp", "Brass lantern");
    const auto coat = crowded.addAsset("Prop", "Coat", "Oilskin coat");
    const auto hero = crowded.addAsset("Character", "Alice", "Red wool coat");
    const auto buddy = crowded.addAsset("Character", "Elena", "Silver coat");
    crowded.approve(crowded.offer(pier, "Wide", QString(64, '1'), "Sample"));
    crowded.approve(crowded.offer(lamp, "Main", QString(64, '2'), "Sample"));
    crowded.approve(crowded.offer(coat, "Main", QString(64, '3'), "Sample"));
    crowded.approve(crowded.offer(hero, "Front", QString(64, '4'), "Sample"));
    crowded.approve(crowded.offer(buddy, "Front", QString(64, '5'), "Sample"));
    const auto inOrder =
        bindShots({{"Two", "Alice hands the Lamp to Elena.", 5, {}, {}}}, crowded, refRoute);
    check(inOrder[0].prompt.indexOf("@Alice.front") < inOrder[0].prompt.indexOf("@Lamp.main") &&
              inOrder[0].prompt.indexOf("@Lamp.main") < inOrder[0].prompt.indexOf("@Elena.front"),
          "Mention order is preserved when every matched asset fits maxRefs");
    const auto truncated = bindShots(
        {{"Five", "On the Pier, Lamp and Coat sit beside Alice and Elena.", 5, {}, {}}}, crowded,
        refRoute);
    check(truncated[0].references.size() == 4 &&
              truncated[0].prompt.contains("@Alice.front") &&
              truncated[0].prompt.contains("@Elena.front") &&
              truncated[0].prompt.contains("@Pier.wide") &&
              !truncated[0].prompt.contains("@Coat.main"),
          "maxRefs truncation prefers Characters and Sets over lower-priority Props");

    // suggestPlanCounts, writingPrompt with ShotBrief + AssetCue, parseSuggestion scene, templateSuggestion.
    check(suggestPlanCounts("Evening snow.", true) == QPair<int, int>(1, 3) &&
              suggestPlanCounts("Evening snow.", false) == QPair<int, int>(1, 1) &&
              suggestPlanCounts(
                  "A fox steps into the first snow. A branch drops white flakes on her nose. "
                  "Her tracks lead home.") == QPair<int, int>(1, 3),
          "suggestPlanCounts distinguishes full story vs selection on single paragraphs");
    const QString multiScene =
        "Beginning\nAlice reaches the pier. She lights a lamp.\n\n"
        "Turning point\nElena arrives by boat. She hands over a map.\n\n"
        "Resolution\nThey sail toward dawn.";
    check(suggestPlanCounts(multiScene) == QPair<int, int>(3, 5) &&
              suggestPlanCounts("Alice walks in.\n\nElena waits.") == QPair<int, int>(2, 2),
          "suggestPlanCounts derives scenes and shots from multi-section outlines");

    const auto coverage =
        templateSuggestion("shots", "Alice opens a letter. No zoom.", {3, 0, 1, 5, 2, 10, {}});
    check(coverage.shots.size() == 3 && coverage.shots.first().prompt != coverage.shots.last().prompt &&
              std::ranges::all_of(coverage.shots,
                                  [](const auto& shot) {
                                      return shot.prompt.contains("opens a letter") &&
                                             shot.prompt.contains("No zoom.");
                                  }),
          "Offline coverage advances an action without treating camera constraints as shots");
    const QString passage = "Alice meets Elena on the foggy pier.";
    const ShotBrief brief{6, 0, 3, 8, 2, 10,
                          {{"Alice", "Alice", "Character", "red wool coat, short dark hair"},
                           {"HarborPier", "Harbor Pier", "Set", ""}}};
    const auto wp = writingPrompt("shots", passage, brief);
    check(wp.instruction.contains("screen direction") && wp.instruction.contains("one continuous") &&
              wp.instruction.contains("cut point") && wp.instruction.contains("eyeline"),
          "Shot directions specify continuity, action boundaries and usable cutting points");
    check(wp.material == passage && wp.instruction.contains("6 linked shots") &&
              wp.instruction.contains("3 scenes") && wp.instruction.contains("8 seconds") &&
              wp.instruction.contains("2 and 10 seconds") &&
              wp.instruction.contains("Character: Alice (@Alice) — red wool coat, short dark hair") &&
              wp.instruction.contains("Set: Harbor Pier (@HarborPier)") &&
              !wp.instruction.contains("HarborPier) —"),
          "writingPrompt includes scene/shot/length guidance and AssetCues without altering material");
    check(wp.schema["properties"].toObject()["shots"].toObject()["items"].toObject()["required"]
              .toArray()
              .contains("scene"),
          "shots JSON schema requires scene");
    rejects([&] { writingPrompt("shots", passage, {2, 0, 3, 0, 1, 30, {}}); }, "shot plan");

    const auto withScene = parseSuggestion(
        "shots",
        R"({"shots":[{"scene":"Scene 1 · Harbor","title":"Meet","action":"Alice greets Elena.","seconds":8}]})",
        {1, 0, 1, 0, 1, 30, {}});
    check(withScene.shots.size() == 1 && withScene.shots[0].scene == "Scene 1 · Harbor" &&
              withScene.shots[0].seconds == 8,
          "parseSuggestion stores scene label");
    const auto legacyShot = parseSuggestion(
        "shots", R"({"shots":[{"title":"Meet","action":"Alice greets Elena.","seconds":5}]})",
        {1, 0, 1, 0, 1, 30, {}});
    check(legacyShot.shots.size() == 1 && legacyShot.shots[0].scene.isEmpty() &&
              legacyShot.shots[0].seconds == 5,
          "parseSuggestion still accepts legacy shots without scene");
    rejects(
        [] {
            parseSuggestion(
                "shots",
                R"({"shots":[{"scene":"S","title":"Meet","action":"A","seconds":5,"extra":1}]})",
                {1, 0, 1, 0, 1, 30, {}});
        },
        "fields");
    rejects(
        [] {
            const auto longScene = QString(101, 's').toUtf8();
            parseSuggestion("shots",
                            QByteArray(R"({"shots":[{"scene":")") + longScene +
                                R"(","title":"Meet","action":"A","seconds":5}]})",
                            {1, 0, 1, 0, 1, 30, {}});
        },
        "long");

    const auto planned = templateSuggestion("shots", multiScene, {6, 0, 3, 7, 2, 10, {}});
    check(planned.shots.size() == 6 && planned.shots[0].scene == "Beginning" &&
              planned.shots[2].scene == "Turning point" && planned.shots[4].scene == "Resolution" &&
              planned.shots[0].seconds == 7,
          "templateSuggestion honors explicit shot count, scenes, headings and clip length");
    QString combined;
    for (const auto& shot : planned.shots)
        combined += shot.prompt + " ";
    check(combined.contains("reaches the pier") && combined.contains("lights a lamp") &&
              combined.contains("arrives by boat") && combined.contains("hands over a map") &&
              combined.contains("sail toward dawn"),
          "templateSuggestion retains every story sentence across requested shots");
}
void handoff() {
    check(writingPrompt("videoPrompt", "Fog").forBrowser().contains("camera") &&
              writingPrompt("imagePrompt", "Fog").forBrowser().contains("still"),
          "Medium-specific prompt help");
    rejects([] { pastedSuggestion("imagePrompt", QString(2001, 'b')); }, "long");
    rejects([] { pastedSuggestion("videoPrompt", QString(3501, 'b')); }, "long");
    check(pastedSuggestion("scene", "A wave curls.").text == "A wave curls.",
          "Review plain pasted scenes");
    const auto json =
        "```json\n{\"references\":[{\"kind\":\"Set\",\"name\":\"Beach\",\"notes\":\"Foam\"}]}\n```";
    check(pastedSuggestion("assets", json).assets.first().name == "Beach",
          "Review fenced reference drafts");
    rejects([] { pastedSuggestion("assets", "```\n```"); }, "fields");
    rejects(
        [] {
            pastedSuggestion(
                "edit", R"({"steps":[{"op":"erase","clip":1,"value":0,"from":0,"to":0,"text":""}]})");
        },
        "supported");
    // A step about two clips names the second one in value, and is still only a proposal.
    const Source take{"take", Rate(), 240, true};
    const EditCut cut{applyEdits(Sequence("cut"), Edits{Place{clipFrom("a", take, {0, 48})},
                                                        Place{clipFrom("b", take, {96, 192}, 48)}})};
    const auto swap = pastedSuggestion(
        "edit", R"({"steps":[{"op":"swap","clip":1,"value":2,"from":0,"to":0,"text":""}]})");
    const auto plan = planEdit(cut, swap.steps);
    check(plan.after.get("b").picture->at == 0 && plan.base == cut.sequence.revision &&
              cut.sequence.get("a").picture->at == 0,
          "A pasted reply can swap clips without touching the cut");
    const auto offered = QString::fromUtf8(QJsonDocument(writingPrompt("edit", "x").schema).toJson());
    for (const auto& op : editOperations())
        check(offered.contains('"' + op + '"') && editInstructions().contains(op),
              "Every edit is offered and explained: " + op.toStdString());
    check(writingPrompt("shots", "  A wave. ").forBrowser().contains("A wave.") &&
              writingPrompt("scene", "A wave.").forBrowser().contains("only the revised scene"),
          "App handoff includes a clear reply format");
    rejects([] { writingPrompt("unknown", "A wave."); }, "Unknown");
}
// Every shot goes to a model on its own, so each one has to carry what the whole film shares.
void wholeFilmDirection() {
    using namespace providers;
    Book book;
    const QString heron = "A weathered, pear-shaped tin heron with a riveted chest, fine rattling feathers and "
                         "an extraordinarily slender, jointed neck ending in a tiny rounded reading lamp. "
                         "No beak. Its neck can reach the top of the tallest house.";
    const QString harbor = "A harbor town of crooked timber houses with visible iron braces, drifting chimney "
                           "smoke, and shafts of diffuse silver light filtering through blue-gray morning fog.";
    const auto add = [&](const QString& kind, const QString& name, const QString& notes, const QString& view) {
        const auto id = book.addAsset(kind, name, notes);
        if (!view.isEmpty())
            book.approve(book.offer(id, view, QString(64, 'a'), "Test"));
        return id;
    };
    add("Style", "Miniature Stopmotion", "Muted slate-blue palette with amber highlights.", "Look");
    add("Set", "Crooked Quayside", harbor, "Wide");
    add("Prop", "Signal Lantern", "A clear globe with a luminous golden rim.", {});
    add("Character", "Marlow heron", heron, "Front");
    const QString shot = "Wide, Miniature Stopmotion. In Crooked Quayside, Marlow heron waits "
                         "beside a signal fire.";
    const auto ask = [&](const QString& model, const QString& prompt) {
        Request q;
        q.route = model;
        q.prompt = prompt;
        q.seconds = 8;
        return q;
    };

    const auto bound = bindShots({{"Heron", shot, 8, {}, {}}}, book, route("fal.muse2")).first().prompt;
    check(bound.contains(harbor) && bound.contains("Marlow heron — A weathered") &&
              bound.contains("top of the tallest house") && !bound.contains(".. "),
          "A shot made from words describes everyone and everything named in it, in full");
    check(bound.indexOf("Marlow heron —") < bound.indexOf("Crooked Quayside —"),
          "The character comes first, so nothing pushes it out");
    check(!bound.contains("golden rim"), "An everyday word from a prop's name does not call for the prop");

    const auto sent = wordsFor(ask("fal.muse2", bound), book);
    check(sent.startsWith(shot) && sent.count("Marlow heron —") == 1 &&
              sent.contains("natural sound") && sent.contains("No music"),
          "A model that always makes sound is asked for natural sound without a score");
    check(wordsFor(ask("fal.muse2", sent), book) == sent, "Sending a saved request again adds nothing");

    // Projects planned before this carried the first 180 characters of only two descriptions.
    const auto old = shot + "\nMiniature Stopmotion — Muted slate-blue palette with amber highlights.. "
                     "Crooked Quayside — " + harbor.left(140);
    const auto mended = wordsFor(ask("fal.muse2", old), book);
    check(mended.contains(harbor) && mended.contains(heron) && mended.count("Crooked Quayside —") == 1 &&
              !mended.contains(".. "),
          "An older shot gets its missing and shortened descriptions when it is made again");

    const auto spoken = wordsFor(ask("fal.muse2", shot + " Narration: “No beak, no song.”"), book);
    check(spoken.contains("same voice in every shot") && !sent.contains("same voice") && sent.contains("No narration"),
          "Narrated shots all ask for one voice and the others ask for none");
    book.shared = {"Soft amber light, fine film grain", "A calm woman in her fifties, close and dry", false};
    const auto styled = wordsFor(ask("fal.muse2", shot + " Narration: “No beak, no song.”"), book);
    check(styled.contains("Soft amber light, fine film grain") && styled.contains("A calm woman in her fifties"),
          "The film's look and narrator go with every shot");
    book.shared.music = true;
    check(!wordsFor(ask("fal.muse2", shot), book).contains("No music"), "Shots may bring music when the film asks");
    book.shared = {};

    const auto band = wordsFor(ask("fal.muse2", "A street band plays a slow waltz in the rain."), book);
    check(!band.contains("No music") && band.contains("No background score"),
          "Music played in the scene is kept while a score is not added");
    auto quiet = ask("fal.kling", shot);
    check(!wordsFor(quiet, book).contains("natural sound"), "A silent request says nothing about sound");
    quiet.nativeAudio = true;
    check(wordsFor(quiet, book).contains("natural sound"), "A request with sound does");
    check(wordsFor(ask("local.story", shot), book) == shot, "A storyboard on this computer keeps the plain words");

    // A model with a short limit still gets the shot whole, then what matters most.
    const auto tight = wordsFor(ask("runway.gen45", shot), book);
    check(tight.size() <= route("runway.gen45").promptLimit() && tight.startsWith(shot) &&
              tight.contains("Marlow heron — A weathered") && !tight.contains("filtering through blue-gr\n"),
          "Descriptions shorten to fit the model");
    const auto full = QString(980, 'x');
    check(wordsFor(ask("runway.gen45", full), book) == full, "Nothing pushes the shot's own words over the limit");

    // Pictures carry the look of whoever is in them. Only the others need words.
    auto pictured = ask("fal.wan-reference", shot + "\n@MarlowHeron.front");
    pictured.references = book.resolve(pictured.prompt);
    const auto guided = wordsFor(pictured, book);
    check(guided.contains("Character reference for Marlow heron") && !guided.contains("Marlow heron —") &&
              guided.contains("Crooked Quayside — A harbor"),
          "A reference model still learns about the places and things without a picture");
    check(takeLoudness(ask("fal.muse2", shot)) == -24 &&
              takeLoudness(ask("fal.muse2", shot + " Narration: “No beak, no song.”")) == -16 &&
              takeLoudness(ask("fal.muse2", "Mara turns and whispers to the dog.")) == -16 &&
              takeLoudness(ask("fal.sfx", "Soft wind")) == -16,
          "Water and wind are not lifted to the level of a voice");
    check(shortened("One two three. Four five six seven.", 20) == "One two three." &&
              shortened("Alpha beta gamma delta", 12) == "Alpha beta" && shortened("Whole.", 20) == "Whole.",
          "A shortened description ends at a sentence or a word");
}
void schema() {
    handoff();
    const auto initial =
        templateSuggestion("shots", "A fox crosses a clearing. The snow falls. Paw prints fade.");
    check(initial.shots.size() == 3 && initial.shots.at(1).prompt.contains("snow"),
          "Divide a scene into connected actions");
    check(templateSuggestion("shorten", "A short one. A much longer sentence about a forest. The end.")
                  .text.size() < 55,
          "Trim a script");
    check(!templateSuggestion("assets", "Noah carries his hammer on deck.").assets.isEmpty(),
          "Draft a reference list");
    rejects([] { parseSuggestion("scene", R"({"text":"a","command":"bad"})"); }, "fields");
    rejects([] { parseSuggestion("shots", R"({"shots":[{"title":"a","action":"y","seconds":4}]})"); },
            "three");
    rejects(
        [] {
            parseSuggestion("assets", R"({"references":[{"name":"a","kind":"secret","notes":"x"}]})");
        },
        "type");
    const auto intent = [](const char* action, double seconds) {
        Suggestion wanted;
        wanted.kind = "edit";
        wanted.action = action;
        wanted.seconds = seconds;
        return wanted;
    };
    auto q = intent("lead", .5);
    Source source{"test", Rate(), 240, true};
    auto seq = applyEdits(Sequence("cut"), Edits{Place{clipFrom("a", source, {0, 96})},
                                                 Place{clipFrom("b", source, {96, 192}, 96)}});
    auto proposal = propose(seq, "b", q);
    check(proposal.base == seq.revision && proposal.sequence == seq.id &&
              proposal.after.get("b").sound->at == 84 && proposal.after.get("b").sound->lane == 1 &&
              seq.get("b").sound->at == 96,
          "Preview audio lead picks free lane and leaves original");
    check(applyEdits(seq, proposal.edits) == proposal.after, "Approval yields the exact preview");
    rejects([&] { propose(seq, "missing", q); }, "selected");
    rejects([&] { propose(seq, "a", q); }, "unused");
    auto lock = applyEdits(seq, Edits{Lock{Lane::Audio, true}});
    rejects([&] { propose(lock, "b", q); }, "locked");
    auto shorter = propose(seq, "a", intent("shorten", 1));
    check(shorter.after.get("b").picture->at == 72 && shorter.after.length() == 168,
          "Preview ripple consequences");
    auto fade = propose(seq, "b", intent("fade", 1));
    check(fade.after.get("b").mix.fadeOut == 24, "Fade intent");
    auto stale = seq;
    stale.revision++;
    rejects([&] { validateBase(stale, proposal.sequence, proposal.base); }, "revision");
    const auto fake = [](const providers::Packet& p, const media::Work&) {
        check(p.url.toString() == "http://127.0.0.1:11434/api/chat" && p.authorization.isEmpty(),
              "Ollama is loopback only");
        auto req = QJsonDocument::fromJson(p.body).object();
        check(req["format"].isObject() && req["stream"] == false && req["model"] == "local",
              "Structured, explicit model");
        return providers::Reply{200, R"({"message":{"content":"{\"text\":\"A fox watches snow.\"}"}})",
                                0};
    };
    check(ollamaSuggestion("scene", "Fox", "local", fake, {}).text == "A fox watches snow.",
          "Local model accepted");
    rejects([&] { ollamaSuggestion("scene", "Fox", "requested:cloud", fake, {}); }, "local");
}
} // namespace
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    return runTests([] {
        planning();
        faithfulShots();
        bindingAndScenes();
        wholeFilmDirection();
        schema();
    });
}
