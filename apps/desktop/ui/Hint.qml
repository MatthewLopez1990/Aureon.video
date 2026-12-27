pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Templates as T

// A passive handler so hovering a slider, label or drag surface never steals
// its click, drag, wheel gestures or keyboard focus.
HoverHandler {
    id: hint
    required property string text
    property bool preferBelow: false
    property bool beside: parent instanceof T.MenuItem
    blocking: false
    readonly property Timer delay: Timer {
        interval: Theme.tipDelay
        running: hint.hovered && hint.enabled
        onTriggered: {
            if (hint.hovered && hint.parent?.visible && hint.text)
                Theme.showTip(hint.parent, hint.text, hint.preferBelow, hint.beside);
        }
    }
    onHoveredChanged: if (!hovered) Theme.hideTip(parent)
    onEnabledChanged: if (!enabled) Theme.hideTip(parent)
}
