pragma ComponentBehavior: Bound
import QtQuick

Window {
    id: win
    required property var shell
    required property string panelId
    required property string panelName
    required property bool showing
    property bool macUnifiedTitlebar: false
    property real macTrafficLightWidth: 74
    readonly property alias surface: content
    readonly property var spec: shell.panelSpecs[panelId] || []
    objectName: "floating-" + panelId
    title: panelName + " — " + Studio.title
    transientParent: null
    color: Theme.surround
    palette.window: Theme.tools
    palette.windowText: Theme.text
    palette.base: Theme.raised
    palette.text: Theme.text
    palette.button: Theme.raised
    palette.buttonText: Theme.text
    palette.highlight: Theme.gold
    palette.highlightedText: Theme.ink
    palette.mid: Theme.line
    palette.light: Theme.hover
    palette.dark: Theme.surround
    palette.placeholderText: Theme.muted
    minimumWidth: spec[2] || 302
    minimumHeight: spec[3] || 330
    width: spec[4] || Math.max(minimumWidth, 382)
    height: spec[5] || 630
    function updateWindow() {
        if (!showing) {
            hide();
            return;
        }
        shell.displays.place(win, shell, shell.prefs.placements[panelId] || {});
        show();
        raise();
        requestActivate();
    }
    function rememberBounds() {
        if (!visible || !showing || visibility !== Window.Windowed)
            return;
        let saved = Object.assign({}, shell.prefs.placements);
        saved[panelId] = shell.displays.capture(win);
        shell.prefs.placements = saved;
    }
    onShowingChanged: Qt.callLater(updateWindow)
    Component.onCompleted: if (showing)
    updateWindow()
    onClosing: event => {
        event.accepted = false;
        shell.dockPanel(panelId);
    }
    onActiveFocusItemChanged: {
        if (active)
        shell.panelFocus = activeFocusItem;
    }
    onActiveChanged: {
        if (active)
        shell.panelFocus = activeFocusItem;
        else if (shell.panelFocus === activeFocusItem)
        shell.panelFocus = null;
    }
    Timer {
        id: remember
        interval: 250
        onTriggered: win.rememberBounds()
    }
    onXChanged: remember.restart()
    onYChanged: remember.restart()
    onWidthChanged: remember.restart()
    onHeightChanged: remember.restart()
    Connections {
        target: win.shell
        function onShowFloating(id) {
            if (id === win.panelId && win.showing) {
                win.showNormal();
                win.raise();
                win.requestActivate();
            }
        }
    }
    Connections {
        target: win.shell.displays
        function onDisplaysChanged() {
            if (win.showing)
                win.shell.displays.revalidate(win);
        }
    }
    Item {
        id: dragBar
        visible: win.macUnifiedTitlebar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 28
        MouseArea {
            id: dragArea
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton
            onPressed: win.startSystemMove()
            onDoubleClicked: {
                if (win.visibility === Window.Maximized)
                    win.showNormal();
                else if (win.visibility !== Window.FullScreen)
                    win.showMaximized();
            }
        }
        Rectangle {
            anchors.centerIn: parent
            width: 34
            height: 3
            radius: 2
            color: dragArea.containsMouse ? Theme.muted : Theme.line
            Behavior on color { ColorAnimation { duration: Theme.feedbackMs } }
        }
    }
    Item {
        id: content
        anchors.fill: parent
        anchors.margins: 6
        anchors.topMargin: win.macUnifiedTitlebar ? dragBar.height : 6
    }
}
