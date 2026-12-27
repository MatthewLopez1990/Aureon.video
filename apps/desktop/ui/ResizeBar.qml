import QtQuick
import QtQuick.Layouts

// The divider between two panels. Drag it, or focus it and use the arrow keys, to give one of them more
// room. Double-click for the usual size. Each divider remembers its place on this device.
Item {
    id: bar
    required property var shell
    required property string key
    required property real standard // The size until someone changes it.
    property real least: 180
    property real most: Infinity
    property bool stacked: false // The panels are above each other, not side by side.
    property bool after: false // The bar changes the panel to its right, or below it.
    property string what: "the panels beside it"
    property real held: 0
    // A small window shows less than the saved size without forgetting it.
    readonly property real size: Math.round(Math.max(least, Math.min(Math.max(least, most), held || shell.prefs.panelSizes[key] || standard)))
    readonly property bool lit: grab.containsMouse || grab.pressed || activeFocus
    objectName: "resize-" + key
    implicitWidth: stacked ? 40 : 2
    implicitHeight: stacked ? 2 : 40
    Layout.fillWidth: stacked
    Layout.fillHeight: !stacked
    z: 5
    activeFocusOnTab: true
    Accessible.role: Accessible.Grip
    Accessible.focusable: true
    Accessible.name: "Resize " + what
    function keep(value) {
        const next = Object.assign({}, shell.prefs.panelSizes);
        if (value > 0)
            next[key] = Math.round(Math.max(least, Math.min(Math.max(least, most), value)));
        else
            delete next[key];
        shell.prefs.panelSizes = next;
    }
    function step(amount) {
        keep(size + (after ? -amount : amount));
    }
    Keys.onLeftPressed: event => stacked ? event.accepted = false : step(-16)
    Keys.onRightPressed: event => stacked ? event.accepted = false : step(16)
    Keys.onUpPressed: event => stacked ? step(-16) : event.accepted = false
    Keys.onDownPressed: event => stacked ? step(16) : event.accepted = false
    Rectangle {
        anchors.centerIn: parent
        width: bar.stacked ? (bar.lit ? 64 : 34) : 3
        height: bar.stacked ? 3 : (bar.lit ? 64 : 34)
        radius: 2
        color: grab.pressed || bar.activeFocus ? Theme.gold : grab.containsMouse ? Theme.goldHover : Theme.grip
    }
    MouseArea {
        id: grab
        property real from: 0
        property real base: 0
        property bool cleared: false // A double-click must survive a hand that still moves a little.
        function place(mouse) {
            const p = mapToItem(null, mouse.x, mouse.y);
            return bar.stacked ? p.y : p.x;
        }
        anchors.fill: parent
        anchors.leftMargin: bar.stacked ? 0 : -5
        anchors.rightMargin: bar.stacked ? 0 : -5
        anchors.topMargin: bar.stacked ? -5 : 0
        anchors.bottomMargin: bar.stacked ? -5 : 0
        hoverEnabled: true
        preventStealing: true
        cursorShape: bar.stacked ? Qt.SplitVCursor : Qt.SplitHCursor
        onPressed: mouse => {
            from = place(mouse);
            base = bar.size;
            cleared = false;
        }
        onPositionChanged: mouse => {
            if (pressed && !cleared)
                bar.held = Math.max(1, base + (bar.after ? from - place(mouse) : place(mouse) - from));
        }
        onReleased: {
            if (bar.held)
                bar.keep(bar.held);
            bar.held = 0;
        }
        onCanceled: bar.held = 0
        onDoubleClicked: {
            cleared = true;
            bar.held = 0;
            bar.keep(0);
        }
    }
    Hint { text: "Drag to resize " + bar.what + ". Double-click for the usual size." }
}
