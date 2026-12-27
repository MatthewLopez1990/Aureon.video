pragma ComponentBehavior: Bound
import QtQuick

// Holds the place of a graphic while it is being designed.
Rectangle {
    id: mark
    required property var timing
    readonly property var work: Graphics.designing
    readonly property bool making: !!work.phase
    property double now: Date.now()
    readonly property int elapsed: making ? Math.max(0, Math.round((now - work.started) / 1000)) : 0
    readonly property string clock: Math.floor(elapsed / 60) + ":" + String(elapsed % 60).padStart(2, "0")

    objectName: "graphicWork"
    visible: making
    x: timing.inset + (work.from ?? 0) * timing.unit
    y: timing.graphicY(work.track ?? 0)
    z: 4
    width: Math.max(30, ((work.to ?? 0) - (work.from ?? 0)) * timing.unit)
    height: timing.graphicHeight - 3
    radius: 5
    color: Qt.alpha(Qt.tint(Theme.surround, Qt.alpha(Theme.violet, .12)), .88)
    border.width: 1
    border.color: Theme.violet
    clip: true
    Accessible.role: Accessible.Indicator
    Accessible.name: making ? work.phase + ", " + clock : ""
    Timer {
        interval: 1000
        repeat: true
        running: mark.visible
        triggeredOnStart: true
        onTriggered: mark.now = Date.now()
    }
    Rectangle {
        id: sheen
        visible: !Theme.stillInterface
        width: Math.max(50, Math.min(240, mark.width * .5))
        height: parent.height
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0; color: Qt.alpha(Theme.violet, 0) }
            GradientStop { position: .5; color: Qt.alpha(Theme.violet, .3) }
            GradientStop { position: 1; color: Qt.alpha(Theme.violet, 0) }
        }
        NumberAnimation on x {
            running: mark.visible && !Theme.stillInterface
            loops: Animation.Infinite
            from: -sheen.width
            to: mark.width
            duration: 1500
        }
    }
    Row {
        id: line
        x: Math.max(8, mark.timing.scroll - mark.x + 8)
        anchors.verticalCenter: parent.verticalCenter
        spacing: 7
        ActivityRing {
            implicitHeight: 13
            tint: Theme.violet
            anchors.verticalCenter: parent.verticalCenter
        }
        LabelText {
            visible: mark.width > 90
            width: Math.min(implicitWidth, mark.width - 60)
            text: (mark.work.phase ?? "") + "  ·  " + mark.clock
            font.pixelSize: 11
            font.weight: Font.DemiBold
        }
    }
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onClicked: mark.timing.shell.go("Graphics")
    }
    Hint { text: "AI is designing \"" + (mark.work.request ?? "") + "\". You can keep editing." }
}
