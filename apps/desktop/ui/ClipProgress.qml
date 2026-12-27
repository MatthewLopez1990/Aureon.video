pragma ComponentBehavior: Bound
import QtQuick

// Lies over a clip while a new version of it is made, and says when that version is ready.
Item {
    id: mark
    required property var timing
    required property var modelData
    readonly property var work: modelData
    readonly property bool making: work.stage === "making" || work.stage === "waiting"
    readonly property bool ready: work.stage === "ready"
    readonly property color ink: ready ? Theme.gold : making ? Theme.teal : "#F0A08C"
    property double now: Date.now()
    readonly property int elapsed: Math.max(0, Math.round((now - work.started) / 1000))
    readonly property string clock: Math.floor(elapsed / 60) + ":" + String(elapsed % 60).padStart(2, "0")
    // Keep the label on screen while a long clip is scrolled.
    readonly property real seenFrom: Math.max(0, timing.scroll - x)
    readonly property real seenTo: Math.min(width, timing.scroll + timing.viewWidth - x)
    readonly property real room: Math.max(0, seenTo - seenFrom)

    objectName: "clipWork-" + work.stage
    visible: timing.dragId !== work.clipId
    x: timing.inset + work.at * timing.unit
    y: timing.yFor(work.audio, work.lane)
    width: Math.max(3, (work.end - work.at) * timing.unit)
    height: timing.heightFor(work.audio, work.lane)
    Accessible.role: Accessible.Indicator
    Accessible.name: work.text + (making ? ", " + clock : "")

    Timer {
        interval: 1000
        repeat: true
        running: mark.making && mark.visible
        triggeredOnStart: true
        onTriggered: mark.now = Date.now()
    }
    // Only the part that changes is covered. The rest of the clip stays easy to see.
    Item {
        id: part
        x: (mark.work.from - mark.work.at) * mark.timing.unit
        width: Math.max(3, (mark.work.to - mark.work.from) * mark.timing.unit)
        height: parent.height
        clip: true
        Rectangle {
            anchors.fill: parent
            radius: 5
            color: mark.making ? "#B80C1416" : "transparent"
            border.width: 2
            border.color: mark.ink
        }
        // A sheen runs across the clip for as long as the model works.
        Rectangle {
            id: sheen
            visible: mark.work.stage === "making" && !Theme.stillInterface
            width: Math.max(60, Math.min(260, part.width * .5))
            height: parent.height
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "#009EDACC" }
                GradientStop { position: .5; color: "#4D9EDACC" }
                GradientStop { position: 1; color: "#009EDACC" }
            }
            NumberAnimation on x {
                running: sheen.visible && mark.visible
                loops: Animation.Infinite
                from: -sheen.width
                to: part.width
                duration: 1700
            }
        }
        // The provider reports no percentage, so the bar shows activity and the label shows time.
        Rectangle {
            objectName: "clipWorkBar"
            visible: mark.making
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 2
            x: 2
            width: parent.width - 4
            height: 4
            radius: 2
            color: "#3A4A4C"
            clip: true
            Rectangle {
                id: runner
                visible: mark.work.stage === "making"
                width: Math.max(18, parent.width * .32)
                height: parent.height
                radius: 2
                color: Theme.teal
                SequentialAnimation on x {
                    running: runner.visible && mark.visible && !Theme.stillInterface
                    loops: Animation.Infinite
                    NumberAnimation { from: -runner.width; to: runner.parent.width; duration: 1350; easing.type: Easing.InOutSine }
                }
            }
        }
    }
    Rectangle {
        id: pill
        readonly property bool wordy: mark.room > words.implicitWidth + 62
        visible: mark.room > 30 && mark.height > 22
        x: mark.seenFrom + Math.max(0, (mark.room - width) / 2)
        anchors.verticalCenter: parent.verticalCenter
        width: line.implicitWidth + 18
        height: Math.min(28, mark.height - 6)
        radius: height / 2
        color: mark.ready ? (press.containsMouse ? Theme.goldHover : Theme.gold) : "#F0121A1C"
        border.width: mark.ready ? 0 : 1
        border.color: mark.ink
        Row {
            id: line
            anchors.centerIn: parent
            spacing: 7
            ActivityRing {
                visible: mark.making
                implicitHeight: 15
                tint: Theme.teal
                anchors.verticalCenter: parent.verticalCenter
            }
            Glyph {
                visible: !mark.making
                name: mark.ready ? "spark" : "alert"
                size: 15
                ink: mark.ready ? Theme.ink : mark.ink
                anchors.verticalCenter: parent.verticalCenter
            }
            LabelText {
                id: words
                objectName: "clipWorkText"
                visible: pill.wordy
                anchors.verticalCenter: parent.verticalCenter
                text: mark.ready ? mark.work.text + "  ·  Review"
                      : mark.making ? mark.work.text + "  ·  " + mark.clock
                      : mark.work.text + "  ·  Details"
                color: mark.ready ? Theme.ink : Theme.text
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
        }
        MouseArea {
            id: press
            objectName: "openClipWork"
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                if (mark.ready)
                    mark.timing.shell.dialogs.reviewShot(mark.work.takeId);
                else
                    Film.showGenerationJob(mark.work.jobId);
            }
        }
        Hint {
            text: mark.ready ? "Compare the new version with your shot, then use it or keep the original."
                  : mark.making ? mark.work.model + " is working on this shot. You can keep editing. Click to see the job."
                  : (mark.work.issue || "Open Jobs to see what happened.")
        }
    }
    Rectangle {
        visible: !mark.making && pill.visible && mark.room > pill.width + 34
        x: pill.x + pill.width + 5
        anchors.verticalCenter: parent.verticalCenter
        width: 22
        height: 22
        radius: 11
        color: "#F0121A1C"
        border.width: 1
        border.color: Theme.line
        Glyph {
            anchors.centerIn: parent
            name: "close"
            size: 11
            ink: Theme.secondary
        }
        MouseArea {
            objectName: "dismissClipWork"
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            Accessible.name: "Put this away"
            onClicked: Film.dismissWork(mark.work.jobId)
        }
        Hint { text: mark.ready ? "Put this away. The version stays in Fix shot." : "Put this away." }
    }
}
