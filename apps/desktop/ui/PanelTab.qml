import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Stands where a closed panel was, so the way back is always in sight.
Button {
    id: tab
    required property var shell
    required property string panelId
    readonly property string title: shell.panelName(panelId)
    objectName: "open-" + panelId
    visible: shell.isHidden(panelId) && !shell.floatingPanels.includes(panelId)
    Layout.preferredWidth: 38
    Layout.fillHeight: true
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    Accessible.name: "Open " + title
    Hint { text: "Open " + tab.title + " again." }
    onClicked: shell.revealPanel(panelId)
    background: Rectangle {
        radius: 10
        color: tab.hovered ? Theme.hover : Theme.tools
        border.width: tab.visualFocus ? 2 : 1
        border.color: tab.visualFocus ? Theme.focus : tab.hovered ? Theme.gold : Theme.panelBorder
    }
    contentItem: Item {
        Glyph {
            id: mark
            anchors.horizontalCenter: parent.horizontalCenter
            y: 8
            name: "layout"
            size: 16
            ink: Theme.gold
        }
        LabelText {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: mark.bottom
            anchors.topMargin: 12 + width / 2 - height / 2
            rotation: 90
            text: tab.title
            font.weight: Font.DemiBold
            font.pixelSize: 13
        }
    }
}
