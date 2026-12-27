import QtQuick
import QtQuick.Controls

TextField {
    id: input
    property bool numeric: false
    property bool dictatable: !numeric && echoMode === TextInput.Normal && !(inputMethodHints & (Qt.ImhHiddenText | Qt.ImhSensitiveData))
    rightPadding: microphone.visible ? 40 : padding
    DictateButton {
        id: microphone
        field: input
        fieldId: input.objectName
        subject: input.Accessible.name || input.placeholderText
        permitted: input.dictatable
        anchors.right: parent.right
        anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
    }
    // Leaving a field with Esc returns the editing keys. A surrounding sheet still closes.
    Keys.onEscapePressed: event => {
        input.focus = false;
        event.accepted = false;
    }
    // A hidden field must not hold on to the keyboard, or the editing keys stay off.
    onVisibleChanged: if (!visible && activeFocus)
                          focus = false
    color: Theme.text
    hoverEnabled: true
    placeholderTextColor: Theme.muted
    selectByMouse: true
    selectionColor: Theme.gold
    selectedTextColor: Theme.ink
    font.pixelSize: 14
    FontMetrics {
        id: systemFont
    }
    font.family: numeric ? Theme.mono : systemFont.font.family
    padding: 11
    // Compact fields still need the complete ascent and descent of their font.
    topPadding: Math.max(0, Math.min(padding, Math.floor((height - font.pixelSize * 1.4) / 2)))
    bottomPadding: topPadding
    verticalAlignment: TextInput.AlignVCenter
    implicitHeight: 40
    background: Rectangle {
        color: input.activeFocus ? Theme.surround : Theme.well
        radius: 7
        border.color: input.activeFocus ? Theme.gold : input.hovered && input.enabled ? Theme.grip : Theme.line
        border.width: input.activeFocus ? 2 : 1
        Behavior on border.color { ColorAnimation { duration: Theme.feedbackMs } }
    }
}
