import QtQuick
import QtQuick.Controls

ComboBox {
    id: choice
    readonly property string hint: (Accessible.name || "Choose an option") + (displayText ? "  ·  " + displayText : "")
    hoverEnabled: true
    readonly property bool tipReady: hovered && !pressed && !popup.visible && visible && !!hint
    onTipReadyChanged: {
        if (tipReady) {
            tipTimer.restart();
        } else {
            tipTimer.stop();
            Theme.hideTip(choice);
        }
    }
    Timer {
        id: tipTimer
        interval: Theme.tipDelay
        onTriggered: {
            if (choice.tipReady)
                Theme.showTip(choice, choice.hint, true, false);
        }
    }
    implicitHeight: 36
    implicitWidth: 210
    font.pixelSize: 13
    focusPolicy: Qt.StrongFocus
    palette.buttonText: Theme.text
    palette.text: Theme.text
    palette.button: Theme.raised
    palette.window: Theme.tools
    palette.highlightedText: Theme.ink
    palette.highlight: Theme.gold
    // An open list keeps the keyboard. Choosing with the mouse then gives editing keys back.
    Connections {
        target: choice.popup
        function onVisibleChanged() {
            if (choice.popup.visible)
                Theme.openMenu = choice;
            else if (Theme.openMenu === choice) {
                Theme.openMenu = null;
                if (!choice.visualFocus)
                    choice.focus = false;
            }
        }
    }
    contentItem: LabelText {
        text: choice.displayText
        leftPadding: 8
        rightPadding: 24
        color: choice.enabled ? Theme.text : Theme.secondary
    }
    indicator: Glyph {
        x: choice.width - width - 11
        y: (choice.height - height) / 2
        size: 15
        name: "down"
        ink: choice.popup.visible || choice.visualFocus ? Theme.gold : Theme.secondary
        visible: choice.enabled
    }
    background: Rectangle {
        radius: 7
        color: choice.popup.visible ? Theme.selected : choice.hovered && choice.enabled ? Theme.hover : Theme.raised
        border.color: choice.visualFocus || choice.popup.visible ? Theme.gold : choice.hovered ? Theme.grip : Theme.line
        border.width: choice.visualFocus ? 2 : 1
        Behavior on color { ColorAnimation { duration: Theme.feedbackMs } }
        Behavior on border.color { ColorAnimation { duration: Theme.feedbackMs } }
    }
}
