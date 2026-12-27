import QtQuick
import QtQuick.Controls

Item {
    id: container
    property alias text: entry.text
    property string placeholder: ""
    property string name: ""
    property alias readOnly: entry.readOnly
    property alias input: entry
    property int textSize: 14
    // For a short request: Return sends it, Shift-Return starts a new line.
    property bool submits: false
    signal edited
    signal submitted
    clip: true
    implicitHeight: 118
    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true
        TextArea {
            id: entry
            rightPadding: mic.visible ? 48 : padding
            Keys.onEscapePressed: event => {
                entry.focus = false;
                event.accepted = false;
            }
            Keys.onPressed: event => {
                const enter = event.key === Qt.Key_Return || event.key === Qt.Key_Enter;
                event.accepted = container.submits && enter && !(event.modifiers & Qt.ShiftModifier);
                if (event.accepted)
                    container.submitted();
            }
            Accessible.name: container.name
            Accessible.description: container.placeholder
            color: Theme.text
            hoverEnabled: true
            font.pixelSize: container.textSize
            placeholderTextColor: Theme.muted
            selectionColor: Theme.gold
            selectedTextColor: Theme.ink
            textFormat: TextEdit.PlainText
            selectByMouse: true
            padding: 14
            wrapMode: Text.Wrap
            onTextChanged: if (activeFocus)
                               container.edited()
            background: Rectangle {
                color: entry.activeFocus ? Theme.surround : Theme.well
                border.width: entry.activeFocus ? 2 : 1
                border.color: entry.activeFocus ? Theme.gold : entry.hovered && !entry.readOnly ? Theme.grip : Theme.line
                radius: 8
                Behavior on border.color { ColorAnimation { duration: Theme.feedbackMs } }
            }
        }
    }
    LabelText {
        objectName: container.objectName + "-placeholder"
        visible: !entry.length && !entry.preeditText
        anchors.fill: parent
        anchors.topMargin: entry.topPadding
        anchors.leftMargin: entry.leftPadding
        anchors.rightMargin: entry.rightPadding
        anchors.bottomMargin: entry.bottomPadding
        text: container.placeholder
        font: entry.font
        wrapMode: Text.Wrap
        verticalAlignment: Text.AlignTop
        color: Theme.muted
        Accessible.ignored: true
    }
    DictateButton {
        id: mic
        field: entry
        subject: container.name
        fieldId: container.objectName
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.margins: 7
    }
}
