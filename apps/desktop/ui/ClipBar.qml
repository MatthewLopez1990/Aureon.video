pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: bar
    required property var timing
    required property var modelData
    readonly property var part: modelData
    readonly property bool audio: part.audio
    readonly property bool primarySelected: Studio.selectedId === part.id
    readonly property bool selected: Studio.selectedIds.includes(part.id)
    readonly property bool moving: timing.dragId === part.id && timing.edge === 0 && (!timing.independentEdge || audio === timing.dragPart.audio)
    readonly property bool multiMoving: !!timing.dragId && timing.edge === 0 && Studio.selectedCount > 1 && selected && timing.dragId !== part.id && Studio.selectedIds.includes(timing.dragId)
    readonly property bool trimming: timing.dragId === part.id && timing.edge !== 0 && (timing.independentEdge ? (audio === timing.dragPart.audio)
                                                                                                               : (audio === timing.audioDrag || (!timing.audioDrag && part.linked)))
    readonly property bool fadeDraggingSelf: !!timing.fadeDrag && timing.fadeDrag.clipId === part.id && (timing.fadeDrag.both || timing.fadeDrag.audio === audio)
    readonly property int shownFadeIn: fadeDraggingSelf && timing.fadeDrag.isIn ? timing.fadeDrag.frames : part.fadeIn
    readonly property int shownFadeOut: fadeDraggingSelf && !timing.fadeDrag.isIn ? timing.fadeDrag.frames : part.fadeOut
    readonly property int shownDissolve: (!!timing.dissolveDrag && timing.dissolveDrag.clipId === part.id && timing.dissolveDrag.audio === audio)
                                         ? timing.dissolveDrag.frames : (audio ? (part.audioCrossfade || 0) : (part.dissolve || 0))
    readonly property color fadeColor: audio ? Theme.teal : Theme.gold
    readonly property color ink: Theme.trackInk(audio, part.trackColor || 0)
    readonly property bool dropTargeted: !!timing.dropHighlight
                                         && (timing.dropHighlight.id === part.id || (timing.dropHighlight.zone === "cut" && timing.dropHighlight.prevId === part.id))
                                         && (timing.dropHighlight.group === "both" || timing.dropHighlight.audio === audio)
    readonly property int nextCutFrames: audio ? (part.nextAudioCrossfade || 0) : (part.nextDissolve || 0)
    readonly property int shownPostFrames: (!!timing.dissolveDrag && timing.dissolveDrag.clipId === part.id && timing.dissolveDrag.audio === audio)
                                           ? Math.ceil(timing.dissolveDrag.frames / 2)
                                           : (part.dissolvePost || shownDissolve)
    readonly property int shownNextPreFrames: (part.nextDissolvePre || 0)
    readonly property string jlBadge: {
        if (!audio || !part.linked)
            return "";
        const fps = Math.max(1, Studio.fps || 24);
        const parts = [];
        if (part.soundLead)
            parts.push("J " + (part.soundLead > 0 ? "+" : "") + (part.soundLead / fps).toFixed(1) + "s");
        if (part.soundTail)
            parts.push("L " + (part.soundTail > 0 ? "+" : "") + (part.soundTail / fps).toFixed(1) + "s");
        return parts.join(" · ");
    }
    readonly property int fromFrame: part.first + (trimming && timing.edge < 0 ? timing.delta : 0)
    readonly property int toFrame: part.end + (trimming && timing.edge > 0 ? timing.delta : 0)
    readonly property int position: part.at + (moving || multiMoving || (trimming && timing.edge < 0) ? timing.delta : 0)
    readonly property bool handles: primarySelected && Studio.selectedCount === 1 && Studio.canTrim && !Studio.busy && !timing.shell.bladeMode
    readonly property real offset: Math.max(0, timing.scroll - x)
    readonly property int keySize: height >= 110 ? 11 : 7 // Keyframes grow with a stretched track.
    objectName: audio ? "audioClip" : "videoClip"
    x: timing.inset + position * timing.unit
    width: Math.max(1, (toFrame - fromFrame) * timing.unit)
    y: moving ? Math.max(timing.rulerHeight - 14, timing.yFor(audio, timing.lane)) : timing.yFor(audio, part.lane)
    height: timing.heightFor(audio, moving ? timing.lane : part.lane)
    z: selected ? 3 : 2
    opacity: moving || multiMoving ? .78 : 1
    activeFocusOnTab: true
    Accessible.role: Accessible.Button
    Accessible.name: part.title + ", " + (audio ? "sound" : "video") + ", " + Studio.seconds(part.end - part.first) + " seconds"
    Accessible.onPressAction: choose()
    Keys.onReturnPressed: choose()

    function choose() {
        Studio.selectClip(part.id);
        Studio.player.seek(part.at);
    }
    function cut() {
        if (audio && part.linked)
            timing.shell.dialogs.soundEdges();
        else
            timing.shell.dialogs.trim();
    }
    Rectangle {
        id: surface
        anchors.fill: parent
        anchors.rightMargin: bar.width > 6 ? 1 : 0 // A hairline of lane separates neighbors.
        radius: 4
        clip: true
        color: !Studio.ready ? "#522c34" : Qt.tint(Theme.tools, Qt.alpha(bar.ink, bar.selected ? .34 : .2))
        readonly property bool caption: !bar.audio || height > 67 || !bar.part.linked
        Strip {
            studio: Studio
            source: bar.part.file
            waveform: bar.audio
            waveColor: Qt.tint(bar.ink, Theme.strongContrast ? "#80ffffff" : "#40ffffff")
            x: bar.offset
            y: surface.caption ? (bar.audio ? 15 : 21) : 2
            height: Math.max(0, parent.height - y - 2)
            width: Math.max(0, Math.min(bar.timing.viewWidth, parent.width - x))
            scroll: x
            fullWidth: bar.width
            first: bar.fromFrame
            end: bar.toFrame
            available: bar.part.maxFrames
            gain: bar.audio ? audioEnv.clipGain : 1.0
            volumeKeys: bar.audio ? audioEnv.points : []
            fadeIn: bar.audio ? bar.shownFadeIn : 0
            fadeOut: bar.audio ? bar.shownFadeOut : 0
            crossfadeIn: bar.audio && bar.shownDissolve > 0 ? bar.shownPostFrames : 0
            crossfadeOut: bar.audio ? bar.shownNextPreFrames : 0
        }
        Row {
            visible: surface.caption && bar.width > 44
            z: 1 // Fades and envelopes pass behind the name.
            x: bar.offset + (bar.handles && !bar.offset ? 18 : 9)
            y: 3
            spacing: 5
            Glyph {
                name: "link"
                size: 14
                visible: bar.part.linked && bar.timing.inViewport(bar.y, height)
                ink: bar.ink
            }
            LabelText {
                text: (bar.part.speed !== 100 ? bar.part.speed / 100 + "×  " : "") + bar.part.title
                font.pixelSize: bar.audio ? 11 : 12
                font.weight: Font.Medium
                width: Math.max(0, bar.width - parent.x - (bar.jlBadge && bar.width > 96 ? jlPill.width + 42 : bar.handles ? 28 : 18))
            }
        }
        Rectangle {
            id: jlPill
            visible: !!bar.jlBadge && bar.width > 72
            z: 1
            anchors.right: parent.right
            anchors.rightMargin: bar.handles ? 17 : 8
            y: 2
            radius: 3
            color: Qt.alpha(Theme.surround, .8)
            border.width: 1
            border.color: Qt.alpha(Theme.teal, .6)
            width: jlText.implicitWidth + 8
            height: 15
            LabelText {
                id: jlText
                anchors.centerIn: parent
                font.family: Theme.mono
                font.pixelSize: 9
                color: Theme.teal
                text: bar.jlBadge
            }
        }
        Canvas {
            id: audioEnv
            objectName: bar.audio && bar.selected ? "audioEnvelope" : ""
            readonly property var basePoints: bar.audio ? (bar.part.volumeKeys || []) : []
            readonly property var points: pointDrag.activeDrag && (pointDrag.mode === "key" || pointDrag.mode === "newkey")
                                          ? pointDrag.previewKeys()
                                          : pointDrag.activeDrag && pointDrag.mode === "segment"
                                            ? pointDrag.previewSegmentKeys()
                                            : basePoints
            readonly property real clipGain: pointDrag.activeDrag && pointDrag.mode === "gain"
                                             ? pointDrag.gain
                                             : (bar.part.gain ?? 1.0)
            readonly property real unit: bar.timing.unit
            visible: bar.audio && !bar.trimming && bar.height >= 24
            x: bar.offset
            width: Math.max(0, Math.min(bar.timing.viewWidth, bar.width - x))
            y: surface.caption ? 15 : 1
            height: Math.max(0, surface.height - y - 1)
            readonly property color keyInk: Theme.keyframe
            onKeyInkChanged: requestPaint()
            onPointsChanged: requestPaint()
            onClipGainChanged: requestPaint()
            onUnitChanged: requestPaint()
            onXChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            function keyY(gain) {
                return Theme.gainToY(gain, height, 4);
            }
            onPaint: Theme.envelope(getContext("2d"), points, unit, x, width, height, clipGain, bar.keySize / 2 + 1)
        }
        // Incoming half of a centered dissolve/crossfade (post-cut), and outgoing pre-cut tail half on the preceding clip.
        Canvas {
            id: wedge
            objectName: bar.audio ? "audioCrossfade" : "dissolve"
            visible: bar.shownDissolve > 0
            width: Math.min(bar.width, Math.max(1, bar.shownPostFrames) * bar.timing.unit)
            height: parent.height
            readonly property color shade: Theme.surround
            onShadeChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d");
                ctx.clearRect(0, 0, width, height);
                if (bar.audio) {
                    ctx.fillStyle = Qt.alpha(Theme.teal, .21);
                    ctx.beginPath();
                    ctx.moveTo(0, height);
                    ctx.lineTo(width, 0);
                    ctx.lineTo(width, height);
                    ctx.lineTo(0, 0);
                    ctx.closePath();
                    ctx.fill();
                    ctx.strokeStyle = Theme.teal;
                    ctx.lineWidth = 1.5;
                    ctx.beginPath();
                    ctx.moveTo(0, height);
                    ctx.lineTo(width, 0);
                    ctx.moveTo(0, 0);
                    ctx.lineTo(width, height);
                    ctx.stroke();
                } else {
                    ctx.fillStyle = Qt.alpha(Theme.surround, .63);
                    ctx.beginPath();
                    ctx.moveTo(0, 0);
                    ctx.lineTo(width, 0);
                    ctx.lineTo(0, height);
                    ctx.fill();
                }
            }
        }
        Canvas {
            id: outWedge
            visible: bar.shownNextPreFrames > 0
            readonly property real preW: Math.min(bar.width, bar.shownNextPreFrames * bar.timing.unit)
            x: Math.max(0, bar.width - preW)
            width: preW
            height: parent.height
            readonly property color shade: Theme.surround
            onShadeChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d");
                ctx.clearRect(0, 0, width, height);
                if (bar.audio) {
                    ctx.fillStyle = Qt.alpha(Theme.teal, .21);
                    ctx.beginPath();
                    ctx.moveTo(0, 0);
                    ctx.lineTo(width, height);
                    ctx.lineTo(0, height);
                    ctx.closePath();
                    ctx.fill();
                    ctx.strokeStyle = Theme.teal;
                    ctx.lineWidth = 1.5;
                    ctx.beginPath();
                    ctx.moveTo(0, 0);
                    ctx.lineTo(width, height);
                    ctx.moveTo(0, height);
                    ctx.lineTo(width, 0);
                    ctx.stroke();
                } else {
                    ctx.fillStyle = Qt.alpha(Theme.surround, .63);
                    ctx.beginPath();
                    ctx.moveTo(0, 0);
                    ctx.lineTo(width, 0);
                    ctx.lineTo(width, height);
                    ctx.fill();
                }
            }
        }
        Canvas {
            id: fadeCurve
            anchors.fill: parent
            visible: bar.shownFadeIn > 0 || bar.shownFadeOut > 0
            readonly property real inW: Math.min(width, bar.shownFadeIn * bar.timing.unit)
            readonly property real outW: Math.min(width, bar.shownFadeOut * bar.timing.unit)
            readonly property var finish: [Theme.surround, Theme.text]
            onFinishChanged: requestPaint()
            onInWChanged: requestPaint()
            onOutWChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d");
                ctx.clearRect(0, 0, width, height);
                const tint = Qt.alpha(Theme.surround, bar.audio ? .4 : .55);
                const stroke = bar.audio ? Theme.teal : Theme.text;
                ctx.lineWidth = 1.5;
                if (inW > 0.5) {
                    ctx.fillStyle = tint;
                    ctx.beginPath();
                    ctx.moveTo(0, 0);
                    ctx.lineTo(inW, 0);
                    ctx.quadraticCurveTo(inW * 0.45, height * 0.2, 0, height);
                    ctx.closePath();
                    ctx.fill();
                    ctx.strokeStyle = stroke;
                    ctx.beginPath();
                    ctx.moveTo(0, height);
                    ctx.quadraticCurveTo(inW * 0.45, height * 0.2, inW, 0);
                    ctx.stroke();
                }
                if (outW > 0.5) {
                    const x0 = Math.max(0, width - outW);
                    ctx.fillStyle = tint;
                    ctx.beginPath();
                    ctx.moveTo(x0, 0);
                    ctx.lineTo(width, 0);
                    ctx.lineTo(width, height);
                    ctx.quadraticCurveTo(x0 + outW * 0.55, height * 0.2, x0, 0);
                    ctx.closePath();
                    ctx.fill();
                    ctx.strokeStyle = stroke;
                    ctx.beginPath();
                    ctx.moveTo(x0, 0);
                    ctx.quadraticCurveTo(x0 + outW * 0.55, height * 0.2, width, height);
                    ctx.stroke();
                }
            }
        }
        Rectangle {
            visible: bar.dropTargeted
            readonly property string zone: bar.timing.dropHighlight ? bar.timing.dropHighlight.zone : ""
            readonly property bool isPrevCut: zone === "cut" && bar.timing.dropHighlight.prevId === bar.part.id
            readonly property real edgeW: Math.max(18, Math.min(bar.width * 0.45, 42))
            x: (zone === "end" || isPrevCut) ? bar.width - edgeW : 0
            width: zone === "start" || zone === "end" || zone === "cut" ? edgeW : bar.width
            height: parent.height
            color: Qt.alpha(bar.fadeColor, .26)
            border.width: 2
            border.color: bar.fadeColor
        }
        Rectangle {
            visible: bar.selected && !bar.primarySelected
            anchors.fill: parent
            radius: surface.radius
            color: Qt.alpha(Theme.gold, .12)
        }
        Rectangle {
            anchors.fill: parent
            radius: surface.radius
            color: "transparent"
            border.width: bar.selected || bar.activeFocus ? 2 : 1
            border.color: bar.activeFocus ? Theme.focus : bar.selected ? Theme.gold : Qt.alpha(bar.ink, body.containsMouse ? .85 : .42)
            Behavior on border.color { ColorAnimation { duration: Theme.feedbackMs } }
        }
        Rectangle {
            id: bladeGuide
            visible: bar.timing.shell.bladeMode && body.containsMouse && !Studio.busy && !Studio.readOnly && (bar.part.end - bar.part.first) > 1
            x: Math.max(1, Math.min(bar.width - 2, (body.bladeFrame - bar.part.at) * bar.timing.unit))
            y: 0
            width: 2
            height: parent.height
            color: Theme.text
            z: 8
        }
    }
    MouseArea {
        id: body
        objectName: !bar.audio && bar.part.at === 0 && bar.part.lane === 0 ? "selectFirstClip" : ""
        anchors.fill: parent
        enabled: !Studio.busy
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        preventStealing: true
        hoverEnabled: true
        cursorShape: bar.timing.shell.bladeMode ? Qt.CrossCursor : pressed ? Qt.ClosedHandCursor : Qt.PointingHandCursor
        property real anchorX
        property real anchorY
        property bool pendingSingleSelect: false
        property int bladeFrame: bar.part.at
        function computeBladeFrame(mx, modifiers) {
            const p = mapToItem(bar.timing.plane, mx, 0);
            const raw = bar.timing.frameAt(p.x);
            const tol = bar.timing.snapping && !(modifiers & Qt.ShiftModifier) ? Math.floor(6 / Math.max(0.0001, bar.timing.unit)) : 0;
            const snapped = tol > 0 ? Studio.snap(raw, tol, "") : raw;
            return Math.max(bar.part.at + 1, Math.min(bar.part.at + (bar.part.end - bar.part.first) - 1, snapped));
        }
        onEntered: if (bar.timing.shell.bladeMode) bladeFrame = computeBladeFrame(mouseX, Qt.NoModifier)
        onPressed: event => {
            bar.timing.takeKeys();
            pendingSingleSelect = false;
            if (event.button === Qt.LeftButton && bar.timing.shell.bladeMode) {
                if ((bar.part.end - bar.part.first) > 1 && !Studio.readOnly && !Studio.busy)
                    Studio.splitClipAt(bar.part.id, computeBladeFrame(event.x, event.modifiers));
                event.accepted = true;
                return;
            }
            if (event.button === Qt.LeftButton && (event.modifiers & Qt.ControlModifier)) {
                Studio.toggleClipSelection(bar.part.id);
                event.accepted = true;
                return;
            }
            if (event.button === Qt.LeftButton && (event.modifiers & Qt.ShiftModifier)) {
                Studio.selectRangeTo(bar.part.id);
                event.accepted = true;
                return;
            }
            if (event.button === Qt.LeftButton && Studio.selectedCount > 1 && bar.selected) {
                pendingSingleSelect = true;
            } else {
                Studio.selectClip(bar.part.id);
            }
            if (event.button === Qt.RightButton) {
                if (!bar.selected)
                    Studio.selectClip(bar.part.id);
                bar.timing.showOptions(body, event.x, event.y);
                return;
            }
            const p = mapToItem(bar.timing.plane, event.x, event.y);
            anchorX = p.x;
            anchorY = p.y;
            bar.timing.seek(p.x);
        }
        onPositionChanged: event => {
            if (bar.timing.shell.bladeMode) {
                bladeFrame = computeBladeFrame(event.x, event.modifiers);
                return;
            }
            if (!(pressedButtons & Qt.LeftButton) || !Studio.canTrim)
            return;
            const at = mapToItem(bar.timing.plane, event.x, event.y);
            if (!bar.timing.dragId && (Math.abs(at.x - anchorX) > 5 || Math.abs(at.y - anchorY) > 14)) {
                pendingSingleSelect = false;
                bar.timing.begin(bar.part, 0, anchorX, event.modifiers);
            }
            if (bar.timing.dragId)
            bar.timing.updateDrag(at.x, event.modifiers, at.y);
        }
        onReleased: {
            if (bar.timing.dragId)
                bar.timing.commit();
            else if (pendingSingleSelect)
                Studio.selectClip(bar.part.id);
            pendingSingleSelect = false;
        }
        onCanceled: {
            pendingSingleSelect = false;
            bar.timing.cancelTrim();
        }
        onDoubleClicked: if (Studio.canTrim)
        bar.cut()
        Hint {
            enabled: !body.pressed && !Studio.player.playing
            text: Theme.tip(bar.part.title) + "  ·  " + Studio.seconds(bar.toFrame - bar.fromFrame) + " s  ·  Drag along the track to reorder, or up to layer it."
        }
    }
    // Always-visible interactive rubber-band audio volume line and keyframe diamonds.
    // Claims only a keyframe diamond, the rubber-band line, or Alt+click near the line.
    MouseArea {
        id: pointDrag
        visible: bar.audio && !Studio.readOnly && !Studio.busy && !bar.trimming && !bar.timing.shell.bladeMode && bar.height >= 24
        x: bar.offset
        y: surface.caption ? 15 : 1
        width: Math.max(0, Math.min(bar.timing.viewWidth, bar.width - x))
        height: Math.max(0, surface.height - y - 1)
        hoverEnabled: true
        preventStealing: true
        property bool activeDrag: false
        property string mode: "" // "key", "newkey", "gain", "segment"
        property int original: -1
        property int frame: 0
        property real gain: 1.0
        property real startGain: 1.0
        property int segLeft: 0
        property int segRight: 0
        property string hoverKind: "" // "", "key", "line"
        property bool altHeld: false
        cursorShape: hoverKind === "key" ? Qt.SizeAllCursor
                     : altHeld && hoverKind === "line" ? Qt.CrossCursor
                     : hoverKind === "line" ? Qt.SizeVerCursor
                     : Qt.ArrowCursor
        function gainAtLocalFrame(f) {
            const keys = bar.part.volumeKeys || [];
            if (!keys.length)
                return bar.part.gain ?? 1.0;
            if (f <= keys[0].frame)
                return keys[0].gain;
            for (let i = 1; i < keys.length; ++i) {
                if (f <= keys[i].frame) {
                    const a = keys[i - 1], b = keys[i];
                    return a.frame === b.frame ? a.gain : a.gain + (b.gain - a.gain) * (f - a.frame) / (b.frame - a.frame);
                }
            }
            return keys[keys.length - 1].gain;
        }
        function findKey(mx, my) {
            const keys = bar.part.volumeKeys || [];
            return keys.find(k =>
                Math.abs(k.frame * bar.timing.unit - x - mx) <= 8 &&
                Math.abs(Theme.gainToY(k.gain, height, 4) - my) <= 9) || null;
        }
        function lineHit(mx, my, tol) {
            const f = Math.max(0, Math.min(Math.max(0, bar.part.end - bar.part.first - 1), (x + mx) / Math.max(0.0001, bar.timing.unit)));
            const ly = Theme.gainToY(gainAtLocalFrame(f), height, 4);
            return Math.abs(ly - my) <= tol;
        }
        function previewKeys() {
            const keys = (bar.part.volumeKeys || []).filter(k => k.frame !== original && k.frame !== frame);
            keys.push({ frame: frame, gain: gain });
            keys.sort((a, b) => a.frame - b.frame);
            return keys;
        }
        function previewSegmentKeys() {
            const d = gain - startGain;
            return (bar.part.volumeKeys || []).map(k =>
                (k.frame >= segLeft && k.frame <= segRight)
                ? { frame: k.frame, gain: Math.max(0, Math.min(4, k.gain + d)) }
                : k);
        }
        onPressed: mouse => {
            const point = findKey(mouse.x, mouse.y);
            const f = Math.max(0, Math.min(Math.max(0, bar.part.end - bar.part.first - 1), Math.round((x + mouse.x) / Math.max(0.0001, bar.timing.unit))));
            const g = Theme.yToGain(mouse.y, height, 4);
            if (point) {
                mouse.accepted = true;
                Studio.player.pause();
                Studio.selectClip(bar.part.id);
                mode = "key";
                original = frame = point.frame;
                gain = startGain = point.gain;
                activeDrag = true;
                bar.timing.volumeDrag = { isKey: true, frame: frame, gain: gain };
                return;
            }
            if ((mouse.modifiers & Qt.AltModifier) && lineHit(mouse.x, mouse.y, 14)) {
                mouse.accepted = true;
                Studio.player.pause();
                Studio.selectClip(bar.part.id);
                mode = "newkey";
                original = -1;
                frame = f;
                gain = startGain = g;
                activeDrag = true;
                bar.timing.volumeDrag = { isKey: true, frame: frame, gain: gain };
                return;
            }
            if (lineHit(mouse.x, mouse.y, 5)) {
                mouse.accepted = true;
                Studio.player.pause();
                Studio.selectClip(bar.part.id);
                const keys = bar.part.volumeKeys || [];
                if (!keys.length) {
                    mode = "gain";
                    gain = startGain = bar.part.gain ?? 1.0;
                    bar.timing.volumeDrag = { isKey: false, frame: f, gain: gain };
                } else {
                    mode = "segment";
                    let left = -1, right = 1000000000;
                    for (const k of keys) {
                        if (k.frame <= f) left = k.frame;
                        if (k.frame >= f && right === 1000000000) right = k.frame;
                    }
                    segLeft = left < 0 ? 0 : left;
                    segRight = right === 1000000000 ? (bar.part.end - bar.part.first - 1) : right;
                    gain = startGain = gainAtLocalFrame(f);
                    bar.timing.volumeDrag = { isKey: false, frame: f, gain: gain };
                }
                frame = f;
                activeDrag = true;
                return;
            }
            mouse.accepted = false;
        }
        onDoubleClicked: mouse => {
            const point = findKey(mouse.x, mouse.y);
            if (point) {
                mouse.accepted = true;
                Studio.volumeKeyFor(bar.part.id, point.frame, 0, true);
            } else {
                mouse.accepted = false;
            }
        }
        onPositionChanged: mouse => {
            altHeld = !!(mouse.modifiers & Qt.AltModifier);
            if (!pressed || !activeDrag) {
                hoverKind = findKey(mouse.x, mouse.y) ? "key" : (lineHit(mouse.x, mouse.y, altHeld ? 14 : 5) ? "line" : "");
                return;
            }
            const nextGain = Theme.yToGain(mouse.y, height, 4);
            if (mode === "key" || mode === "newkey") {
                frame = Math.max(0, Math.min(Math.max(0, bar.part.end - bar.part.first - 1), Math.round((x + mouse.x) / Math.max(0.0001, bar.timing.unit))));
                gain = nextGain;
                bar.timing.volumeDrag = { isKey: true, frame: frame, gain: gain };
            } else {
                gain = nextGain;
                bar.timing.volumeDrag = { isKey: false, frame: frame, gain: gain };
            }
        }
        onExited: if (!pressed) hoverKind = ""
        onReleased: {
            if (activeDrag) {
                if (mode === "key" && original >= 0)
                    Studio.dragVolumeFor(bar.part.id, original, frame, gain);
                else if (mode === "newkey")
                    Studio.volumeKeyFor(bar.part.id, frame, gain, false);
                else if (mode === "gain" && Math.abs(gain - startGain) >= 0.005)
                    Studio.setClipGain(bar.part.id, gain);
                else if (mode === "segment" && Math.abs(gain - startGain) >= 0.005)
                    Studio.shiftVolumeSegment(bar.part.id, segLeft, segRight, gain - startGain);
            }
            activeDrag = false;
            mode = "";
            original = -1;
            bar.timing.volumeDrag = null;
        }
        onCanceled: {
            activeDrag = false;
            mode = "";
            original = -1;
            bar.timing.volumeDrag = null;
        }
        Rectangle {
            visible: pointDrag.activeDrag && (pointDrag.mode === "key" || pointDrag.mode === "newkey")
            x: pointDrag.frame * bar.timing.unit - pointDrag.x - 5
            y: Theme.gainToY(pointDrag.gain, pointDrag.height, 4) - 5
            color: Theme.gold
            rotation: 45
            width: 10
            height: 10
            border.width: 1
            border.color: Theme.ink
        }
    }
    // Interactive video motion keyframe diamonds along the bottom edge of video clips.
    Repeater {
        model: (!bar.audio && !bar.trimming && !bar.timing.shell.bladeMode && bar.height >= 26) ? (bar.part.motionKeys || []) : []
        Item {
            id: mKeyItem
            required property var modelData
            property bool dragging: false
            property int dragFrame: modelData.frame
            objectName: bar.selected ? "motionKeyDiamond" : ""
            x: Math.max(0, Math.min(bar.width - width, (dragging ? dragFrame : modelData.frame) * bar.timing.unit - width / 2))
            y: bar.height - height - 3
            width: bar.keySize + 5
            height: width
            z: 6
            Rectangle {
                anchors.centerIn: parent
                width: bar.keySize + (mKeyHit.containsMouse || mKeyItem.dragging ? 2 : 0)
                height: width
                rotation: 45
                // The key under the playhead takes the playhead's color.
                color: mKeyItem.dragging || (Studio.player.position - bar.part.at === mKeyItem.modelData.frame && bar.selected) ? Theme.text : Theme.gold
                border.width: 1
                border.color: Theme.ink
            }
            MouseArea {
                id: mKeyHit
                anchors.fill: parent
                hoverEnabled: true
                preventStealing: true
                cursorShape: Qt.SizeHorCursor
                property real pressPlaneX: 0
                onPressed: mouse => {
                    mouse.accepted = true;
                    Studio.player.pause();
                    Studio.selectClip(bar.part.id);
                    pressPlaneX = mapToItem(bar.timing.plane, mouse.x, mouse.y).x;
                    mKeyItem.dragFrame = mKeyItem.modelData.frame;
                    mKeyItem.dragging = true;
                    bar.timing.motionKeyDrag = { frame: mKeyItem.dragFrame };
                }
                onPositionChanged: mouse => {
                    if (!pressed)
                        return;
                    const curX = mapToItem(bar.timing.plane, mouse.x, mouse.y).x;
                    const df = Math.round((curX - pressPlaneX) / Math.max(0.0001, bar.timing.unit));
                    const maxF = Math.max(0, bar.part.end - bar.part.first - 1);
                    mKeyItem.dragFrame = Math.max(0, Math.min(maxF, mKeyItem.modelData.frame + df));
                    bar.timing.motionKeyDrag = { frame: mKeyItem.dragFrame };
                }
                onReleased: {
                    const orig = mKeyItem.modelData.frame;
                    const dest = mKeyItem.dragFrame;
                    mKeyItem.dragging = false;
                    bar.timing.motionKeyDrag = null;
                    if (dest !== orig)
                        Studio.moveMotionKey(bar.part.id, orig, dest);
                    else
                        Studio.player.seek(bar.part.at + orig);
                }
                onDoubleClicked: {
                    mKeyItem.dragging = false;
                    bar.timing.motionKeyDrag = null;
                    Studio.selectClip(bar.part.id);
                    Studio.removeKey(mKeyItem.modelData.frame);
                }
                onCanceled: {
                    mKeyItem.dragging = false;
                    bar.timing.motionKeyDrag = null;
                }
                Hint { text: "Motion keyframe " + mKeyItem.modelData.frame + "f  ·  Drag to move  ·  Double-click to remove" }
            }
        }
    }
    Rectangle {
        id: extendPreview
        visible: bar.timing.dragId === bar.part.id && bar.timing.extendFrames > 0 && bar.timing.edge !== 0
                 && (bar.audio === bar.timing.dragPart.audio || (!bar.timing.independentEdge && !bar.timing.audioDrag && bar.part.linked))
        x: bar.timing.edge > 0 ? bar.width : -width
        width: Math.max(40, bar.timing.extendFrames * bar.timing.unit)
        height: bar.height
        radius: 5
        z: 5
        color: Qt.alpha(bar.fadeColor, .2)
        border.width: 2
        border.color: bar.fadeColor
        LabelText {
            anchors.centerIn: parent
            font.family: Theme.mono
            font.pixelSize: 10
            font.weight: Font.DemiBold
            color: bar.audio ? Theme.teal : Theme.focus
            text: "+" + Studio.seconds(bar.timing.extendFrames) + "s · Extend"
            visible: parent.width > 74
        }
    }
    component FadeHandle: Item {
        id: fadeHandle
        required property bool isIn
        visible: bar.handles && bar.width >= 32
        y: 0
        width: 15
        height: 15
        z: 6
        x: isIn ? Math.max(0, Math.min(bar.width - 15, bar.shownFadeIn * bar.timing.unit - 4))
                : Math.max(0, Math.min(bar.width - 15, bar.width - bar.shownFadeOut * bar.timing.unit - 11))
        Rectangle {
            anchors.centerIn: parent
            width: fadeHit.containsMouse || fadeHit.pressed ? 11 : 8
            height: fadeHit.containsMouse || fadeHit.pressed ? 11 : 8
            radius: width / 2
            color: fadeHit.containsMouse || fadeHit.pressed ? Theme.focus : bar.fadeColor
            border.width: 1.5
            border.color: Theme.ink
        }
        MouseArea {
            id: fadeHit
            objectName: (bar.audio ? "audio" : "video") + (fadeHandle.isIn ? "FadeInHandle" : "FadeOutHandle")
            anchors.fill: parent
            hoverEnabled: true
            preventStealing: true
            cursorShape: Qt.SizeHorCursor
            Accessible.role: Accessible.Slider
            Accessible.name: (bar.audio ? "Audio" : "Video") + (fadeHandle.isIn ? " fade in" : " fade out")
            onPressed: event => bar.timing.beginFadeDrag(bar.part, fadeHandle.isIn, mapToItem(bar.timing.plane, event.x, event.y).x, event.modifiers)
            onPositionChanged: event => {
                if (pressed)
                    bar.timing.updateFadeDrag(mapToItem(bar.timing.plane, event.x, event.y).x, event.modifiers);
            }
            onReleased: event => {
                bar.timing.updateFadeDrag(mapToItem(bar.timing.plane, event.x, event.y).x, event.modifiers);
                bar.timing.commitFadeDrag();
            }
            onCanceled: bar.timing.cancelFadeDrag()
            onDoubleClicked: {
                bar.timing.cancelFadeDrag();
                const both = bar.part.linked && bar.timing.shell.linkFadeHandles;
                if (both) {
                    const vIn = bar.audio ? bar.part.otherFadeIn : bar.part.fadeIn;
                    const vOut = bar.audio ? bar.part.otherFadeOut : bar.part.fadeOut;
                    const aIn = bar.audio ? bar.part.fadeIn : bar.part.otherFadeIn;
                    const aOut = bar.audio ? bar.part.fadeOut : bar.part.otherFadeOut;
                    Studio.selectClip(bar.part.id);
                    Studio.setLevels(fadeHandle.isIn ? 0 : vIn, fadeHandle.isIn ? vOut : 0,
                                     fadeHandle.isIn ? 0 : aIn, fadeHandle.isIn ? aOut : 0,
                                     Studio.selectedPart.gain ?? 1);
                } else {
                    Studio.setClipFades(bar.part.id, bar.audio ? 1 : 0,
                                        fadeHandle.isIn ? 0 : bar.part.fadeIn,
                                        fadeHandle.isIn ? bar.part.fadeOut : 0);
                }
            }
            Hint {
                enabled: !fadeHit.pressed
                text: "Drag to adjust " + (bar.audio ? "audio" : "video") + (fadeHandle.isIn ? " fade in" : " fade out")
                      + (bar.part.linked ? (Qt.platform.os === "osx" ? "  ·  Hold Option for both A/V" : "  ·  Hold Alt for both A/V") : "") + "  ·  Double-click to clear"
            }
        }
    }
    FadeHandle { isIn: true }
    FadeHandle { isIn: false }
    Item {
        id: dissolveGrip
        visible: bar.handles && bar.shownDissolve > 0 && bar.width > 24
        x: Math.min(bar.width - 8, Math.max(1, bar.shownPostFrames) * bar.timing.unit) - 4
        y: bar.height > 28 ? 16 : 0
        width: 9
        height: bar.height > 28 ? bar.height - 16 : bar.height
        z: 5
        Rectangle {
            anchors.centerIn: parent
            width: 2
            height: parent.height
            color: dissolveHit.containsMouse || dissolveHit.pressed ? Theme.focus : bar.fadeColor
        }
        MouseArea {
            id: dissolveHit
            objectName: (bar.audio ? "audioCrossfade" : "dissolve") + "Handle"
            anchors.fill: parent
            hoverEnabled: true
            preventStealing: true
            cursorShape: Qt.SizeHorCursor
            onPressed: event => bar.timing.beginDissolveDrag(bar.part, mapToItem(bar.timing.plane, event.x, event.y).x)
            onPositionChanged: event => {
                if (pressed)
                    bar.timing.updateDissolveDrag(mapToItem(bar.timing.plane, event.x, event.y).x);
            }
            onReleased: event => {
                bar.timing.updateDissolveDrag(mapToItem(bar.timing.plane, event.x, event.y).x);
                bar.timing.commitDissolveDrag();
            }
            onCanceled: bar.timing.cancelDissolveDrag()
            Hint {
                enabled: !dissolveHit.pressed
                text: bar.audio ? "Drag to resize audio crossfade" : "Drag to resize dissolve"
            }
        }
    }
    component Handle: Item {
        id: handle
        required property int side
        visible: bar.handles
        width: Math.min(24, Math.max(8, bar.width * .72))
        y: bar.height > 28 ? 16 : 0
        height: bar.height > 28 ? bar.height - 16 : bar.height
        z: 4
        x: (side < 0 ? 0 : bar.width) - width * .5
        Rectangle {
            width: Math.min(bar.audio ? 6 : 8, bar.width * .35)
            x: handle.width * .5 - (handle.side > 0 ? width : 0)
            height: parent.height
            radius: 3
            color: hit.containsMouse || (!bar.audio && handle.side > 0 && bar.timing.shell.editGuideVisible && Studio.guideStep === 1) ? Theme.focus :
                                                                                                                           Theme.gold
            Rectangle {
                anchors.centerIn: parent
                width: 2
                height: Math.min(20, parent.height * .35)
                color: Theme.ink
                radius: 1
            }
        }
        MouseArea {
            id: hit
            objectName: (bar.audio && bar.part.linked ? "soundTrim" : "trim") + (handle.side < 0 ? "Start" : "End")
            anchors.fill: parent
            hoverEnabled: true
            preventStealing: true
            cursorShape: Qt.SizeHorCursor
            Accessible.role: Accessible.Slider
            Accessible.name: (bar.audio ? "Sound" : "Picture") + (handle.side < 0 ? " start" : " end")
            Accessible.onPressAction: bar.cut()
            onPressed: event => bar.timing.begin(bar.part, handle.side, mapToItem(bar.timing.plane, event.x, event.y).x, event.modifiers)
            onPositionChanged: event => {
                if (pressed)
                bar.timing.updateDrag(mapToItem(bar.timing.plane, event.x, event.y).x, event.modifiers);
            }
            onReleased: event => {
                bar.timing.updateDrag(mapToItem(bar.timing.plane, event.x, event.y).x, event.modifiers);
                bar.timing.commit();
            }
            onCanceled: bar.timing.cancelTrim()
            Hint {
                enabled: !hit.pressed
                text: bar.audio && bar.part.linked ? "Trim sound independently" : "Drag to trim  ·  Hold " + (Qt.platform.os === "osx" ? "Option" : "Alt") + " for J/L edge  ·  Drag past end to extend"
            }
        }
    }
    Handle {
        side: -1
    }
    Handle {
        side: 1
    }
}
