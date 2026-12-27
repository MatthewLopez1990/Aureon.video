pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Item {
    id: actions
    required property var shell
    anchors.fill: parent
    readonly property bool opened: edgeBox.visible || moveBox.visible || draft.visible || add.visible || paceBox.visible
    property var file: ({})
    readonly property var videos: destinations(false)
    readonly property var sounds: destinations(true)
    function destinations(audio) {
        const rows = Studio.tracks.filter(t => t.audio === audio).sort((a, b) => a.lane - b.lane);
        const names = rows.map(t => t.name + (t.locked ? "  ·  Locked" : ""));
        // Keep the older direct jump destinations and offer the next unused track.
        const limit = Math.min(audio ? Studio.soundTracks : Studio.pictureTracks,
                               Math.max(names.length + 1, audio ? 8 : 3));
        while (names.length < limit)
            names.push((audio ? "A" : "V") + (names.length + 1) + "  ·  New");
        return names;
    }
    function soundEdges() {
        Studio.player.pause();
        const clip = Studio.selectedPart;
        if (!clip.sound)
            return;
        begin.text = String(clip.soundFirst);
        end.text = String(clip.soundEnd);
        at.text = String(clip.soundAt);
        autoLane.currentIndex = 0;
        edgeBox.openForClip();
    }
    function moveClip() {
        Studio.player.pause();
        const clip = Studio.selectedPart;
        destination.text = String(clip.at);
        videoLane.currentIndex = Math.max(0, clip.videoLane);
        soundLane.currentIndex = Math.max(0, clip.audioLane);
        moveBox.openForClip();
    }
    function fitDuration() {
        if (!Studio.canTrim || Studio.selectedCount !== 1)
            return shell.tell("Select one unlocked clip first.");
        Studio.player.pause();
        rippleFit.checked = shell.ripple;
        fitSeconds.text = Studio.seconds(Studio.selectedPart.frames);
        fitFrames.text = String(Studio.selectedPart.frames);
        paceBox.openForClip();
    }
    function duplicate() {
        draftName.text = "Version " + (Studio.sequenceList.length + 1);
        draft.open();
    }
    function insert(source) {
        Studio.player.pause();
        file = source;
        rangeFirst.text = "0";
        rangeLength.text = String(source.frames);
        method.currentIndex = 0;
        targetPicture.currentIndex = source.audioOnly ? 0 : 1;
        targetSound.currentIndex = source.audio ? 1 : 0;
        add.open();
    }

    component Value: Field {
        numeric: true
        validator: IntValidator {
            bottom: 0
            top: 9999999
            locale: "C"
        }
        Layout.fillWidth: true
        Layout.minimumWidth: 60
        Layout.preferredWidth: 110
    }
    component SoundLane: Choice {
        model: actions.sounds
        Accessible.name: "Sound track"
        Layout.fillWidth: true
    }
    component Note: LabelText {
        color: Theme.secondary
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        lineHeight: 1.2
    }
    ClipSheet {
        id: paceBox
        shell: actions.shell
        title: "Fit duration"
        readonly property int frames: fitFrames.acceptableInput ? Number(fitFrames.text) : 0
        readonly property var plan: visible && current ? Studio.durationFit(frames, rippleFit.checked) : ({})
        function apply() {
            if (!canApply || !plan.speed) return;
            const target = frames, ripple = rippleFit.checked, ref = original;
            close();
            Studio.applyDurationFit(ref.clip, target, ripple, ref.version);
        }
        onOpened: {
            fitSeconds.forceActiveFocus();
            fitSeconds.selectAll();
        }
        ColumnLayout {
            width: parent.width
            spacing: 12
            Note {
                text: Studio.sourceName + "  ·  " + (Studio.selectedPart.frames || 0) + " frames at "
                      + (Studio.selectedPart.speed || 100) + "% speed"
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                ColumnLayout {
                    Layout.fillWidth: true
                    Note { text: "Seconds" }
                    Field {
                        id: fitSeconds
                        objectName: "durationSeconds"
                        Accessible.name: "Target duration in seconds"
                        numeric: true
                        validator: RegularExpressionValidator { regularExpression: /[0-9]{0,4}(\.[0-9]{0,5})?/ }
                        Layout.fillWidth: true
                        Layout.preferredWidth: 130
                        onTextEdited: fitFrames.text = String(Math.round((Number(text) || 0) * Studio.fps))
                        onAccepted: paceBox.apply()
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Note { text: "Frames" }
                    Value {
                        id: fitFrames
                        objectName: "durationFrames"
                        Accessible.name: "Target duration in frames"
                        onTextEdited: fitSeconds.text = Studio.seconds(Number(text) || 0)
                        onAccepted: paceBox.apply()
                    }
                }
            }
            Tick {
                id: rippleFit
                objectName: "durationRipple"
                text: "Move following clips with this edit"
            }
            Note {
                id: durationSummary
                objectName: "durationPlan"
                // The centered sheet must not move the fields or checkbox while
                // the estimate changes from a short hint to a multi-line edit.
                FontMetrics { id: line; font: durationSummary.font }
                Layout.minimumHeight: Math.ceil(3 * line.height * lineHeight) + 16
                leftPadding: 42
                rightPadding: 14
                topPadding: 8
                bottomPadding: 8
                readonly property bool conflict: !!paceBox.plan.issue && paceBox.frames !== Studio.selectedPart.frames
                readonly property color accent: conflict ? Theme.caution : paceBox.plan.speed ? Theme.gold : Theme.muted
                color: conflict ? Theme.caution : Theme.text
                Rectangle {
                    z: -1
                    anchors.fill: parent
                    color: Qt.tint(Theme.well, Qt.alpha(durationSummary.accent, .045))
                    border.color: Qt.alpha(durationSummary.accent, Theme.strongContrast ? .7 : .28)
                    radius: 8
                }
                Glyph {
                    x: 13
                    anchors.verticalCenter: parent.verticalCenter
                    name: durationSummary.conflict ? "alert" : "clock"
                    size: 18
                    ink: durationSummary.accent
                }
                text: {
                    const plan = paceBox.plan;
                    if (plan.issue || !plan.speed) return plan.issue || "";
                    const length = paceBox.frames + (paceBox.frames === 1 ? " frame" : " frames");
                    const edge = plan.trim ? " Trim " + plan.trim + (plan.trim === 1 ? " retimed frame." : " retimed frames.") : "";
                    return length + " at " + plan.speed + "% speed." + edge
                            + " The film will run " + Studio.seconds(plan.length) + " seconds.";
                }
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Tool { text: "Cancel"; quiet: true; onClicked: paceBox.close() }
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "applyDuration"
                primary: true
                enabled: paceBox.canApply && !!paceBox.plan.speed
                text: "Fit duration"
                hint: "Apply the speed and timing shown above in one undoable edit."
                onClicked: paceBox.apply()
            }
        }
    }
    ClipSheet {
        id: edgeBox
        shell: actions.shell
        title: "Sound edges"
        readonly property int left: Number(begin.text)
        readonly property int right: Number(end.text)
        readonly property int start: Number(at.text)
        readonly property int half: Math.round(Studio.fps * .5)
        readonly property bool valid: begin.text !== "" && end.text !== "" && at.text !== "" && left >= 0 && right > left && right
                                      <= Studio.total
        ColumnLayout {
            width: parent.width
            spacing: 11
            Note {
                text: "Change when you hear the sound without moving the picture. Overlapping sound goes to a free track."
            }
            RowLayout {
                Layout.fillWidth: true
                Tool {
                    objectName: "startEarly"
                    text: "Start ½ second earlier"
                    small: true
                    Layout.fillWidth: true
                    enabled: edgeBox.left > 0 && edgeBox.start > 0
                    onClicked: {
                        const by = Math.min(edgeBox.half, edgeBox.left, edgeBox.start);
                        begin.text = String(edgeBox.left - by);
                        at.text = String(edgeBox.start - by);
                    }
                }
                Tool {
                    text: "Continue ½ second"
                    small: true
                    Layout.fillWidth: true
                    enabled: edgeBox.right < Studio.total
                    onClicked: end.text = String(Math.min(Studio.total, edgeBox.right + edgeBox.half))
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                ColumnLayout {
                    LabelText {
                        text: "Source start"
                    }
                    Value {
                        id: begin
                        Accessible.name: "First source audio frame"
                    }
                }
                ColumnLayout {
                    LabelText {
                        text: "End before"
                    }
                    Value {
                        id: end
                        Accessible.name: "Exclusive end of sound"
                    }
                }
                ColumnLayout {
                    LabelText {
                        text: "Timeline start"
                    }
                    Value {
                        id: at
                        Accessible.name: "Sound position in frames"
                    }
                }
            }
            Note {
                text: edgeBox.valid ? "Sound will play from " + Studio.seconds(edgeBox.start) + " s to " + Studio.seconds(
                                          edgeBox.start + edgeBox.right - edgeBox.left) + " s." :
                                      "Choose frames inside the source, from 0 through " + (Studio.total - 1) + "."
                color: edgeBox.valid ? Theme.teal : Theme.gold
            }
            Note {
                visible: edgeBox.left === 0 || edgeBox.right === Studio.total
                text: "To pull sound earlier or later, the source file needs unused audio on that side—or adjust Timeline start to shift it."
            }
            Choice {
                id: autoLane
                model: ["Choose a free track"].concat(actions.sounds)
                Layout.fillWidth: true
                Accessible.name: "Sound destination"
            }
            RowLayout {
                Layout.fillWidth: true
                Item {
                    Layout.fillWidth: true
                }
                Tool {
                    text: "Cancel"
                    quiet: true
                    onClicked: edgeBox.close()
                }
                Tool {
                    objectName: "applySoundRange"
                    text: "Apply sound"
                    hint: "Set the selected clip’s audio range and track without moving its picture."
                    primary: true
                    enabled: edgeBox.canApply && edgeBox.valid
                    onClicked: {
                        edgeBox.close();
                        Studio.setSoundRange(edgeBox.left, edgeBox.right, edgeBox.start, autoLane.currentIndex - 1);
                    }
                }
            }
        }
    }
    ClipSheet {
        id: moveBox
        shell: actions.shell
        title: "Move clip"
        ColumnLayout {
            width: parent.width
            spacing: 10
            Note {
                text: "Choose where the clip starts. Its linked sound will move by the same amount."
            }
            LabelText {
                text: "Timeline frame"
            }
            Value {
                id: destination
                objectName: "moveDestination"
                Accessible.name: "Timeline frame"
            }
            RowLayout {
                visible: !!Studio.selectedPart.picture
                LabelText {
                    text: "Video"
                    Layout.preferredWidth: 92
                }
                Choice {
                    id: videoLane
                    model: actions.videos
                    Layout.fillWidth: true
                    Accessible.name: "Video layer"
                }
            }
            RowLayout {
                visible: !!Studio.selectedPart.sound
                LabelText {
                    text: "Sound"
                    Layout.preferredWidth: 92
                }
                SoundLane {
                    id: soundLane
                }
            }
            RowLayout {
                Item {
                    Layout.fillWidth: true
                }
                Tool {
                    text: "Cancel"
                    quiet: true
                    onClicked: moveBox.close()
                }
                Tool {
                    objectName: "applyMove"
                    text: "Move clip"
                    hint: "Move the selected clip and its linked sound to the chosen frame and tracks."
                    primary: true
                    enabled: moveBox.canApply && destination.text.length > 0
                    onClicked: {
                        moveBox.close();
                        Studio.moveTo(Number(destination.text), videoLane.currentIndex, soundLane.currentIndex, moveBox.original.version);
                    }
                }
            }
        }
    }
    Sheet {
        id: draft
        title: "Duplicate this cut"
        onOpened: {
            draftName.forceActiveFocus();
            draftName.selectAll();
        }
        function submit() {
            if (!draftName.text.trim())
                return;
            close();
            Studio.duplicateSequence(draftName.text);
        }
        ColumnLayout {
            width: parent.width
            spacing: 12
            Note {
                text: "Try a different edit. Both versions stay in this project, each with its own undo history."
            }
            Field {
                id: draftName
                Layout.fillWidth: true
                Accessible.name: "Cut name"
                maximumLength: 64
                onAccepted: draft.submit()
            }
            RowLayout {
                Item {
                    Layout.fillWidth: true
                }
                Tool {
                    text: "Cancel"
                    quiet: true
                    onClicked: draft.close()
                }
                Tool {
                    text: "Create copy"
                    enabled: !!draftName.text.trim()
                    primary: true
                    onClicked: draft.submit()
                }
            }
        }
    }
    Sheet {
        id: add
        title: "Use a clip"
        ColumnLayout {
            width: parent.width
            spacing: 11
            LabelText {
                text: actions.file.name || ""
                Layout.fillWidth: true
                font.weight: Font.DemiBold
            }
            Choice {
                id: method
                objectName: "placementMode"
                readonly property bool targeted: currentIndex === (actions.file.audioOnly ? 1 : 6)
                Layout.fillWidth: true
                Accessible.name: "How to add this clip"
                model: actions.file.audioOnly ? ["Place sound at playhead", "Choose track at playhead"] : ["Add to end", "Insert at playhead and move later clips",
                                                                               "Overwrite at playhead", "Place above on V2",
                                                                               "Place in a gap", "Use sound only", "Choose tracks at playhead"]
            }
            ColumnLayout {
                visible: method.targeted
                Layout.fillWidth: true
                Choice {
                    id: targetPicture
                    objectName: "targetPicture"
                    Accessible.name: "Place picture on"
                    visible: !actions.file.audioOnly
                    model: ["No picture"].concat(actions.videos)
                    Layout.fillWidth: true
                }
                Choice {
                    id: targetSound
                    objectName: "targetSound"
                    Accessible.name: "Place sound on"
                    visible: !!actions.file.audio
                    model: ["No sound"].concat(actions.sounds)
                    Layout.fillWidth: true
                }
                Note { text: "Use empty space at the playhead. Other clips stay where they are." }
            }
            RowLayout {
                ColumnLayout {
                    LabelText {
                        text: "Source start frame"
                    }
                    Value {
                        id: rangeFirst
                        Accessible.name: "Source start frame"
                    }
                }
                ColumnLayout {
                    LabelText {
                        text: "Length in frames"
                    }
                    Value {
                        id: rangeLength
                        Accessible.name: "Length in frames"
                    }
                }
            }
            Note {
                color: method.currentIndex === 2 ? Theme.gold : Theme.secondary
                text: method.currentIndex === 2 ? "Replaces " + Studio.seconds(Number(rangeLength.text)) + " s from "
                                                  + Studio.player.timecode + ". Undo restores the previous clips." : "Source has " + (
                                                      actions.file.frames || 0) + " frames. No change is made to the original."
            }
            RowLayout {
                Item {
                    Layout.fillWidth: true
                }
                Tool {
                    text: "Cancel"
                    quiet: true
                    onClicked: add.close()
                }
                Tool {
                    text: method.currentIndex === 2 ? "Overwrite" : "Add to timeline"
                    primary: true
                    objectName: "applyPlacement"
                    enabled: (!method.targeted || targetPicture.currentIndex > 0 || targetSound.currentIndex > 0)
                             && rangeFirst.text !== "" && Number(rangeLength.text) > 0 && Number(rangeFirst.text) + Number(
                                 rangeLength.text) <= Number(actions.file.frames)
                    onClicked: {
                        const mode = actions.file.audioOnly ? "sound" : ["append", "insert", "overwrite", "overlay", "here",
                                                                         "sound"][method.currentIndex];
                        add.close();
                        if (method.targeted)
                            Studio.placeOnTracks(actions.file.id, Number(rangeFirst.text), Number(rangeLength.text),
                                                 targetPicture.currentIndex - 1, targetSound.currentIndex - 1);
                        else
                            Studio.place(actions.file.id, mode, Number(rangeFirst.text), Number(rangeLength.text));
                    }
                }
            }
        }
    }
}
