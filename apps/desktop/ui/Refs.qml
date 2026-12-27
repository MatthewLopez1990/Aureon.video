pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ListView {
    id: row
    orientation: ListView.Horizontal
    Layout.fillWidth: true
    implicitHeight: count > 0 ? 44 : 0
    spacing: 6
    clip: true
    visible: count > 0
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.horizontal: ScrollBar {}
    delegate: Rectangle {
        id: ref
        required property var modelData
        required property int index
        readonly property real shape: picture.status === Image.Ready && picture.implicitHeight > 0 ? picture.implicitWidth / picture.implicitHeight : 1
        height: 42
        width: picture.width + words.implicitWidth + 22
        color: Theme.raised
        // The whole picture, edge to edge, because this is exactly what the model receives.
        Image {
            id: picture
            width: Math.round(height * Math.max(.5, Math.min(2.4, ref.shape)))
            height: parent.height
            fillMode: Image.PreserveAspectFit
            source: ref.modelData.image || ""
            sourceSize.height: 132
            asynchronous: true
            Glyph {
                anchors.centerIn: parent
                visible: picture.status !== Image.Ready
                name: "image"
                ink: Theme.muted
            }
        }
        Column {
            id: words
            anchors.left: picture.right
            anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            Row {
                spacing: 6
                LabelText {
                    anchors.baseline: mention.baseline
                    text: "#" + (ref.modelData.index || (ref.index + 1))
                    color: Theme.gold
                    font.family: Theme.mono
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
                LabelText {
                    id: mention
                    text: (ref.modelData.kind ? ref.modelData.kind + " · " : "") + "@" + (ref.modelData.alias || "")
                    font.pixelSize: 12
                }
            }
            LabelText {
                text: (ref.modelData.view || "") + "  ·  v" + (ref.modelData.version || 1)
                font.pixelSize: 11
                color: Theme.secondary
            }
        }
        Accessible.name: "#" + (ref.modelData.index || (ref.index + 1)) + " "
                         + (ref.modelData.kind ? ref.modelData.kind + " " : "")
                         + (ref.modelData.name || "") + " " + (ref.modelData.view || "")
                         + " version " + (ref.modelData.version || 1)
    }
}
