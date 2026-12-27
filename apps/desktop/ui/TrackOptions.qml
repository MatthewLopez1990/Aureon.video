pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Sheet {
    id: sheet
    property var row: ({})
    property string cut: ""
    property string project: ""
    property real base: -1
    property int tag: 0
    readonly property bool audio: !!row.audio
    readonly property int index: row.lane ?? -1
    readonly property var group: Studio.tracks.filter(t => t.audio === audio).sort((a, b) => a.lane - b.lane)
    readonly property bool current: cut === Studio.sequenceId && project === Studio.folder.toString() && base === Studio.revision
    readonly property bool writable: current && !Studio.readOnly && !Studio.busy
    readonly property bool canShift: writable && !row.locked
    readonly property int up: index + (audio ? -1 : 1)
    readonly property int down: index + (audio ? 1 : -1)
    readonly property bool dirty: trackName.text.trim() !== row.label || tag !== row.color
    readonly property var selected: Studio.selectedPart
    readonly property bool canMove: Studio.selectedCount === 1 && Studio.canTrim && canShift
                                    && (audio ? selected.sound && selected.audioLane !== index
                                              : selected.picture && selected.videoLane !== index)
    title: (row.code || "") + (audio ? "  ·  Audio track" : "  ·  Video track")
    function show(track) {
        row = track;
        cut = Studio.sequenceId;
        project = Studio.folder.toString();
        base = Studio.revision;
        tag = track.color;
        trackName.text = track.label;
        open();
    }
    function save() {
        if (!writable) return;
        close();
        if (dirty) Studio.labelTrack(audio, index, trackName.text, tag);
    }
    ColumnLayout {
        width: parent.width
        spacing: 10
        LabelText {
            Layout.fillWidth: true
            leftPadding: 12
            color: sheet.current ? Theme.secondary : Theme.caution
            // The rail this track wears in the timeline, previewing the chosen label.
            Rectangle {
                width: 3
                height: parent.height
                radius: 1.5
                color: Theme.trackInk(sheet.audio, sheet.tag)
            }
            text: !sheet.current ? "This cut changed. Reopen track settings."
                  : (sheet.row.clips === 1 ? "1 clip" : (sheet.row.clips || 0) + " clips")
                    + (sheet.row.locked ? "  ·  Locked" : "") + (sheet.row.contents ? "  ·  " + sheet.row.contents : "")
        }
        Field {
            id: trackName
            objectName: "trackName"
            Accessible.name: "Track name"
            Layout.fillWidth: true
            maximumLength: 40
            placeholderText: sheet.audio ? "Name this track, e.g. Dialogue" : "Name this track, e.g. Cutaways"
            enabled: sheet.writable
            onAccepted: sheet.save()
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            LabelText { text: "Label"; Layout.fillWidth: true }
            Repeater {
                model: ["Default", "Gold", "Coral", "Rose", "Violet", "Sky", "Mint"]
                PaletteDot {
                    required property int index
                    required property string modelData
                    objectName: "trackColor" + index
                    readonly property color swatch: Theme.trackInk(sheet.audio, index)
                    name: modelData
                    Accessible.name: modelData + " track label"
                    colors: ["", "", swatch, swatch]
                    active: sheet.tag === index
                    enabled: sheet.writable
                    implicitWidth: 28
                    onClicked: sheet.tag = index
                }
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
        ColumnLayout {
            enabled: !sheet.dirty
            spacing: 8
            Layout.fillWidth: true
            RowLayout {
                Layout.fillWidth: true
                Tool {
                    objectName: "shiftTrackUp"
                    small: true
                    glyph: "up"
                    text: "Move up"
                    Layout.fillWidth: true
                    enabled: sheet.canShift && !!sheet.group[sheet.up] && !sheet.group[sheet.up].locked
                    onClicked: { sheet.close(); Studio.shiftTrack(sheet.audio, sheet.index, sheet.up); }
                }
                Tool {
                    objectName: "shiftTrackDown"
                    small: true
                    glyph: "down"
                    text: "Move down"
                    Layout.fillWidth: true
                    enabled: sheet.canShift && !!sheet.group[sheet.down] && !sheet.group[sheet.down].locked
                    onClicked: { sheet.close(); Studio.shiftTrack(sheet.audio, sheet.index, sheet.down); }
                }
            }
            Tool {
                objectName: "selectTrackClips"
                text: "Select all clips on " + (sheet.row.code || "")
                hint: "Select complete clips including any linked picture or sound."
                small: true
                Layout.fillWidth: true
                enabled: sheet.current && !!sheet.row.clips
                onClicked: { sheet.close(); Studio.selectTrack(sheet.audio, sheet.index); }
            }
            Tool {
                objectName: "moveHere"
                visible: sheet.canMove
                text: sheet.audio ? "Move selected sound here" : "Move selected picture here"
                hint: "Keep the linked part on its current track and leave all timing unchanged."
                small: true
                Layout.fillWidth: true
                onClicked: {
                    sheet.close();
                    Studio.moveTo(sheet.selected.at, sheet.audio ? sheet.selected.videoLane : sheet.index,
                                  sheet.audio ? sheet.index : sheet.selected.audioLane, sheet.base);
                }
            }
            Tool {
                objectName: "removeTrack"
                small: true
                Layout.fillWidth: true
                text: "Remove empty track"
                glyph: "trash"
                enabled: sheet.canShift && sheet.group.length > 1 && !sheet.row.clips
                         && !sheet.group.some(t => t.lane > sheet.index && t.locked)
                hint: "Keep at least one track. Move clips first and unlock any tracks that would change number."
                onClicked: { sheet.close(); Studio.removeTrack(sheet.audio, sheet.index); }
            }
            RowLayout {
                Layout.fillWidth: true
                visible: sheet.group.some(t => t.solo || t.muted || t.locked)
                Repeater {
                    model: [["solo", "Clear solos"], ["mute", sheet.audio ? "Unmute all" : "Show all"], ["lock", "Unlock all"]]
                    Tool {
                        required property var modelData
                        small: true
                        Layout.fillWidth: true
                        text: modelData[1]
                        hint: modelData[1] + (sheet.audio ? " for audio tracks." : " for video tracks.")
                        visible: sheet.group.some(t => t[modelData[0] === "mute" ? "muted" : modelData[0] === "lock" ? "locked" : "solo"])
                        enabled: sheet.writable
                        onClicked: { sheet.close(); Studio.resetTracks(sheet.audio, modelData[0]); }
                    }
                }
            }
        }
    }
    sheetFooter: RowLayout {
        width: parent.width
        Tool { quiet: true; text: "Cancel"; onClicked: sheet.close() }
        Item { Layout.fillWidth: true }
        Tool {
            objectName: "saveTrack"
            primary: true
            text: sheet.dirty ? "Save label" : "Done"
            enabled: sheet.writable
            onClicked: sheet.save()
        }
    }
}
