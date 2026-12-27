import QtQuick

// A small picture of a shot or take. It shows a mark until the picture has loaded.
Rectangle {
    id: still
    property alias source: picture.source
    property alias fillMode: picture.fillMode
    color: Theme.soft
    radius: 4
    Glyph {
        anchors.centerIn: parent
        visible: picture.status !== Image.Ready
        name: "film"
        ink: Theme.muted
        size: 18
    }
    Image {
        id: picture
        anchors.fill: parent
        fillMode: Image.PreserveAspectCrop
        clip: true
        sourceSize.width: 224
        asynchronous: true
    }
}
