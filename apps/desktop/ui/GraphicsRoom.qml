pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// Animated graphics for the track above the clips: made by AI, from templates, or by hand.
RowLayout {
    id: room
    required property var shell
    readonly property bool chosen: !!Graphics.selectedId
    spacing: 4
    Viewer {
        Layout.fillWidth: true
        Layout.fillHeight: true
        shell: room.shell
    }
    ResizeBar {
        id: toolsBar
        shell: room.shell
        key: "graphics.tools"
        what: "the picture and the graphics tools"
        after: true
        standard: Math.min(470, Math.max(330, room.width * .36))
        least: 300
        most: room.width - 330
    }
    Rectangle {
        objectName: "graphicsPanel"
        Layout.preferredWidth: toolsBar.size
        Layout.fillHeight: true
        color: Theme.tools
        radius: 10
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 10
            RowLayout {
                spacing: 4
                Rectangle {
                    implicitWidth: modes.implicitWidth + 4
                    implicitHeight: modes.implicitHeight + 4
                    radius: 8
                    color: Theme.surround
                    border.color: Theme.line
                    RowLayout {
                        id: modes
                        anchors.centerIn: parent
                        spacing: 2
                        Tool {
                            objectName: "newGraphic"
                            small: true
                            quiet: true
                            implicitHeight: 26
                            rounding: 6
                            glyph: "plus"
                            text: "New"
                            hint: "Describe a new graphic or choose a template."
                            active: !room.chosen
                            onClicked: Graphics.select("")
                        }
                        Tool {
                            objectName: "editGraphic"
                            small: true
                            quiet: true
                            implicitHeight: 26
                            rounding: 6
                            text: "Selected"
                            hint: room.chosen ? "Change the selected graphic." : "Click a graphic on its track to change it."
                            active: room.chosen
                            enabled: room.chosen
                        }
                    }
                }
                Item { Layout.fillWidth: true }
                Tool {
                    small: true
                    quiet: true
                    glyph: "fit"
                    active: room.shell.safeAreas
                    hint: "Title-safe guides"
                    onClicked: room.shell.safeAreas = !room.shell.safeAreas
                }
            }
            GraphicMaker {
                visible: !room.chosen
                shell: room.shell
                Layout.fillWidth: true
                Layout.fillHeight: true
            }
            GraphicEditor {
                visible: room.chosen
                shell: room.shell
                Layout.fillWidth: true
                Layout.fillHeight: true
            }
        }
    }
}
