pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: inspector
    objectName: "inspectorPanel"
    required property var shell
    property string page: shell.inspectorPage
    readonly property var part: Studio.selectedPart
    readonly property bool picture: Studio.selected && !!part.picture
    readonly property bool motionActive: motion.detached || (visible && page === "Motion")
    readonly property int at: motionActive ? Math.max(0, Math.min((part.frames || 1) - 1, Studio.player.position - (part.at || 0))) : 0
    color: Theme.tools
    radius: 10
    border.width: 1
    border.color: Theme.panelBorder
    property string lastFadeClip: ""
    property int lastFadeRevision: -1
    function updateValues() {
        const c = Studio.selectedPart;
        if (Studio.selectedId !== lastFadeClip || Studio.revision !== lastFadeRevision) {
            motionFades.loadValues(c.frames || 0, 0, c.pictureIn || 0, c.pictureOut || 0, 0, 0);
            lastFadeClip = Studio.selectedId;
            lastFadeRevision = Studio.revision;
        }
        blend.currentIndex = c.blend || 0;
        pace.text = String(c.speed || 100);
        clipVolumeControl.value = Math.round((c.gain ?? 1) * 100);
        loadKey();
    }
    function loadKey() {
        if (!picture)
            return;
        const key = Studio.transformAt(at);
        xControl.value = Math.round((key.x ?? .5) * 100);
        yControl.value = Math.round((key.y ?? .5) * 100);
        scaleControl.value = Math.round((key.scale ?? 1) * 100);
        opacityControl.value = Math.round((key.opacity ?? 1) * 100);
    }
    Component.onCompleted: updateValues()
    onAtChanged: if ((motion.detached || (visible && page === "Motion")) && !Studio.player.playing)
    loadKey()
    Connections {
        target: Studio
        function onChanged() {
            inspector.updateValues();
        }
    }
    // A page name with a line of light under the open one.
    // One fact about the clip, name on the left and value in line with the others.
    component Detail: RowLayout {
        id: detail
        property string title
        property string value
        spacing: 8
        Layout.fillWidth: true
        LabelText {
            text: detail.title
            color: Theme.muted
            font.pixelSize: 11
            Layout.preferredWidth: 88
            Layout.alignment: Qt.AlignTop
        }
        LabelText {
            text: detail.value
            Layout.fillWidth: true
            font.pixelSize: 12
            wrapMode: Text.Wrap
            maximumLineCount: 3
        }
    }
    component Rule: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: Theme.line
    }
    component Caption: LabelText {
        color: Theme.secondary
        font.pixelSize: 12
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
    }
    RowLayout {
        id: tabBar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 8
        height: implicitHeight
        spacing: 0
        Repeater {
            model: ["Clip", "Audio", "Color", "Motion", "Words"]
            PageTab {
                required property string modelData
                objectName: modelData.toLowerCase() + "Tab"
                hint: Theme.actionHints[modelData]
                text: modelData
                active: inspector.page === modelData
                leftPadding: inspector.width < 340 ? 4 : 8
                rightPadding: leftPadding
                Layout.fillWidth: true
                onClicked: inspector.shell.openInspector(modelData)
            }
        }
    }
    LivePanel {
        shell: inspector.shell
        panelId: "inspector"
        anchors.fill: parent
        anchors.topMargin: tabBar.height + 12
        visible: !detached && inspector.page === "Clip"
        ScrollView {
            id: scroll
            anchors.fill: parent
            anchors.margins: 12
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                width: scroll.availableWidth - 6
                spacing: 13
                Caption {
                    visible: !Studio.selected
                    text: "Click a clip in the timeline to see its controls."
                }
                ColumnLayout {
                    visible: Studio.selected
                    Layout.fillWidth: true
                    spacing: 11
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Glyph {
                            name: inspector.picture ? "film" : "audio"
                            size: 16
                            ink: inspector.picture ? Theme.ice : Theme.teal
                        }
                        LabelText {
                            text: Studio.sourceName
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            Layout.fillWidth: true
                        }
                        LabelText {
                            text: Studio.seconds(Studio.end - Studio.first) + " s"
                            font.family: Theme.mono
                            font.pixelSize: 12
                            color: Theme.gold
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Caption { text: "Speed" }
                        Tool {
                            objectName: "fitDuration"
                            text: "Fit duration…"
                            hint: "Set an exact frame count or duration by changing the selected clip’s speed."
                            small: true
                            quiet: true
                            enabled: Studio.canTrim && Studio.selectedCount === 1 && !Studio.busy
                            onClicked: inspector.shell.dialogs.fitDuration()
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 5
                        Field {
                            id: pace
                            objectName: "clipSpeed"
                            numeric: true
                            Layout.fillWidth: true
                            Layout.preferredWidth: 60
                            implicitHeight: 32
                            topPadding: 4
                            bottomPadding: 4
                            Accessible.name: "Speed in percent, from 25 to 400"
                            enabled: Studio.canTrim && !Studio.busy
                            validator: IntValidator {
                                bottom: 25
                                top: 400
                            }
                            onEditingFinished: Studio.setSpeed(Number(text), inspector.shell.ripple)
                        }
                        LabelText {
                            text: "%"
                            color: Theme.secondary
                        }
                        Repeater {
                            model: [50, 100, 200]
                            Tool {
                                required property int modelData
                                objectName: "speed" + modelData
                                text: modelData / 100 + "×"
                                hint: modelData < 100 ? "Play in slow motion." : modelData > 100 ? "Play twice as fast." : "Play at the original speed."
                                small: true
                                active: inspector.part.speed === modelData
                                enabled: Studio.canTrim && !Studio.busy
                                onClicked: Studio.setSpeed(modelData, inspector.shell.ripple)
                            }
                        }
                    }
                    Caption {
                        visible: inspector.picture
                        text: "Start of this clip"
                    }
                    Choice {
                        id: opening
                        objectName: "dissolveLength"
                        visible: inspector.picture
                        Layout.fillWidth: true
                        Accessible.name: "Dissolve from the clip before"
                        readonly property var lengths: [0, .25, .5, 1, 2].map(value => Math.round(value * Studio.fps))
                        readonly property int frames: inspector.part.dissolve || 0
                        readonly property bool custom: !lengths.includes(frames)
                        model: ["Hard cut", "Dissolve  ¼ s", "Dissolve  ½ s", "Dissolve  1 s", "Dissolve  2 s"].concat(custom ? ["Dissolve  " + frames + " frames"] : [])
                        currentIndex: custom ? 5 : lengths.indexOf(frames)
                        enabled: Studio.canTrim && !Studio.busy && (!!inspector.part.joined || !!inspector.part.joinedAfter)
                        onActivated: index => {
                            if (index < lengths.length)
                                Studio.setDissolve(lengths[index]);
                            currentIndex = Qt.binding(() => custom ? 5 : lengths.indexOf(frames));
                        }
                    }
                    Caption {
                        visible: inspector.picture && !inspector.part.joined && !inspector.part.joinedAfter
                        text: "Place this clip right next to another to dissolve between them."
                    }
                    Caption {
                        visible: !!inspector.part.sound
                        text: "Audio transition"
                    }
                    Choice {
                        id: audioOpening
                        objectName: "audioCrossfadeLength"
                        visible: !!inspector.part.sound
                        Layout.fillWidth: true
                        Accessible.name: "Audio crossfade from the clip before"
                        readonly property var lengths: [0, .25, .5, 1, 2].map(value => Math.round(value * Studio.fps))
                        readonly property int frames: inspector.part.audioCrossfade || 0
                        readonly property bool custom: !lengths.includes(frames)
                        model: ["Hard audio cut", "Crossfade  ¼ s", "Crossfade  ½ s", "Crossfade  1 s", "Crossfade  2 s"].concat(custom ? ["Crossfade  " + frames + " frames"] : [])
                        currentIndex: custom ? 5 : lengths.indexOf(frames)
                        enabled: Studio.canTrim && !Studio.busy && (!!inspector.part.audioJoined || !!inspector.part.audioJoinedAfter)
                        onActivated: index => {
                            if (index < lengths.length)
                                Studio.setAudioCrossfade(Studio.selectedId, lengths[index]);
                            currentIndex = Qt.binding(() => custom ? 5 : lengths.indexOf(frames));
                        }
                    }
                    Caption {
                        visible: linkRow.visible
                        text: "Audio & video link"
                    }
                    RowLayout {
                        visible: !!inspector.part.picture && !!inspector.part.sound
                        Layout.fillWidth: true
                        spacing: 6
                        Tool {
                            small: true
                            glyph: "unlink"
                            text: "Unlink audio"
                            Layout.fillWidth: true
                            enabled: Studio.canTrim && !Studio.busy
                            onClicked: Studio.separateSound()
                        }
                    }
                    Caption {
                        visible: !!inspector.part.picture && !!inspector.part.sound && (!!inspector.part.soundLead || !!inspector.part.soundTail)
                        color: Theme.teal
                        text: {
                            const fps = Math.max(1, Studio.fps || 24);
                            const bits = [];
                            if (inspector.part.soundLead)
                                bits.push("J lead " + (inspector.part.soundLead > 0 ? "+" : "") + (inspector.part.soundLead / fps).toFixed(2) + " s");
                            if (inspector.part.soundTail)
                                bits.push("L tail " + (inspector.part.soundTail > 0 ? "+" : "") + (inspector.part.soundTail / fps).toFixed(2) + " s");
                            return bits.join("  ·  ");
                        }
                    }
                    ColumnLayout {
                        id: linkRow
                        visible: Boolean(inspector.part.picture) !== Boolean(inspector.part.sound)
                        Layout.fillWidth: true
                        spacing: 6
                        readonly property var candidates: visible ? Studio.linkCandidates(Studio.selectedId) : []
                        RowLayout {
                            visible: linkRow.candidates.length > 0
                            Layout.fillWidth: true
                            spacing: 6
                            Choice {
                                id: linkChoice
                                Layout.fillWidth: true
                                model: linkRow.candidates
                                textRole: "title"
                                valueRole: "id"
                                Accessible.name: "Clip to attach"
                            }
                            Tool {
                                small: true
                                glyph: "link"
                                text: "Attach"
                                enabled: Studio.canTrim && !Studio.busy && linkChoice.currentIndex >= 0
                                onClicked: Studio.linkClips(Studio.selectedId, linkChoice.currentValue)
                            }
                        }
                        Caption {
                            visible: linkRow.candidates.length === 0
                            text: "No unlinked partner clip on the timeline."
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Tool {
                            objectName: "inspectorFixButton"
                            visible: !!Studio.selectedPart.picture
                            Layout.fillWidth: true
                            glyph: "mend"
                            text: "Fix shot…"
                            small: true
                            hint: "Smooth out a glitch, or describe a change and let AI edit the shot."
                            enabled: Studio.canTrim && !Studio.busy
                            onClicked: inspector.shell.dialogs.fixShot(Studio.selectedId)
                        }
                        Tool {
                            objectName: "inspectorExtendButton"
                            Layout.fillWidth: true
                            glyph: "extend"
                            text: "Extend…"
                            small: true
                            hint: "Add extra video frames or ambient audio past a clip edge."
                            enabled: Studio.canTrim && !Studio.busy
                            onClicked: inspector.shell.dialogs.extendClip(Studio.selectedId, -1, false, 0)
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Tool {
                            Layout.fillWidth: true
                            glyph: "trim"
                            text: "Set range"
                            small: true
                            enabled: Studio.canTrim
                            onClicked: inspector.shell.dialogs.trim()
                        }
                        Tool {
                            objectName: "moveClip"
                            Layout.fillWidth: true
                            glyph: "layers"
                            text: "Move clip"
                            small: true
                            hint: "Choose the timeline frame and tracks for this clip and any linked sound."
                            enabled: Studio.canTrim
                            onClicked: inspector.shell.dialogs.moveClip()
                        }
                        Tool {
                            glyph: "trash"
                            hint: "Remove clip  Delete"
                            small: true
                            quiet: true
                            enabled: Studio.canTrim
                            onClicked: Studio.removeSelected(inspector.shell.ripple)
                        }
                    }
                    ColumnLayout {
                        visible: !!inspector.part.sound
                        Layout.fillWidth: true
                        spacing: 6
                        Caption {
                            text: "Audio level"
                        }
                        Adjust {
                            id: clipVolumeControl
                            controlName: "editClipVolume"
                            label: "Clip volume"
                            to: 400
                            step: 1
                            unit: "%"
                            compact: true
                            enabled: Studio.canTrim && !Studio.busy
                            onReleased: pos => Studio.setClipGain(Studio.selectedId, pos / 100)
                        }
                        LabelText {
                            font.family: Theme.mono
                            font.pixelSize: 11
                            color: Theme.secondary
                            text: Theme.gainLabel(clipVolumeControl.value / 100)
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Tool {
                                small: true
                                text: "Level audio"
                                Layout.fillWidth: true
                                enabled: Studio.canTrim && !Studio.busy
                                hint: "Normalize loudness and insert editable keyframes to balance soft drop-offs."
                                onClicked: Studio.levelClipAudio(Studio.selectedId)
                            }
                            Tool {
                                small: true
                                quiet: true
                                text: "Keyframes & EQ…"
                                Layout.fillWidth: true
                                onClicked: inspector.shell.openInspector("Audio")
                            }
                        }
                    }
                    Rule {}
                    Detail {
                        title: "Timeline"
                        value: Studio.format
                    }
                    Detail {
                        title: "Sound"
                        value: inspector.part.sound ? "Stereo  ·  48 kHz" : "No linked audio"
                    }
                    Detail {
                        title: "Source frames"
                        value: Studio.first + "–" + (Studio.end - 1) + " of " + Studio.total
                    }
                    Detail {
                        title: "Duration"
                        value: Studio.seconds(Studio.end - Studio.first) + " s  ·  " + (Studio.end - Studio.first) + " frames"
                    }
                    Detail {
                        title: "Revision"
                        value: String(Studio.revision)
                    }
                }
            }
        }
    }
    LivePanel {
        shell: inspector.shell
        panelId: "audio"
        anchors.fill: parent
        anchors.topMargin: tabBar.height + 12
        visible: !detached && inspector.page === "Audio"
        ScrollView {
            id: audioScroll
            anchors.fill: parent
            anchors.margins: 12
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                width: audioScroll.availableWidth - 6
                spacing: 10
                Caption {
                    visible: !Studio.selected || !inspector.part.sound
                    text: "Select a clip with sound to edit volume, keyframes and EQ."
                }
                ClipAudio {
                    shell: inspector.shell
                    namePrefix: "edit-"
                    showClipMix: true
                }
            }
        }
    }
    LivePanel {
        shell: inspector.shell
        panelId: "color"
        anchors.fill: parent
        anchors.topMargin: tabBar.height + 12
        visible: !detached && inspector.page === "Color"
        ColorFootage {
            shell: inspector.shell
            anchors.fill: parent
            anchors.margins: 12
            anchors.topMargin: 0
        }
    }
    LivePanel {
        shell: inspector.shell
        panelId: "words"
        anchors.fill: parent
        anchors.topMargin: tabBar.height + 12
        visible: !detached && inspector.page === "Words"
        TranscriptPanel {
            shell: inspector.shell
            anchors.fill: parent
            anchors.margins: 12
            anchors.topMargin: 0
        }
    }
    LivePanel {
        id: motion
        shell: inspector.shell
        panelId: "motion"
        anchors.fill: parent
        anchors.topMargin: tabBar.height + 12
        visible: !detached && inspector.page === "Motion"
        ScrollView {
            id: motionScroll
            anchors.fill: parent
            anchors.margins: 12
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                width: motionScroll.availableWidth - 6
                spacing: 9
                Caption {
                    visible: !inspector.picture
                    text: "Select a video clip for picture controls."
                }
                ColumnLayout {
                    visible: inspector.picture
                    Layout.fillWidth: true
                    spacing: 9
                    Caption {
                        text: "Move the playhead, set the picture, then add a keyframe. Values blend between keyframes."
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        LabelText {
                            text: "Clip frame"
                            font.weight: Font.DemiBold
                            Layout.fillWidth: true
                        }
                        LabelText {
                            text: inspector.at
                            font.family: Theme.mono
                            color: Theme.gold
                        }
                    }
                    Rectangle {
                        id: motionStrip
                        Layout.fillWidth: true
                        implicitHeight: 36
                        radius: 6
                        color: Theme.surround
                        border.width: 1
                        border.color: Theme.line
                        readonly property int len: Math.max(1, inspector.part.frames || 1)
                        readonly property var mkeys: inspector.part.keys || []
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.margins: 8
                            height: 2
                            color: Theme.line
                        }
                        Rectangle {
                            width: 1
                            height: parent.height - 6
                            y: 3
                            x: 8 + Math.max(0, parent.width - 16) * inspector.at / Math.max(1, motionStrip.len - 1)
                            color: Theme.text
                        }
                        MouseArea {
                            anchors.fill: parent
                            onClicked: mouse => {
                                const w = Math.max(1, parent.width - 16);
                                const f = Math.round(Math.max(0, Math.min(1, (mouse.x - 8) / w)) * (motionStrip.len - 1));
                                Studio.player.seek((inspector.part.at || 0) + f);
                            }
                        }
                        Repeater {
                            model: motionStrip.mkeys
                            Item {
                                id: sKey
                                required property var modelData
                                property bool dragging: false
                                property int dragFrame: modelData.frame
                                readonly property real usable: Math.max(1, motionStrip.width - 16)
                                x: 8 + usable * (dragging ? dragFrame : modelData.frame) / Math.max(1, motionStrip.len - 1) - 6
                                y: (motionStrip.height - 12) / 2
                                width: 12
                                height: 12
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 8
                                    height: 8
                                    rotation: 45
                                    color: sKey.modelData.frame === inspector.at || sKey.dragging ? Theme.focus : Theme.gold
                                    border.width: 1
                                    border.color: Theme.ink
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    preventStealing: true
                                    cursorShape: Qt.SizeHorCursor
                                    onPressed: mouse => {
                                        mouse.accepted = true;
                                        Studio.player.pause();
                                        sKey.dragFrame = sKey.modelData.frame;
                                        sKey.dragging = true;
                                    }
                                    onPositionChanged: mouse => {
                                        if (!pressed)
                                            return;
                                        const px = mapToItem(motionStrip, mouse.x, mouse.y).x;
                                        sKey.dragFrame = Math.round(Math.max(0, Math.min(1, (px - 8) / sKey.usable)) * (motionStrip.len - 1));
                                    }
                                    onReleased: {
                                        const orig = sKey.modelData.frame;
                                        const dest = sKey.dragFrame;
                                        sKey.dragging = false;
                                        if (dest !== orig)
                                            Studio.moveMotionKey(Studio.selectedId, orig, dest);
                                        else
                                            Studio.player.seek((inspector.part.at || 0) + orig);
                                    }
                                    onDoubleClicked: {
                                        sKey.dragging = false;
                                        Studio.removeKey(sKey.modelData.frame);
                                    }
                                }
                            }
                        }
                    }
                    Adjust {
                        id: xControl
                        label: "Horizontal"
                        neutral: 50
                        from: -100
                        to: 200
                        step: 1
                        unit: "%"
                        compact: true
                        onReleased: pos => {
                            if (inspector.part.keys?.some(k => k.frame === inspector.at))
                                Studio.setKey(inspector.at, pos / 100, yControl.value / 100, scaleControl.value / 100, opacityControl.value / 100);
                        }
                    }
                    Adjust {
                        id: yControl
                        label: "Vertical"
                        neutral: 50
                        from: -100
                        to: 200
                        step: 1
                        unit: "%"
                        compact: true
                        onReleased: pos => {
                            if (inspector.part.keys?.some(k => k.frame === inspector.at))
                                Studio.setKey(inspector.at, xControl.value / 100, pos / 100, scaleControl.value / 100, opacityControl.value / 100);
                        }
                    }
                    Adjust {
                        id: scaleControl
                        label: "Scale"
                        neutral: 100
                        from: 5
                        to: 500
                        step: 1
                        unit: "%"
                        compact: true
                        onReleased: pos => {
                            if (inspector.part.keys?.some(k => k.frame === inspector.at))
                                Studio.setKey(inspector.at, xControl.value / 100, yControl.value / 100, pos / 100, opacityControl.value / 100);
                        }
                    }
                    Adjust {
                        id: opacityControl
                        label: "Opacity"
                        from: 0
                        to: 100
                        step: 1
                        unit: "%"
                        compact: true
                        onReleased: pos => {
                            if (inspector.part.keys?.some(k => k.frame === inspector.at))
                                Studio.setKey(inspector.at, xControl.value / 100, yControl.value / 100, scaleControl.value / 100, pos / 100);
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 5
                        Tool {
                            objectName: "prevMotionKey"
                            glyph: "back"
                            iconSize: 14
                            small: true
                            quiet: true
                            enabled: (inspector.part.keys || []).length > 0
                            hint: "Previous motion keyframe"
                            onClicked: {
                                const ks = inspector.part.keys || [];
                                let target = ks[ks.length - 1].frame;
                                for (const k of ks)
                                    if (k.frame < inspector.at)
                                        target = k.frame;
                                Studio.player.seek((inspector.part.at || 0) + target);
                            }
                        }
                        Tool {
                            objectName: "setMotionKey"
                            hint: "Save position, size and opacity at the current frame."
                            glyph: "diamond"
                            primary: true
                            Layout.fillWidth: true
                            text: inspector.part.keys?.some(k => k.frame === inspector.at) ? "Update keyframe" : "Add keyframe"
                            enabled: Studio.canTrim && !Studio.busy && !Studio.player.playing
                            onClicked: Studio.setKey(inspector.at, xControl.value / 100, yControl.value / 100, scaleControl.value / 100,
                                                     opacityControl.value / 100)
                        }
                        Tool {
                            objectName: "nextMotionKey"
                            glyph: "forward"
                            iconSize: 14
                            small: true
                            quiet: true
                            enabled: (inspector.part.keys || []).length > 0
                            hint: "Next motion keyframe"
                            onClicked: {
                                const ks = inspector.part.keys || [];
                                let target = ks[0].frame;
                                for (const k of ks)
                                    if (k.frame > inspector.at) {
                                        target = k.frame;
                                        break;
                                    }
                                Studio.player.seek((inspector.part.at || 0) + target);
                            }
                        }
                        Tool {
                            objectName: "resetMotionKeys"
                            text: "Reset"
                            small: true
                            quiet: true
                            enabled: Studio.canTrim && (inspector.part.keys || []).length > 0
                            hint: "Remove all motion keyframes from this clip."
                            onClicked: Studio.removeKey(-1)
                        }
                    }
                    Repeater {
                        model: inspector.part.keys || []
                        RowLayout {
                            id: key
                            required property var modelData
                            Layout.fillWidth: true
                            Tool {
                                text: "Frame " + key.modelData.frame
                                hint: "Move the playhead to this keyframe."
                                glyph: "diamond"
                                small: true
                                quiet: true
                                active: key.modelData.frame === inspector.at
                                onClicked: Studio.player.seek(inspector.part.at + key.modelData.frame)
                            }
                            Item {
                                Layout.fillWidth: true
                            }
                            Tool {
                                glyph: "close"
                                hint: "Remove this keyframe"
                                small: true
                                quiet: true
                                enabled: Studio.canTrim
                                onClicked: Studio.removeKey(key.modelData.frame)
                            }
                        }
                    }
                    Caption {
                        text: "Layer blend"
                    }
                    Choice {
                        id: blend
                        Layout.fillWidth: true
                        Accessible.name: "Layer blend mode"
                        model: ["Normal", "Screen", "Multiply"]
                        onActivated: index => Studio.setLook(inspector.part.exposure, inspector.part.contrast,
                                                             inspector.part.warmth, inspector.part.saturation,
                                                             inspector.part.midtones, inspector.part.pictureIn,
                                                             inspector.part.pictureOut, index)
                    }
                    FadeCurveEditor {
                        id: motionFades
                        mode: "video"
                        compact: true
                        videoInObjectName: "pictureFadeIn"
                        enabled: Studio.canTrim && !Studio.busy
                        onFadesEdited: (vIn, vOut, aIn, aOut) => Studio.setClipFades(Studio.selectedId, 0, vIn, vOut)
                    }
                }
            }
        }
    }
}
