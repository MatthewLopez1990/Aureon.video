pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

// The transparent tracks above the picture. What lies on them covers the clips below.
Item {
    id: tracks
    required property var timing
    objectName: "graphicTracks"
    y: timing.rulerHeight
    width: timing.plane.width
    height: timing.graphicRows * timing.graphicHeight
    visible: height > 0

    // The checkerboard that stands for "see-through" everywhere.
    Canvas {
        readonly property var finish: [Theme.surround, Theme.tools]
        onFinishChanged: requestPaint()
        x: tracks.timing.scroll
        width: tracks.timing.viewWidth
        height: parent.height
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d"), size = 6, row = tracks.timing.graphicHeight;
            ctx.clearRect(0, 0, width, height);
            for (let top = 0; top < height; top += row) {
                ctx.fillStyle = Theme.surround;
                ctx.fillRect(0, top, width, row - 3);
                ctx.fillStyle = Theme.tools;
                for (let y = 0; y < row - 3; y += size)
                    for (let x = (y / size) % 2 * size; x < width; x += size * 2)
                        ctx.fillRect(x, top + y, size, Math.min(size, row - 3 - y));
            }
        }
    }
    Row {
        x: tracks.timing.scroll + 12
        visible: !Graphics.items.length && !Graphics.designing.phase && tracks.timing.inViewport(tracks.y, height)
        height: tracks.timing.graphicHeight - 3
        spacing: 7
        Glyph {
            name: "plus"
            size: 13
            ink: Theme.violet
            anchors.verticalCenter: parent.verticalCenter
        }
        LabelText {
            anchors.verticalCenter: parent.verticalCenter
            text: "Graphics go here, above your clips"
            color: Theme.secondary
            font.pixelSize: 11
        }
        TapHandler { onTapped: tracks.timing.shell.go("Graphics") }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
    }
    Menu {
        id: menu
        objectName: "graphicMenu"
        width: 240
        readonly property var item: Graphics.items.find(g => g.id === Graphics.selectedId) ?? null
        readonly property bool writable: !Studio.readOnly && !!item
        onAboutToShow: Theme.openMenu = menu
        onAboutToHide: if (Theme.openMenu === menu)
            Theme.openMenu = null
        MenuItem {
            text: "Edit in Graphics"
            onTriggered: tracks.timing.shell.go("Graphics")
        }
        MenuItem {
            objectName: "splitGraphic"
            text: "Split at playhead   S"
            enabled: menu.writable && Studio.player.position > menu.item.start && Studio.player.position < menu.item.end
            onTriggered: Graphics.split(menu.item.id, Studio.player.position)
        }
        MenuItem {
            objectName: "duplicateGraphic"
            text: Theme.keys("Duplicate   ⌘D")
            enabled: menu.writable
            onTriggered: Graphics.duplicate(menu.item.id)
        }
        MenuItem {
            text: "Move to playhead"
            enabled: menu.writable
            onTriggered: Graphics.place(menu.item.id, Studio.player.position, Studio.player.position + menu.item.end - menu.item.start, menu.item.track)
        }
        MenuItem {
            text: "Bring in front"
            enabled: menu.writable && menu.item.track < Graphics.trackCount
            onTriggered: Graphics.place(menu.item.id, menu.item.start, menu.item.end, menu.item.track + 1)
        }
        MenuItem {
            text: "Fit to the clips below"
            Hint { text: "Start and end with the cut nearest to each side." }
            enabled: menu.writable
            onTriggered: {
                const far = Math.round(Studio.fps * 1.5);
                Graphics.place(menu.item.id, Studio.snap(menu.item.start, far, ""), Studio.snap(menu.item.end, far, ""), menu.item.track);
            }
        }
        MenuSeparator {}
        MenuItem {
            text: "Delete"
            enabled: menu.writable
            onTriggered: Graphics.remove(menu.item.id)
        }
    }
    GraphicWork { timing: tracks.timing; y: tracks.timing.graphicY(work.track ?? 0) - tracks.y }
    Repeater {
        model: Graphics.items
        GraphicBar {
            timing: tracks.timing
            y: tracks.timing.graphicY(track) - tracks.y
            onMenuWanted: menu.popup()
        }
    }
}
