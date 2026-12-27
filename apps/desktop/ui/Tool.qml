pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

Button {
    id: control
    property string glyph: ""
    property string hint: Theme.actionHints[text] || text
    property bool tipBelow: false
    property bool primary: false
    property bool quiet: false
    property bool small: false
    property bool active: false
    property int iconSize: 18
    property color accentTone: glyph === "spark" ? Theme.violet : Theme.gold
    property color tint: primary ? Theme.ink : active || glyph === "spark" ? accentTone :
                         hovered || !quiet ? Theme.text : Theme.secondary
    property int rounding: 7
    readonly property bool iconOnly: text.length === 0
    Accessible.name: iconOnly ? Theme.keys(hint) : text
    Accessible.description: iconOnly ? "" : Theme.keys(hint)
    focusPolicy: Qt.TabFocus
    hoverEnabled: true
    padding: small ? 8 : 13
    implicitHeight: small ? 30 : 36
    implicitWidth: iconOnly ? implicitHeight : contentItem.implicitWidth + 2 * padding
    opacity: enabled ? 1 : Theme.strongContrast ? .64 : .44
    font.pixelSize: small ? 12 : 13
    font.weight: primary ? Font.DemiBold : Font.Medium
    background: Rectangle {
        id: plate
        readonly property bool solid: control.primary || !control.quiet || control.active
        readonly property color accent: control.accentTone
        radius: control.rounding
        color: control.primary ? control.down ? Qt.darker(accent, 1.13)
                                 : control.hovered ? Qt.tint(accent, "#2bffffff") : accent
               : control.active ? Qt.tint(Theme.tools, Qt.alpha(accent, control.hovered ? .20 : .12))
               : control.down ? Theme.line : control.hovered ? Theme.hover
               : control.quiet ? "transparent" : Theme.raised
        gradient: Gradient {
            GradientStop {
                position: 0
                color: !plate.solid || control.down ? plate.color :
                       Qt.tint(plate.color, control.primary ? "#32ffffff" : "#09ffffff")
            }
            GradientStop { position: 1; color: plate.color }
        }
        border.width: control.visualFocus ? 2 : solid ? 1 : 0
        border.color: control.visualFocus ? (control.primary ? Theme.ink : Theme.focus)
                      : control.primary ? Qt.tint(accent, "#61ffffff")
                      : control.active ? Qt.alpha(accent, Theme.strongContrast ? .84 : .41)
                      : control.hovered ? Theme.grip : Theme.line
        Behavior on color { ColorAnimation { duration: Theme.feedbackMs } }
        Behavior on border.color { ColorAnimation { duration: Theme.feedbackMs } }
        Rectangle {
            visible: control.visualFocus && control.primary
            anchors.fill: parent
            anchors.margins: -1
            radius: parent.radius + 1
            color: "transparent"
            border.color: Theme.focus
        }
    }
    contentItem: Item {
        implicitWidth: content.implicitWidth
        implicitHeight: content.implicitHeight
        Row {
            id: content
            anchors.centerIn: parent
            spacing: control.small ? 5 : 8
            Loader {
                active: control.glyph !== ""
                visible: active
                anchors.verticalCenter: parent.verticalCenter
                sourceComponent: Glyph {
                    name: control.glyph
                    size: control.iconSize
                    ink: control.tint
                }
            }
            LabelText {
                visible: !control.iconOnly
                text: control.text
                font: control.font
                color: control.tint
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
    readonly property bool tipReady: hovered && !!hint && !down && visible
    onTipReadyChanged: {
        if (tipReady) {
            tipTimer.restart();
        } else {
            tipTimer.stop();
            Theme.hideTip(control);
        }
    }
    Timer {
        id: tipTimer
        interval: Theme.tipDelay
        onTriggered: {
            if (control.tipReady)
                Theme.showTip(control, control.hint, control.tipBelow, false);
        }
    }
}
