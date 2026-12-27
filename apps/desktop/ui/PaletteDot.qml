import QtQuick
import QtQuick.Controls

// A set of colors, shown as one round button.
Button {
    id: dot
    property string name
    property var colors: []
    property bool active: false
    implicitWidth: 22
    implicitHeight: 30
    padding: 0
    focusPolicy: Qt.TabFocus
    Accessible.name: name + " colors"
    background: Rectangle {
        anchors.centerIn: parent
        width: 20
        height: 20
        radius: 10
        color: "transparent"
        border.width: dot.active || dot.visualFocus ? 2 : 1
        border.color: dot.visualFocus ? Theme.focus : dot.active ? Theme.text : Theme.line
        Rectangle {
            visible: dot.visualFocus
            anchors.fill: parent
            anchors.margins: -3
            radius: 13
            color: "transparent"
            border.color: Theme.focus
        }
        Rectangle {
            anchors.centerIn: parent
            width: 13
            height: 13
            radius: 7
            rotation: 45
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: .49; color: dot.colors[2] ?? "#888888" }
                GradientStop { position: .51; color: dot.colors[3] ?? "#444444" }
            }
        }
    }
    contentItem: Item {}
    Hint { text: dot.name + " colors" }
}
