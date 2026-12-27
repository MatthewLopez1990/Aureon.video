pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: editor
    property string mode: "both" // "video", "audio", "both"
    property int videoFrames: 0
    property int audioFrames: 0
    property int videoIn: 0
    property int videoOut: 0
    property int audioIn: 0
    property int audioOut: 0
    property bool linked: true
    property bool compact: false
    property string videoInObjectName: ""
    property string videoOutObjectName: ""
    property string audioInObjectName: ""
    property string audioOutObjectName: ""
    signal fadesEdited(int vIn, int vOut, int aIn, int aOut)

    readonly property bool showVideo: mode === "video" || mode === "both"
    readonly property bool showAudio: mode === "audio" || mode === "both"
    readonly property bool dualLane: showVideo && showAudio && !linked
    readonly property real fps: Math.max(1, Studio.fps || 24)
    readonly property int maxVideoLen: Math.max(1, videoFrames)
    readonly property int maxAudioLen: Math.max(1, audioFrames)
    readonly property int baseLen: showVideo && showAudio ? Math.min(maxVideoLen, maxAudioLen)
                                   : showVideo ? maxVideoLen : maxAudioLen
    readonly property real canvasHeight: dualLane ? 84 : compact ? 60 : 72

    function formatDur(frames) {
        return " f · " + (frames / fps).toFixed(2) + " s";
    }
    function syncSliders() {
        vInAdjust.value = videoIn;
        vOutAdjust.value = videoOut;
        aInAdjust.value = audioIn;
        aOutAdjust.value = audioOut;
    }
    function loadValues(vFrames, aFrames, vIn, vOut, aIn, aOut) {
        videoFrames = Math.max(0, vFrames);
        audioFrames = Math.max(0, aFrames);
        videoIn = Math.max(0, Math.min(videoFrames, vIn));
        videoOut = Math.max(0, Math.min(Math.max(0, videoFrames - videoIn), vOut));
        audioIn = Math.max(0, Math.min(audioFrames, aIn));
        audioOut = Math.max(0, Math.min(Math.max(0, audioFrames - audioIn), aOut));
        syncSliders();
        curve.requestPaint();
    }
    function applyPreset(seconds) {
        const vN = Math.min(Math.floor(videoFrames / 2), Math.round(seconds * fps));
        const aN = Math.min(Math.floor(audioFrames / 2), Math.round(seconds * fps));
        if (showVideo) {
            videoIn = vN;
            videoOut = vN;
        }
        if (showAudio) {
            audioIn = aN;
            audioOut = aN;
        }
        syncSliders();
        curve.requestPaint();
        fadesEdited(videoIn, videoOut, audioIn, audioOut);
    }
    function commitChange() {
        fadesEdited(videoIn, videoOut, audioIn, audioOut);
    }
    function setSingle(isVideo, isIn, rawValue) {
        const val = Math.round(rawValue);
        if (isVideo) {
            if (isIn) {
                videoIn = Math.max(0, Math.min(maxVideoLen - videoOut, val));
                if (showAudio && linked)
                    audioIn = Math.max(0, Math.min(maxAudioLen - audioOut, val));
            } else {
                videoOut = Math.max(0, Math.min(maxVideoLen - videoIn, val));
                if (showAudio && linked)
                    audioOut = Math.max(0, Math.min(maxAudioLen - audioIn, val));
            }
        } else {
            if (isIn) {
                audioIn = Math.max(0, Math.min(maxAudioLen - audioOut, val));
                if (showVideo && linked)
                    videoIn = Math.max(0, Math.min(maxVideoLen - videoOut, val));
            } else {
                audioOut = Math.max(0, Math.min(maxAudioLen - audioIn, val));
                if (showVideo && linked)
                    videoOut = Math.max(0, Math.min(maxVideoLen - videoIn, val));
            }
        }
        syncSliders();
        curve.requestPaint();
    }

    onVideoInChanged: curve.requestPaint()
    onVideoOutChanged: curve.requestPaint()
    onAudioInChanged: curve.requestPaint()
    onAudioOutChanged: curve.requestPaint()
    onModeChanged: curve.requestPaint()
    onLinkedChanged: curve.requestPaint()

    Layout.fillWidth: true
    spacing: 7

    RowLayout {
        Layout.fillWidth: true
        spacing: 4
        LabelText {
            text: editor.mode === "video" ? "Picture fades"
                  : editor.mode === "audio" ? "Audio fades"
                  : "Video & audio fades"
            font.pixelSize: 12
            font.weight: Font.DemiBold
            color: editor.mode === "audio" ? Theme.teal : Theme.gold
            Layout.fillWidth: true
        }
        Tool {
            visible: editor.showVideo && editor.showAudio
            small: true
            quiet: !active
            active: editor.linked
            glyph: active ? "link" : "unlink"
            iconSize: 13
            text: "Link A/V"
            hint: active ? "Video and audio fades move together." : "Adjust video and audio fades separately."
            onClicked: editor.linked = !editor.linked
        }
    }

    Rectangle {
        Layout.fillWidth: true
        implicitHeight: editor.canvasHeight
        radius: 7
        color: Theme.surround
        border.width: 1
        border.color: dragArea.pressed ? Theme.gold : Theme.line

        Canvas {
            id: curve
            Connections {
                target: Theme
                function onGoldChanged() { curve.requestPaint(); }
                function onStrongContrastChanged() { curve.requestPaint(); }
            }
            anchors.fill: parent
            anchors.margins: 6
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d");
                ctx.clearRect(0, 0, width, height);
                const drawCurve = (y0, h, len, fIn, fOut, stroke, fill, dotColor, label) => {
                    const top = y0 + 5;
                    const bot = y0 + h - 3;
                    const span = Math.max(1, bot - top);
                    const total = Math.max(1, len);
                    const xIn = Math.max(0, Math.min(width, width * fIn / total));
                    const xOut = Math.max(0, Math.min(width, width * (1 - fOut / total)));
                    ctx.fillStyle = fill;
                    ctx.beginPath();
                    ctx.moveTo(0, bot);
                    if (fIn > 0)
                        ctx.quadraticCurveTo(xIn * 0.45, top + span * 0.15, xIn, top);
                    else
                        ctx.lineTo(0, top);
                    ctx.lineTo(xOut, top);
                    if (fOut > 0)
                        ctx.quadraticCurveTo(xOut + (width - xOut) * 0.55, top + span * 0.15, width, bot);
                    else
                        ctx.lineTo(width, top);
                    ctx.lineTo(width, bot);
                    ctx.closePath();
                    ctx.fill();

                    ctx.strokeStyle = stroke;
                    ctx.lineWidth = 2;
                    ctx.beginPath();
                    ctx.moveTo(0, bot);
                    if (fIn > 0)
                        ctx.quadraticCurveTo(xIn * 0.45, top + span * 0.15, xIn, top);
                    else
                        ctx.lineTo(0, top);
                    ctx.lineTo(xOut, top);
                    if (fOut > 0)
                        ctx.quadraticCurveTo(xOut + (width - xOut) * 0.55, top + span * 0.15, width, bot);
                    else
                        ctx.lineTo(width, top);
                    ctx.stroke();

                    // Nodes on fade-in and fade-out handles.
                    ctx.fillStyle = dotColor;
                    for (const nx of [xIn, xOut]) {
                        ctx.beginPath();
                        ctx.arc(Math.max(4, Math.min(width - 4, nx)), top, 4.5, 0, Math.PI * 2);
                        ctx.fill();
                        ctx.strokeStyle = Theme.ink;
                        ctx.lineWidth = 1.2;
                        ctx.stroke();
                    }
                    if (label) {
                        ctx.fillStyle = Theme.muted;
                        ctx.font = "10px " + Theme.mono;
                        ctx.fillText(label, 4, bot - 3);
                    }
                };

                if (editor.dualLane) {
                    const half = height * 0.5 - 2;
                    ctx.fillStyle = Theme.line;
                    ctx.fillRect(0, height * 0.5 - 0.5, width, 1);
                    drawCurve(0, half, editor.maxVideoLen, editor.videoIn, editor.videoOut,
                              Theme.gold, Qt.alpha(Theme.gold, .19), Theme.focus, "V");
                    drawCurve(height * 0.5 + 2, half, editor.maxAudioLen, editor.audioIn, editor.audioOut,
                              Theme.teal, Qt.alpha(Theme.teal, .19), Theme.teal, "A");
                } else if (editor.showVideo && editor.showAudio) {
                    drawCurve(0, height, editor.maxAudioLen, editor.audioIn, editor.audioOut,
                              Theme.teal, Qt.alpha(Theme.teal, .14), Theme.teal, "");
                    drawCurve(0, height, editor.maxVideoLen, editor.videoIn, editor.videoOut,
                              Theme.gold, Qt.alpha(Theme.gold, .17), Theme.focus, "");
                } else if (editor.showVideo) {
                    drawCurve(0, height, editor.maxVideoLen, editor.videoIn, editor.videoOut,
                              Theme.gold, Qt.alpha(Theme.gold, .20), Theme.focus, "");
                } else {
                    drawCurve(0, height, editor.maxAudioLen, editor.audioIn, editor.audioOut,
                              Theme.teal, Qt.alpha(Theme.teal, .20), Theme.teal, "");
                }
            }
        }

        MouseArea {
            id: dragArea
            anchors.fill: curve
            enabled: editor.enabled
            hoverEnabled: true
            preventStealing: true
            cursorShape: pressed || containsMouse ? Qt.SizeHorCursor : Qt.PointingHandCursor
            property bool dragVideo: true
            property bool dragIn: true
            onPressed: mouse => {
                const halfH = height * 0.5;
                if (editor.dualLane)
                    dragVideo = mouse.y < halfH;
                else
                    dragVideo = editor.showVideo;
                const len = dragVideo ? editor.maxVideoLen : editor.maxAudioLen;
                const curIn = dragVideo ? editor.videoIn : editor.audioIn;
                const curOut = dragVideo ? editor.videoOut : editor.audioOut;
                const xIn = width * curIn / len;
                const xOut = width * (1 - curOut / len);
                dragIn = Math.abs(mouse.x - xIn) <= Math.abs(mouse.x - xOut);
                updateFromMouse(mouse.x);
            }
            onPositionChanged: mouse => {
                if (pressed)
                    updateFromMouse(mouse.x);
            }
            onReleased: editor.commitChange()
            function updateFromMouse(mx) {
                const clamped = Math.max(0, Math.min(width, mx));
                const len = dragVideo ? editor.maxVideoLen : editor.maxAudioLen;
                const raw = dragIn ? (clamped / Math.max(1, width)) * len
                                   : ((width - clamped) / Math.max(1, width)) * len;
                editor.setSingle(dragVideo, dragIn, raw);
            }
            Hint {
                enabled: !dragArea.pressed
                text: editor.dualLane ? "Drag top curve for video fades or bottom curve for audio fades."
                      : "Drag the left or right dot to expand or contract fades."
            }
        }

        Rectangle {
            visible: dragArea.pressed
            anchors.horizontalCenter: parent.horizontalCenter
            y: 4
            radius: 4
            color: Qt.alpha(Theme.raised, .96)
            border.color: Theme.gold
            border.width: 1
            width: readout.implicitWidth + 12
            height: 18
            LabelText {
                id: readout
                anchors.centerIn: parent
                font.family: Theme.mono
                font.pixelSize: 10
                color: Theme.focus
                text: (dragArea.dragVideo ? "V" : "A") + (dragArea.dragIn ? " in " : " out ")
                      + ((dragArea.dragVideo ? (dragArea.dragIn ? editor.videoIn : editor.videoOut)
                                             : (dragArea.dragIn ? editor.audioIn : editor.audioOut))
                         / editor.fps).toFixed(2) + " s"
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 5
        Repeater {
            model: [[0, "None"], [0.25, "¼ s"], [0.5, "½ s"], [1, "1 s"]]
            Tool {
                required property var modelData
                small: true
                quiet: true
                text: modelData[1]
                Layout.fillWidth: true
                enabled: editor.enabled
                onClicked: editor.applyPreset(modelData[0])
            }
        }
    }

    GridLayout {
        columns: editor.compact ? 1 : 2
        columnSpacing: 14
        rowSpacing: 4
        Layout.fillWidth: true
        visible: editor.showVideo
        MixFields.Setting {
            id: vInAdjust
            controlName: editor.videoInObjectName
            label: editor.showAudio && editor.linked ? "A/V fade in" : editor.showAudio ? "Video fade in" : "Fade in"
            from: 0
            to: Math.max(1, editor.maxVideoLen - editor.videoOut)
            step: 1
            value: editor.videoIn
            unit: editor.formatDur(value)
            ink: Theme.gold
            stacked: true
            readingWidth: 110
            enabled: editor.enabled && editor.videoFrames > 0
            onReleased: pos => {
                editor.setSingle(true, true, pos);
                editor.commitChange();
            }
        }
        MixFields.Setting {
            id: vOutAdjust
            controlName: editor.videoOutObjectName
            label: editor.showAudio && editor.linked ? "A/V fade out" : editor.showAudio ? "Video fade out" : "Fade out"
            from: 0
            to: Math.max(1, editor.maxVideoLen - editor.videoIn)
            step: 1
            value: editor.videoOut
            unit: editor.formatDur(value)
            ink: Theme.gold
            stacked: true
            readingWidth: 110
            enabled: editor.enabled && editor.videoFrames > 0
            onReleased: pos => {
                editor.setSingle(true, false, pos);
                editor.commitChange();
            }
        }
    }

    GridLayout {
        columns: editor.compact ? 1 : 2
        columnSpacing: 14
        rowSpacing: 4
        Layout.fillWidth: true
        visible: editor.showAudio && (!editor.showVideo || !editor.linked)
        MixFields.Setting {
            id: aInAdjust
            controlName: editor.audioInObjectName
            label: editor.showVideo ? "Audio fade in" : "Fade in"
            from: 0
            to: Math.max(1, editor.maxAudioLen - editor.audioOut)
            step: 1
            value: editor.audioIn
            unit: editor.formatDur(value)
            ink: Theme.teal
            stacked: true
            readingWidth: 110
            enabled: editor.enabled && editor.audioFrames > 0
            onReleased: pos => {
                editor.setSingle(false, true, pos);
                editor.commitChange();
            }
        }
        MixFields.Setting {
            id: aOutAdjust
            controlName: editor.audioOutObjectName
            label: editor.showVideo ? "Audio fade out" : "Fade out"
            from: 0
            to: Math.max(1, editor.maxAudioLen - editor.audioIn)
            step: 1
            value: editor.audioOut
            unit: editor.formatDur(value)
            ink: Theme.teal
            stacked: true
            readingWidth: 110
            enabled: editor.enabled && editor.audioFrames > 0
            onReleased: pos => {
                editor.setSingle(false, false, pos);
                editor.commitChange();
            }
        }
    }
}
