pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: room
    required property var shell
    required property Item editMixerDock
    readonly property bool modalOpen: match.visible
    readonly property var cues: Film.takes.filter(t => t.sound)
    property string cueId: ""
    readonly property var selected: cues.find(t => t.id === cueId) || cues[0] || null
    property int pinnedAt: -1
    property int rangeEnd: -1
    readonly property int start: !visible ? 0 : (pinnedAt < 0 ? Studio.player.position : Math.min(Studio.duration, pinnedAt))
    readonly property int frames: rangeEnd > start ? rangeEnd - start : 0
    component Shared: Rectangle {
        id: shared
        property alias glyph: sign.name
        property alias nameTag: heading.objectName
        property alias title: heading.text
        property alias about: detail.text
        default property alias action: row.data
        Layout.fillWidth: true
        implicitHeight: row.implicitHeight + 20
        radius: 8
        color: Theme.well
        border.color: Theme.line
        RowLayout {
            id: row
            x: 12
            y: 10
            width: parent.width - 22
            spacing: 10
            Glyph { id: sign; size: 18; ink: Theme.gold }
            ColumnLayout {
                spacing: 2
                Layout.fillWidth: true
                LabelText {
                    id: heading
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                LabelText {
                    id: detail
                    font.pixelSize: 12
                    color: Theme.secondary
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    Layout.fillWidth: true
                }
            }
        }
    }
    Sheet {
        id: match
        parent: Overlay.overlay
        title: "Match shots and sound"
        width: Math.min(540, parent.width - 40)
        ColumnLayout {
            width: parent.width
            spacing: 9
            SetupNote {
                text: "Make a new cut locally. The original cut and separate audio cues stay intact."
            }
            Tick {
                id: colorMatch
                text: "Balance brightness and color across V1"
                checked: true
            }
            Tick {
                id: smooth
                text: "Level linked sound and soften cuts"
                checked: match.linkedAudio
                enabled: match.linkedAudio
            }
            Tick {
                id: separate
                text: "Split video audio into Effects and Music"
                checked: match.linkedAudio
                enabled: match.linkedAudio
                onToggled: if (!checked) score.checked = false
            }
            SetupNote {
                text: match.linkedAudio ? "Separates background music from sound effects and dialogue onto two tracks. Overlapping voices or instruments can bleed between tracks—use Solo in the Mixer to check each one." :
                    "No linked video sound. You can still match the pictures or add a score."
            }
            Tick {
                id: mute
                text: "Mute the extracted music"
                visible: separate.checked
                enabled: !score.checked
                checked: true
            }
            Tick {
                id: score
                objectName: "continuousScore"
                text: "Add one score for the whole cut"
                enabled: !match.linkedAudio || separate.checked
                onToggled: if (checked) mute.checked = true
            }
            SetupNote {
                text: score.checked ? "Written on this device and placed on its own Score track. Use Make a score to have one composed to the picture instead." :
                    "Prefer your own soundtrack? Use Import score after matching to start it at frame one."
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Tool {
                objectName: "cancelMatchedCut"
                text: "Cancel"
                onClicked: match.close()
            }
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "makeMatchedCut"
                text: "Create matched cut"
                primary: true
                enabled: !Studio.busy && (colorMatch.checked || smooth.checked || separate.checked || score.checked)
                onClicked: {
                    match.close();
                    Studio.matchCut(colorMatch.checked, separate.checked, smooth.checked, mute.checked, score.checked);
                }
            }
        }
        readonly property bool linkedAudio: visible && Studio.visibleParts(0, Studio.duration).some(part => part.audio && part.linked)
        onOpened: {
            smooth.checked = match.linkedAudio;
            separate.checked = match.linkedAudio;
            score.checked = false;
            mute.checked = true;
        }
    }
    function selectRange(first, last) {
        pinnedAt = first;
        rangeEnd = last;
        if (frames > 0)
            duration.text = String(Math.ceil(frames / Studio.fps));
    }
    Connections {
        target: Film
        function onTakeReady(id) {
            if (room.cues.find(c => c.id === id))
                room.cueId = id;
        }
    }
    RowLayout {
        anchors.fill: parent
        spacing: 4
        PanelTab { shell: room.shell; panelId: "sound" }
        LivePanel {
            id: makePanel
            shell: room.shell
            panelId: "sound"
            Layout.fillHeight: true
            Layout.preferredWidth: makeBar.size
            Rectangle {
                anchors.fill: parent
                radius: 9
                color: "transparent"
                ScrollView {
                    id: cueEntry
                    anchors.fill: parent
                    anchors.margins: 13
                    anchors.topMargin: 4
                    contentWidth: availableWidth
                    clip: true
                    ColumnLayout {
                        width: cueEntry.availableWidth - 5
                        spacing: 10
                        ModelPicker {
                            id: source
                            task: "sound"
                            Accessible.name: "Sound provider"
                            Layout.fillWidth: true
                        }
                        // Where the sound is made, before anything is requested.
                        RowLayout {
                            readonly property color tone: source.local ? Theme.teal : Theme.violet
                            id: origin
                            Layout.fillWidth: true
                            Layout.topMargin: -2
                            spacing: 7
                            Glyph {
                                name: source.local ? "disk" : "spark"
                                size: 14
                                ink: origin.tone
                            }
                            LabelText {
                                objectName: "soundOrigin"
                                text: source.local ? "Made on this device" : "AI service · you review the request first"
                                font.pixelSize: 12
                                color: origin.tone
                                Layout.fillWidth: true
                            }
                        }
                        Choice {
                            id: effect
                            Layout.fillWidth: true
                            visible: source.local
                            model: ["Wind", "Footsteps", "Impact", "Chimes", "Low pulse", "Rain"]
                            Accessible.name: "Synthesized sound"
                        }
                        TextBox {
                            id: describe
                            objectName: "soundPrompt"
                            Layout.fillWidth: true
                            visible: !source.local
                            placeholder: "Wind through the trees…"
                            Layout.preferredHeight: 92
                            name: "Sound prompt"
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: timing.implicitHeight + 20
                            radius: 8
                            color: Theme.well
                            border.color: Theme.line
                            ColumnLayout {
                                id: timing
                                x: 11
                                y: 10
                                width: parent.width - 22
                                spacing: 7
                                RowLayout {
                                    Layout.fillWidth: true
                                    LabelText {
                                        text: "Start"
                                        font.pixelSize: 12
                                        color: Theme.secondary
                                        Layout.preferredWidth: 52
                                    }
                                    LabelText {
                                        text: Studio.timecode(room.start)
                                        font.family: Theme.mono
                                        font.pixelSize: 14
                                        Layout.fillWidth: true
                                    }
                                    Tool {
                                        objectName: "cueStart"
                                        small: true
                                        text: "Set start"
                                        hint: "Set start at the playhead"
                                        onClicked: room.selectRange(Studio.player.position, -1)
                                    }
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    Tool {
                                        objectName: "cueEnd"
                                        text: "End at playhead"
                                        small: true
                                        quiet: true
                                        enabled: room.pinnedAt >= 0 && Studio.player.position > room.start
                                        hint: "Matches the selected timeline range (generates in whole seconds and trims cleanly when inserted)."
                                        onClicked: room.selectRange(room.start, Studio.player.position)
                                    }
                                    Item {
                                        Layout.fillWidth: true
                                    }
                                    Tool {
                                        visible: room.pinnedAt >= 0
                                        text: "Reset"
                                        quiet: true
                                        small: true
                                        onClicked: room.selectRange(-1, -1)
                                    }
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    LabelText {
                                        text: "Seconds"
                                        font.pixelSize: 12
                                        color: Theme.secondary
                                        Layout.preferredWidth: 52
                                    }
                                    Field {
                                        id: duration
                                        Layout.preferredWidth: 64
                                        implicitHeight: 32
                                        padding: 8
                                        numeric: true
                                        readonly property int limit: source.local ? 120 : 30
                                        text: "3"
                                        onTextEdited: room.rangeEnd = -1
                                        Accessible.name: "Sound duration in seconds"
                                        validator: IntValidator {
                                            bottom: 1
                                            top: duration.limit
                                        }
                                    }
                                    Item {
                                        Layout.fillWidth: true
                                    }
                                    Tool {
                                        text: "Fit film"
                                        small: true
                                        enabled: Studio.occupied && Studio.duration <= duration.limit * Studio.fps
                                        onClicked: room.selectRange(0, Studio.duration)
                                    }
                                }
                                LabelText {
                                    visible: room.frames > 0
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    color: Theme.secondary
                                    font.pixelSize: 12
                                    text: "Inserts up to " + Studio.seconds(room.frames) + " s (" + room.frames + " frames). Extra audio stays in the project bin."
                                }
                            }
                        }
                        Tick {
                            objectName: "autoLevelSound"
                            text: "Auto-level generated audio (−16 LUFS)"
                            checked: Film.autoLevelAudio
                            onToggled: Film.autoLevelAudio = checked
                            Hint { text: "Normalize loudness and gently lift soft passages in newly generated sound cues." }
                        }
                        Tool {
                            objectName: "createCue"
                            hint: source.local ? "Make this sound on the device." : "Check the provider, duration and estimate for this sound."
                            text: source.local ? "Create sound" : "Review sound request"
                            primary: !room.selected
                            glyph: "audio"
                            Layout.fillWidth: true
                            enabled: duration.acceptableInput && !Studio.readOnly && !Film.working && !Studio.busy && (source.local || !
                                                                                                                       !describe.text.trim(
                                                                                                                           ))
                            onClicked: {
                                room.pinnedAt = room.start;
                                const label = source.local ? effect.currentText : describe.text.trim().slice(0, 55);
                                Film.planSound(label, source.local ? effect.currentText : describe.text, Number(duration.text),
                                               source.routeId, Film.takes.length + 1);
                            }
                        }
                        Tool {
                            glyph: "import"
                            text: "Import audio"
                            quiet: true
                            Layout.fillWidth: true
                            enabled: !Studio.readOnly
                            onClicked: room.shell.dialogs.pick(false, room.start)
                        }
                    }
                }
            }
        }
        ResizeBar {
            id: makeBar
            shell: room.shell
            key: "sound.make"
            what: "Sound and Cues"
            visible: makePanel.visible && (cuePanel.visible || mixerSlot.visible)
            standard: Math.max(286, room.width * .31)
            least: 240
            most: room.width - 260 - (mixerSlot.visible ? mixerBar.size : 0)
        }
        PanelTab { shell: room.shell; panelId: "cues" }
        LivePanel {
            id: cuePanel
            shell: room.shell
            panelId: "cues"
            Layout.fillHeight: true
            Layout.fillWidth: true
            Rectangle {
                anchors.fill: parent
                color: "transparent"
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 13
                    anchors.topMargin: 4
                    spacing: 10
                    // What the whole film shares: one piece of music and one narrator.
                    Shared {
                        glyph: "audio"
                        nameTag: "currentScore"
                        title: Film.score.title || "Score"
                        about: Film.scoring.underway > 0 ? "Your score is being played. It goes in when it is ready."
                               : Film.scoring.waiting ? "A score you ordered is ready. Open it to put it in."
                               : Film.score.title ? Film.score.about || "One piece of music under your whole cut."
                               : Film.scoring.cleared ? "Your shots play without the music they came with." : "One piece of original music, in place of what your shots came with."
                        Tool {
                            objectName: "openScore"
                            text: Film.score.title ? "Change…" : "Make a score…"
                            small: true
                            primary: !Film.score.title
                            hint: "Have one score written for your film, and take out the music its shots came with."
                            enabled: Studio.ready && !Studio.busy && !Studio.readOnly
                            onClicked: room.shell.dialogs.cutTools.openScore()
                        }
                    }
                    Shared {
                        visible: !!Film.narration.supported
                        glyph: "mic"
                        nameTag: "currentNarrator"
                        title: "Narrator"
                        about: Film.narration.underway > 0 ? "Recording " + Film.narration.underway + (Film.narration.underway === 1 ? " line…" : " lines…")
                               : Film.narration.narrated ? "One voice speaks in this cut." : "One voice for every line of the film."
                        Tool {
                            objectName: "openNarrator"
                            text: Film.narration.narrated ? "Change…" : "One narrator…"
                            small: true
                            hint: "Have every line of your film said again by one voice."
                            enabled: Studio.ready && !Studio.busy && !Studio.readOnly
                            onClicked: room.shell.dialogs.cutTools.openNarrator()
                        }
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: width >= 330 ? 2 : 1
                        columnSpacing: 6
                        rowSpacing: 6
                        Tool {
                            objectName: "matchCut"
                            Layout.fillWidth: true
                            text: "Match shots & sound…"
                            hint: "Balance picture and volume or separate music from everything else in a new cut."
                            enabled: Studio.ready && !Studio.busy && !Studio.readOnly
                            glyph: "color"
                            small: true
                            onClicked: match.open()
                        }
                        Tool {
                            objectName: "importScore"
                            Layout.fillWidth: true
                            text: "Import score"
                            glyph: "import"
                            small: true
                            enabled: Studio.ready && !Studio.readOnly && !Studio.busy
                            hint: "Place one audio file from the beginning on a separate track. Trim it to the cut as needed."
                            onClicked: room.shell.dialogs.pick(false, 0)
                        }
                    }
                    ColumnLayout {
                        visible: !room.cues.length
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 8
                        Item { Layout.fillHeight: true }
                        Glyph {
                            Layout.alignment: Qt.AlignHCenter
                            name: "audio"
                            size: 30
                            ink: Theme.teal
                        }
                        LabelText {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: "No sound takes yet"
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }
                        LabelText {
                            Layout.fillWidth: true
                            Layout.maximumWidth: 340
                            Layout.alignment: Qt.AlignHCenter
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            lineHeight: 1.18
                            text: "Preview a sound before you put it in the film. It gets its own editable track."
                            color: Theme.secondary
                        }
                        Item { Layout.fillHeight: true }
                    }
                    ListView {
                        id: list
                        visible: room.cues.length > 0
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        model: room.cues
                        clip: true
                        spacing: 6
                        ScrollBar.vertical: ScrollBar {}
                        delegate: Button {
                            id: cue
                            required property var modelData
                            readonly property bool chosen: room.selected?.id === modelData.id
                            readonly property bool local: modelData.route.startsWith("local.")
                            readonly property string origin: modelData.imported ? "Imported" : local ? "On this device"
                                                             : modelData.sample ? "Sample" : "AI"
                            width: list.width - 4
                            height: 64
                            padding: 10
                            leftPadding: 12
                            Accessible.name: "Select " + modelData.name
                            Hint { text: "Select " + cue.modelData.name + " for preview or insertion." }
                            onClicked: room.cueId = modelData.id
                            background: Rectangle {
                                color: cue.chosen ? Theme.selected : cue.hovered ? Theme.hover : Theme.raised
                                border.width: cue.visualFocus ? 2 : 1
                                border.color: cue.visualFocus ? Theme.focus : cue.chosen ? Theme.gold : Theme.line
                                radius: 8
                            }
                            contentItem: RowLayout {
                                spacing: 11
                                Tool {
                                    glyph: "play"
                                    rounding: 18
                                    iconSize: 15
                                    hint: "Listen"
                                    tint: Theme.teal
                                    onClicked: Film.compare(cue.modelData.id, "")
                                }
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3
                                    LabelText {
                                        text: cue.modelData.name
                                        font.weight: Font.DemiBold
                                        Layout.fillWidth: true
                                    }
                                    RowLayout {
                                        spacing: 8
                                        LabelText {
                                            visible: cue.modelData.frames > 0
                                            text: Studio.seconds(cue.modelData.frames) + " s"
                                            font.family: Theme.mono
                                            font.pixelSize: 11
                                            color: Theme.secondary
                                        }
                                        LabelText {
                                            text: cue.origin
                                            font.pixelSize: 11
                                            color: cue.origin === "AI" ? Theme.violet : Theme.secondary
                                            Layout.fillWidth: true
                                        }
                                    }
                                }
                                Glyph {
                                    visible: !!cue.modelData.kept
                                    name: "check"
                                    size: 13
                                    ink: Theme.teal
                                }
                                LabelText {
                                    Layout.leftMargin: cue.modelData.kept ? -6 : 0
                                    text: cue.modelData.kept ? "Kept" : cue.modelData.sample ? "Sample" : "Review"
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                    color: cue.modelData.kept ? Theme.teal : Theme.secondary
                                }
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: !!room.selected
                        spacing: 8
                        LabelText {
                            text: room.selected?.name || ""
                            font.pixelSize: 12
                            Layout.fillWidth: true
                        }
                        LabelText {
                            text: "Inserts at " + Studio.timecode(room.start)
                            font.pixelSize: 11
                            color: Theme.secondary
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: !!room.selected
                        Tool {
                            objectName: "keepCue"
                            hint: "Add this sound to your project bin before placing it in the cut."
                            Layout.fillWidth: true
                            primary: !room.selected?.kept
                            text: room.selected?.kept ? "Kept" : "Keep"
                            enabled: !room.selected?.kept && !Studio.readOnly
                            onClicked: Film.keep(room.selected.id, "")
                        }
                        Tool {
                            objectName: "insertCue"
                            Layout.fillWidth: true
                            primary: !!room.selected?.kept
                            text: "Insert"
                            enabled: !!room.selected?.kept && !Studio.readOnly && !Studio.busy
                            onClicked: {
                                Studio.player.seek(room.start);
                                const file = Studio.library.find(m => m.id === room.selected.id);
                                Film.insert(room.selected.id, "sound", Math.min(file?.frames || 0, room.frames));
                            }
                        }
                    }
                }
            }
        }
        ResizeBar {
            id: mixerBar
            shell: room.shell
            key: "sound.mixer"
            what: "Cues and Mixer"
            after: true
            visible: mixerSlot.visible && cuePanel.visible
            standard: Math.min(464, room.width * .34)
            least: 240
            most: room.width - 500
        }
        PanelTab { shell: room.shell; panelId: "mixer" }
        LivePanel {
            id: mixerSlot
            shell: room.shell
            dockTarget: room.shell.editRoom ? room.editMixerDock : mixerSlot
            panelId: "mixer"
            ownHeader: true
            Layout.preferredWidth: mixerBar.size
            Layout.fillHeight: true
            Mixer {
                anchors.fill: parent
                shell: room.shell
            }
        }
    }
}
