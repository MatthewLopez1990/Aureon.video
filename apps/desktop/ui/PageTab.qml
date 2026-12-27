pragma ComponentBehavior: Bound
import QtQuick

Tool {
    Accessible.checkable: true
    Accessible.checked: active
    id: pageTab
    small: true
    tint: active ? Theme.text : hovered ? Theme.gold : Theme.secondary
    background: Rectangle {
        radius: 6
        color: pageTab.hovered && !pageTab.active ? Theme.soft : "transparent"
        border.width: pageTab.visualFocus ? 2 : 0
        border.color: Theme.focus
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: pageTab.active ? 2 : 1
            color: pageTab.active ? Theme.gold : Theme.line
        }
    }
}
