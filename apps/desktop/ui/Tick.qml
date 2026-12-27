import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// A check box whose words wrap, so a narrow panel never grows past its edge.
CheckBox {
    id: tick
    Layout.fillWidth: true
    Layout.minimumWidth: 60
    hoverEnabled: true
    indicator: Rectangle {
        x: tick.leftPadding
        y: Math.round((tick.height - height) / 2)
        implicitWidth: 18
        implicitHeight: 18
        radius: 5
        opacity: tick.enabled ? 1 : .55
        color: tick.checked ? (tick.hovered ? Theme.goldHover : Theme.gold)
                            : (tick.hovered ? Theme.hover : Theme.well)
        border.color: tick.visualFocus ? Theme.focus : tick.checked ? Theme.goldHover : tick.hovered ? Theme.text : Theme.muted
        border.width: tick.visualFocus ? 2 : 1
        Behavior on color { ColorAnimation { duration: Theme.feedbackMs } }
        Glyph {
            anchors.centerIn: parent
            name: "check"
            size: 16
            ink: Theme.ink
            visible: tick.checked
        }
    }
    contentItem: LabelText {
        leftPadding: tick.indicator.width + tick.spacing
        text: tick.text
        font: tick.font
        opacity: tick.enabled ? 1 : .5
        wrapMode: Text.Wrap
        verticalAlignment: Text.AlignVCenter
    }
}
