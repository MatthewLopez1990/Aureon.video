pragma ComponentBehavior: Bound
import QtCore
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: fx
    objectName: namePrefix + "clipAudio"
    required property var shell
    property string namePrefix: ""
    property bool showClipMix: false
    readonly property var clip: Studio.selectedPart
    readonly property int at: visible ? Studio.player.position - (clip.soundAt || 0) : -1
    readonly property int frames: clip.soundEnd - clip.soundFirst || 0
    readonly property var points: clip.volumeKeys || []
    readonly property bool onKey: points.some(k => k.frame === at)
    readonly property bool inside: at >= 0 && at < frames
    visible: Studio.selected && !!clip.sound
    enabled: Studio.canTrim && !Studio.busy
    Layout.fillWidth: true
    spacing: 7
    // Automation multiplies the clip volume, so a clip without keys sits at 100%.
    function gainAt(frame) {
        if (!points.length) return 1;
        let a = points[0];
        for (const b of points) {
            if (frame <= b.frame)
                return a.frame === b.frame ? a.gain : a.gain + (b.gain - a.gain) * (frame - a.frame) / (b.frame - a.frame);
            a = b;
        }
        return a.gain;
    }
    function level(frame) {
        return Math.round(100 * gainAt(frame));
    }
    function nudgeKey(by) {
        const to = Math.max(0, Math.min(frames - 1, at + by));
        // Landing on another key would erase it.
        if (!onKey || points.some(k => k.frame === to))
            return;
        const start = clip.soundAt;
        Studio.dragVolume(at, to, gainAt(at));
        Studio.player.seek(start + to);
    }
    function shiftKeys(by) {
        let left = 0, right = frames;
        if (section) {
            left = right = at;
            for (const k of points) {
                if (k.frame <= at)
                    left = k.frame;
                else {
                    right = k.frame;
                    break;
                }
            }
        }
        Studio.shiftVolumeSegment(Studio.selectedId, left, right, by);
    }
    readonly property int second: Math.max(12, Math.round(Studio.fps))
    readonly property bool shapeFits: inside && frames > second + 1
    // One second around the playhead, moved inward near the ends of the clip.
    function shape(edge, level) {
        const start = Math.max(0, Math.min(frames - 1 - second, at - Math.round(second / 2)));
        Studio.dip(start, start + second, edge, level);
    }
    property bool section: false
    readonly property var gainMarks: [[0, "−∞"], [50.12, "−6"], [100, "0"], [200, "+6"], [400, "+12"]]

    // A copied sound is kept with the layout, so every panel and later project can use it.
    property var copied: null
    Settings {
        id: shelf
        category: "mixdesk"
        location: Studio.layoutFile
    }
    function recall() {
        copied = null;
        try {
            const sound = JSON.parse(String(shelf.value("sound", "null")));
            const inRange = (name, low, high) => Number.isFinite(sound[name]) && sound[name] >= low && sound[name] <= high;
            if (sound && inRange("gain", 0, 4) && inRange("pan", -1, 1) && sound.fadeIn >= 0 && sound.fadeOut >= 0
                    && ["low", "mid", "high"].every(name => inRange(name, -12, 12)))
                copied = sound;
        } catch (e) {
            console.warn("The copied sound could not be read.");
        }
    }
    function copySound() {
        const sound = {};
        for (const name of ["gain", "pan", "fadeIn", "fadeOut", "low", "mid", "high", "bypass", "noise"])
            sound[name] = clip[name];
        shelf.setValue("sound", JSON.stringify(sound));
        Studio.notice("Sound copied");
    }
    // The mixer and the inspector can both be open.
    Connections {
        target: Studio
        function onNotice() { if (fx.visible) fx.recall(); }
    }
    function pasteSound() {
        if (copied) Studio.applyClipSound(Studio.selectedId, copied);
    }

    property bool auditioning: false
    property bool looping: false
    property string auditioned: ""
    function playClip() {
        auditioned = Studio.selectedId;
        auditioning = true;
        Studio.player.playRange(clip.soundAt, clip.soundAt + frames);
    }
    function followClip() {
        if (auditioning && !Studio.player.playingRange)
            auditioning = false;
    }
    Connections {
        target: Studio.player
        enabled: fx.auditioning
        // An edit stops and restarts playback in one go. Wait for the outcome.
        function onStateChanged() { Qt.callLater(fx.followClip); }
        function onRangeFinished() {
            if (fx.looping && fx.auditioned === Studio.selectedId)
                fx.playClip();
            else
                fx.auditioning = false;
        }
    }

    function jumpKey(dir) {
        if (!points.length)
            return;
        let target = null;
        if (dir < 0) {
            for (const k of points)
                if (k.frame < at)
                    target = k.frame;
        } else {
            for (const k of points)
                if (k.frame > at) {
                    target = k.frame;
                    break;
                }
        }
        if (target === null)
            target = dir < 0 ? points[points.length - 1].frame : points[0].frame;
        Studio.player.seek(clip.soundAt + Math.min(Math.max(0, frames - 1), target));
    }
    function sync() {
        gain.value = level(at);
        mixGain.value = Math.round((clip.gain ?? 1) * 100);
        mixBalance.side = Math.round((clip.pan || 0) * 100);
        bass.value = clip.low || 0;
        middle.value = clip.mid || 0;
        treble.value = clip.high || 0;
        audioFades.loadValues(0, Math.max(0, frames), 0, 0, clip.fadeIn || 0, clip.fadeOut || 0);
    }
    onClipChanged: {
        if (auditioning && Studio.selectedId !== auditioned)
            auditioning = false;
        if (visible) {
            sync();
            recall();
        }
    }
    onVisibleChanged: {
        if (visible) {
            sync();
            recall();
        } else {
            auditioning = false;
        }
    }
    onAtChanged: if (visible) gain.value = level(at)
    ColumnLayout {
        visible: fx.showClipMix
        Layout.fillWidth: true
        spacing: 7
        MixFields.Heading { text: "Clip mix" }
        MixFields.Setting {
            id: mixGain
            controlName: fx.namePrefix + "clipVolume"
            label: "Clip volume"
            labelWidth: 78
            to: 400
            step: 1
            unit: "%"
            marks: fx.gainMarks
            onReleased: pos => Studio.setClipGain(Studio.selectedId, pos / 100)
        }
        MixFields.Balance {
            id: mixBalance
            level: fx.clip.gain ?? 1
            entryName: fx.namePrefix + "clipLevel"
            downName: fx.namePrefix + "clipDown"
            upName: fx.namePrefix + "clipUp"
            panLabel: "Clip pan"
            panName: fx.namePrefix + "clipPan"
            panEntryName: fx.namePrefix + "clipPanEntry"
            pan: fx.clip.pan || 0
            onLevelPicked: level => Studio.setClipGain(Studio.selectedId, level)
            onPanReleased: pos => Studio.setClipPan(Studio.selectedId, pos / 100)
            onPanPicked: next => Studio.setClipPan(Studio.selectedId, next)
        }
        FadeCurveEditor {
            id: audioFades
            mode: "audio"
            compact: true
            enabled: Studio.canTrim && !Studio.busy
            onFadesEdited: (vIn, vOut, aIn, aOut) => Studio.setClipFades(Studio.selectedId, 1, aIn, aOut)
        }
    }
    MixFields.Heading {
        text: "Clip automation"
        Tool {
            objectName: fx.namePrefix + "levelClipAudio"
            text: "Level audio"
            small: true
            hint: "Normalize loudness and insert editable keyframes to balance soft drop-offs."
            onClicked: Studio.levelClipAudio(Studio.selectedId)
        }
        Tool { text: "Dip…"; small: true; onClicked: fx.shell.dialogs.workbench.show(1,"") }
    }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 84
        radius: 6
        color: Theme.well
        border.width: 1
        border.color: Theme.line
        Strip {
            anchors.fill: curve
            studio: Studio
            source: fx.clip.soundSource || fx.clip.source || ""
            waveform: true
            fullWidth: curve.width
            scroll: 0
            first: fx.clip.soundFirst || 0
            end: fx.clip.soundEnd || 0
            available: fx.clip.soundMaxFrames || 0
            gain: curve.liveGain
            volumeKeys: curve.livePoints
            fadeIn: fx.clip.fadeIn || 0
            fadeOut: fx.clip.fadeOut || 0
            opacity: 0.72
        }
        Canvas {
            id: curve
            anchors.fill: parent
            anchors.margins: 6
            readonly property real unit: width / Math.max(1, fx.frames)
            readonly property var livePoints: envDrag.activeDrag && envDrag.mode === "key"
                                              ? envDrag.previewKeys()
                                              : envDrag.activeDrag && envDrag.mode === "newkey"
                                                ? envDrag.previewNewKeys()
                                                : fx.points
            readonly property real liveGain: envDrag.activeDrag && envDrag.mode === "gain"
                                             ? envDrag.dragGain
                                             : (fx.clip.gain ?? 1.0)
            onLivePointsChanged: requestPaint()
            onLiveGainChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: Theme.envelope(getContext("2d"), livePoints, unit, 0, width, height, liveGain)
            Rectangle {
                visible: fx.inside
                width: 1
                height: parent.height
                x: parent.width * fx.at / Math.max(1, fx.frames)
                color: Theme.text
            }
            MouseArea {
                id: envDrag
                anchors.fill: parent
                hoverEnabled: true
                preventStealing: true
                property bool activeDrag: false
                property string mode: "" // "key", "newkey", "gain"
                property int original: -1
                property int frame: 0
                property real dragGain: 1.0
                property real startGain: 1.0
                property bool moved: false
                function findKey(mx, my) {
                    return fx.points.find(k =>
                        Math.abs(k.frame * curve.unit - mx) <= 8 &&
                        Math.abs(Theme.gainToY(k.gain, height, 4) - my) <= 9) || null;
                }
                function previewKeys() {
                    const out = fx.points.filter(k => k.frame !== original && k.frame !== frame);
                    out.push({ frame: frame, gain: dragGain });
                    out.sort((a, b) => a.frame - b.frame);
                    return out;
                }
                function previewNewKeys() {
                    const out = fx.points.filter(k => k.frame !== frame);
                    out.push({ frame: frame, gain: dragGain });
                    out.sort((a, b) => a.frame - b.frame);
                    return out;
                }
                cursorShape: activeDrag ? Qt.ClosedHandCursor : Qt.CrossCursor
                onPressed: mouse => {
                    const maxF = Math.max(0, fx.frames - 1);
                    const f = Math.max(0, Math.min(maxF, Math.round(mouse.x / Math.max(0.0001, curve.unit))));
                    const g = Theme.yToGain(mouse.y, height, 4);
                    const pt = findKey(mouse.x, mouse.y);
                    moved = false;
                    if (pt) {
                        Studio.player.pause();
                        mode = "key";
                        original = frame = pt.frame;
                        dragGain = startGain = pt.gain;
                        activeDrag = true;
                        return;
                    }
                    if (mouse.modifiers & Qt.AltModifier) {
                        Studio.player.pause();
                        mode = "newkey";
                        original = -1;
                        frame = f;
                        dragGain = startGain = g;
                        activeDrag = true;
                        return;
                    }
                    if (!fx.points.length && Math.abs(Theme.gainToY(fx.clip.gain ?? 1.0, height, 4) - mouse.y) <= 10) {
                        Studio.player.pause();
                        mode = "gain";
                        frame = f;
                        dragGain = startGain = fx.clip.gain ?? 1.0;
                        activeDrag = true;
                        return;
                    }
                    Studio.player.seek(fx.clip.soundAt + f);
                }
                onPositionChanged: mouse => {
                    if (!pressed || !activeDrag)
                        return;
                    moved = true;
                    const maxF = Math.max(0, fx.frames - 1);
                    if (mode === "key" || mode === "newkey")
                        frame = Math.max(0, Math.min(maxF, Math.round(mouse.x / Math.max(0.0001, curve.unit))));
                    dragGain = Theme.yToGain(mouse.y, height, 4);
                }
                onReleased: {
                    if (activeDrag) {
                        if (mode === "key" && original >= 0 && (moved || frame !== original))
                            Studio.dragVolume(original, frame, dragGain);
                        else if (mode === "newkey")
                            Studio.volumeKey(frame, dragGain, false);
                        else if (mode === "gain" && Math.abs(dragGain - startGain) >= 0.005)
                            Studio.setClipGain(Studio.selectedId, dragGain);
                    }
                    activeDrag = false;
                    mode = "";
                    original = -1;
                }
                onDoubleClicked: mouse => {
                    const pt = findKey(mouse.x, mouse.y);
                    if (pt)
                        Studio.volumeKey(pt.frame, 0, true);
                }
                onCanceled: {
                    activeDrag = false;
                    mode = "";
                    original = -1;
                }
                Hint { text: "Drag line for volume · Drag diamond to edit · Option-click to add key · Double-click diamond to remove" }
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        MixFields.Setting {
            id: gain
            controlName: fx.namePrefix + "keyGain"
            label: "Volume at playhead"
            stacked: true
            to: 400
            step: 1
            unit: "%"
            marks: fx.gainMarks
            enabled: fx.inside
            onReleased: pos => {
                if (fx.onKey)
                    Studio.volumeKey(fx.at, pos / 100, false);
            }
        }
        MixFields.LevelEntry {
            Layout.alignment: Qt.AlignVCenter
            objectName: fx.namePrefix + "keyLevel"
            amount: fx.gainAt(fx.at)
            repeats: true
            enabled: fx.inside && !Studio.player.playing
            Accessible.name: "Key level at the playhead in decibels"
            Hint { text: "Type a level such as -6 or 50% to set a key at the playhead." }
            onEntered: next => Studio.volumeKey(fx.at, next, false)
        }
    }
    Flow {
        Layout.fillWidth: true
        spacing: 4
        Tool {
            objectName: fx.namePrefix + "prevVolumeKey"
            glyph: "back"
            iconSize: 14
            small: true
            quiet: true
            enabled: fx.points.length > 0
            hint: "Previous volume keyframe"
            onClicked: fx.jumpKey(-1)
        }
        Tool {
            objectName: fx.namePrefix + "volumeKey"
            text: !fx.inside ? "Go to clip" : fx.onKey ? "Update key" : "Add key"
            small: true
            primary: true
            enabled: !Studio.player.playing
            onClicked: fx.inside ? Studio.volumeKey(fx.at, gain.value / 100, false) : Studio.player.seek(fx.clip.soundAt)
        }
        Tool {
            objectName: fx.namePrefix + "nextVolumeKey"
            glyph: "forward"
            iconSize: 14
            small: true
            quiet: true
            enabled: fx.points.length > 0
            hint: "Next volume keyframe"
            onClicked: fx.jumpKey(1)
        }
        Tool {
            objectName: fx.namePrefix + "keyEarlier"
            small: true; quiet: true; text: "−1 f"; hint: "Move this key one frame earlier."
            enabled: fx.onKey && fx.at > 0 && !Studio.player.playing
            onClicked: fx.nudgeKey(-1)
        }
        Tool {
            objectName: fx.namePrefix + "keyLater"
            small: true; quiet: true; text: "+1 f"; hint: "Move this key one frame later."
            enabled: fx.onKey && fx.at < fx.frames - 1 && !Studio.player.playing
            onClicked: fx.nudgeKey(1)
        }
        Tool {
            objectName: fx.namePrefix + "removeVolumeKey"
            small: true; text: "Remove"; hint: "Remove the key at the playhead."
            enabled: fx.onKey; onClicked: Studio.volumeKey(fx.at, 0, true)
        }
        Tool {
            objectName: fx.namePrefix + "resetVolumeKeys"
            small: true; quiet: true; text: "Reset"; hint: "Remove every volume key from this clip."
            enabled: !!fx.points.length; onClicked: Studio.volumeKey(-1, 0, true)
        }
    }
    Flow {
        Layout.fillWidth: true
        spacing: 4
        Tool {
            objectName: fx.namePrefix + "softDip"
            small: true; text: "Dip 1 s"; hint: "Lower one second around the playhead to 30%, with soft edges."
            enabled: fx.shapeFits
            onClicked: fx.shape(Math.max(1, Math.round(fx.second / 4)), .3)
        }
        Tool {
            objectName: fx.namePrefix + "silence"
            small: true; text: "Silence 1 s"; hint: "Silence one second around the playhead."
            enabled: fx.shapeFits
            onClicked: fx.shape(2, 0)
        }
        Tool {
            objectName: fx.namePrefix + "lowerKeys"
            small: true; quiet: true; text: "Keys −5%"
            hint: fx.section ? "Lower the keys on each side of the playhead." : "Lower every key and keep the shape."
            enabled: fx.points.length > 0
            onClicked: fx.shiftKeys(-.05)
        }
        Tool {
            objectName: fx.namePrefix + "raiseKeys"
            small: true; quiet: true; text: "+5%"; Accessible.name: "Keys +5%"
            hint: fx.section ? "Raise the keys on each side of the playhead." : "Raise every key and keep the shape."
            enabled: fx.points.length > 0
            onClicked: fx.shiftKeys(.05)
        }
        MixFields.Latch {
            objectName: fx.namePrefix + "sectionOnly"
            text: "This section"
            hint: "Raise or lower only the keys on each side of the playhead."
            active: fx.section
            enabled: fx.points.length > 0
            onClicked: fx.section = !fx.section
        }
    }
    Flow {
        Layout.fillWidth: true
        spacing: 4
        Repeater {
            model: fx.visible ? fx.points : []
            Tool {
                required property var modelData
                small: true
                implicitHeight: 24
                glyph: "diamond"
                iconSize: 9
                font.family: Theme.mono
                font.pixelSize: 11
                text: modelData.frame + "f  ·  " + Math.round(modelData.gain*100) + "%"
                active: fx.at === modelData.frame
                onClicked: Studio.player.seek(fx.clip.soundAt + Math.min(fx.frames-1, modelData.frame))
            }
        }
    }
    readonly property var eqBands: [bass.value, middle.value, treble.value]
    onEqBandsChanged: eqCurve.requestPaint()
    // The same filters as media/ClipAudio.hpp, so the line shows what the mix does.
    function eqBand(index, db, hz) {
        const w0 = 2 * Math.PI * [180, 1200, 6000][index] / 48000;
        const a = Math.pow(10, db / 40), c = Math.cos(w0);
        let over, under;
        if (index === 1) {
            const alpha = Math.sin(w0) / 2;
            over = [1 + alpha * a, -2 * c, 1 - alpha * a];
            under = [1 + alpha / a, -2 * c, 1 - alpha / a];
        } else {
            const s = index === 0 ? 1 : -1, u = a + 1, v = a - 1, r = Math.sqrt(2 * a) * Math.sin(w0);
            over = [a * (u - s * v * c + r), 2 * a * (s * v - u * c), a * (u - s * v * c - r)];
            under = [u + s * v * c + r, -2 * (s * v + u * c), u + s * v * c - r];
        }
        const w = 2 * Math.PI * hz / 48000;
        const power = k => k[0] * k[0] + k[1] * k[1] + k[2] * k[2]
                         + 2 * (k[0] * k[1] + k[1] * k[2]) * Math.cos(w) + 2 * k[0] * k[2] * Math.cos(2 * w);
        return 10 * Math.log10(power(over) / power(under));
    }
    function eqResponse(hz) {
        return eqBands.reduce((sum, db, index) => db ? sum + eqBand(index, db, hz) : sum, 0);
    }
    MixFields.Heading {
        text: "Equalizer"
        MixFields.Latch {
            text: "Bypass"; lit: "#F4C574"; active: !!fx.clip.bypass
            onClicked: Studio.audioOptions(!active,!!fx.clip.noise,Studio.limiting)
        }
    }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: 76
        radius: 6
        color: Theme.well
        border.width: 1
        border.color: Theme.line
        Hint { text: "How the equalizer changes this clip, from low sounds on the left to high on the right." }
        // Plain canvas on purpose. One with its own functions could lose them while the panel was in use.
        Canvas {
            id: eqCurve
            objectName: fx.namePrefix + "eqCurve"
            anchors.fill: parent
            anchors.margins: 4
            anchors.bottomMargin: 16
            opacity: fx.clip.bypass ? .35 : 1
            readonly property color frame: Theme.line
            onFrameChanged: requestPaint()
            onWidthChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d");
                ctx.clearRect(0, 0, width, height);
                const y = db => height * (.5 - Math.max(-15, Math.min(15, db)) / 30);
                const x = hz => width * Math.log(hz / 30) / Math.log(16000 / 30);
                ctx.lineWidth = 1;
                ctx.strokeStyle = String(Theme.line);
                ctx.beginPath();
                for (const hz of [100, 1000, 10000]) {
                    ctx.moveTo(x(hz), 0);
                    ctx.lineTo(x(hz), height);
                }
                for (const db of [-12, 12]) {
                    ctx.moveTo(0, y(db));
                    ctx.lineTo(width, y(db));
                }
                ctx.stroke();
                ctx.strokeStyle = String(Theme.grip);
                ctx.beginPath();
                ctx.moveTo(0, y(0));
                ctx.lineTo(width, y(0));
                ctx.stroke();
                const line = [];
                for (let at = 0; at < width + 3; at += 3)
                    line.push([Math.min(at, width), y(fx.eqResponse(30 * Math.pow(16000 / 30, at / Math.max(1, width))))]);
                const trace = () => line.forEach((p, i) => i ? ctx.lineTo(p[0], p[1]) : ctx.moveTo(p[0], p[1]));
                ctx.beginPath();
                trace();
                ctx.lineTo(width, y(0));
                ctx.lineTo(0, y(0));
                ctx.closePath();
                ctx.fillStyle = String(Qt.tint(Theme.well, Qt.alpha(Theme.teal, .2)));
                ctx.fill();
                ctx.lineWidth = 2;
                ctx.strokeStyle = String(Theme.teal);
                ctx.beginPath();
                trace();
                ctx.stroke();
            }
        }
        Repeater {
            model: [[100, "100"], [1000, "1k"], [10000, "10k Hz"]]
            LabelText {
                required property var modelData
                x: Math.min(eqCurve.x + eqCurve.width - width, eqCurve.x + eqCurve.width * Math.log(modelData[0] / 30) / Math.log(16000 / 30) - width / 2)
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 2
                text: modelData[1]
                font.family: Theme.mono
                font.pixelSize: 10
                color: Theme.muted
                Accessible.ignored: true
            }
        }
    }
    component Band: MixFields.Setting {
        from: -12; to: 12; step: .5; origin: 0; signed: true; unit: " dB"; labelWidth: 104; readingWidth: 60
    }
    Band { id: bass; controlName: fx.namePrefix + "eqBass"; label: "Bass  ·  180 Hz" }
    Band { id: middle; controlName: fx.namePrefix + "eqMid"; label: "Mid  ·  1.2 kHz" }
    Band { id: treble; controlName: fx.namePrefix + "eqTreble"; label: "Treble  ·  6 kHz" }
    function setBands(low, mid, high) {
        bass.value = low;
        middle.value = mid;
        treble.value = high;
    }
    readonly property bool eqWaiting: bass.value !== (clip.low || 0) || middle.value !== (clip.mid || 0)
                                      || treble.value !== (clip.high || 0)
    Flow {
        Layout.fillWidth: true
        spacing: 4
        Repeater {
            model: [
                ["Flat", 0, 0, 0, "Turn the equalizer back to neutral."],
                ["Voice", -4, 3, 1, "Clear up speech and reduce rumble."],
                ["Warm", 3, -1, -2.5, "Fuller lows and softer highs."],
                ["Bright", -1, 1, 4, "Add air and detail."],
                ["Phone", -12, 6, -12, "Sound like a small speaker or a phone call."],
                ["Under voice", 1, -5, -1, "Make room in music for someone speaking."]
            ]
            Tool {
                required property var modelData
                objectName: fx.namePrefix + "eqPreset-" + modelData[0]
                small: true
                text: modelData[0]
                hint: modelData[4]
                onClicked: {
                    Studio.equalize(modelData[1], modelData[2], modelData[3]);
                    fx.setBands(modelData[1], modelData[2], modelData[3]);
                }
            }
        }
    }
    Flow {
        Layout.fillWidth: true
        spacing: 4
        Tool {
            objectName: fx.namePrefix + "applyEq"
            small: true; text: "Apply EQ"; primary: fx.eqWaiting
            enabled: fx.eqWaiting
            onClicked: Studio.equalize(bass.value,middle.value,treble.value)
        }
        Tool {
            objectName: fx.namePrefix + "revertEq"
            small: true; quiet: true; text: "Revert"; hint: "Return the bands to the saved equalizer."
            enabled: fx.eqWaiting
            onClicked: fx.setBands(fx.clip.low || 0, fx.clip.mid || 0, fx.clip.high || 0)
        }
        MixFields.Latch {
            active: !!fx.clip.noise; text: "Noise gate"
            hint: "Reduce room tone between phrases. Toggle during playback to compare."
            onClicked: Studio.audioOptions(!!fx.clip.bypass,!active,Studio.limiting)
        }
        MixFields.Latch {
            active: Studio.limiting; text: "Mix limiter"
            hint: "Limit the full stereo mix to −1 dBFS."
            onClicked: Studio.audioOptions(!!fx.clip.bypass,!!fx.clip.noise,!active)
        }
    }
    MixFields.Heading { text: "Listen and reuse" }
    Flow {
        Layout.fillWidth: true
        spacing: 4
        Tool {
            objectName: fx.namePrefix + "playClip"
            small: true
            glyph: fx.auditioning ? "stop" : "play"
            iconSize: 13
            text: fx.auditioning ? "Stop" : "Play clip"
            hint: "Play the mix from the start of this clip to its end."
            onClicked: fx.auditioning ? Studio.player.pause() : fx.playClip()
        }
        MixFields.Latch {
            objectName: fx.namePrefix + "loopClip"
            text: "Loop"
            hint: "Repeat this clip while you adjust it."
            active: fx.looping
            onClicked: fx.looping = !fx.looping
        }
        Tool {
            objectName: fx.namePrefix + "copySound"
            small: true; text: "Copy sound"
            hint: "Copy this clip’s volume, pan, fades, equalizer and noise gate. It stays available in later projects."
            onClicked: fx.copySound()
        }
        Tool {
            objectName: fx.namePrefix + "pasteSound"
            small: true; text: "Paste sound"
            hint: "Use the copied volume, pan, fades, equalizer and noise gate here. Volume keys stay as they are."
            enabled: !!fx.copied
            onClicked: fx.pasteSound()
        }
    }
    LabelText {
        id: levelText
        font.family: Theme.mono
        font.pixelSize: 11
        color: Theme.secondary
        function refresh() { text = "Mix · " + Studio.loudness().toFixed(1)+" LUFS  ·  400 ms" }
        Timer { running: fx.visible && Studio.player.playing; interval: 180; repeat: true; onTriggered: levelText.refresh() }
        // Paused, the reading only changes with an edit or a new position.
        onVisibleChanged: if (visible) refresh()
        Component.onCompleted: refresh()
        Connections {
            target: Studio.player
            enabled: fx.visible
            function onStateChanged() { levelText.refresh(); }
            function onMoved() { if (!Studio.player.playing) levelText.refresh(); }
        }
    }
}
