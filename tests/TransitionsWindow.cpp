#include "Screen.hpp"
#include "apps/desktop/Film.hpp"
#include "apps/desktop/Window.hpp"
#include "apps/desktop/ui/Surfaces.hpp"
#include <QJsonDocument>
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
#include <cmath>

using namespace ui_test;
using namespace aureon::desktop;

namespace {
QRectF sceneRect(QQuickItem* item) {
    return item->mapRectToScene(item->boundingRect());
}

void dragBy(QQuickWindow* w, const QPoint& from, const QPoint& delta) {
    QTest::mousePress(w, Qt::LeftButton, Qt::NoModifier, from);
    for (int i = 1; i <= 6; ++i)
        QTest::mouseMove(w, from + delta * i / 6, 12);
    QTest::mouseRelease(w, Qt::LeftButton, Qt::NoModifier, from + delta);
}

void collectVisible(QQuickItem* root, const char* name, QList<QQuickItem*>& out) {
    if (!root || !root->isVisible())
        return;
    if (root->objectName() == name && root->width() > 0 && root->height() > 0)
        out.append(root);
    for (auto* child : root->childItems())
        collectVisible(child, name, out);
}

QQuickItem* rightmostClip(QQuickWindow* w, const char* name) {
    QList<QQuickItem*> items;
    collectVisible(w->contentItem(), name, items);
    QQuickItem* best = nullptr;
    double bestX = -1e9;
    for (auto* item : items) {
        const double x = sceneRect(item).left();
        if (x > bestX) {
            bestX = x;
            best = item;
        }
    }
    check(best != nullptr, std::string("Missing visible clip bar: ") + name);
    return best;
}

QQuickItem* visibleByName(QQuickWindow* w, const char* name) {
    QQuickItem* found = nullptr;
    const std::string reason = std::string("Missing visible item: ") + name;
    waitFor([&] {
        QList<QQuickItem*> items;
        collectVisible(w->contentItem(), name, items);
        if (!items.isEmpty()) {
            found = items.first();
            return true;
        }
        return false;
    }, reason.c_str());
    return found;
}

void dragCardTo(QQuickWindow* w, const char* cardName, const QPoint& target) {
    auto* card = visibleByName(w, cardName);
    const QPoint from = sceneRect(card).center().toPoint();
    QTest::mousePress(w, Qt::LeftButton, Qt::NoModifier, from);
    for (int i = 1; i <= 8; ++i)
        QTest::mouseMove(w, from + (target - from) * i / 8, 12);
    QTest::mouseRelease(w, Qt::LeftButton, Qt::NoModifier, target);
}

void exercise(Studio& studio, Screen ui) {
    auto* w = ui.window;
    w->resize(1440, 900);
    waitFor([&] { return w->isExposed(); }, "Expose transitions window");
    w->requestActivate();

    ui.click("trySample");
    waitFor([&] { return studio.ready() && !studio.busy(); }, "Load sample clip");
    check(studio.selected(), "Sample clip selected");

    // 1. Separate graphical fade handles directly on the timeline clip bars.
    const auto vInStart = sceneRect(visibleByName(w, "videoFadeInHandle")).center().toPoint();
    dragBy(w, vInStart, QPoint(80, 0));
    waitFor([&] { return !studio.busy() && studio.selectedPart()["pictureIn"].toInt() > 0; },
            "Video fade-in handle drags picture fade");
    check(studio.selectedPart()["fadeIn"].toInt() == 0,
          "Separate video fade handle does not change audio fade");

    const auto aOutStart = sceneRect(visibleByName(w, "audioFadeOutHandle")).center().toPoint();
    dragBy(w, aOutStart, QPoint(-80, 0));
    waitFor([&] { return !studio.busy() && studio.selectedPart()["fadeOut"].toInt() > 0; },
            "Audio fade-out handle drags audio fade");
    check(studio.selectedPart()["pictureOut"].toInt() == 0,
          "Separate audio fade handle does not change video fade");

    // 2. Link fade handles so dragging one handle fades both video and audio together.
    ui.click("transitionsToggle");
    waitFor([&] { return w->findChild<QQuickItem*>("linkFadeHandles") != nullptr; },
            "Open inline transitions tray");
    ui.click("linkFadeHandles");
    const auto vOutStart = sceneRect(visibleByName(w, "videoFadeOutHandle")).center().toPoint();
    dragBy(w, vOutStart, QPoint(-110, 0));
    waitFor([&] { return !studio.busy() && studio.selectedPart()["pictureOut"].toInt() > 0; },
            "Linked fade handle updates video fade out");
    check(studio.selectedPart()["fadeOut"].toInt() == studio.selectedPart()["pictureOut"].toInt(),
          "Linked fade handle updates audio fade out together");
    ui.click("linkFadeHandles");

    // 3. Split clip and drag-and-drop transitions (video-only, audio-only, A/V dissolve).
    studio.player()->seek(96);
    waitFor([&] { return studio.player()->position() == 96; }, "Seek to split frame");
    ui.click("splitButton");
    waitFor([&] { return !studio.busy() && studio.clipCount() == 2; }, "Split clip");
    studio.setLevels(0, 0, 0, 0, 1.0);
    waitFor([&] {
        const auto p = studio.selectedPart();
        return !studio.busy() && p["pictureIn"].toInt() == 0 && p["pictureOut"].toInt() == 0 &&
               p["fadeIn"].toInt() == 0 && p["fadeOut"].toInt() == 0;
    },
            "Clear fades on second clip");

    const QPoint v2Center = sceneRect(rightmostClip(w, "videoClip")).center().toPoint();
    dragCardTo(w, "transition-video-fade-in", v2Center);
    waitFor([&] { return !studio.busy() && studio.selectedPart()["pictureIn"].toInt() > 0; },
            "Drag video-only fade in card");
    check(studio.selectedPart()["fadeIn"].toInt() == 0,
          "Dropped video-only fade leaves audio fade untouched");

    const QPoint a2Center = sceneRect(rightmostClip(w, "audioClip")).center().toPoint();
    dragCardTo(w, "transition-audio-fade-out", a2Center);
    waitFor([&] { return !studio.busy() && studio.selectedPart()["fadeOut"].toInt() > 0; },
            "Drag audio-only fade out card");
    check(studio.selectedPart()["pictureOut"].toInt() == 0,
          "Dropped audio-only fade leaves video fade untouched");

    dragCardTo(w, "transition-av-dissolve", v2Center);
    waitFor([&] { return !studio.busy() && studio.selectedPart()["dissolve"].toInt() > 0; },
            "Drag A/V dissolve card onto cut");
    check(studio.selectedPart()["audioCrossfade"].toInt() > 0,
          "Dropped A/V dissolve applies audio crossfade too");
    ui.capture("transitions-tray");

    // 4. Project bin Transitions tab switches cleanly.
    ui.click("transitionsToggle");
    ui.click("binTransitionsTab");
    const auto keyRevision = studio.revision();
    const auto keyClip = studio.selectedId();
    visibleByName(w, "transition-av-fade-both")->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(w, Qt::Key_Return);
    waitFor([&] { return !studio.busy() && studio.revision() > keyRevision; },
            "Return applies the focused transition");
    check(studio.revision() == keyRevision + 1 && studio.selectedPart()["pictureOut"].toInt() > 0 &&
              studio.selectedPart()["fadeOut"].toInt() > 0,
          "Apply the keyboard transition to picture and audio once");
    studio.undo();
    waitFor([&] { return !studio.busy(); }, "Undo the keyboard transition");
    studio.selectClip(keyClip);
    ui.click("binMediaTab");

    // 5. Detach audio, create J-cut, and re-link preserving offset.
    ui.click("linkToggleButton");
    waitFor([&] { return !studio.busy() && studio.clipCount() == 3; }, "Unlink audio from video");
    check(!studio.selectedPart()["picture"].toBool() && studio.selectedPart()["sound"].toBool(),
          "Unlinked audio clip selected");
    studio.setSoundRange(84, 240, 84, 1);
    waitFor([&] { return !studio.busy() && studio.selectedPart()["soundAt"].toInt() == 84; },
            "Shift detached audio earlier for J-cut");
    ui.click("linkToggleButton");
    waitFor([&] { return !studio.busy() && studio.clipCount() == 2; }, "Re-link audio to video");
    check(studio.selectedPart()["picture"].toBool() && studio.selectedPart()["sound"].toBool() &&
              studio.selectedPart()["soundLead"].toInt() == 12,
          "Re-link preserves J-cut lead offset");

    // 6. Extend clip locally (Hold) and undo back to exact prior duration.
    const int beforeDur = studio.duration();
    const int beforeVMax = studio.selectedPart()["videoMaxFrames"].toInt();
    const int beforeSMax = studio.selectedPart()["soundMaxFrames"].toInt();
    ui.click("extendClipButton");
    ui.click("extendTabLocal");
    ui.click("extendModeHold");
    ui.capture("extend-sheet");
    ui.click("applyLocalExtend");
    waitFor([&] { return !studio.busy() && studio.duration() > beforeDur; },
            "Local hold extend increases timeline duration", making);
    check(studio.selectedPart()["videoMaxFrames"].toInt() > beforeVMax &&
              studio.selectedPart()["soundMaxFrames"].toInt() > beforeSMax,
          "Local extend increases video and audio available frames");
    studio.undo();
    waitFor([&] { return !studio.busy() && studio.duration() == beforeDur; },
            "Undo restores original duration after extend");

    // 7. Over-dragging trimEnd past source end opens ExtendClip without committing a trim.
    const QPoint trimEnd = sceneRect(visibleByName(w, "trimEnd")).center().toPoint();
    dragBy(w, trimEnd, QPoint(120, 0));
    waitFor([&] { return ui.find("applyLocalExtend") != nullptr; },
            "Over-drag past clip end opens ExtendClip sheet");
    check(studio.duration() == beforeDur, "Over-drag does not commit a trim");
    ui.click("sheetClose");
    waitFor([&] { return !ui.find("applyLocalExtend"); }, "Close extend sheet");

    // 8. Full-length dual-clip A/V dissolve auto-trims handles in one undoable edit.
    const int baseCount = studio.clipCount();
    const auto srcId = studio.selectedSourceId();
    studio.place(srcId, "append", 0, 0);
    waitFor([&] { return !studio.busy() && studio.clipCount() == baseCount + 1; },
            "Append first full-length copy for auto-trim dissolve");
    studio.place(srcId, "append", 0, 0);
    waitFor([&] { return !studio.busy() && studio.clipCount() == baseCount + 2; },
            "Append second full-length copy for auto-trim dissolve");
    const int fullLen = studio.duration();
    ui.click("transitionsToggle");
    visibleByName(w, "transition-av-dissolve");
    const QPoint fullTailCenter = sceneRect(rightmostClip(w, "videoClip")).center().toPoint();
    dragCardTo(w, "transition-av-dissolve", fullTailCenter);
    waitFor([&] { return !studio.busy() && studio.selectedPart()["dissolve"].toInt() > 0 && studio.duration() < fullLen; },
            "Auto-trim and apply centered A/V dissolve between two full-length clips");
    const int appliedDissolve = studio.selectedPart()["dissolve"].toInt();
    check(studio.selectedPart()["audioCrossfade"].toInt() == appliedDissolve &&
              studio.duration() == fullLen - appliedDissolve,
          "Auto-trimmed A/V dissolve adds matching audio crossfade and trims exact overlap handles");
    studio.undo();
    waitFor([&] { return !studio.busy() && studio.duration() == fullLen; },
            "Single undo restores exact pre-dissolve duration");

    // 9. Always-visible audio rubber-band line drag & Alt-click keyframe in Edit room.
    auto* env = visibleByName(w, "audioEnvelope");
    const QPoint linePt = env->mapToScene({env->width() * 0.4, env->height() * 0.5}).toPoint();
    dragBy(w, linePt, QPoint(0, -14));
    waitFor([&] { return !studio.busy() && studio.selectedPart()["gain"].toDouble() > 1.05; },
            "Dragging audio rubber-band line raises clip gain in Edit room");
    studio.undo();
    waitFor([&] { return !studio.busy() && std::abs(studio.selectedPart()["gain"].toDouble() - 1.0) < 0.01; },
            "Undo restores unity gain");

    env = visibleByName(w, "audioEnvelope");
    const QPoint altPt = env->mapToScene({env->width() * 0.5, env->height() * 0.5}).toPoint();
    QTest::mouseClick(w, Qt::LeftButton, Qt::AltModifier, altPt);
    waitFor([&] { return !studio.busy() && !studio.selectedPart()["volumeKeys"].toList().isEmpty(); },
            "Option-click on audio rubber-band line inserts volume keyframe in Edit room");

    // 10. Edit Inspector Audio tab & Motion tab keyframes.
    ui.click("panelsButton");
    ui.click("audioChoice");
    ui.click("audioTab");
    visibleByName(w, "edit-volumeKey");
    visibleByName(w, "edit-levelClipAudio");
    ui.click("edit-levelClipAudio");
    waitFor([&] { return !studio.busy(); }, "Level clip audio from Edit Inspector");

    ui.click("motionTab");
    visibleByName(w, "setMotionKey");
    ui.click("setMotionKey");
    waitFor([&] { return !studio.busy() && !studio.selectedPart()["keys"].toList().isEmpty(); },
            "Add video motion keyframe from Edit Inspector");
    visibleByName(w, "motionKeyDiamond");

    // 11. Sound room audio keyframes.
    ui.click("roomSound");
    visibleByName(w, "volumeKey");
    visibleByName(w, "audioEnvelope");
    ui.click("roomEdit");
    waitFor([&] { return !studio.busy(); }, "Return to Edit room");

    // 12. Compact 900x610 layout usability (including 5-tab Inspector Audio tab).
    w->resize(900, 610);
    QTest::qWait(120);
    ui.click("audioTab");
    const QRectF viewport(QPointF(0, 0), w->size());
    check(viewport.contains(sceneRect(ui.get("audioTab"))),
          "5-tab Inspector Audio tab fits inside compact 900x610 viewport");
    ui.click("panelsButton");
    ui.click("audioChoice");
    ui.click("transitionsToggle");
    ui.click("extendClipButton");
    auto* applyExtend = ui.get("applyLocalExtend");
    check(viewport.contains(sceneRect(applyExtend)),
          "Extend footer button fits inside compact 900x610 viewport");
    check(!w->findChildren<QQuickItem*>("selectedElo-extendModelChoice").isEmpty(),
          "Extend clip model dropdown uses ModelChoice with Elo badge");
    ui.capture("compact-extend");
    ui.click("extendTabAI");
    check(!ui.find("emptyOpening"), "Only the start of a shot can open on an empty scene");
    ui.click("extendStart");
    ui.click("emptyOpening");
    ui.get("extendPrompt")->setProperty("text", "Only the dark den.");
    ui.capture("extend-start");
    ui.click("reviewAiExtend");
    waitFor([&] { return !studio.busy(); }, "Plan AI clip extension");
    check(studio.error().isEmpty(),
          std::string("AI extend must not fail with unavailable model: ") + studio.error().toStdString());
    check(
        QJsonDocument::fromVariant(studio.film()->review()).toJson().contains("out of sight completely"),
        "AI extend opens a review request that runs back to the empty scene");
    studio.film()->discardReview();
    check(studio.error().isEmpty(), studio.error().toStdString());

    // Dynamic waveform gain scaling (DaVinci Resolve / Premiere Pro style).
    auto near = [](double a, double b) { return std::abs(a - b) < 1e-4; };
    const std::vector<std::pair<double, double>> noKeys;
    check(near(Strip::effectiveGain(50, 100, 1.0, noKeys, 0, 0, 0, 0), 1.0),
          "Unity gain with no keys or fades returns 1.0");
    check(near(Strip::effectiveGain(50, 100, 0.5, noKeys, 0, 0, 0, 0), 0.5),
          "Half clip gain scales waveform to 0.5");
    check(near(Strip::effectiveGain(50, 100, 0.0, noKeys, 0, 0, 0, 0), 0.0),
          "Zero clip gain flattens waveform to 0.0");
    const std::vector<std::pair<double, double>> keys{{0.0, 1.0}, {10.0, 0.25}, {20.0, 1.0}};
    check(near(Strip::effectiveGain(10, 100, 1.0, keys, 0, 0, 0, 0), 0.25),
          "Keyframe midpoint reduces waveform to 0.25");
    check(near(Strip::effectiveGain(5, 100, 1.0, keys, 0, 0, 0, 0), 0.625),
          "Linear interpolation between keyframes yields 0.625");
    check(near(Strip::effectiveGain(25, 100, 1.0, keys, 0, 0, 0, 0), 1.0),
          "Post-last keyframe holds final key gain");
    check(near(Strip::effectiveGain(0, 100, 1.0, noKeys, 10, 0, 0, 0), 0.0) &&
              near(Strip::effectiveGain(5, 100, 1.0, noKeys, 10, 0, 0, 0), 0.5) &&
              near(Strip::effectiveGain(95, 100, 1.0, noKeys, 0, 10, 0, 0), 0.5),
          "Fade in/out ramps scale waveform linearly");
}
} // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("TransitionsWindow");
    return runTests([&] {
        QTemporaryDir temp;
        const auto args = app.arguments();
        check(temp.isValid() && QDir().mkpath(args.at(2)), "Test area");
        Studio studio({args.at(1), temp.path() + "/Projects", temp.path() + "/Cache",
                       temp.path() + "/prefs.ini"});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load transitions editor");
        exercise(studio, {window, args.at(2)});
    });
}
