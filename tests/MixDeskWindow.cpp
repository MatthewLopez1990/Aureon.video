#include "Screen.hpp"
#include "apps/desktop/Window.hpp"
#include "media/ClipAudio.hpp"
#include <QDir>
#include <QQmlApplicationEngine>
#include <QTemporaryDir>
#include <cmath>
using namespace ui_test;
using namespace aureon::desktop;
namespace {
// A script error leaves a control dead without failing a click, so it fails the test instead.
QStringList scriptErrors;
QtMessageHandler printMessage;
void watch(QtMsgType type, const QMessageLogContext& where, const QString& text) {
    for (auto file : {"/ClipAudio.qml", "/Mixer.qml", "/Meter.qml", "/Hint.qml"})
        if (text.contains(file) && !scriptErrors.contains(text))
            scriptErrors << text;
    printMessage(type, where, text);
}
QRectF bounds(QQuickItem* item) {
    return item->mapRectToScene(item->boundingRect());
}
bool near(double a, double b, double slack = .006) {
    return std::abs(a - b) <= slack;
}
struct Desk {
    Studio& editor;
    Screen ui;
    QVariantMap part() { return editor.selectedPart(); }
    QVariantList keys() { return part()["volumeKeys"].toList(); }
    QVariantMap key(int index) { return keys().at(index).toMap(); }
    QVariantMap track(int lane) {
        for (const auto& row : editor.tracks())
            if (row.toMap()["audio"].toBool() && row.toMap()["lane"].toInt() == lane)
                return row.toMap();
        return {};
    }
    int soundTracks() {
        int count = 0;
        for (const auto& row : editor.tracks())
            count += row.toMap()["audio"].toBool();
        return count;
    }
    void settle(const char* reason) {
        waitFor([&] { return !editor.busy(); }, reason, making);
        check(editor.error().isEmpty(), std::string(reason) + ": " + editor.error().toStdString());
        QTest::qWait(30);
    }
    // Scroll the panel, as a person would, until the control can be clicked.
    QQuickItem* reach(const QString& name) {
        const auto id = name.toUtf8();
        auto* item = ui.get(id.constData());
        auto* pane = item->parentItem();
        while (pane && !pane->property("contentY").isValid())
            pane = pane->parentItem();
        if (pane) {
            const double top = pane->mapFromItem(item, QPointF()).y();
            const double most = pane->property("contentHeight").toDouble() - pane->height();
            if (top < 0 || top + item->height() > pane->height())
                pane->setProperty("contentY", std::clamp(pane->property("contentY").toDouble() + top -
                                                             pane->height() / 2,
                                                         0., std::max(0., most)));
            QTest::qWait(40);
        }
        return ui.get(id.constData());
    }
    void press(const QString& name) {
        reach(name);
        ui.click(name.toUtf8().constData());
        settle(name.toUtf8().constData());
    }
    void type(const QString& name, const char* text, Qt::Key finish = Qt::Key_Return) {
        auto* field = reach(name);
        ui.click(name.toUtf8().constData());
        check(field->hasActiveFocus(), "Click a number to edit it");
        QTest::keyClick(ui.window, Qt::Key_A, Qt::ControlModifier);
        for (const char* c = text; *c; ++c)
            QTest::keyClick(ui.window, *c);
        QTest::keyClick(ui.window, finish);
        QTest::qWait(30);
        settle(text);
    }
    QString shown(const QString& name) { return reach(name)->property("text").toString(); }
    // Every edit is one step that undo takes back.
    template <class Action> void oneStep(Action action, const char* reason) {
        const auto before = editor.revision();
        action();
        check(editor.revision() == before + 1, std::string(reason) + " is one edit");
    }
    void undo() {
        editor.undo();
        settle("Undo");
    }
    void choose(int lane) {
        for (const auto& item : editor.visibleParts(0, editor.duration()))
            if (item.toMap()["audio"].toBool() && item.toMap()["lane"].toInt() == lane)
                return editor.selectClip(item.toMap()["id"].toString());
        check(false, "A clip on the track");
    }
};

void trackLevels(Desk& desk) {
    auto& editor = desk.editor;
    desk.oneStep([&] { desk.type("trackLevel0", "-6"); }, "Typed track level");
    check(near(desk.track(0)["gain"].toDouble(), std::pow(10, -6 / 20.), 1e-6),
          "A track level in exact dB");
    check(desk.shown("trackLevel0") == "-6.0 dB", "The level reads back in dB");
    check(near(desk.ui.get("trackVolume0")->property("value").toDouble(), 50),
          "The fader follows the number");
    desk.oneStep([&] { desk.press("trackDown0"); }, "Step down");
    check(desk.shown("trackLevel0") == "-7.0 dB", "One click lowers by exactly 1 dB");
    desk.press("trackUp0");
    check(desk.shown("trackLevel0") == "-6.0 dB", "One click raises by exactly 1 dB");
    desk.type("trackLevel0", "50%");
    check(near(desk.track(0)["gain"].toDouble(), .5, 1e-9), "Percent is accepted too");

    const auto revision = editor.revision();
    desk.type("trackLevel0", "loud");
    check(editor.revision() == revision && desk.shown("trackLevel0") == "-6.0 dB",
          "Words are not a level");
    desk.type("trackLevel0", "-20", Qt::Key_Escape);
    check(editor.revision() == revision && desk.shown("trackLevel0") == "-6.0 dB",
          "Esc keeps the old level");
    desk.type("trackLevel0", "40");
    check(near(desk.track(0)["gain"].toDouble(), 2), "A level stops at the top of the fader");
    desk.type("trackLevel0", "-inf");
    check(desk.track(0)["gain"].toDouble() == 0, "Silence can be typed");
    desk.press("trackUp0");
    check(desk.track(0)["gain"].toDouble() > 0, "Silence can be raised again");

    desk.oneStep([&] { desk.type("trackPanEntry0", "L30"); }, "Typed pan");
    check(near(desk.track(0)["pan"].toDouble(), -.3, 1e-9) && desk.shown("trackPanEntry0") == "L30",
          "Pan in left and right terms");
    desk.type("trackLevel0", "-6");
    desk.type("trackPanEntry0", "25");
    check(near(desk.track(0)["gain"].toDouble(), std::pow(10, -6 / 20.), 1e-6),
          "Panning keeps the exact level");
    check(desk.shown("trackPanEntry0") == "R25", "A bare number pans right");
    editor.setDuck(0, .4);
    desk.settle("Duck");
    desk.oneStep([&] { desk.press("trackReset0"); }, "Reset level and pan");
    const auto row = desk.track(0);
    check(row["gain"].toDouble() == 1 && row["pan"].toDouble() == 0 && near(row["duck"].toDouble(), .4),
          "Reset keeps lowering under voices");
    check(desk.reach("trackPan0")->property("value").toDouble() == 0 &&
              desk.shown("trackPanEntry0") == "C",
          "Centered pan is named");

    // An edit used to rebuild every strip, which dropped the keyboard after each step.
    auto* slider = desk.reach("trackVolume0");
    slider->forceActiveFocus(Qt::TabFocusReason);
    for (int step = 1; step <= 2; ++step) {
        QTest::keyClick(desk.ui.window, Qt::Key_Left);
        waitFor([&] { return near(desk.track(0)["gain"].toDouble(), 1 - step * .01, 1e-6); },
                "Arrow keys keep working after each saved step");
        desk.settle("Arrow step");
    }
    check(desk.ui.get("trackVolume0") == slider, "An edit keeps the same strip");
    desk.press("trackReset0");
    slider = desk.reach("trackVolume0");
    auto at = [&](double x) {
        return slider->mapToScene({x * slider->width(), slider->property("travel").toReal() / 2})
            .toPoint();
    };
    const auto before = editor.revision();
    QTest::mousePress(desk.ui.window, Qt::LeftButton, {}, at(.5));
    QTest::mouseMove(desk.ui.window, at(.4));
    QTest::mouseMove(desk.ui.window, at(.3));
    check(editor.revision() == before && desk.shown("trackLevel0") != "0.0 dB",
          "Dragging the fader previews its level without writing each movement");
    QTest::mouseRelease(desk.ui.window, Qt::LeftButton, {}, at(.3));
    desk.settle("Store fader position");
    check(editor.revision() == before + 1 && near(desk.track(0)["gain"].toDouble(), .58, .08),
          "Releasing a dragged fader saves one edit at the chosen level");
    desk.press("trackReset0");
}

// A strip shows its track's label and its clips. Either can be missing, or both the same.
void stripTitles(Desk& desk) {
    const auto shown = desk.track(2)["contents"].toString();
    check(!shown.isEmpty() && desk.track(1)["contents"].toString().isEmpty(), "One track is empty");
    const auto edge = [&](int lane) {
        return bounds(desk.reach("trackSolo" + QString::number(lane))).right();
    };
    for (const QString& label : {QString(), QString("Rain"), shown}) {
        desk.editor.labelTrack(true, 2, label, 1);
        desk.settle("Name the track");
        const auto about = " with the label '" + label.toStdString() + "'";
        for (int lane : {1, 2}) {
            check(near(edge(lane), edge(0), 1), "Mute and Solo line up down the mixer" + about);
            check(!desk.reach("trackTitle" + QString::number(lane))->property("truncated").toBool(),
                  "A short track name is shown whole" + about);
        }
    }
    desk.ui.capture("mixer-titles");
    desk.undo();
    desk.undo();
}

void soloWorkflow(Desk& desk) {
    check(!desk.ui.find("clearSolos") && !desk.ui.find("clearMutes"), "Nothing to clear yet");
    desk.press("trackSolo0");
    check(desk.track(0)["solo"].toBool(), "Solo one track");
    check(desk.shown("trackState2") == "Silent · another track is soloed", "A silent track says why");
    desk.press("trackSolo2");
    desk.press("trackMute1");
    check(desk.shown("trackState1") == "Muted", "A muted track says so");
    check(desk.shown("mixSummary") == "2 of 3 tracks heard", "How much of the mix is heard");
    desk.ui.capture("mixer-solo");
    desk.press("clearSolos");
    waitFor([&] { return !desk.track(0)["solo"].toBool() && !desk.track(2)["solo"].toBool(); },
            "One click clears every solo");
    desk.settle("Clear solos");
    check(desk.track(1)["muted"].toBool(), "Clearing solos leaves mutes alone");
    desk.press("clearMutes");
    waitFor([&] { return !desk.track(1)["muted"].toBool(); }, "One click clears every mute");
    desk.settle("Clear mutes");
    check(!desk.ui.find("clearSolos") && !desk.ui.find("clearMutes") && !desk.ui.find("trackState0"),
          "Nothing left to clear");

    auto* lanes = desk.ui.get("trackMute0");
    if (desk.shown("mixJump") == "Clip")
        desk.ui.click("mixJump");
    desk.ui.click("mixJump");
    check(bounds(desk.ui.get("mixerPanel")).contains(bounds(lanes)), "Jump to the track levels");
    desk.ui.click("mixJump");
    check(bounds(desk.ui.get("mixerPanel")).contains(bounds(desk.ui.get("volumeKey"))),
          "Jump back to the clip");

    desk.editor.player()->seek(130);
    desk.press("trackClip2");
    check(desk.part()["audioLane"].toInt() == 2, "Open the clip under the playhead on this track");
    desk.press("trackClip0");
    check(desk.part()["audioLane"].toInt() == 0, "Move to the clip that is playing on another track");
}

void clipAutomation(Desk& desk) {
    auto& editor = desk.editor;
    desk.choose(0);
    const int start = desk.part()["soundAt"].toInt();
    desk.oneStep([&] { desk.type("mixerClipLevel", "-3"); }, "Typed clip level");
    check(near(desk.part()["gain"].toDouble(), .71), "Clip level in dB");
    desk.type("mixerClipPanEntry", "R40");
    check(near(desk.part()["pan"].toDouble(), .4), "Clip pan in left and right terms");

    editor.player()->seek(start + 20);
    desk.press("volumeKey");
    check(desk.key(0)["gain"].toDouble() == 1, "The first key keeps the clip as loud as it was");
    desk.undo();
    desk.oneStep([&] { desk.type("keyLevel", "-6"); }, "Typed key");
    check(desk.keys().size() == 1 && desk.key(0)["frame"] == 20 &&
              near(desk.key(0)["gain"].toDouble(), .5),
          "A typed level writes a key at the playhead");
    desk.oneStep([&] { desk.press("keyLater"); }, "Nudge a key");
    check(desk.key(0)["frame"] == 21 && editor.player()->position() == start + 21,
          "A key moves one frame and the playhead goes with it");
    desk.press("keyEarlier");
    desk.press("keyEarlier");
    check(desk.key(0)["frame"] == 19 && near(desk.key(0)["gain"].toDouble(), .5),
          "Nudging keeps the level");

    editor.player()->seek(start + 60);
    desk.type("keyLevel", "0");
    desk.oneStep([&] { desk.press("raiseKeys"); }, "Raise automation");
    check(near(desk.key(0)["gain"].toDouble(), .55) && near(desk.key(1)["gain"].toDouble(), 1.05),
          "The whole automation line rises together");
    desk.press("lowerKeys");
    check(near(desk.key(0)["gain"].toDouble(), .5) && near(desk.key(1)["gain"].toDouble(), 1),
          "The whole line lowers together");
    // Only the keys on each side of the playhead.
    editor.player()->seek(start + 90);
    desk.type("keyLevel", "0");
    editor.player()->seek(start + 30);
    desk.press("sectionOnly");
    desk.press("raiseKeys");
    check(near(desk.key(0)["gain"].toDouble(), .55) && near(desk.key(1)["gain"].toDouble(), 1.05) &&
              near(desk.key(2)["gain"].toDouble(), 1),
          "Section mode leaves the rest of the line alone");
    desk.press("sectionOnly");
    desk.ui.capture("automation-keys");

    editor.volumeKey(-1, 0, true);
    desk.settle("Clear keys");
    editor.player()->seek(start + 60);
    desk.oneStep([&] { desk.press("softDip"); }, "Dip");
    check(desk.keys().size() == 4 && near(desk.key(1)["gain"].toDouble(), .3) &&
              desk.key(0)["frame"].toInt() < 60 && desk.key(3)["frame"].toInt() > 60 &&
              near(desk.key(3)["gain"].toDouble(), 1),
          "A dip centers on the playhead and comes back up");
    desk.undo();
    editor.player()->seek(start + 1);
    desk.oneStep([&] { desk.press("silence"); }, "Silence");
    check(desk.key(0)["frame"].toInt() == 0 && desk.key(1)["gain"].toDouble() == 0,
          "Silence near the start stays inside the clip");
    desk.undo();
    check(desk.keys().isEmpty(), "Undo removes the shape");
    editor.player()->seek(desk.part()["soundAt"].toInt() + 300);
    check(!desk.ui.find("softDip"), "No shapes away from the clip");
    editor.player()->seek(start + 20);
}

// The level of a tone after the filters that make the real mix, in dB.
double heard(double hz, std::array<double, 3> eq) {
    aureon::Mix mix;
    mix.eq = eq;
    aureon::media::ClipAudio filter(mix, aureon::Rate(), 0);
    double in = 0, out = 0;
    for (int i = 0; i < 96000; ++i) {
        const double x = 8000 * std::sin(2 * std::numbers::pi * hz * i / 48000);
        const double y = filter.filter(0, x);
        if (i >= 48000) {
            in += x * x;
            out += y * y;
        }
    }
    return 10 * std::log10(out / in);
}
void equalizer(Desk& desk) {
    desk.choose(0);
    desk.oneStep([&] { desk.press("eqPreset-Phone"); }, "EQ preset");
    check(desk.part()["low"].toDouble() == -12 && desk.part()["high"].toDouble() == -12, "Phone sound");
    desk.press("eqPreset-Warm");
    const std::array eq{desk.part()["low"].toDouble(), desk.part()["mid"].toDouble(),
                        desk.part()["high"].toDouble()};
    check(eq[0] > 0 && eq[2] < 0, "A warm sound");
    auto* curve = desk.reach("eqCurve");
    for (double hz : {60., 180., 600., 1200., 3000., 6000., 12000.}) {
        QVariant db;
        QMetaObject::invokeMethod(desk.ui.get("clipAudio"), "eqResponse", Q_RETURN_ARG(QVariant, db),
                                  Q_ARG(QVariant, hz));
        check(near(db.toDouble(), heard(hz, eq), .1), "The curve shows what the mix does");
    }
    desk.ui.capture("equalizer");
    const auto image = desk.ui.window->grabWindow();
    const auto area = bounds(curve).toRect().intersected(image.rect());
    int columns = 0, highest = area.bottom(), lowest = area.top();
    for (int x = area.left(); x < area.right(); ++x)
        for (int y = area.top(); y < area.bottom(); ++y)
            if (const auto c = image.pixelColor(x, y); c.green() > 160 && c.green() > c.red() + 30) {
                ++columns;
                highest = std::min(highest, y);
                lowest = std::max(lowest, y);
                break;
            }
    check(columns > area.width() * .9 && lowest - highest > 4,
          "The curve is drawn across the panel and bends");

    auto* bass = desk.reach("eqBass");
    check(!desk.ui.find("applyEq") && !desk.ui.find("revertEq"), "Nothing to apply");
    bass->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(desk.ui.window, Qt::Key_Right);
    QTest::qWait(250);
    check(desk.part()["low"].toDouble() == eq[0], "Bands wait for Apply");
    desk.press("revertEq");
    check(near(desk.ui.get("eqBass")->property("value").toDouble(), eq[0]), "Revert puts the band back");
    desk.reach("eqBass")->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(desk.ui.window, Qt::Key_Right);
    QTest::qWait(250);
    desk.oneStep([&] { desk.press("applyEq"); }, "Apply EQ");
    check(near(desk.part()["low"].toDouble(), eq[0] + .5), "Bands move in half dB steps");
}

void reuseSound(Desk& desk) {
    auto& editor = desk.editor;
    desk.choose(0);
    editor.setSound(.8, -.2, 6, 12);
    desk.settle("Fades");
    editor.equalize(4, -2, 1.5);
    desk.settle("EQ");
    editor.audioOptions(false, true, editor.limiting());
    desk.settle("Noise gate");
    const auto source = desk.part();
    desk.press("copySound");
    editor.player()->seek(130);
    desk.press("trackClip2");
    check(desk.part()["id"] != source["id"] && desk.part()["low"].toDouble() == 0, "Another clip");
    desk.press("pasteSound");
    const auto same = [&] {
        const auto now = desk.part();
        for (auto name : {"gain", "pan", "fadeIn", "fadeOut", "low", "mid", "high", "bypass", "noise"})
            if (now[name] != source[name])
                return false;
        return true;
    };
    waitFor(same, "Volume, pan, fades, EQ and cleanup move to another clip");
    desk.settle("Paste sound");
    check(desk.part()["soundAt"] != source["soundAt"] && desk.keys().isEmpty(),
          "Its place and keys stay");
}

void audition(Desk& desk) {
    auto* player = desk.editor.player();
    desk.choose(2);
    const int start = desk.part()["soundAt"].toInt();
    const int end = start + desk.part()["soundEnd"].toInt() - desk.part()["soundFirst"].toInt();
    player->seek(0);
    desk.reach("loopClip");
    desk.ui.click("loopClip");
    desk.reach("playClip");
    desk.ui.click("playClip");
    check(player->playingRange() && player->position() >= start, "Play only the selected range");
    player->pause();
    QTest::qWait(60);
    check(!player->playing(), "Pause ends the loop");

    // Peaks: read while playing, keep the highest and stop when asked.
    player->seek(start);
    player->toggle();
    auto* reading = desk.ui.get("meterReadout");
    waitFor([&] { return reading->property("text").toString().contains("dB"); }, "Peak in numbers");
    auto* meter = reading->property("meter").value<QObject*>();
    waitFor([&] { return meter->property("highest").toDouble() > 0; }, "Hold the highest peak");
    const double held = meter->property("highest").toDouble();
    QTest::qWait(200);
    check(meter->property("highest").toDouble() >= held, "The highest peak never drops by itself");
    waitFor([&] { return !player->playing() || player->position() < end - 12; }, "Keep playing");
    player->pause();
    QTest::qWait(60);
    check(meter->property("leftPeak").toDouble() == 0 && meter->property("highest").toDouble() >= held,
          "Pausing keeps the reading");
    desk.ui.capture("meter-held");
    QMetaObject::invokeMethod(meter, "note", Q_ARG(QVariant, 1.), Q_ARG(QVariant, .2));
    check(meter->property("overs").toInt() == 1 &&
              desk.ui.get("meterReset")->property("active").toBool(),
          "An overload stays lit");
    desk.ui.click("meterReset");
    check(meter->property("highest").toDouble() == 0 && meter->property("overs").toInt() == 0,
          "Clear the peaks");

    // The loop returns to the start when it reaches the end of the clip.
    desk.reach("playClip");
    desk.ui.click("playClip");
    waitFor([&] { return player->position() >= end - 24; }, "Reach the end of the clip", 15000);
    waitFor([&] { return player->playingRange() && player->position() < end - 24; }, "Loop the clip",
            5000);
    player->pause();
    QTest::qWait(60);
    desk.reach("loopClip");
    desk.ui.click("loopClip");
}

void loudness(Desk& desk) {
    auto& editor = desk.editor;
    desk.reach("mixMeasure");
    desk.ui.click("mixMeasure");
    waitFor([&] { return editor.filmCheck().value("loudness", -96).toDouble() > -70; },
            "Measure the mix", making);
    waitFor([&] { return desk.ui.find("mixMatch") != nullptr; }, "Offer to match", making);
    check(desk.shown("mixLoudness").contains("LUFS"), "Loudness of the whole mix");
    desk.oneStep([&] { desk.press("mixMatch"); }, "Match loudness");
    check(editor.limiting(), "Matching keeps peaks under the limiter");
    check(!desk.ui.find("mixMatch") && desk.ui.find("mixMeasure"),
          "An edit makes the reading out of date");
    desk.press("mixLimiter");
    check(!editor.limiting(), "Limiter from the mixer");
}

void compactPanels(Desk& desk) {
    auto* w = desk.ui.window;
    desk.choose(0);
    desk.editor.player()->seek(20);
    desk.editor.volumeKey(20, .5);
    desk.settle("A key to edit");
    desk.type("trackLevel0", "-6");
    // Every control stays inside the narrowest mixer, and nothing overlaps its neighbour.
    for (const QSize size : {QSize(1440, 900), QSize(1000, 660), QSize(900, 610)}) {
        w->resize(size);
        QTest::qWait(200);
        const auto context = " at " + std::to_string(size.width());
        auto* panel = desk.ui.get("mixerPanel");
        const auto area = bounds(panel);
        QStringList names{"trackLevel0",   "trackPanEntry0",  "trackReset0",     "trackSolo0",
                          "volumeKey",     "keyLevel",        "softDip",         "raiseKeys",
                          "eqCurve",       "copySound",       "playClip",        "mixMeasure",
                          "nextVolumeKey", "removeVolumeKey", "resetVolumeKeys", "eqPreset-Bright",
                          "mixerClipLevel"};
        for (const auto& name : names) {
            const auto box = bounds(desk.reach(name));
            check(box.left() >= area.left() && box.right() <= area.right() + .5,
                  name.toStdString() + " fits the mixer" + context);
        }
        for (auto pair : {std::pair{"trackMute0", "trackSolo0"}, {"trackLevel0", "trackPanEntry0"}}) {
            desk.reach(pair.first);
            check(!bounds(desk.ui.get(pair.first)).intersects(bounds(desk.ui.get(pair.second))),
                  std::string(pair.first) + " stands apart" + context);
        }
        desk.ui.capture(QString("mixer-%1").arg(size.width()));
    }
    w->resize(1440, 900);
    QTest::qWait(150);
}

void inspectorPage(Desk& desk) {
    auto* w = desk.ui.window;
    desk.choose(0);
    desk.editor.player()->seek(20);
    desk.editor.setClipGain(desk.editor.selectedId(), .8);
    desk.settle("Clip level");
    desk.press("copySound");
    desk.ui.click("roomEdit");
    QMetaObject::invokeMethod(w, "openInspector", Q_ARG(QVariant, "Audio"));
    desk.ui.click("edit-volumeKey");
    desk.settle("The key button is in view without scrolling");
    desk.editor.undo();
    desk.settle("Undo key");
    desk.oneStep([&] { desk.type("edit-clipLevel", "-12"); }, "Inspector level");
    check(near(desk.part()["gain"].toDouble(), .25), "The same exact level in the inspector");
    desk.press("edit-clipUp");
    check(near(desk.part()["gain"].toDouble(), .28), "Step a clip by 1 dB");
    desk.type("edit-clipLevel", "-40");
    desk.press("edit-clipUp");
    check(near(desk.part()["gain"].toDouble(), .02, 1e-9), "A step always moves a quiet clip");
    desk.press("edit-pasteSound");
    waitFor([&] { return near(desk.part()["gain"].toDouble(), .8); },
            "A copied sound works in either panel");
    desk.settle("Paste in the inspector");
    desk.ui.capture("inspector-audio");
}

void locks(Desk& desk) {
    auto& editor = desk.editor;
    desk.ui.click("roomSound");
    desk.choose(2);
    editor.player()->seek(130);
    check(desk.ui.find("keyLevel"), "Open to edits before the lock");
    const int lane = desk.part()["audioLane"].toInt();
    editor.toggleTrack(true, lane, "lock");
    desk.settle("Lock");
    for (auto name :
         {"keyLevel", "pasteSound", "softDip", "raiseKeys", "mixerClipLevel", "eqPreset-Warm"})
        check(!desk.ui.find(name), std::string("A locked track refuses ") + name);
    check(desk.shown("trackState" + QString::number(lane)).contains("Clips locked"),
          "The strip shows the lock");
    editor.toggleTrack(true, lane, "lock");
    desk.settle("Unlock");
    check(desk.ui.find("keyLevel"), "Unlocking brings the controls back");
}

const std::vector<std::pair<QString, void (*)(Desk&)>> sections{
    {"titles", stripTitles},        {"levels", trackLevels}, {"solo", soloWorkflow},
    {"automation", clipAutomation}, {"eq", equalizer},       {"reuse", reuseSound},
    {"audition", audition},         {"loudness", loudness},  {"compact", compactPanels},
    {"inspector", inspectorPage},   {"locks", locks}};

// A third argument runs one section, so several can run side by side.
void exercise(Studio& editor, Screen ui, const QString& only) {
    Desk desk{editor, ui};
    ui.window->resize(1440, 900);
    waitFor([&] { return ui.window->isExposed(); }, "Workspace");
    ui.click("trySample");
    waitFor([&] { return editor.ready() && !editor.busy(); }, "Load clip", making);
    editor.skipGuide();
    // Two clips on two tracks, with an empty track between them.
    editor.splitAt(120);
    desk.settle("Split");
    editor.selectClip(editor.visibleParts(120, 121).first().toMap()["id"].toString());
    editor.separateSound();
    desk.settle("Separate");
    for (const auto& item : editor.visibleParts(120, 121))
        if (item.toMap()["audio"].toBool())
            editor.selectClip(item.toMap()["id"].toString());
    editor.moveTo(120, -1, 2, editor.revision());
    desk.settle("Move to the third track");
    check(desk.soundTracks() == 3, "Three sound tracks");
    ui.click("roomSound");
    ui.window->resize(1350, 820);
    QTest::qWait(150);
    ui.point("volumeKey");
    ui.click("volumeKey"); // In view without scrolling, as the tour expects.
    desk.settle("Key button");
    if (editor.canUndo() && !desk.keys().isEmpty())
        desk.undo();
    ui.window->resize(1440, 900);
    QTest::qWait(150);
    ui.capture("mixer");

    int ran = 0;
    for (const auto& [name, section] : sections)
        if (only.isEmpty() || only == name) {
            section(desk);
            ++ran;
        }
    check(ran > 0, "A known section");
    check(scriptErrors.isEmpty(), "No script errors: " + scriptErrors.join("; ").toStdString());
}
} // namespace
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    printMessage = qInstallMessageHandler(watch);
    QStandardPaths::setTestModeEnabled(true);
    app.setOrganizationName("AureonTest");
    app.setApplicationName("MixDeskWindow");
    return runTests([&] {
        QTemporaryDir temp;
        const auto args = app.arguments();
        check(args.size() >= 3 && temp.isValid() && QDir().mkpath(args.at(2)), "Test area");
        Studio studio(
            {args.at(1), temp.path() + "/Projects", temp.path() + "/Cache", temp.path() + "/prefs.ini"});
        QQmlApplicationEngine engine;
        auto* window = openWindow(engine, studio);
        check(window, "Load the editor");
        exercise(studio, {window, args.at(2)}, args.value(3));
    });
}
