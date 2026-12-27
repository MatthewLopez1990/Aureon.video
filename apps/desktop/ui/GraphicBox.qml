pragma ComponentBehavior: Bound
import QtQuick

// A frame around the selected graphic, on the picture. Drag it to place the graphic, pull a corner to size it.
Item {
    id: canvas
    readonly property var graphic: Graphics.selected
    readonly property string partId: Graphics.part
    readonly property var part: partId ? (graphic.parts ?? []).find(p => p.id === partId) ?? null : null
    readonly property bool onScreen: !!graphic.id && Studio.player.position >= graphic.start && Studio.player.position < graphic.end
    readonly property rect place: {
        const box = graphic.id ? Graphics.box(graphic.id, partId) : null;
        return box && box.width > 0 ? Qt.rect(box.x, box.y, box.width, box.height) : Qt.rect(0, 0, 0, 0);
    }
    property point shift: Qt.point(0, 0) // Parts of the frame
    property real grow: 1
    readonly property bool held: move.pressed || Math.abs(grow - 1) > .001
    readonly property point middle: Qt.point(place.x + place.width / 2, place.y + place.height / 2)
    readonly property color accent: part ? Theme.gold : Theme.violet
    readonly property bool centerX: held && Math.abs(middle.x + shift.x - .5) < .0005
    readonly property bool centerY: held && Math.abs(middle.y + shift.y - .5) < .0005
    visible: onScreen && !Studio.readOnly && !Studio.player.playing && place.width > 0

    function save() {
        const g = graphic, k = grow, dx = shift.x, dy = shift.y;
        if (part) {
            const next = { x: part.x + dx / g.scale, y: part.y + dy / g.scale };
            if (k !== 1) {
                if (part.shape === "text")
                    next.size = part.size * k;
                if (part.w > 0)
                    next.w = part.w * k;
                if (part.h > 0)
                    next.h = part.h * k;
            }
            Graphics.editPart(g.id, part.id, next);
        } else // Growing keeps the middle of the graphic where it is.
            Graphics.position(g.id, middle.x + dx + (g.x - middle.x) * k, middle.y + dy + (g.y - middle.y) * k, g.scale * k);
        settle.start();
    }
    function rest() {
        shift = Qt.point(0, 0);
        grow = 1;
    }
    onGraphicChanged: rest()
    onPartIdChanged: rest()
    Timer {
        id: settle
        interval: 2500
        onTriggered: canvas.rest()
    }
    // The graphic itself, as it will be placed.
    SceneView {
        visible: canvas.held && !canvas.part
        opacity: .8
        width: canvas.width * (canvas.graphic.scale ?? 1) * canvas.grow
        height: canvas.height * (canvas.graphic.scale ?? 1) * canvas.grow
        x: (canvas.middle.x + canvas.shift.x + ((canvas.graphic.x ?? .5) - canvas.middle.x) * canvas.grow) * canvas.width - width / 2
        y: (canvas.middle.y + canvas.shift.y + ((canvas.graphic.y ?? .5) - canvas.middle.y) * canvas.grow) * canvas.height - height / 2
        scene: visible ? canvas.graphic.scene : ""
        length: canvas.graphic.seconds ?? 4
        seconds: (Studio.player.position - (canvas.graphic.start ?? 0)) / Studio.fps
    }
    Rectangle { visible: canvas.centerX; x: canvas.width / 2; width: 1; height: canvas.height; color: Theme.teal }
    Rectangle { visible: canvas.centerY; y: canvas.height / 2; width: canvas.width; height: 1; color: Theme.teal }
    Rectangle {
        id: outline
        objectName: "graphicBox"
        readonly property real w: canvas.place.width * canvas.width * canvas.grow
        readonly property real h: canvas.place.height * canvas.height * canvas.grow
        x: (canvas.middle.x + canvas.shift.x) * canvas.width - width / 2
        y: (canvas.middle.y + canvas.shift.y) * canvas.height - height / 2
        width: Math.max(18, w + 10)
        height: Math.max(18, h + 10)
        color: canvas.held ? Qt.alpha(canvas.accent, .1) : "transparent"
        border.width: 1.5
        border.color: canvas.accent
        radius: 2
        // A dark edge on both sides keeps the frame clear on any picture.
        Rectangle { anchors.fill: parent; anchors.margins: -1; color: "transparent"; border.color: "#80000000"; radius: 3 }
        Rectangle { anchors.fill: parent; anchors.margins: 1.5; color: "transparent"; border.color: "#59000000"; radius: 1 }
        // Where it will land: its left and top edges, as they are typed under Arrange.
        Rectangle {
            objectName: "graphicPlace"
            visible: canvas.held
            x: Math.max(-outline.x, Math.min(canvas.width - outline.x - width, 0))
            y: outline.y > height + 10 ? -height - 9 : outline.height + 9
            width: spot.implicitWidth + 14
            height: 22
            radius: 5
            color: "#E60B0D11"
            LabelText {
                id: spot
                anchors.centerIn: parent
                text: ((canvas.middle.x + canvas.shift.x - canvas.place.width * canvas.grow / 2) * 100).toFixed(1) + "%  "
                      + ((canvas.middle.y + canvas.shift.y - canvas.place.height * canvas.grow / 2) * 100).toFixed(1) + "%"
                font.family: Theme.mono
                font.pixelSize: 11
            }
        }
        MouseArea {
            id: move
            anchors.fill: parent
            preventStealing: true
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            property point from
            onPressed: event => {
                forceActiveFocus(Qt.MouseFocusReason);
                from = mapToItem(canvas, event.x, event.y);
            }
            onPositionChanged: event => {
                const at = mapToItem(canvas, event.x, event.y);
                let dx = (at.x - from.x) / canvas.width, dy = (at.y - from.y) / canvas.height;
                if (event.modifiers & Qt.ShiftModifier)
                    Math.abs(dx) > Math.abs(dy) ? dy = 0 : dx = 0;
                if (Math.abs(canvas.middle.x + dx - .5) < .012)
                    dx = .5 - canvas.middle.x;
                if (Math.abs(canvas.middle.y + dy - .5) < .016)
                    dy = .5 - canvas.middle.y;
                canvas.shift = Qt.point(dx, dy);
            }
            onReleased: if (canvas.shift.x || canvas.shift.y)
                canvas.save()
            onCanceled: canvas.rest()
            Hint { enabled: !move.pressed; text: "Drag to place it. Hold Shift to move in a straight line. Pull a corner to size it." }
        }
        Repeater {
            model: 4
            Rectangle {
                id: corner
                required property int index
                objectName: "graphicCorner" + index
                x: (index % 2 ? outline.width : 0) - 5
                y: (index > 1 ? outline.height : 0) - 5
                width: 10
                height: 10
                radius: 2
                color: Theme.text
                border.width: 1.5
                border.color: Theme.ink
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -5
                    preventStealing: true
                    cursorShape: corner.index === 0 || corner.index === 3 ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                    property real reach: 1
                    function away(event) {
                        const at = mapToItem(canvas, event.x, event.y);
                        return Math.max(4, Math.hypot(at.x - canvas.middle.x * canvas.width, at.y - canvas.middle.y * canvas.height));
                    }
                    onPressed: event => reach = away(event)
                    onPositionChanged: event => canvas.grow = Math.max(.1, Math.min(10, away(event) / reach))
                    onReleased: if (canvas.grow !== 1)
                        canvas.save()
                    onCanceled: canvas.rest()
                }
            }
        }
    }
}
