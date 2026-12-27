pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: ring
    property color tint: Theme.gold
    implicitHeight: 26
    implicitWidth: implicitHeight
    Accessible.role: Accessible.Indicator
    Accessible.name: "Generating"
    Repeater {
        model: 10
        Item {
            required property int index
            anchors.fill: parent
            rotation: index * 36
            opacity: (index + 1) / 10
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.max(2, ring.width * 0.105)
                height: ring.height * 0.235
                radius: width / 2
                color: ring.tint
            }
        }
    }
    RotationAnimator on rotation {
        from: 0
        to: 360
        loops: Animation.Infinite
        duration: 870
        running: ring.visible && !Theme.stillInterface
    }
}
