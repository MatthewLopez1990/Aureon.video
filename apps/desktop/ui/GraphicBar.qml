pragma ComponentBehavior: Bound
import QtQuick

// One graphic on its track. Drag it anywhere, pull its edges, or double-click to change what is inside.
Rectangle {
    id: bar
    required property var timing
    required property var modelData
    required property int index
    readonly property var item: modelData
    property var moved: null // Where it is being dragged to.
    readonly property int start: moved?.start ?? item.start
    readonly property int end: moved?.end ?? item.end
    readonly property int track: moved?.track ?? item.track
    readonly property bool chosen: Graphics.selectedId === item.id
    readonly property bool writable: !Studio.readOnly
    signal menuWanted

    objectName: "graphicBar" + index
    x: timing.inset + start * timing.unit
    y: timing.graphicY(track)
    z: chosen || grab.pressed ? 3 : 2
    width: Math.max(4, (end - start) * timing.unit)
    height: timing.graphicHeight - 3
    radius: 4
    color: Qt.tint(Theme.tools, Qt.alpha(Theme.violet, grab.pressed ? .5 : chosen ? .4 : grab.containsMouse ? .32 : .24))
    border.width: chosen ? 2 : 1
    border.color: chosen ? Theme.gold : Qt.alpha(Theme.violet, grab.containsMouse ? .9 : .5)
    clip: true
    Accessible.role: Accessible.Button
    Accessible.name: "Graphic " + item.name
    Accessible.onPressAction: Graphics.select(item.id)

    // Edges to pull. A cut edge is drawn open, because its animation continues in the other half.
    component Edge: Rectangle {
        property bool open
        visible: bar.width > 26
        width: 3
        radius: 1.5
        height: bar.height - 10
        anchors.verticalCenter: parent.verticalCenter
        color: open ? "transparent" : bar.chosen ? Theme.gold : Theme.violet
        border.width: open ? 1 : 0
        border.color: Theme.violet
        opacity: .85
    }
    Edge { x: 4; open: bar.item.cutStart }
    Edge { x: bar.width - 7; open: bar.item.cutEnd }
    Row {
        // Keep the name on screen while a long graphic is scrolled.
        x: Math.max(13, Math.min(bar.width - 40, bar.timing.scroll - bar.x + 8))
        anchors.verticalCenter: parent.verticalCenter
        spacing: 6
        visible: bar.width > 30
        Glyph {
            name: "layers"
            visible: bar.timing.inViewport(bar.timing.graphicY(bar.track), bar.height)
            size: 13
            ink: Theme.violet
            anchors.verticalCenter: parent.verticalCenter
        }
        LabelText {
            width: Math.max(0, bar.width - parent.x - 32)
            text: bar.moved ? Studio.seconds(bar.start) + " – " + Studio.seconds(bar.end) + " s" : bar.item.name
            font.pixelSize: 11
            font.weight: Font.DemiBold
        }
    }
    // If the change is refused, the bar goes back.
    Timer {
        id: settle
        interval: 2500
        onTriggered: bar.moved = null
    }
    MouseArea {
        id: grab
        anchors.fill: parent
        hoverEnabled: true
        preventStealing: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property int side: 0
        property real origin: 0
        property bool far: false
        function sideAt(x) {
            const reach = Math.min(9, bar.width / 4);
            return x < reach ? -1 : x > bar.width - reach ? 1 : 0;
        }
        cursorShape: bar.timing.shell.bladeMode ? Qt.CrossCursor : (pressed ? side : sideAt(mouseX)) ? Qt.SizeHorCursor
                                                                                                     : Qt.PointingHandCursor
        onPressed: event => {
            bar.timing.takeKeys();
            const at = mapToItem(bar.timing.plane, event.x, event.y);
            if (event.button === Qt.LeftButton && bar.timing.shell.bladeMode) {
                Graphics.split(bar.item.id, bar.timing.frameAt(at.x));
                return;
            }
            Graphics.select(bar.item.id);
            if (event.button === Qt.RightButton)
                return bar.menuWanted();
            side = sideAt(event.x);
            origin = at.x;
            far = false;
        }
        onPositionChanged: event => {
            if (!(pressedButtons & Qt.LeftButton) || !bar.writable || bar.timing.shell.bladeMode)
                return;
            const at = mapToItem(bar.timing.plane, event.x, event.y);
            far = far || Math.abs(at.x - origin) > 3 || bar.timing.graphicTrackAt(at.y) !== bar.item.track;
            if (far)
                bar.moved = bar.timing.graphicMove(bar.item, side, Math.round((at.x - origin) / bar.timing.unit), at.y, event.modifiers);
        }
        onReleased: event => {
            bar.timing.magnet = -1;
            if (event.button !== Qt.LeftButton || bar.timing.shell.bladeMode)
                return;
            const to = bar.moved;
            if (!to)
                return Graphics.reveal(bar.item.id);
            settle.start();
            Graphics.place(bar.item.id, to.start, to.end, to.track);
        }
        onCanceled: {
            bar.moved = null;
            bar.timing.magnet = -1;
        }
        onDoubleClicked: event => {
            if (event.button === Qt.LeftButton)
                bar.timing.shell.go("Graphics");
        }
    }
    Hint {
        enabled: !grab.pressed
        text: bar.item.name + ". Drag to move it anywhere, pull an edge to change its time, double-click to edit."
    }
}
