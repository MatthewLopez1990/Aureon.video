pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Button {
    id: option
    required property string detail
    property string mark: text.slice(0, 1)
    property string status: ""
    property string hint: [text, detail, status].filter(s => !!s).join(". ")
    Hint { text: option.hint }
    Layout.fillWidth: true
    Layout.preferredWidth: 1
    implicitHeight: 66
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.name: [text, detail, status].filter(s => !!s).join(". ")
    background: Rectangle {
        color: option.down ? Theme.soft : option.hovered ? Theme.hover : Theme.raised
        border.color: option.visualFocus ? Theme.focus : option.hovered ? Theme.grip : Theme.line
        border.width: option.visualFocus ? 2 : 1
        radius: 9
        Behavior on color { ColorAnimation { duration: Theme.feedbackMs } }
    }
    contentItem: RowLayout {
        spacing: 12
        Rectangle {
            Layout.leftMargin: 9
            implicitWidth: 34
            implicitHeight: 34
            radius: 9
            color: Qt.tint(Theme.tools, Qt.alpha(option.status ? Theme.teal : Theme.gold, .12))
            border.color: Qt.alpha(option.status ? Theme.teal : Theme.gold, .17)
            LabelText {
                anchors.centerIn: parent
                text: option.mark
                font.pixelSize: option.mark.length === 3 ? 12 : option.mark.length === 2 ? 14 : 17
                font.weight: Font.DemiBold
                color: option.status ? Theme.teal : Theme.gold
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            LabelText {
                Layout.fillWidth: true
                text: option.text
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            LabelText {
                Layout.fillWidth: true
                text: option.detail
                font.pixelSize: option.status ? 12 : 13
                color: Theme.secondary
            }
        }
        LabelText {
            visible: !!text
            text: option.status
            color: Theme.teal
            font.pixelSize: 12
        }
        Glyph {
            name: "forward"
            size: 16
            Layout.rightMargin: 8
        }
    }
}
