import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: adjust
    property string controlName: ""
    property string label
    property real from: 0
    property real to: 1
    property real step: .01
    property real value: 0
    property real neutral: from < 0 && to > 0 ? 0 : from
    property string unit: ""
    property bool compact: false
    property int decimals: step < 1 ? 2 : 0
    signal moved(real position)
    signal released(real position)
    Layout.fillWidth: true
    spacing: 0
    RowLayout {
        Layout.fillWidth: true
        LabelText {
            text: adjust.label
            Layout.fillWidth: true
            font.pixelSize: 12
            color: Theme.secondary
        }
        LabelText {
            text: adjust.value.toFixed(adjust.decimals) + adjust.unit
            font.family: Theme.mono
            font.pixelSize: 11
            color: slider.pressed || slider.visualFocus ? Theme.gold : Theme.text
        }
    }
    Slider {
        id: slider
        objectName: adjust.controlName
        readonly property string hint: (Theme.adjustments[adjust.label] || "Adjust " + adjust.label + ".")
                                       + " Drag or use the arrow keys."
        Accessible.description: hint
        Hint { text: slider.hint; preferBelow: true }
        Layout.fillWidth: true
        Layout.preferredHeight: adjust.compact ? 18 : 24
        from: adjust.from
        to: adjust.to
        stepSize: adjust.step
        value: adjust.value
        Accessible.name: adjust.label
        onMoved: {
            adjust.value = value;
            adjust.moved(value);
            if (!pressed)
                saveKeys.restart();
        }
        onPressedChanged: if (!pressed) {
                              saveKeys.stop();
                              adjust.released(value);
                          }
        Timer {
            id: saveKeys
            interval: 180
            onTriggered: adjust.released(slider.value)
        }
        background: Rectangle {
            x: slider.leftPadding
            y: slider.height / 2 - 1.5
            width: slider.availableWidth
            height: 3
            radius: 2
            color: Theme.grip
            readonly property real rest: slider.to !== slider.from ?
                                             (adjust.neutral - slider.from) / (slider.to - slider.from) : 0
            readonly property real home: slider.mirrored ? 1 - rest : rest
            Rectangle {
                x: parent.width * Math.min(parent.home, slider.visualPosition)
                height: 3
                width: parent.width * Math.abs(slider.visualPosition - parent.home)
                radius: 2
                color: Theme.gold
            }
            Rectangle {
                visible: parent.rest > 0 && parent.rest < 1
                x: Math.round(parent.home * parent.width)
                anchors.verticalCenter: parent.verticalCenter
                width: 1
                height: 9
                color: Theme.secondary
            }
        }
        handle: Rectangle {
            x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
            y: (slider.height - height) / 2
            width: 12
            height: 12
            radius: 6
            color: slider.pressed || slider.hovered ? Theme.gold : Theme.text
            border.width: slider.visualFocus ? 2 : 1
            border.color: slider.visualFocus ? Theme.gold : Theme.surround
        }
    }
}
