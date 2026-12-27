pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Work on one take before the edit: a large player with trim handles, and everything that can be
// changed without making the take again. What plays here is what the cut will show.
Item {
    id: desk
    required property var shell
    property var take: null
    property var others: []
    signal leave
    signal another(string takeId)
    signal tweak(string words)
    signal toEdit
    readonly property string takeId: take?.id || ""
    readonly property bool open: !!takeId && Film.shaping.id === takeId
    readonly property var info: open ? Film.shaping : ({})
    readonly property var player: open ? Film.shapePlayer : null
    readonly property bool editable: open && !Studio.readOnly
    readonly property int frames: info.frames || 1
    readonly property int place: others.findIndex(row => row.id === takeId)
    readonly property bool compact: width < 700
    property var shape: ({}) // The numbers on screen, ahead of the saved ones while something is dragged.
    property bool dragging: false
    property string failedId: ""
    readonly property int first: shape.first || 0
    readonly property int end: shape.end || frames
    readonly property var neutral: ({
        x: .5, y: .5, scale: 1, exposure: 0, contrast: 1, warmth: 0, saturation: 1, midtones: 0, shadows: 0,
        highlights: 0, tint: 0, blacks: 0, whites: 0, gain: 1, speed: 100, first: 0, end: frames
    })
    readonly property var looks: [
        ["Natural", {}],
        ["Warm", {warmth: .28, saturation: 1.06}],
        ["Cool", {warmth: -.28, saturation: .96}],
        ["Vivid", {contrast: 1.12, saturation: 1.32}],
        ["Soft", {contrast: .86, shadows: .2, highlights: -.15}],
        ["Moody", {exposure: -.35, contrast: 1.2, saturation: .82, shadows: -.12}],
        ["Mono", {saturation: 0, contrast: 1.12}]
    ]
    readonly property var colorKeys: ["exposure", "contrast", "warmth", "saturation", "midtones", "shadows", "highlights", "tint", "blacks", "whites"]
    // How far the picture can move before its edge shows.
    function room(axis, zoom) {
        return Math.max(0, ((info[axis === "x" ? "spareX" : "spareY"] || 1) * zoom - 1) / 2);
    }
    function within(axis, value, zoom) {
        const most = room(axis, zoom);
        return Math.max(.5 - most, Math.min(.5 + most, value));
    }
    function change(values, save) {
        if (!editable)
            return;
        const next = Object.assign({}, shape, values);
        next.x = within("x", next.x, next.scale);
        next.y = within("y", next.y, next.scale);
        shape = next;
        dragging = !save;
        if (save) {
            soon.stop();
            Film.setShape(next, true);
        } else if (!soon.running)
            soon.start();
    }
    function plainOf(keys) {
        const values = {};
        for (const key of keys)
            values[key] = neutral[key];
        return values;
    }
    function differs(keys) {
        return keys.some(key => Math.abs((shape[key] ?? neutral[key]) - neutral[key]) > .0005);
    }
    function wears(look) {
        const wanted = Object.assign(plainOf(colorKeys), look);
        return colorKeys.every(key => Math.abs((shape[key] ?? neutral[key]) - wanted[key]) < .005);
    }
    // Source frames run along the strip. The player counts frames of the shaped take.
    readonly property real playhead: player && info.length ? first + (end - first) * player.position / info.length : first
    function seekSource(frame) {
        if (player && info.length)
            player.seek(Math.round((frame - first) / Math.max(1, end - first) * info.length));
    }
    function trimHere(start) {
        const at = Math.round(playhead);
        change(start ? {first: Math.min(at, end - 1)} : {end: Math.max(at + 1, first + 1)}, true);
    }
    function openTake() {
        if (visible && takeId && !open && failedId !== takeId && !Studio.busy)
            Film.openShape(takeId);
    }
    function takeKeys() {
        forceActiveFocus(Qt.OtherFocusReason);
    }
    function sync() {
        if (open && !dragging)
            shape = Object.assign({}, neutral, Film.shaping.shape);
    }
    Timer {
        id: soon
        interval: 30
        onTriggered: if (desk.dragging) Film.setShape(desk.shape, false)
    }
    onTakeIdChanged: {
        dragging = false;
        failedId = "";
        Qt.callLater(openTake);
    }
    onOpenChanged: sync()
    onVisibleChanged: {
        if (visible) {
            takeKeys(); // A text box that is no longer shown would keep the keyboard.
            Qt.callLater(openTake);
        } else
            player?.pause();
    }
    Component.onCompleted: Qt.callLater(openTake)
    Connections {
        target: Film
        function onShapingChanged() { desk.sync(); }
    }
    Connections {
        target: Studio
        function onJobsChanged() { Qt.callLater(desk.openTake); }
        function onErrorChanged() {
            if (Studio.error && !desk.open)
                desk.failedId = desk.takeId;
        }
    }
    readonly property bool keys: visible && open && shell.room === "Shots" && shell.clearKeys
    Shortcut { sequence: "Space"; enabled: desk.keys && !desk.shell.pressingButton; onActivated: desk.player.toggle() }
    Shortcut { sequence: "Left"; enabled: desk.keys && !(desk.shell.focusedControl instanceof Slider); onActivated: desk.player.step(-1) }
    Shortcut { sequence: "Right"; enabled: desk.keys && !(desk.shell.focusedControl instanceof Slider); onActivated: desk.player.step(1) }
    Shortcut { sequence: "I"; enabled: desk.keys && desk.editable; onActivated: desk.trimHere(true) }
    Shortcut { sequence: "O"; enabled: desk.keys && desk.editable; onActivated: desk.trimHere(false) }

    component Heading: RowLayout {
        id: heading
        property string text
        property var keys: []
        property string resetName: ""
        Layout.fillWidth: true
        Layout.topMargin: 6
        LabelText {
            Layout.fillWidth: true
            text: heading.text
            font.pixelSize: 14
            font.weight: Font.DemiBold
        }
        Tool {
            objectName: heading.resetName
            visible: heading.keys.length > 0 && desk.differs(heading.keys)
            small: true
            quiet: true
            implicitHeight: 24
            glyph: "undo"
            iconSize: 13
            hint: "Put " + heading.text.toLowerCase() + " back to how the take was made."
            enabled: desk.editable
            onClicked: desk.change(desk.plainOf(heading.keys), true)
        }
    }
    component Knob: Adjust {
        id: knob
        required property string key
        property real unitsPerStep: 1 // 100 shows a factor as percent.
        readonly property real current: (desk.shape[key] ?? desk.neutral[key]) * unitsPerStep
        compact: true
        controlName: "shape-" + key
        enabled: desk.editable
        onCurrentChanged: value = current
        Component.onCompleted: value = current
        onMoved: position => desk.change({[key]: position / unitsPerStep}, false)
        onReleased: position => desk.change({[key]: position / unitsPerStep}, true)
    }

    Rectangle {
        anchors.fill: parent
        radius: 10
        color: Theme.tools
        border.color: Theme.panelBorder
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: desk.compact ? 10 : 14
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            spacing: 7
            Tool {
                objectName: "leaveShape"
                glyph: "back"
                text: "Shot"
                small: true
                hint: "Back to the shot and its takes. Your changes are saved."
                onClicked: desk.leave()
            }
            LabelText {
                Layout.fillWidth: true
                text: desk.take?.name || "No take yet"
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }
            Tool {
                objectName: "previousTake"
                visible: desk.others.length > 1
                small: true
                quiet: true
                glyph: "back"
                hint: "Newer take"
                enabled: desk.place > 0
                onClicked: desk.another(desk.others[desk.place - 1].id)
            }
            LabelText {
                visible: desk.others.length > 1
                text: "Take " + (desk.others.length - desk.place) + " of " + desk.others.length
                color: Theme.secondary
                font.pixelSize: 12
            }
            Tool {
                objectName: "nextTake"
                visible: desk.others.length > 1
                small: true
                quiet: true
                glyph: "forward"
                hint: "Older take"
                enabled: desk.place >= 0 && desk.place < desk.others.length - 1
                onClicked: desk.another(desk.others[desk.place + 1].id)
            }
            Tool {
                objectName: "resetShape"
                visible: desk.open && !desk.info.plain
                small: true
                quiet: true
                text: "Reset all"
                hint: "Take back every change here. The take itself was never altered."
                enabled: desk.editable
                onClicked: desk.change(desk.neutral, true)
            }
            Tool {
                objectName: "shapeToEdit"
                primary: true
                small: true
                glyph: "arrow"
                text: "Add to edit"
                hint: "Keep this take and put it at the end of your timeline, trimmed and colored as you see it."
                enabled: desk.editable && !Studio.busy
                onClicked: desk.toEdit()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 6
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 8
                Rectangle {
                    id: monitor
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 110
                    color: "#060709"
                    radius: 7
                    clip: true
                    Picture {
                        id: screen
                        objectName: "shapePicture"
                        anchors.fill: parent
                        frame: desk.player ? desk.player.picture : Film.shapeTile(0)
                        visible: desk.open
                        Accessible.role: Accessible.Graphic
                        Accessible.name: "Take, " + (desk.player?.timecode || "")
                        TapHandler {
                            onTapped: {
                                desk.takeKeys();
                                desk.player?.toggle();
                            }
                        }
                        DragHandler {
                            id: mover
                            target: null
                            enabled: desk.editable && (desk.room("x", desk.shape.scale || 1) > 0 || desk.room("y", desk.shape.scale || 1) > 0)
                            property real fromX: .5
                            property real fromY: .5
                            readonly property real ratio: desk.info.canvas || 16 / 9
                            readonly property real shownWidth: Math.min(screen.width, screen.height * ratio)
                            onActiveChanged: {
                                if (active) {
                                    fromX = desk.shape.x;
                                    fromY = desk.shape.y;
                                } else
                                    desk.change({}, true);
                            }
                            onActiveTranslationChanged: if (active)
                                desk.change({x: fromX + activeTranslation.x / shownWidth,
                                             y: fromY + activeTranslation.y / (shownWidth / ratio)}, false)
                        }
                        HoverHandler { cursorShape: mover.active ? Qt.ClosedHandCursor : mover.enabled ? Qt.OpenHandCursor : Qt.ArrowCursor }
                    }
                    ColumnLayout {
                        visible: !desk.open
                        anchors.centerIn: parent
                        width: parent.width - 40
                        spacing: 10
                        ActivityRing {
                            visible: !!desk.takeId && desk.failedId !== desk.takeId
                            Layout.alignment: Qt.AlignHCenter
                            implicitHeight: 24
                        }
                        LabelText {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            color: Theme.secondary
                            text: !desk.takeId ? "This shot has no take yet. Go back to make or import one." :
                                  desk.failedId === desk.takeId ? "This take could not be opened." : "Opening the take…"
                        }
                    }
                }
                // The whole take. The bright part goes into the cut.
                Item {
                    id: strip
                    objectName: "shapeStrip"
                    Layout.fillWidth: true
                    Layout.preferredHeight: 50
                    enabled: desk.open
                    readonly property real margin: 11
                    readonly property real span: width - 2 * margin
                    function xOf(frame) {
                        return margin + span * frame / desk.frames;
                    }
                    function frameAt(x) {
                        return Math.max(0, Math.min(desk.frames, Math.round((x - margin) / span * desk.frames)));
                    }
                    Row {
                        id: tiles
                        x: strip.margin
                        width: strip.span
                        height: parent.height
                        clip: true
                        readonly property int shown: Math.max(1, Math.min(12, Math.ceil(width / 72)))
                        Repeater {
                            model: desk.info.tiles ? tiles.shown : 0
                            Picture {
                                required property int index
                                width: tiles.width / tiles.shown
                                height: tiles.height
                                crop: true
                                readonly property string source: desk.info.id || ""
                                readonly property real place: (index + .5) / tiles.shown
                                function load() { frame = Film.shapeTile(place); }
                                onSourceChanged: load()
                                onPlaceChanged: load()
                                Component.onCompleted: load()
                            }
                        }
                    }
                    Rectangle {
                        x: strip.margin
                        width: strip.xOf(desk.first) - x
                        height: parent.height
                        color: "#c8101114"
                    }
                    Rectangle {
                        x: strip.xOf(desk.end)
                        width: strip.margin + strip.span - x
                        height: parent.height
                        color: "#c8101114"
                    }
                    Rectangle {
                        x: strip.xOf(desk.first)
                        width: strip.xOf(desk.end) - x
                        height: parent.height
                        color: "transparent"
                        border.width: 2
                        border.color: Theme.gold
                    }
                    MouseArea {
                        anchors.fill: parent
                        function go(x) {
                            desk.seekSource(Math.max(desk.first, Math.min(desk.end - 1, strip.frameAt(x))));
                        }
                        onPressed: mouse => {
                            desk.takeKeys();
                            go(mouse.x);
                        }
                        onPositionChanged: mouse => go(mouse.x)
                    }
                    Rectangle {
                        visible: desk.open && !leftGrip.pressed && !rightGrip.pressed
                        x: strip.xOf(desk.playhead) - 1
                        width: 2
                        height: parent.height
                        color: Theme.text
                    }
                    component TrimGrip: MouseArea {
                        id: grip
                        property bool start: false
                        property real grabbed: 0
                        x: strip.xOf(start ? desk.first : desk.end) - (start ? width : 0)
                        width: 11
                        height: strip.height
                        enabled: desk.editable
                        cursorShape: Qt.SizeHorCursor
                        preventStealing: true
                        Accessible.name: start ? "Start of the take" : "End of the take"
                        Rectangle {
                            anchors.fill: parent
                            radius: 3
                            color: grip.pressed || grip.containsMouse ? Theme.goldHover : Theme.gold
                            Rectangle { anchors.centerIn: parent; width: 2; height: 16; radius: 1; color: Theme.ink }
                        }
                        hoverEnabled: true
                        onPressed: mouse => {
                            desk.takeKeys();
                            desk.player.pause();
                            grabbed = start ? width - mouse.x : -mouse.x;
                        }
                        onPositionChanged: mouse => {
                            if (!pressed)
                                return;
                            const frame = strip.frameAt(mapToItem(strip, mouse.x, 0).x + grabbed);
                            const next = Object.assign({}, desk.shape);
                            if (start)
                                next.first = Math.min(frame, desk.end - 1);
                            else
                                next.end = Math.max(frame, desk.first + 1);
                            desk.dragging = true;
                            desk.shape = next;
                            Film.peekShape(start ? next.first : next.end - 1);
                        }
                        onReleased: {
                            desk.change({}, true);
                            desk.player.seek(start ? 0 : desk.info.length - 1);
                        }
                    }
                    TrimGrip { id: leftGrip; objectName: "shapeStart"; start: true }
                    TrimGrip { id: rightGrip; objectName: "shapeEnd" }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    enabled: desk.open
                    Tool {
                        objectName: "playShape"
                        glyph: desk.player?.playing ? "pause" : "play"
                        hint: desk.player?.playing ? "Pause.  Space" : "Play the take as it will look in the cut.  Space"
                        quiet: true
                        iconSize: 20
                        tint: Theme.text
                        onClicked: desk.player.toggle()
                    }
                    Tool { glyph: "back"; quiet: true; small: true; hint: "Previous frame  ←"; onClicked: desk.player.step(-1) }
                    Tool { glyph: "forward"; quiet: true; small: true; hint: "Next frame  →"; onClicked: desk.player.step(1) }
                    LabelText {
                        objectName: "shapeLength"
                        Layout.fillWidth: true
                        Layout.leftMargin: 5
                        text: Number(desk.info.seconds || 0).toFixed(1) + " s in the cut"
                              + (desk.info.plain === false && (desk.end - desk.first < desk.frames || desk.shape.speed !== 100)
                                 ? "  ·  was " + (desk.frames / (desk.info.fps || 24)).toFixed(1) + " s" : "")
                        color: Theme.secondary
                        font.pixelSize: 12
                    }
                    Tool {
                        objectName: "shapeIn"
                        small: true
                        text: "Start here"
                        hint: "Begin the take at the frame you are looking at.  I"
                        enabled: desk.editable
                        onClicked: desk.trimHere(true)
                    }
                    Tool {
                        objectName: "shapeOut"
                        small: true
                        text: "End here"
                        hint: "End the take at the frame you are looking at.  O"
                        enabled: desk.editable
                        onClicked: desk.trimHere(false)
                    }
                }
            }
            ResizeBar {
                id: toolsBar
                shell: desk.shell
                key: "shots.shape"
                what: "the take and its controls"
                after: true
                standard: desk.compact ? 236 : Math.min(340, Math.max(262, desk.width * .32))
                least: 220
                most: desk.width - 380
            }
            ScrollView {
                id: tools
                Layout.preferredWidth: toolsBar.size
                Layout.fillHeight: true
                contentWidth: availableWidth
                clip: true
                ScrollBar.vertical.policy: contentHeight > availableHeight ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
                ColumnLayout {
                    width: tools.availableWidth - 12
                    spacing: 7
                    LabelText {
                        text: "Change it with words"
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                    }
                    TextBox {
                        id: wish
                        objectName: "shapeWords"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 70
                        name: "What should be different in this take"
                        placeholder: "Like “remove the second tail” or “make it dusk”"
                        submits: true
                        onSubmitted: send.clicked()
                    }
                    Tool {
                        id: send
                        objectName: "shapeTweak"
                        Layout.fillWidth: true
                        small: true
                        glyph: "spark"
                        text: "Tweak with AI…"
                        hint: "See the ways to make this change and the price. Nothing is ordered yet, and this take stays."
                        enabled: desk.editable && !Studio.busy
                        onClicked: {
                            desk.player?.pause();
                            desk.tweak(wish.text);
                            wish.text = "";
                        }
                    }
                    Heading { text: "Speed"; keys: ["speed"]; resetName: "resetSpeed" }
                    Knob { key: "speed"; label: "Speed"; from: 25; to: 400; step: 5; unit: "%" }
                    Heading { text: "Framing"; keys: ["scale", "x", "y"]; resetName: "resetFraming" }
                    Knob { key: "scale"; label: "Zoom"; from: 100; to: 400; step: 1; unit: "%"; unitsPerStep: 100 }
                    Knob {
                        key: "x"
                        label: "Horizontal"
                        visible: desk.room("x", desk.shape.scale || 1) > 0
                        from: .5 - desk.room("x", desk.shape.scale || 1)
                        to: .5 + desk.room("x", desk.shape.scale || 1)
                    }
                    Knob {
                        key: "y"
                        label: "Vertical"
                        visible: desk.room("y", desk.shape.scale || 1) > 0
                        from: .5 - desk.room("y", desk.shape.scale || 1)
                        to: .5 + desk.room("y", desk.shape.scale || 1)
                    }
                    SetupNote {
                        font.pixelSize: 12
                        text: mover.enabled ? "Drag the picture to place it." : "Zoom in, then drag the picture to reframe it."
                    }
                    Heading { text: "Color"; keys: desk.colorKeys; resetName: "resetColor" }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 5
                        Repeater {
                            model: desk.looks
                            Tool {
                                required property var modelData
                                objectName: "look" + modelData[0]
                                small: true
                                text: modelData[0]
                                active: desk.open && desk.wears(modelData[1])
                                enabled: desk.editable
                                hint: modelData[0] === "Natural" ? "The colors the take was made with." : "Give the take a " + modelData[0].toLowerCase() + " look. Adjust it below."
                                onClicked: desk.change(Object.assign(desk.plainOf(desk.colorKeys), modelData[1]), true)
                            }
                        }
                    }
                    Knob { key: "exposure"; label: "Exposure"; from: -4; to: 4; step: .05; unit: " EV" }
                    Knob { key: "contrast"; label: "Contrast"; from: 0; to: 3 }
                    Knob { key: "warmth"; label: "Temperature"; from: -1; to: 1 }
                    Knob { key: "saturation"; label: "Saturation"; from: 0; to: 3 }
                    Tool {
                        id: more
                        objectName: "moreColor"
                        property bool wide: false
                        small: true
                        quiet: true
                        glyph: wide ? "up" : "down"
                        iconSize: 13
                        text: wide ? "Fewer controls" : "More color controls"
                        onClicked: wide = !wide
                    }
                    Knob { visible: more.wide; key: "shadows"; label: "Shadows"; from: -1; to: 1 }
                    Knob { visible: more.wide; key: "highlights"; label: "Highlights"; from: -1; to: 1 }
                    Knob { visible: more.wide; key: "midtones"; label: "Midtone curve"; from: -1; to: 1 }
                    Knob { visible: more.wide; key: "blacks"; label: "Black level"; from: -1; to: 1 }
                    Knob { visible: more.wide; key: "whites"; label: "White level"; from: -1; to: 1 }
                    Knob { visible: more.wide; key: "tint"; label: "Tint · green to magenta"; from: -1; to: 1 }
                    Heading { visible: !!desk.info.hasAudio; text: "Sound"; keys: ["gain"]; resetName: "resetVolume" }
                    Knob { visible: !!desk.info.hasAudio; key: "gain"; label: "Clip volume"; from: 0; to: 200; step: 1; unit: "%"; unitsPerStep: 100 }
                    SetupNote {
                        font.pixelSize: 12
                        text: "Saved with this take and used by Add to edit and Build starter cut. The original is never altered."
                    }
                }
            }
        }
    }
}
