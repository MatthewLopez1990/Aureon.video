pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// The layout slot stays put. The live controls move together, including their
// scroll positions, in-progress edits and current focus.
Item {
    id: slot
    required property var shell
    required property string panelId
    property Item dockTarget: slot
    property bool ownHeader: false
    property bool windowEnabled: true
    readonly property bool detached: shell.floatingPanels.includes(panelId)
    readonly property bool windowWanted: detached && windowEnabled
    readonly property string title: shell.panelName(panelId)
    default property alias contents: body.data
    visible: !detached && !shell.isHidden(panelId)
    Loader {
        id: separateLoader
        active: false
        sourceComponent: PanelWindow {
            shell: slot.shell
            panelId: slot.panelId
            panelName: slot.title
            showing: slot.windowWanted
        }
    }
    onWindowWantedChanged: if (windowWanted && !separateLoader.active) separateLoader.active = true
    Component.onCompleted: if (windowWanted) separateLoader.active = true
    Rectangle {
        id: surface
        parent: (slot.detached && separateLoader.item) ? (separateLoader.item as PanelWindow).surface : slot.dockTarget
        objectName: "surface-" + slot.panelId
        anchors.fill: parent
        clip: true
        radius: 10
        color: slot.ownHeader ? "transparent" : Theme.tools
        border.width: slot.ownHeader ? 0 : 1
        border.color: Theme.panelBorder
        Rectangle {
            visible: !slot.ownHeader
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.margins: 1
            y: 1
            height: bar.height
            radius: 9
            gradient: Gradient {
                GradientStop { position: 0; color: "#09ffffff" }
                GradientStop { position: 1; color: "#00ffffff" }
            }
        }
        RowLayout {
            id: bar
            visible: !slot.ownHeader
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 13
            anchors.rightMargin: 6
            height: visible ? 42 : 0
            spacing: 5
            Glyph {
                visible: bar.width > 398 && !!name
                name: ({viewer: "video", script: "pencil", planner: "guide", assets: "layers",
                        views: "image", shots: "film", direction: "spark", takes: "video",
                        sound: "audio", cues: "volume", scopes: "color"})[slot.panelId] || ""
                ink: name === "spark" ? Theme.violet : name === "audio" ? Theme.teal : Theme.secondary
                size: 16
                Layout.rightMargin: 3
            }
            LabelText {
                text: slot.title
                Hint { text: Theme.panelHints[slot.panelId] || slot.title }
                font.pixelSize: 14
                font.weight: Font.DemiBold
                font.letterSpacing: -.18
                Layout.minimumWidth: 0
            }
            Rectangle {
                visible: monitorFormat.visible
                Layout.leftMargin: 7
                Layout.rightMargin: 7
                implicitWidth: 1
                implicitHeight: 13
                color: Theme.line
            }
            LabelText {
                id: monitorFormat
                objectName: "monitorFormat"
                visible: slot.panelId === "viewer" && bar.width > 420 && Studio.ready
                text: visible ? Studio.format : ""
                color: Theme.muted
                font.family: Theme.mono
                font.pixelSize: 11
            }
            Item { Layout.fillWidth: true }
            Tool {
                visible: slot.detached && slot.panelId !== "viewer" && slot.shell.editRoom
                small: true
                quiet: true
                glyph: Studio.player.playing ? "pause" : "play"
                hint: Studio.player.playing ? "Pause" : "Play"
                enabled: Studio.ready
                onClicked: Studio.player.toggle()
            }
            PanelGrip {
                shell: slot.shell
                panelId: slot.panelId
            }
            Tool {
                objectName: "close-" + slot.panelId
                visible: !slot.detached
                small: true
                quiet: true
                implicitWidth: 24
                implicitHeight: 24
                iconSize: 13
                glyph: "close"
                hint: "Close " + slot.title
                Accessible.name: "Close " + slot.title
                onClicked: slot.shell.togglePanel(slot.panelId)
            }
        }
        Item {
            id: body
            anchors.top: bar.bottom
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
        }
        // The lit screen in a dark room.
        Rectangle {
            visible: slot.panelId === "viewer" && !slot.ownHeader
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            height: 1
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Qt.alpha(Theme.gold, 0) }
                GradientStop { position: .5; color: Qt.alpha(Theme.gold, .5) }
                GradientStop { position: 1; color: Qt.alpha(Theme.gold, 0) }
            }
        }
    }
}
