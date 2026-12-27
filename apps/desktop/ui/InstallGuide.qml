pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: guide
    required property url disk
    title: "Install Aureon.video"
    visible: true
    width: 680
    height: 478
    minimumWidth: 520
    minimumHeight: 386
    maximumWidth: 680
    maximumHeight: 478
    color: "#101116"
    topPadding: 0
    leftPadding: 0
    rightPadding: 0
    bottomPadding: 0
    property bool finderFailed: false
    AnimatedImage {
        id: animation
        objectName: "installAnimation"
        source: "qrc:/install/install.gif"
        anchors.fill: parent
        fillMode: Image.PreserveAspectFit
        cache: false
        playing: visible
        visible: !guide.finderFailed && status !== AnimatedImage.Error
        Accessible.name: directions.text
        Accessible.role: Accessible.Graphic
    }
    LabelText {
        id: directions
        anchors.centerIn: parent
        width: parent.width - 90
        visible: !animation.visible
        text: "In Finder, select the Aureon.video disk. Drag the app to Applications. After the copy finishes, eject the disk and open Aureon.video from Applications."
        font.pixelSize: 19
        wrapMode: Text.WordWrap
    }
    footer: Rectangle {
        color: Theme.tools
        height: 68
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            spacing: 10
            Tool {
                visible: animation.visible
                text: animation.paused ? "Play animation" : "Pause animation"
                glyph: animation.paused ? "play" : "pause"
                quiet: true
                onClicked: animation.paused = !animation.paused
            }
            Item {
                Layout.fillWidth: true
            }
            Tool {
                text: "Quit"
                onClicked: guide.close()
            }
            Tool {
                id: show
                objectName: "showDisk"
                glyph: "folder"
                text: "Show disk in Finder"
                primary: true
                focus: true
                onClicked: {
                    if (Qt.openUrlExternally(guide.disk))
                        guide.close();
                    else
                        guide.finderFailed = true;
                }
                Keys.onReturnPressed: click()
            }
        }
    }
}
