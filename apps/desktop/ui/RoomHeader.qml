import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: titleBlock
    property string title
    property string caption
    Layout.fillWidth: true
    spacing: 5
    LabelText {
        text: titleBlock.title
        Layout.fillWidth: true
        font.pixelSize: 25
        font.family: Theme.titleFace
    }
    LabelText {
        text: titleBlock.caption
        visible: !!text
        Layout.fillWidth: true
        color: Theme.secondary
        wrapMode: Text.WordWrap
        maximumLineCount: 2
    }
}
