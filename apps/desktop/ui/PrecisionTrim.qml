pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ClipSheet {
    id: desk
    title: "Precision trim"
    width: Math.min(825, parent.width - 38)
    property string mode: "slip"
    property int delta: 0
    readonly property var modes: [
        ["slip", "Slip", "Change the source frames while the clip stays in place."],
        ["slide", "Slide", "Move this clip between its neighbors. Its source frames stay the same."],
        ["in", "Roll start", "Trade frames with the preceding clip. The far ends stay in place."],
        ["out", "Roll end", "Trade frames with the next clip. The far ends stay in place."]
    ]
    readonly property var preview: visible && current ? Studio.precisionView(mode, delta) : ({})
    property var images: []
    property int requested: 0
    onPreviewChanged: {
        requested = Studio.requestTrimFrames(preview.stills || []);
        if (!requested) images = [];
    }
    Connections {
        target: Studio
        function onTrimFramesReady(request, pictures) {
            if (request !== desk.requested || !desk.visible) return;
            desk.images = pictures;
            desk.requested = 0;
        }
    }
    readonly property int low: preview.minimum ?? 0
    readonly property int high: preview.maximum ?? 0
    readonly property int shift: preview.delta ?? 0
    function show(which) {
        if (!Studio.canTrim || Studio.selectedCount !== 1)
            return shell.tell("Select one unlocked clip first.");
        Studio.player.pause();
        setMode(which);
        openForClip();
    }
    function setMode(which) {
        delta = 0;
        mode = which;
    }
    function nudge(step) { delta = Math.max(low, Math.min(high, shift + step)); }
    ColumnLayout {
        width: parent.width
        spacing: desk.compactSheet ? 8 : 13
        RowLayout {
            Layout.fillWidth: true
            Repeater {
                model: desk.modes
                Tool {
                    required property var modelData
                    objectName: "trim-" + modelData[0]
                    Layout.preferredWidth: 1
                    Layout.fillWidth: true
                    text: modelData[1]
                    hint: modelData[2]
                    active: desk.mode === modelData[0]
                    onClicked: desk.setMode(modelData[0])
                }
            }
        }
        SetupNote {
            text: desk.preview.issue || desk.modes.find(item => item[0] === desk.mode)[2]
            color: desk.preview.issue ? Theme.caution : Theme.secondary
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 7
            visible: !!desk.preview.stills?.length
            Repeater {
                model: ["Previous · last", "Selected · first", "Selected · last", "Next · first"]
                ColumnLayout {
                    id: cell
                    required property int index
                    required property string modelData
                    Layout.preferredWidth: 1
                    Layout.fillWidth: true
                    readonly property bool inner: index === 1 || index === 2
                    LabelText {
                        text: cell.modelData
                        color: cell.inner ? Theme.gold : Theme.muted
                        font.pixelSize: 12
                        Layout.fillWidth: true
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: Math.max(70, Math.min(140, width * .625))
                        color: Theme.surround
                        border.width: 1
                        border.color: cell.inner ? Theme.gold : Theme.line
                        radius: 6
                        Picture {
                            objectName: "trimFrame" + cell.index
                            anchors.fill: parent
                            anchors.margins: 2
                            readonly property bool pending: desk.requested !== 0
                            visible: desk.images.length === 4
                            opacity: pending ? 0.42 : 1
                            frame: desk.images[cell.index] ?? Studio.poster
                            radius: 4
                        }
                    }
                }
            }
        }
        RowLayout {
            visible: !desk.preview.issue
            Layout.fillWidth: true
            LabelText {
                Layout.fillWidth: true
                font.family: Theme.mono
                font.pixelSize: 12
                color: Theme.secondary
                text: "Source  " + (desk.preview.first ?? 0) + " – " + (desk.preview.last ?? 0)
            }
            LabelText {
                font.family: Theme.mono
                font.pixelSize: 12
                text: "Timeline  " + (desk.preview.in ?? 0) + " – " + ((desk.preview.out ?? 1) - 1)
            }
        }
        RowLayout {
            Layout.fillWidth: true
            LabelText { text: desk.low; color: Theme.muted; font.family: Theme.mono }
            Slider {
                objectName: "trimByFrames"
                Layout.fillWidth: true
                Accessible.name: "Shift in frames"
                from: desk.low
                to: desk.high
                enabled: desk.low !== desk.high
                stepSize: 1
                snapMode: Slider.SnapAlways
                value: desk.shift
                onMoved: desk.delta = Math.round(value)
            }
            LabelText { text: "+" + desk.high; color: Theme.muted; font.family: Theme.mono }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Repeater {
                model: [[-5, "minusFive"], [-1, "minusOne"], [0, "zeroShift"], [1, "plusOne"], [5, "plusFive"]]
                Tool {
                    required property var modelData
                    objectName: modelData[1]
                    small: true
                    Layout.fillWidth: true
                    text: modelData[0] ? (modelData[0] > 0 ? "+" : "") + modelData[0] : "Reset"
                    hint: modelData[0] ? "Shift by " + modelData[0] + " frames" : "Return to the original cut."
                    enabled: modelData[0] === 0 ? !!desk.shift : modelData[0] < 0 ? desk.shift > desk.low : desk.shift < desk.high
                    onClicked: modelData[0] === 0 ? desk.delta = 0 : desk.nudge(modelData[0])
                }
            }
        }
        SetupNote {
            text: !desk.low && !desk.high ? "No spare frames for this change. Try another mode or trim a source first."
                 : "The pictures show source frames before effects. The film’s duration stays the same."
            visible: !desk.preview.issue
        }
    }
    sheetFooter: RowLayout {
        width: parent.width
        LabelText {
            text: (desk.shift > 0 ? "+" : "") + desk.shift + (Math.abs(desk.shift) === 1 ? " frame" : " frames")
            color: Theme.gold
            font.family: Theme.mono
            font.pixelSize: 15
            Layout.fillWidth: true
        }
        Tool { text: "Cancel"; quiet: true; onClicked: desk.close() }
        Tool {
            objectName: "applyPrecision"
            text: "Apply trim"
            primary: true
            enabled: desk.canApply && !desk.preview.issue && desk.shift !== 0
            onClicked: {
                const frames = desk.shift;
                const original = desk.original;
                desk.close();
                Studio.applyPrecision(original.clip, desk.mode, frames, original.version);
            }
        }
    }
}
