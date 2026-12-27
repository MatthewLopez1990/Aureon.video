pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Sheet {
    id: cues
    required property var shell
    title: "Markers & chapters"
    width: Math.min(580, parent.width - 32)
    property string cut: ""
    property real version: -1
    property int originalFrame: -1
    property int tag: 0
    readonly property var markers: Studio.markerDetails
    readonly property bool valid: !Studio.busy && !Studio.readOnly && cut === Studio.sequenceId && version === Studio.revision
    readonly property int point: Number(position.text)
    readonly property bool occupied: originalFrame !== point && markers.some(m => m.frame === point)
    function choose(frame) {
        const marker = markers.find(m => m.frame === frame);
        originalFrame = marker ? frame : -1;
        position.text = String(frame);
        titleField.text = marker?.name ?? "";
        tag = marker?.color ?? 0;
        Studio.player.seek(Math.min(frame, Studio.duration-1));
    }
    function show(frame) {
        if (!Studio.ready) return shell.tell("Open a playable cut first.");
        Studio.player.pause();
        cut = Studio.sequenceId;
        version = Studio.revision;
        search.text = "";
        choose(frame);
        open();
    }
    function save() {
        if (!apply.enabled) return;
        close();
        Studio.saveMarker(originalFrame, point, titleField.text, tag, version);
    }
    ColumnLayout {
        width: parent.width
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            Field {
                id: titleField
                objectName: "markerName"
                Layout.fillWidth: true
                placeholderText: "Marker or chapter name"
                Accessible.name: "Marker name"
                maximumLength: 80
                onAccepted: cues.save()
            }
            Field {
                id: position
                objectName: "cueFrame"
                numeric: true
                Accessible.name: "Marker frame"
                validator: IntValidator { bottom: 0; top: Math.max(cues.originalFrame, Studio.duration - 1); locale: "C" }
                Layout.preferredWidth: 99
                onAccepted: cues.save()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            LabelText {
                text: position.acceptableInput ? Studio.timecode(cues.point) : "Check frame"
                font.family: Theme.mono
                color: Theme.gold
                Layout.fillWidth: true
            }
            Repeater {
                model: ["Default", "Gold", "Coral", "Rose", "Violet", "Sky", "Mint"]
                PaletteDot {
                    required property int index
                    required property string modelData
                    objectName: "markerColor" + index
                    name: modelData
                    readonly property color swatch: Theme.trackInk(true,index)
                    colors: ["","",swatch,swatch]
                    implicitWidth: 29
                    active: cues.tag === index
                    enabled: cues.valid
                    onClicked: cues.tag = index
                }
            }
        }
        SetupNote {
            color: Theme.gold
            visible: !cues.valid || cues.occupied
            text: cues.occupied ? "There’s already a marker here. Pick it from the list to edit it."
                                : Studio.readOnly ? "This cut is read-only." : "The timeline changed. Reopen the marker list."
        }
        Field {
            id: search
            objectName: "markerSearch"
            Layout.fillWidth: true
            implicitHeight: 34
            visible: !!cues.markers.length
            placeholderText: "Search by name, frame or timecode"
            Accessible.name: "Find a marker"
            dictatable: false
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(cues.compactSheet ? 120 : 215, contentHeight)
            clip: true
            model: cues.markers.filter(m => [m.name, m.time, m.frame].join(" ").toLowerCase().includes(search.text.trim().toLowerCase()))
            ScrollBar.vertical: ScrollBar {}
            delegate: AbstractButton {
                id: cue
                required property var modelData
                width: list.width - 8
                height: 37
                hoverEnabled: true
                objectName: "cue" + modelData.frame
                Accessible.name: (modelData.name || "Marker") + " at " + modelData.time
                onClicked: cues.choose(modelData.frame)
                readonly property bool current: modelData.frame === cues.originalFrame
                background: Rectangle {
                    color: cue.hovered || cue.visualFocus ? Theme.hover : cue.current ? Theme.selected : "transparent"
                    radius: 6
                    border.width: cue.visualFocus ? 2 : cue.current ? 1 : 0
                    border.color: cue.visualFocus ? Theme.focus : Theme.selectedEdge
                }
                contentItem: RowLayout {
                    spacing: 11
                    Item { implicitWidth: 1 }
                    // The same flag that marks this frame on the ruler.
                    Item {
                        id: flag
                        readonly property color tint: Theme.trackInk(true, cue.modelData.color)
                        implicitWidth: 9
                        implicitHeight: 14
                        Rectangle { width: 2; height: parent.height; color: flag.tint }
                        Rectangle { x: 1; width: 8; height: 7; radius: 1; color: flag.tint }
                    }
                    LabelText { Layout.fillWidth: true; text: cue.modelData.name || "Marker at frame " + cue.modelData.frame }
                    LabelText { color: cue.current ? Theme.gold : Theme.secondary; font.family: Theme.mono; text: cue.modelData.time }
                    Item { implicitWidth: 1 }
                }
            }
        }
        SetupNote {
            visible: !list.count
            text: cues.markers.length ? "No matching markers." : "Add a cue at the playhead. Named markers can become chapters when you hand off the cut."
        }
    }
    sheetFooter: RowLayout {
        width: parent.width
        Tool {
            text: "Remove"
            glyph: "trash"
            quiet: true
            visible: cues.originalFrame >= 0
            enabled: cues.valid
            onClicked: { cues.close(); Studio.markAt(cues.originalFrame); }
        }
        Item { Layout.fillWidth: true }
        Tool { text: "Cancel"; quiet: true; onClicked: cues.close() }
        Tool {
            id: apply
            objectName: "saveMarker"
            text: cues.originalFrame < 0 ? "Add marker" : "Save marker"
            primary: true
            enabled: cues.valid && !cues.occupied && position.acceptableInput &&
                     (cues.point === cues.originalFrame || cues.point < Studio.duration)
            onClicked: cues.save()
        }
    }
}
