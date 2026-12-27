pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: mixer
    objectName: "mixerPanel"
    required property var shell
    property bool floating: false
    color: Theme.tools
    radius: 10
    border.color: Theme.panelBorder
    // Solo, mute and lowering keep these colors in every interface finish.
    readonly property color soloInk: "#F4C574"
    readonly property color muteInk: "#FF8D73"
    readonly property var trackMarks: [[0, "−∞"], [25.12, "−12"], [50.12, "−6"], [100, "0"], [141.25, "+3"], [200, "+6"]]
    readonly property var clipMarks: [[0, "−∞"], [50.12, "−6"], [100, "0"], [200, "+6"], [400, "+12"]]
    readonly property var strips: Studio.hasAudio ? Studio.tracks.filter(t => t.audio) : []
    readonly property bool soloed: strips.some(t => t.solo)
    readonly property bool editable: !Studio.readOnly && !Studio.busy
    function heard(track) {
        return !track.muted && (track.solo || !soloed);
    }
    // The clip on this track at the playhead, else the next one, else the last one.
    function openClip(lane) {
        const at = Studio.player.position;
        const clips = Studio.visibleParts(0, Studio.extent).filter(c => c.audio && c.lane === lane)
                            .sort((a, b) => a.at - b.at);
        const end = c => c.at + c.end - c.first;
        const clip = clips.find(c => end(c) > at) || clips[clips.length - 1];
        if (clip)
            Studio.selectClip(clip.id);
    }
    // An edit makes the last measurement out of date.
    readonly property var report: Studio.revision >= 0 ? Studio.filmCheck : ({})
    readonly property real loudness: report.loudness ?? -96
    readonly property bool measured: loudness > -70
    FontMetrics { id: plain }
    // The same light across the header as the other panels.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 1
        y: 1
        height: 42
        radius: 9
        gradient: Gradient {
            GradientStop { position: 0; color: "#09ffffff" }
            GradientStop { position: 1; color: "#00ffffff" }
        }
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 13
        anchors.rightMargin: 13
        anchors.bottomMargin: 10
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            Layout.rightMargin: -7
            Layout.bottomMargin: -8
            spacing: 4
            Glyph {
                visible: mixer.width > 398
                name: "settings"
                size: 16
                ink: Theme.teal
                Layout.rightMargin: 4
            }
            LabelText {
                text: "Mixer"
                font.pixelSize: 14
                font.letterSpacing: -.18
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }
            Tool {
                small: true
                quiet: true
                enabled: Studio.ready
                active: Studio.player.playing
                text: Studio.player.playing ? "Pause" : "Play mix"
                hint: Studio.player.playing ? "Pause the current mix." : "Preview all active tracks at their current levels."
                glyph: Studio.player.playing ? "pause" : "play"
                onClicked: Studio.player.toggle()
            }
            PanelGrip {
                shell: mixer.shell
                panelId: "mixer"
            }
            Tool {
                objectName: "close-mixer"
                visible: !mixer.shell.floatingPanels.includes("mixer")
                small: true
                quiet: true
                implicitWidth: 24
                implicitHeight: 24
                iconSize: 13
                glyph: "close"
                hint: "Close Mixer"
                Accessible.name: "Close Mixer"
                onClicked: mixer.shell.togglePanel("mixer")
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.rightMargin: 4
            implicitHeight: bridge.implicitHeight + 14
            radius: 7
            color: Theme.well
            border.color: Theme.line
            Meter {
                id: bridge
                x: 10
                y: 7
                width: parent.width - 20
            }
        }
        RowLayout {
            visible: mixer.strips.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: 24
            Layout.rightMargin: 4
            spacing: 4
            LabelText {
                objectName: "mixSummary"
                text: mixer.strips.filter(t => mixer.heard(t)).length + " of " + mixer.strips.length
                      + (mixer.strips.length === 1 ? " track heard" : " tracks heard")
                font.pixelSize: 11
                color: Theme.secondary
                Layout.fillWidth: true
            }
            Tool {
                objectName: "clearSolos"
                visible: mixer.soloed
                enabled: mixer.editable
                small: true
                implicitHeight: 24
                active: true
                accentTone: mixer.soloInk
                text: "Clear solo"
                hint: "Turn off solo on every track."
                onClicked: Studio.resetTracks(true, "solo")
            }
            Tool {
                objectName: "clearMutes"
                visible: mixer.strips.some(t => t.muted)
                enabled: mixer.editable
                small: true
                implicitHeight: 24
                active: true
                accentTone: mixer.muteInk
                text: "Unmute all"
                hint: "Turn off mute on every track."
                onClicked: Studio.resetTracks(true, "mute")
            }
            Tool {
                id: jump
                objectName: "mixJump"
                readonly property Flickable viewport: channelArea.contentItem as Flickable
                readonly property bool away: viewport && viewport.contentY >= Math.min(trackList.y, jump.most) - 2
                readonly property real most: Math.max(0, channelArea.contentHeight - channelArea.height)
                visible: Studio.selected && !!Studio.selectedPart.sound
                small: true
                quiet: true
                implicitHeight: 24
                text: away ? "Clip" : "Tracks"
                hint: away ? "Go to the selected clip’s controls." : "Go to the track levels."
                onClicked: if (viewport) viewport.contentY = away ? 0 : Math.min(trackList.y, most)
            }
        }
        ScrollView {
            id: channelArea
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                width: channelArea.availableWidth - 4
                spacing: 13
                LabelText {
                    visible: !Studio.hasAudio
                    text: "Add a sound or import a movie with audio."
                    color: Theme.secondary
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                }
                ClipAudio { shell: mixer.shell }
                ColumnLayout {
                    id: trackList
                    Layout.fillWidth: true
                    spacing: 8
                    // Counting the tracks keeps each strip, its drag and its focus through an edit.
                    Repeater {
                        model: mixer.strips.length
                        Rectangle {
                            id: channel
                            required property int index
                            readonly property var track: mixer.strips[index] || ({ lane: -1, name: "", gain: 1, pan: 0, duck: 0 })
                            readonly property int lane: track.lane
                            readonly property bool showContents: !!track.contents && track.label !== track.contents
                            readonly property string note: {
                                const notes = [];
                                if (track.locked)
                                    notes.push("Clips locked");
                                if (track.muted)
                                    notes.push("Muted");
                                else if (!mixer.heard(track))
                                    notes.push("Silent · another track is soloed");
                                return notes.join(" · ");
                            }
                            readonly property bool heard: mixer.heard(track)
                            readonly property color ink: heard ? Theme.trackInk(true, track.color ?? 0) : Theme.muted
                            Layout.fillWidth: true
                            implicitHeight: channelControls.implicitHeight + 18
                            color: heard ? Theme.raised : Theme.soft
                            border.color: track.solo ? Qt.alpha(mixer.soloInk, .65) : Theme.line
                            radius: 8
                            onTrackChanged: sync()
                            Component.onCompleted: sync()
                            function sync() {
                                volume.value = Math.round(track.gain * 100);
                                balance.side = Math.round(track.pan * 100);
                                duck.value = Math.round(track.duck * 100);
                            }
                            function save(gain, side) {
                                Studio.setTrack(lane, track.muted, track.solo, gain, side);
                            }
                            Rectangle {
                                y: 9
                                width: 3
                                height: 30
                                color: channel.heard ? channel.ink : Theme.grip
                            }
                            ColumnLayout {
                                id: channelControls
                                anchors.centerIn: parent
                                width: parent.width - 24
                                spacing: 6
                                enabled: mixer.editable
                                // A change that arrived during other work was not saved.
                                onEnabledChanged: if (enabled) channel.sync()
                                RowLayout {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 30
                                    spacing: 4
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 0
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 7
                                            LabelText {
                                                objectName: "trackTitle" + channel.lane
                                                text: channel.track.name
                                                font.weight: Font.DemiBold
                                                color: channel.ink
                                                // Alone, the name fills the row and keeps Mute and Solo at its end.
                                                Layout.fillWidth: true
                                                Layout.maximumWidth: channel.showContents ? Math.ceil(implicitWidth) : Infinity
                                            }
                                            LabelText {
                                                visible: channel.showContents
                                                text: channel.track.contents || ""
                                                color: channel.heard ? Theme.text : Theme.muted
                                                Layout.fillWidth: true
                                            }
                                        }
                                        LabelText {
                                            objectName: "trackState" + channel.lane
                                            visible: text !== ""
                                            text: channel.note
                                            font.pixelSize: 11
                                            color: channel.track.muted ? mixer.muteInk : Theme.secondary
                                            Layout.fillWidth: true
                                        }
                                    }
                                    MixFields.Latch {
                                        objectName: "trackMute" + channel.lane
                                        text: "Mute"
                                        lit: mixer.muteInk
                                        active: !!channel.track.muted
                                        onClicked: Studio.toggleTrack(true, channel.lane, "mute")
                                    }
                                    MixFields.Latch {
                                        objectName: "trackSolo" + channel.lane
                                        text: "Solo"
                                        lit: mixer.soloInk
                                        active: !!channel.track.solo
                                        onClicked: Studio.toggleTrack(true, channel.lane, "solo")
                                    }
                                }
                                MixFields.Fader {
                                    id: volume
                                    objectName: "trackVolume" + channel.lane
                                    label: "Volume"
                                    large: true
                                    to: 200
                                    stepSize: 1
                                    marks: mixer.trackMarks
                                    ink: channel.ink
                                    Layout.fillWidth: true
                                    onSettled: position => {
                                        if (position !== Math.round(channel.track.gain * 100))
                                            channel.save(position / 100, channel.track.pan);
                                    }
                                }
                                MixFields.Balance {
                                    id: balance
                                    subject: channel.track.name
                                    level: volume.pressed ? volume.value / 100 : channel.track.gain
                                    most: 2
                                    grid: 0
                                    entryName: "trackLevel" + channel.lane
                                    downName: "trackDown" + channel.lane
                                    upName: "trackUp" + channel.lane
                                    panLabel: "Pan"
                                    panName: "trackPan" + channel.lane
                                    panEntryName: "trackPanEntry" + channel.lane
                                    pan: channel.track.pan
                                    ink: channel.ink
                                    onLevelPicked: level => channel.save(level, channel.track.pan)
                                    onPanReleased: position => {
                                        if (position !== Math.round(channel.track.pan * 100))
                                            channel.save(channel.track.gain, position / 100);
                                    }
                                    onPanPicked: next => channel.save(channel.track.gain, next)
                                }
                                Flow {
                                    id: extras
                                    readonly property real spare: width - actions.width - spacing
                                    Layout.fillWidth: true
                                    spacing: 10
                                    MixFields.Setting {
                                        id: duck
                                        controlName: "trackDuck" + channel.lane
                                        label: "Lower under voices"
                                        to: 100
                                        step: 5
                                        unit: "%"
                                        labelWidth: 122
                                        readingWidth: 38
                                        ink: channel.heard ? Theme.ice : Theme.muted
                                        width: extras.spare >= 220 ? extras.spare : extras.width
                                        visible: mixer.strips.length > 1
                                        onReleased: position => {
                                            if (Math.abs(position / 100 - channel.track.duck) > .0001)
                                                Studio.setDuck(channel.lane, position / 100);
                                        }
                                    }
                                    Row {
                                        id: actions
                                        spacing: 2
                                        Tool {
                                            objectName: "trackClip" + channel.lane
                                            text: "Clip"
                                            hint: "Select this track’s clip at the playhead, or the next one, to adjust it."
                                            quiet: true
                                            small: true
                                            implicitHeight: 24
                                            enabled: !!channel.track.contents
                                            onClicked: mixer.openClip(channel.lane)
                                        }
                                        Tool {
                                            objectName: "trackReset" + channel.lane
                                            text: "Reset"
                                            hint: "Return this track to 0 dB and center."
                                            quiet: true
                                            small: true
                                            implicitHeight: 24
                                            enabled: channel.track.gain !== 1 || channel.track.pan !== 0
                                            onClicked: channel.save(1, 0)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                MixFields.Heading { text: "Selected clip" }
                LabelText {
                    text: Studio.selected && Studio.selectedPart.sound ? Studio.sourceName : "Select a clip with sound."
                    color: Theme.secondary
                    Layout.fillWidth: true
                }
                ColumnLayout {
                    visible: Studio.selected && !!Studio.selectedPart.sound
                    spacing: 9
                    Layout.fillWidth: true
                    MixFields.Setting {
                        id: clipGain
                        controlName: "mixerClipGain"
                        label: "Clip volume"
                        to: 400
                        step: 1
                        unit: "%"
                        labelWidth: 78
                        marks: mixer.clipMarks
                        onReleased: pos => Studio.setClipGain(Studio.selectedId, pos / 100)
                    }
                    MixFields.Balance {
                        id: clipBalance
                        enabled: Studio.canTrim && !Studio.busy
                        level: Studio.selectedPart.gain ?? 1
                        entryName: "mixerClipLevel"
                        downName: "mixerClipDown"
                        upName: "mixerClipUp"
                        panLabel: "Clip pan"
                        panName: "mixerClipPan"
                        panEntryName: "mixerClipPanEntry"
                        pan: Studio.selectedPart.pan || 0
                        onLevelPicked: level => Studio.setClipGain(Studio.selectedId, level)
                        onPanReleased: pos => Studio.setClipPan(Studio.selectedId, pos / 100)
                        onPanPicked: next => Studio.setClipPan(Studio.selectedId, next)
                    }
                    FadeCurveEditor {
                        id: mixerFades
                        mode: "audio"
                        compact: mixer.width <= 380
                        enabled: Studio.canTrim && !Studio.busy
                        onFadesEdited: (vIn, vOut, aIn, aOut) => Studio.setClipFades(Studio.selectedId, 1, aIn, aOut)
                    }
                    Tool {
                        text: "Apply mix"
                        glyph: "check"
                        Layout.fillWidth: true
                        enabled: Studio.canTrim && !Studio.busy && (
                                     clipGain.value / 100 !== Studio.selectedPart.gain || clipBalance.side / 100
                                     !== Studio.selectedPart.pan)
                        onClicked: Studio.setSound(clipGain.value / 100, clipBalance.side / 100,
                                                   mixerFades.audioIn, mixerFades.audioOut)
                    }
                    Tool {
                        text: "Set edges and track"
                        quiet: true
                        glyph: "trim"
                        Layout.fillWidth: true
                        enabled: Studio.canTrim
                        onClicked: mixer.shell.dialogs.soundEdges()
                    }
                }
                ColumnLayout {
                    visible: Studio.hasAudio
                    Layout.fillWidth: true
                    spacing: 7
                    MixFields.Heading { text: "Whole mix" }
                    LabelText {
                        objectName: "mixLoudness"
                        text: mixer.report.running ? "Measuring…  " + (mixer.report.percent || 0) + "%"
                              : mixer.report.issue ? mixer.report.issue
                              : mixer.measured ? mixer.loudness.toFixed(1).replace("-", "−") + " LUFS  ·  online target −14"
                              : mixer.report.findings ? "The mix is silent."
                              : "Measure to compare with online loudness."
                        color: mixer.measured && !mixer.report.running ? Theme.text : Theme.secondary
                        font.family: mixer.measured && !mixer.report.running ? Theme.mono : plain.font.family
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                    // The measured loudness against the online target, from −36 to −6 LUFS.
                    Item {
                        id: rail
                        visible: mixer.measured && !mixer.report.running
                        Layout.fillWidth: true
                        implicitHeight: 12
                        function spot(lufs) {
                            return Math.round((width - 2) * Math.max(0, Math.min(1, (lufs + 36) / 30)));
                        }
                        Rectangle {
                            y: 3
                            width: parent.width
                            height: 6
                            radius: 3
                            color: Theme.well
                            border.color: Theme.line
                        }
                        Rectangle {
                            y: 4
                            width: rail.spot(mixer.loudness)
                            height: 4
                            radius: 2
                            color: Theme.teal
                        }
                        Rectangle {
                            x: rail.spot(-14)
                            width: 2
                            height: parent.height
                            color: Theme.text
                        }
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 4
                        Tool {
                            objectName: "mixMeasure"
                            small: true
                            text: "Measure mix"
                            hint: "Measure the loudness of the whole mix. This does not change the cut."
                            enabled: Studio.ready && !Studio.busy && !mixer.report.running && !mixer.measured
                            onClicked: Studio.checkFilm()
                        }
                        Tool {
                            objectName: "mixMatch"
                            visible: mixer.measured && !mixer.report.running
                            small: true
                            text: "Match −14 LUFS"
                            hint: "Bring the whole mix as close to −14 LUFS as its peaks allow, with the limiter on. The balance between clips stays."
                            enabled: mixer.editable
                            onClicked: Studio.matchLoudness()
                        }
                        MixFields.Latch {
                            objectName: "mixLimiter"
                            text: "Limiter"
                            hint: "Limit the full stereo mix to −1 dBFS."
                            active: Studio.limiting
                            enabled: Studio.ready && mixer.editable
                            onClicked: Studio.audioOptions(!!Studio.selectedPart.bypass, !!Studio.selectedPart.noise,
                                                           !Studio.limiting)
                        }
                    }
                }
            }
        }
    }
    function reset() {
        const part = Studio.selectedPart;
        clipGain.value = (part.gain ?? 1) * 100;
        clipBalance.side = (part.pan || 0) * 100;
        mixerFades.loadValues(0, Math.max(0, (part.soundEnd || 0) - (part.soundFirst || 0)),
                              0, 0, part.fadeIn || 0, part.fadeOut || 0);
    }
    Component.onCompleted: reset()
    Connections {
        target: Studio
        function onChanged() {
            mixer.reset();
        }
    }
}
