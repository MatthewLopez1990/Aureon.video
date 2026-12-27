pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The program monitor. It plays the cut and holds the tools for judging it: guides, a held frame to
// compare against, magnification and exact times. None of them change the film.
Item {
    id: viewer
    required property var shell
    readonly property bool floating: shell.floatingPanels.includes("viewer")
    readonly property var player: Studio.player
    readonly property bool narrow: width < 730
    readonly property bool tiny: width < 420
    readonly property bool detached: !!Window.window && Window.window !== shell
    // The Graphics room has its own viewer, which takes the keys while the other one floats.
    readonly property bool owner: visible && (!detached || shell.room !== "Graphics")

    // ---- Exact times

    property string units: "timecode" // or "frames", "seconds"
    property bool countDown: false
    function timeText(frame) {
        return units === "frames" ? String(frame) : units === "seconds" ? (frame / Studio.fps).toFixed(3) + " s" : Studio.timecode(frame);
    }
    // The frame someone means by "00:00:04:00", "412", "96f", "2.5s" or "+12". -1 when it is not a time.
    function frameFor(value) {
        const [, sign, size] = value.trim().toLowerCase().replace(/;/g, ":").match(/^([+-]?)\s*(.*)$/);
        const base = Math.round(Studio.fps), digits = base > 100 ? 3 : 2;
        let frames = -1;
        if (/^\d+\s*f$/.test(size) || (units === "frames" && /^\d+$/.test(size)))
            frames = parseInt(size);
        else if (/^(\d+\.?\d*|\.\d+)\s*s$/.test(size) || /^\d*\.\d+$/.test(size) || (units === "seconds" && /^\d+$/.test(size)))
            frames = Math.round(parseFloat(size) * Studio.fps);
        else if (/^\d+(:\d+){0,3}$/.test(size)) {
            // Digits without colons fill the timecode from the right.
            const seconds = size.slice(0, -digits);
            const parts = size.includes(":") ? size.split(":") : [seconds.slice(0, -4), seconds.slice(-4, -2), seconds.slice(-2), size.slice(-digits)];
            const [f, s = 0, m = 0, h = 0] = parts.map(Number).reverse();
            frames = ((h * 60 + m) * 60 + s) * base + f;
        }
        if (frames < 0)
            return -1;
        const target = sign === "+" ? player.position + frames : sign === "-" ? player.position - frames : frames;
        return Math.max(0, Math.min(Studio.duration - 1, target));
    }

    // ---- Zoom. The view keeps one point of the picture in the middle, so it survives resizing.

    property real zoom: 1
    property point middle: Qt.point(.5, .5) // Parts of the frame
    readonly property real canvasWidth: Math.min(live.width, live.height * Studio.canvasRatio)
    readonly property real canvasHeight: canvasWidth / Studio.canvasRatio
    readonly property point center: {
        const keep = (at, room, size) => {
            const half = room / 2 / Math.max(1, size * zoom);
            return half >= .5 ? .5 : Math.max(half, Math.min(1 - half, at));
        };
        return Qt.point(keep(middle.x, live.width, canvasWidth), keep(middle.y, live.height, canvasHeight));
    }
    // Where a point on the monitor lies in its half, measured from the middle.
    function fromMiddle(at) {
        const beside = viewer.side && !stacked, below = viewer.side && stacked;
        return Qt.point((beside ? at.x % live.width : at.x) - live.width / 2, (below ? at.y % live.height : at.y) - live.height / 2);
    }
    function zoomTo(level, at) {
        const next = Math.max(1, Math.min(8, level)), from = center;
        const by = at ? fromMiddle(at) : Qt.point(0, 0);
        const shift = 1 / zoom - 1 / next;
        middle = Qt.point(from.x + by.x / canvasWidth * shift, from.y + by.y / canvasHeight * shift);
        zoom = next;
    }
    function pan(from, dx, dy) {
        middle = Qt.point(from.x - dx / (canvasWidth * zoom), from.y - dy / (canvasHeight * zoom));
        middle = center;
    }

    // ---- Comparing with a held frame

    property bool comparing: false
    property string comparison: "wipe" // or "side", "mix"
    property bool onlyHeld: false
    property real wipe: .5
    property real mix: .5
    property int heldAt: -1 // -1 when the held picture is not a frame of the cut
    property string heldCut: ""
    readonly property bool side: comparing && !onlyHeld && comparison === "side"
    readonly property bool wiping: comparing && !onlyHeld && comparison === "wipe"
    // Halves above each other when that leaves more picture.
    readonly property bool stacked: {
        const r = Studio.canvasRatio, w = monitor.width, h = monitor.height;
        return Math.min(w, h / 2 * r) > Math.min(w / 2, h * r);
    }
    // One clip shown directly counts frames from its source.
    readonly property bool settled: player.presented === player.position
                                    || (Studio.clipCount === 1 && player.presented === player.position + Studio.first)
    function hold() {
        player.pause();
        if (settled)
            takeHeld();
        else
            late.restart();
    }
    function takeHeld() {
        late.stop();
        reference.frame = player.picture;
        heldAt = settled ? player.position : -1;
        heldCut = Studio.sequenceId;
        onlyHeld = false;
        comparing = true;
    }
    function dropHeld() {
        late.stop();
        comparing = onlyHeld = false;
    }
    onSettledChanged: if (settled && late.running)
        takeHeld()
    // The picture of another clip never settles. It can still be held.
    Timer {
        id: late
        interval: 900
        onTriggered: viewer.takeHeld()
    }

    // ---- Guides and other aids

    property var guides: []
    property string crop: ""
    readonly property var crops: ["9:16", "4:5", "1:1", "16:9", "2.39:1"]
    property bool mirrored: false
    property bool clipInfo: false
    property int surround: 0
    readonly property var surrounds: [["Dark", "#060709"], ["Gray", "#767676"], ["White", "#ffffff"]]
    property bool looping: false
    property var scrubChoice: null
    readonly property bool scrubbing: Studio.ready && (scrubChoice ?? (detached || !!shell.focusedViewer))
    readonly property bool aided: shell.safeAreas || guides.length > 0 || !!crop || mirrored || clipInfo || surround > 0 || looping
                                  || comparing || zoom > 1
    function openReview() { if (Studio.ready) review.open(); }
    function toggleGuide(name) {
        guides = guides.includes(name) ? guides.filter(g => g !== name) : guides.concat([name]);
    }
    function reset() {
        zoom = 1;
        middle = Qt.point(.5, .5);
        dropHeld();
        guides = [];
        crop = "";
        mirrored = clipInfo = looping = shell.safeAreas = false;
        surround = 0;
        scrubChoice = null;
    }
    function dropProject() {
        zoom = 1;
        dropHeld();
    }
    readonly property url project: Studio.folder
    onProjectChanged: dropProject()

    // ---- Repeating the film, or the range between In and Out

    readonly property var marks: shell.dialogs?.workbench ?? null
    readonly property bool ranged: !!marks && marks.sequence === Studio.sequenceId && marks.markIn >= 0 && marks.markOut > marks.markIn
                                   && marks.markIn < Studio.duration
    readonly property int loopStart: ranged ? marks.markIn : 0
    readonly property int loopEnd: ranged ? Math.min(marks.markOut, Studio.duration) : Studio.duration
    function repeat() {
        player.seek(loopStart);
        player.toggle();
    }
    Connections {
        target: viewer.player
        enabled: viewer.looping && viewer.owner && !viewer.player.playingRange
        function onMoved() {
            if (viewer.player.playing && viewer.player.rate > 0 && viewer.player.position >= viewer.loopEnd - 1)
                Qt.callLater(viewer.repeat);
        }
    }

    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "H"
        enabled: viewer.owner && viewer.shell.letterKeys
        onActivated: viewer.hold()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "X"
        enabled: viewer.owner && viewer.shell.letterKeys && viewer.comparing
        onActivated: viewer.onlyHeld = !viewer.onlyHeld
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Z"
        enabled: viewer.owner && viewer.shell.letterKeys
        onActivated: viewer.zoomTo(viewer.zoom > 1 ? 1 : 2)
    }

    // The monitor area magnified around the chosen point. Everything on the picture shares it.
    component Stage: Item {
        width: live.width * viewer.zoom
        height: live.height * viewer.zoom
        x: (live.width - width) / 2 - (viewer.center.x - .5) * viewer.canvasWidth * viewer.zoom
        y: (live.height - height) / 2 - (viewer.center.y - .5) * viewer.canvasHeight * viewer.zoom
        transform: Scale {
            origin.x: live.width * viewer.zoom / 2
            xScale: viewer.mirrored ? -1 : 1
        }
    }
    // Previews are at most 1280 pixels wide, so a magnified picture needs no larger surface than this.
    component Shot: Picture {
        anchors.fill: parent
        readonly property real shrink: Math.min(1, 2560 / Math.max(1, width, height))
        textureSize: viewer.zoom > 1 ? Qt.size(width * shrink, height * shrink) : Qt.size(0, 0)
    }
    component Line: Rectangle {
        color: "#a6ffffff"
    }
    component Safe: Rectangle {
        anchors.centerIn: parent
        anchors.alignWhenCentered: false
        color: "transparent"
        border.color: "#ccffffff"
    }
    component Chip: Tool {
        small: true
        padding: 9
    }
    component Heading: LabelText {
        color: Theme.muted
        font.pixelSize: 11
        font.weight: Font.DemiBold
        Layout.topMargin: 5
    }
    component Chips: Flow {
        spacing: 5
        Layout.fillWidth: true
    }

    Rectangle {
        id: monitor
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: scrub.top
        color: Studio.ready ? viewer.surrounds[viewer.surround][1] : Theme.surround
        radius: 7
        Item {
            id: pictures
            anchors.fill: parent
            visible: Studio.ready
            Item {
                id: live
                readonly property bool below: viewer.side && viewer.stacked
                readonly property bool beside: viewer.side && !viewer.stacked
                width: beside ? parent.width / 2 : parent.width
                height: below ? parent.height / 2 : parent.height
                x: beside ? width : 0
                y: below ? height : 0
                clip: viewer.zoom > 1
                Stage {
                    Shot {
                        objectName: "videoFrame"
                        frame: viewer.player.picture
                        Accessible.role: Accessible.Graphic
                        Accessible.name: "Viewer, " + viewer.player.timecode
                    }
                }
            }
            Item {
                visible: viewer.comparing
                width: viewer.wiping ? wipeGrip.at : live.width
                height: live.height
                clip: true
                opacity: !viewer.onlyHeld && viewer.comparison === "mix" ? viewer.mix : 1
                Stage {
                    Shot {
                        id: reference
                        objectName: "heldFrame"
                        Accessible.role: Accessible.Graphic
                        Accessible.name: "Held frame"
                    }
                }
            }
            TapHandler {
                onTapped: {
                    monitor.forceActiveFocus(Qt.MouseFocusReason);
                    viewer.player.toggle();
                }
            }
            DragHandler {
                id: look
                target: null
                enabled: viewer.zoom > 1
                acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                property point from
                onActiveChanged: if (active)
                    from = viewer.center
                onActiveTranslationChanged: if (active)
                    viewer.pan(from, activeTranslation.x, activeTranslation.y)
            }
            PinchHandler {
                target: null
                property real from: 1
                onActiveChanged: if (active)
                    from = viewer.zoom
                onActiveScaleChanged: if (active)
                    viewer.zoomTo(from * activeScale, centroid.position)
            }
            HoverHandler {
                enabled: viewer.zoom > 1
                cursorShape: look.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            }
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.NoButton
                onWheel: event => {
                    if (event.modifiers & Qt.ControlModifier)
                        viewer.zoomTo(viewer.zoom * Math.pow(1.2, event.angleDelta.y / 120), Qt.point(event.x, event.y));
                    else if (viewer.zoom > 1)
                        viewer.pan(viewer.center, event.pixelDelta.x || event.angleDelta.x / 2, event.pixelDelta.y || event.angleDelta.y / 2);
                    else
                        event.accepted = false;
                }
            }
        }
        Item {
            visible: Studio.ready
            x: live.x
            y: live.y
            width: live.width
            height: live.height
            clip: viewer.zoom > 1
            Stage {
                Item {
                    id: canvas
                    objectName: "reviewCanvas"
                    // Qt rounds the parent's center for an odd-sized anchor. Match
                    // the fractional rectangle used to paint the source instead.
                    x: (parent.width - width) / 2
                    y: (parent.height - height) / 2
                    width: viewer.canvasWidth * viewer.zoom
                    height: viewer.canvasHeight * viewer.zoom
                    // What a crop to another shape would lose.
                    Item {
                        visible: !!viewer.crop
                        anchors.fill: parent
                        Repeater {
                            model: 2
                            Rectangle {
                                required property int index
                                readonly property bool across: kept.width < canvas.width - .5
                                color: "#b8000000"
                                width: across ? kept.x : canvas.width
                                height: across ? canvas.height : kept.y
                                x: index && across ? canvas.width - width : 0
                                y: index && !across ? canvas.height - height : 0
                            }
                        }
                        Safe {
                            id: kept
                            objectName: "cropGuide"
                            readonly property real ratio: {
                                const [across, down] = viewer.crop.split(":").map(Number);
                                return across > 0 && down > 0 ? across / down : Studio.canvasRatio;
                            }
                            width: Math.min(canvas.width, canvas.height * ratio)
                            height: width / ratio
                            border.color: Theme.gold
                        }
                    }
                    Safe {
                        objectName: "actionSafe"
                        visible: viewer.shell.safeAreas
                        width: canvas.width * .93
                        height: canvas.height * .93
                        border.color: "#80ffffff"
                    }
                    Safe {
                        objectName: "titleSafe"
                        visible: viewer.shell.safeAreas
                        width: canvas.width * .9
                        height: canvas.height * .9
                    }
                    Item {
                        objectName: "thirds"
                        visible: viewer.guides.includes("thirds")
                        anchors.fill: parent
                        Line { x: canvas.width / 3; width: 1; height: canvas.height }
                        Line { x: canvas.width * 2 / 3; width: 1; height: canvas.height }
                        Line { y: canvas.height / 3; width: canvas.width; height: 1 }
                        Line { y: canvas.height * 2 / 3; width: canvas.width; height: 1 }
                    }
                    Item {
                        objectName: "centerMark"
                        visible: viewer.guides.includes("center")
                        anchors.centerIn: parent
                        width: 44
                        height: 44
                        Line { anchors.centerIn: parent; width: parent.width; height: 1; color: Theme.teal }
                        Line { anchors.centerIn: parent; width: 1; height: parent.height; color: Theme.teal }
                    }
                    Item {
                        objectName: "diagonals"
                        visible: viewer.guides.includes("diagonals")
                        anchors.fill: parent
                        Repeater {
                            model: [1, -1]
                            Line {
                                required property int modelData
                                anchors.centerIn: parent
                                width: Math.hypot(canvas.width, canvas.height)
                                height: 1
                                antialiasing: true
                                rotation: modelData * Math.atan2(canvas.height, canvas.width) * 180 / Math.PI
                            }
                        }
                    }
                    GraphicBox { anchors.fill: parent }
                }
            }
        }
        Item {
            id: wipeGrip
            objectName: "wipeHandle"
            readonly property real start: Math.max(0, (monitor.width - viewer.canvasWidth * viewer.zoom) / 2)
            readonly property real span: monitor.width - 2 * start
            readonly property real at: start + span * viewer.wipe
            visible: Studio.ready && viewer.wiping
            x: at - width / 2
            width: 28
            height: monitor.height
            Accessible.role: Accessible.Grip
            Accessible.name: "Wipe between the held frame and the current frame"
            Rectangle { anchors.centerIn: parent; width: 2; height: parent.height; color: Theme.gold }
            Rectangle {
                anchors.centerIn: parent
                width: 26
                height: 26
                radius: 13
                color: "#e614161a"
                border.color: Theme.gold
                Glyph { anchors.centerIn: parent; name: "fit"; size: 14; ink: Theme.gold }
            }
            MouseArea {
                id: wiper
                anchors.fill: parent
                preventStealing: true
                cursorShape: Qt.SizeHorCursor
                onPositionChanged: event => viewer.wipe = Math.max(0, Math.min(1, (mapToItem(monitor, event.x, 0).x - wipeGrip.start) / wipeGrip.span))
                onDoubleClicked: viewer.wipe = .5
                Hint { enabled: !wiper.pressed; text: "Drag to reveal the held frame or the current frame. Double-click for the middle." }
            }
        }
        Rectangle {
            objectName: "compareBar"
            visible: Studio.ready && viewer.comparing
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.margins: 8
            width: compareTools.width + 10
            height: 38
            radius: 8
            color: "#e614161a"
            border.color: Theme.line
            MouseArea { anchors.fill: parent }
            Row {
                id: compareTools
                anchors.centerIn: parent
                spacing: 2
                Chip {
                    objectName: "goToHeld"
                    visible: !viewer.tiny
                    quiet: true
                    font.family: Theme.mono
                    text: viewer.heldAt < 0 ? "Held" : viewer.timeText(viewer.heldAt)
                    hint: viewer.heldAt < 0 ? "This picture is not a frame of the cut." : "Go to the frame you are holding."
                    enabled: viewer.heldAt >= 0 && viewer.heldCut === Studio.sequenceId && viewer.heldAt < Studio.duration
                    onClicked: viewer.player.seek(viewer.heldAt)
                }
                Repeater {
                    model: [["wipe", "Wipe", "Drag a line between the held frame and the current frame."],
                        ["side", "Side", "Held frame first, current frame second."], ["mix", "Mix", "See both frames through each other."]]
                    Chip {
                        required property var modelData
                        objectName: "compare-" + modelData[0]
                        quiet: true
                        text: modelData[1]
                        hint: modelData[2]
                        active: !viewer.onlyHeld && viewer.comparison === modelData[0]
                        onClicked: {
                            viewer.onlyHeld = false;
                            viewer.comparison = modelData[0];
                        }
                    }
                }
                Chip {
                    objectName: "compare-held"
                    quiet: true
                    text: "Held"
                    hint: "Switch between the held frame and the current frame.  X"
                    active: viewer.onlyHeld
                    onClicked: viewer.onlyHeld = !viewer.onlyHeld
                }
                Tool {
                    small: true
                    quiet: true
                    glyph: "image"
                    hint: "Hold the current frame instead.  H"
                    onClicked: viewer.hold()
                }
                Tool {
                    objectName: "dropHeld"
                    small: true
                    quiet: true
                    glyph: "close"
                    iconSize: 14
                    hint: "Stop comparing."
                    onClicked: viewer.dropHeld()
                }
            }
        }
        Chip {
            objectName: "zoomBadge"
            visible: Studio.ready && viewer.zoom > 1
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 8
            glyph: "search"
            iconSize: 13
            text: Number(viewer.zoom.toFixed(1)) + "×"
            hint: "Show the whole picture.  Z"
            onClicked: viewer.zoomTo(1)
        }
        Rectangle {
            visible: info.visible
            anchors.fill: info
            anchors.margins: -6
            radius: 5
            color: "#cc14161a"
        }
        LabelText {
            id: info
            objectName: "clipInfo"
            visible: Studio.ready && viewer.clipInfo
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: 14
            width: Math.min(implicitWidth, parent.width - 110)
            font.family: Theme.mono
            font.pixelSize: 11
            text: {
                if (!visible)
                    return "";
                const at = viewer.player.position, now = [Studio.revision, Studio.sequenceId];
                const shown = now && Studio.visibleParts(at, at + 1).filter(p => !p.audio && p.trackEnabled).sort((a, b) => b.lane - a.lane)[0];
                return (shown ? shown.title : "No picture") + "  ·  " + viewer.player.timecode + "  ·  frame " + at
                        + (shown ? "  ·  clip frame " + (at - shown.at) : "");
            }
        }
        Rectangle {
            objectName: "shuttleBadge"
            visible: Studio.ready && viewer.player.playing && viewer.player.rate !== 1
            anchors.top: parent.top
            anchors.right: parent.right
            anchors.margins: 12
            anchors.topMargin: viewer.comparing ? 52 : 12
            radius: 6
            color: "#cc14161a"
            border.width: 1
            border.color: Theme.gold
            width: shuttleLabel.implicitWidth + 16
            height: 24
            LabelText {
                id: shuttleLabel
                anchors.centerIn: parent
                font.family: Theme.mono
                font.pixelSize: 11
                font.weight: Font.DemiBold
                color: Theme.gold
                text: viewer.player.rate < 0 ? "◀◀  " + Math.abs(viewer.player.rate) + "×" : viewer.player.rate + "×  ▶▶"
            }
        }
        ColumnLayout {
            id: empty
            anchors.centerIn: parent
            visible: !Studio.ready
            width: Math.min(550, parent.width - 20)
            readonly property bool tight: monitor.width < 470
            spacing: monitor.height < 164 ? 5 : 12
            Loader {
                active: empty.visible && !Studio.unavailable && monitor.height >= 246
                visible: active
                Layout.alignment: Qt.AlignHCenter
                Layout.preferredHeight: 92
                Layout.preferredWidth: 265
                sourceComponent: Item {
                    Repeater {
                        model: ["ridge", "city", "orbit"]
                        Rectangle {
                            id: still
                            required property int index
                            required property string modelData
                            readonly property int side: index - 1
                            x: 69 + side * (designer.hovered ? 76 : 65)
                            y: side ? 12 : 3
                            rotation: side * (designer.hovered ? 9 : 6)
                            z: side ? 0 : 1
                            width: 128
                            height: 76
                            radius: 6
                            color: Theme.raised
                            border.color: side ? Theme.grip : designer.hovered ? Theme.violet : Theme.muted
                            Behavior on x { NumberAnimation { duration: Theme.feedbackMs; easing.type: Easing.OutQuad } }
                            Behavior on rotation { NumberAnimation { duration: Theme.feedbackMs; easing.type: Easing.OutQuad } }
                            Image {
                                anchors.fill: parent
                                anchors.margins: 4
                                source: "qrc:/motion/" + still.modelData + ".webp"
                                fillMode: Image.PreserveAspectCrop
                                clip: true
                                mipmap: true
                                Accessible.ignored: true
                            }
                        }
                    }
                }
            }
            Glyph {
                visible: !!Studio.unavailable && monitor.height >= 211
                name: Studio.unavailable ? "alert" : "film"
                size: 32
                ink: Studio.unavailable ? Theme.gold : Theme.muted
                Layout.alignment: Qt.AlignHCenter
            }
            LabelText {
                visible: monitor.height >= 95
                text: Studio.unavailable ? "Original unavailable" : "Start your cut"
                font.pixelSize: empty.tight ? 20 : 26
                font.family: Theme.titleFace
                Layout.alignment: Qt.AlignHCenter
            }
            LabelText {
                visible: monitor.height >= 158
                text: Studio.unavailable || (Studio.readOnly ? "This cut has no clips." : "Drop footage here or create a scene in Motion Studio.")
                color: Theme.secondary
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                maximumLineCount: monitor.height < 224 ? 2 : 4
                Layout.fillWidth: true
            }
            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                visible: !Studio.readOnly
                Layout.topMargin: 6
                spacing: empty.tight ? 4 : 8
                Tool {
                    objectName: "addClip"
                    primary: true
                    small: empty.tight
                    glyph: Studio.unavailable ? "folder" : "plus"
                    text: Studio.unavailable ? "Locate original" : "Add a clip"
                    onClicked: viewer.shell.dialogs.pick(!!Studio.unavailable)
                }
                Tool {
                    id: designer
                    objectName: "createMotionFromEdit"
                    visible: !Studio.occupied
                    enabled: !Studio.busy
                    small: empty.tight
                    glyph: "spark"
                    text: "Motion Studio"
                    hint: "Design a scene locally, then insert it in your cut."
                    onClicked: viewer.shell.dialogs.openMotion()
                }
                Tool {
                    visible: !Studio.occupied
                    small: empty.tight
                    quiet: true
                    text: empty.tight ? "Sample" : "Try a sample"
                    hint: "Open the Golden Hour practice clip"
                    onClicked: Studio.trySample()
                }
            }
        }
    }
    // The whole film on one line, for when the timeline is out of sight.
    Item {
        id: scrub
        objectName: "reviewScrub"
        anchors.bottom: transport.top
        x: 10
        width: parent.width - 20
        height: visible ? 24 : 0
        visible: viewer.scrubbing
        readonly property int last: Math.max(1, Studio.duration - 1)
        readonly property var cuts: {
            const now = [Studio.revision, Studio.sequenceId];
            return visible && now ? Array.from(new Set(Studio.visibleParts(0, Studio.duration).filter(p => !p.audio && p.at > 0).map(p => p.at))) : [];
        }
        function frameAt(x) {
            return Math.max(0, Math.min(Studio.duration - 1, Math.round(x / width * last)));
        }
        Accessible.role: Accessible.Slider
        Accessible.name: "Film position, " + viewer.player.timecode
        Accessible.onIncreaseAction: viewer.player.step(1)
        Accessible.onDecreaseAction: viewer.player.step(-1)
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: 4
            radius: 2
            color: Theme.line
            Rectangle {
                visible: viewer.ranged
                x: viewer.loopStart / scrub.last * scrub.width
                width: (viewer.loopEnd - 1 - viewer.loopStart) / scrub.last * scrub.width
                height: parent.height
                color: Theme.teal
                opacity: .6
            }
            Rectangle {
                width: viewer.player.position / scrub.last * scrub.width
                height: parent.height
                radius: 2
                color: Theme.gold
                opacity: .7
            }
        }
        Repeater {
            model: scrub.cuts
            Rectangle {
                required property int modelData
                x: modelData / scrub.last * scrub.width
                anchors.verticalCenter: parent?.verticalCenter
                width: 1
                height: 12
                color: Theme.secondary
            }
        }
        Repeater {
            model: scrub.visible ? Studio.markers : []
            Rectangle {
                required property int modelData
                x: modelData / scrub.last * scrub.width - 3
                y: 1
                width: 6
                height: 6
                rotation: 45
                color: Theme.gold
            }
        }
        Rectangle {
            visible: viewer.comparing && viewer.heldAt >= 0 && viewer.heldCut === Studio.sequenceId
            x: viewer.heldAt / scrub.last * scrub.width - 1
            anchors.verticalCenter: parent.verticalCenter
            width: 2
            height: 16
            color: Theme.teal
        }
        Rectangle {
            x: viewer.player.position / scrub.last * scrub.width - width / 2
            anchors.verticalCenter: parent.verticalCenter
            width: 10
            height: 16
            radius: 3
            color: Theme.gold
        }
        MouseArea {
            id: scrubber
            anchors.fill: parent
            hoverEnabled: true
            preventStealing: true
            onPressed: event => viewer.player.seek(scrub.frameAt(event.x))
            onPositionChanged: event => {
                if (pressed)
                    viewer.player.seek(scrub.frameAt(event.x));
            }
        }
        Rectangle {
            visible: scrubber.containsMouse || scrubber.pressed
            x: Math.max(0, Math.min(scrub.width - width, scrubber.mouseX - width / 2))
            y: -height - 2
            width: under.implicitWidth + 14
            height: 22
            radius: 5
            color: "#e614161a"
            LabelText {
                id: under
                anchors.centerIn: parent
                font.family: Theme.mono
                font.pixelSize: 11
                text: viewer.timeText(scrub.frameAt(scrubber.mouseX))
            }
        }
    }
    Item {
        id: transport
        height: 47
        anchors.bottom: parent.bottom
        width: parent.width
        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 1
            color: Theme.panelBorder
        }
        // The film's own thread of light. It runs under the picture, never over it.
        Rectangle {
            objectName: "filmThread"
            visible: Studio.ready && Studio.duration > 1
            width: parent.width * Math.min(1, viewer.player.position / Math.max(1, Studio.duration - 1))
            height: 2
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Qt.alpha(Theme.gold, 0) }
                GradientStop { position: 1; color: Theme.gold }
            }
        }
        Row {
            anchors.left: parent.left
            anchors.leftMargin: viewer.tiny ? 7 : 14
            anchors.verticalCenter: parent.verticalCenter
            spacing: 10
            height: 30
            LabelText {
                objectName: "positionLabel"
                anchors.verticalCenter: parent.verticalCenter
                opacity: timeEntry.visible ? 0 : 1
                color: Studio.ready ? Theme.gold : Theme.muted
                text: viewer.timeText(viewer.player.position)
                font.family: Theme.mono
                font.pixelSize: viewer.tiny ? 12 : 14
                font.weight: Font.DemiBold
                TapHandler {
                    enabled: Studio.ready
                    onTapped: timeEntry.begin()
                }
                HoverHandler { enabled: Studio.ready; cursorShape: Qt.IBeamCursor }
                Hint { text: Studio.ready ? "Click to type a time: 00:00:04:00, 2.5s, 96f, or +12 and -1:00 to move from here." : "" }
            }
            Rectangle {
                visible: !viewer.narrow
                anchors.verticalCenter: parent.verticalCenter
                width: 1
                height: 13
                color: Theme.grip
            }
            LabelText {
                id: length
                objectName: "durationLabel"
                anchors.verticalCenter: parent.verticalCenter
                visible: !viewer.narrow
                text: viewer.countDown ? "−" + viewer.timeText(Math.max(0, Studio.duration - 1 - viewer.player.position))
                                       : viewer.timeText(Studio.duration)
                color: Theme.secondary
                font.family: Theme.mono
                font.pixelSize: 13
                TapHandler { onTapped: viewer.countDown = !viewer.countDown }
                Hint { text: viewer.countDown ? "Time left. Click for the length of the film." : "Length of the film. Click for the time left." }
            }
            Tool {
                objectName: "compareShortcut"
                visible: viewer.width >= 946 && Studio.ready
                anchors.verticalCenter: parent.verticalCenter
                small: true
                quiet: true
                active: viewer.comparing
                glyph: "image"
                iconSize: 15
                text: active ? "Release" : "Hold"
                hint: active ? "Release the reference picture" : "Hold the current picture for comparison  H"
                onClicked: viewer.comparing ? viewer.dropHeld() : viewer.hold()
            }
        }
        Field {
            id: timeEntry
            objectName: "timeEntry"
            visible: false
            z: 2
            anchors.left: parent.left
            anchors.leftMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            width: 140
            implicitHeight: 32
            padding: 6
            numeric: true
            property bool wrong: false
            color: wrong ? "#ff9d8f" : Theme.text
            Accessible.name: "Go to time"
            function begin() {
                viewer.player.pause();
                text = viewer.timeText(viewer.player.position);
                wrong = false;
                visible = true;
                forceActiveFocus(Qt.MouseFocusReason);
                selectAll();
            }
            onTextEdited: wrong = false
            onActiveFocusChanged: if (!activeFocus)
                visible = false
            onAccepted: {
                const frame = viewer.frameFor(text);
                wrong = frame < 0;
                if (wrong)
                    return selectAll();
                viewer.player.seek(frame);
                focus = false;
            }
        }
        Row {
            anchors.centerIn: parent
            spacing: viewer.narrow ? 2 : 8
            enabled: Studio.ready && !Studio.busy
            Tool {
                visible: !viewer.narrow
                glyph: "previous"
                hint: "Go to start  Home"
                quiet: true
                onClicked: viewer.player.seek(0)
            }
            Tool {
                objectName: "previousFrame"
                glyph: "back"
                hint: "Previous frame  ←"
                quiet: true
                onClicked: viewer.player.step(-1)
            }
            Tool {
                objectName: "playButton"
                glyph: viewer.player.playing ? "pause" : "play"
                hint: viewer.player.playing ? "Pause the preview.  Space" : "Play from the current frame.  Space"
                primary: true
                rounding: 18
                iconSize: 19
                onClicked: viewer.player.toggle()
            }
            Tool {
                objectName: "nextFrame"
                glyph: "forward"
                hint: "Next frame  →"
                quiet: true
                onClicked: viewer.player.step(1)
            }
            Tool {
                visible: !viewer.narrow
                glyph: "next"
                hint: "Go to end  End"
                quiet: true
                onClicked: viewer.player.seek(Studio.duration - 1)
            }
        }
        Row {
            anchors.right: parent.right
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            spacing: viewer.tiny ? 0 : 5
            Tool {
                objectName: "frameShape"
                visible: !viewer.narrow
                anchors.verticalCenter: parent.verticalCenter
                small: true
                quiet: true
                text: Studio.frame.label || "Frame"
                hint: "Choose the shape of the finished picture, such as 9:16 for a phone."
                enabled: Studio.ready && !Studio.busy
                onClicked: viewer.shell.dialogs.frameShape()
            }
            Tool {
                id: reviewButton
                objectName: "reviewButton"
                anchors.verticalCenter: parent.verticalCenter
                small: viewer.tiny
                glyph: "settings"
                hint: "Review tools: guides, compare, zoom and exact times."
                quiet: true
                active: viewer.aided
                enabled: Studio.ready
                onClicked: review.opened ? review.close() : review.open()
            }
            Tool {
                objectName: "muteViewer"
                anchors.verticalCenter: parent.verticalCenter
                small: viewer.tiny
                enabled: Studio.ready && Studio.hasAudio
                glyph: !Studio.hasAudio || viewer.player.muted ? "muted" : "volume"
                hint: !Studio.hasAudio ? "Add a clip with sound to use the preview mute button."
                      : viewer.player.muted ? "Unmute preview  U" : "Mute preview  U"
                quiet: true
                onClicked: viewer.player.muted = !viewer.player.muted
            }
            Tool {
                objectName: "focusViewer"
                anchors.verticalCenter: parent.verticalCenter
                small: viewer.tiny
                visible: !viewer.floating && viewer.shell.editRoom
                glyph: viewer.shell.focusedViewer ? "collapse" : "expand"
                hint: viewer.shell.focusedViewer ? "Return to timeline  F" : "Focus viewer  F"
                quiet: true
                onClicked: viewer.shell.focusedViewer = !viewer.shell.focusedViewer
            }
        }
    }

    onDetachedChanged: review.close()
    onVisibleChanged: if (!visible)
        review.close()
    Popup {
        id: review
        parent: reviewButton
        readonly property real room: (reviewButton.Window.window?.height ?? 600) - 16
        x: parent.width - width
        y: -height - 10
        width: 326
        height: Math.min(room, tools.implicitHeight + 24)
        margins: 8
        padding: 12
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        onAboutToShow: Theme.openMenu = review
        onAboutToHide: if (Theme.openMenu === review)
            Theme.openMenu = null
        background: Rectangle {
            radius: 10
            color: Theme.tools
            border.color: Theme.line
        }
        contentItem: Flickable {
            objectName: "reviewPanel"
            clip: true
            contentHeight: tools.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: tools.implicitHeight > review.availableHeight ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }
            ColumnLayout {
                id: tools
                width: parent.width - 8
                spacing: 5
                RowLayout {
                    LabelText {
                        text: "Review tools"
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                    }
                    Chip {
                        objectName: "resetReview"
                        quiet: true
                        text: "Reset"
                        hint: "Turn off every guide, comparison and zoom."
                        enabled: viewer.aided || viewer.scrubChoice !== null
                        onClicked: viewer.reset()
                    }
                    Tool {
                        objectName: "closeReview"
                        small: true
                        quiet: true
                        iconSize: 14
                        glyph: "close"
                        hint: "Close review tools"
                        onClicked: review.close()
                    }
                }
                Heading { text: "Compare" }
                Chips {
                    Chip {
                        objectName: "holdFrame"
                        glyph: "image"
                        iconSize: 14
                        text: viewer.comparing ? "Hold this frame instead" : "Hold this frame"
                        hint: "Keep this picture and compare it with any other moment or cut.  H"
                        onClicked: {
                            viewer.hold();
                            review.close();
                        }
                    }
                    Chip {
                        visible: viewer.comparing
                        text: "Stop comparing"
                        onClicked: viewer.dropHeld()
                    }
                }
                Slider {
                    id: mixer
                    visible: viewer.comparing && viewer.comparison === "mix"
                    Layout.fillWidth: true
                    value: viewer.mix
                    onMoved: viewer.mix = value
                    Accessible.name: "Held frame strength"
                    Hint { enabled: !mixer.pressed; text: "How strongly the held frame shows." }
                }
                Heading { text: "Zoom" }
                Chips {
                    Repeater {
                        model: [1, 2, 4, 8]
                        Chip {
                            required property int modelData
                            objectName: "zoom-" + modelData
                            text: modelData === 1 ? "Fit" : modelData + "×"
                            hint: modelData === 1 ? "Show the whole picture.  Z" : Theme.keys("Look closer. Drag to move. ⌘-scroll or pinch also zooms.")
                            active: Math.abs(viewer.zoom - modelData) < .01
                            onClicked: viewer.zoomTo(modelData)
                        }
                    }
                    Chip {
                        objectName: "mirror"
                        text: "Mirror"
                        hint: "Flip the view to see the composition fresh. The film stays as it is."
                        active: viewer.mirrored
                        onClicked: {
                            viewer.mirrored = !viewer.mirrored;
                            viewer.middle = Qt.point(1 - viewer.center.x, viewer.center.y);
                        }
                    }
                }
                Heading { text: "Guides" }
                Chips {
                    Chip {
                        objectName: "guide-safe"
                        text: "Safe areas"
                        hint: "Keep action inside 93% and titles inside 90% of the frame."
                        active: viewer.shell.safeAreas
                        onClicked: viewer.shell.safeAreas = !viewer.shell.safeAreas
                    }
                    Repeater {
                        model: [["thirds", "Thirds", "Divide the frame into nine equal parts."], ["center", "Center", "Mark the middle of the frame."],
                            ["diagonals", "Diagonals", "Lines from corner to corner."]]
                        Chip {
                            required property var modelData
                            objectName: "guide-" + modelData[0]
                            text: modelData[1]
                            hint: modelData[2]
                            active: viewer.guides.includes(modelData[0])
                            onClicked: viewer.toggleGuide(modelData[0])
                        }
                    }
                }
                Heading { text: "Preview a crop" }
                Chips {
                    Repeater {
                        model: viewer.crops
                        Chip {
                            required property string modelData
                            objectName: "crop-" + modelData
                            text: modelData
                            hint: "Dim what a centered " + modelData + " crop would lose. The film stays as it is."
                            active: viewer.crop === modelData
                            onClicked: viewer.crop = active ? "" : modelData
                        }
                    }
                }
                Heading { text: "Playback" }
                Chips {
                    Chip {
                        objectName: "loop"
                        glyph: "clockwise"
                        iconSize: 13
                        text: viewer.ranged ? "Loop In to Out" : "Loop"
                        hint: "Repeat the film, or the range between In and Out.  I and O set the range."
                        active: viewer.looping
                        onClicked: viewer.looping = !viewer.looping
                    }
                    Chip {
                        objectName: "scrubToggle"
                        text: "Scrub bar"
                        hint: "Show cuts, markers and position under the picture. It appears by itself in focus and in a separate window."
                        active: viewer.scrubbing
                        onClicked: viewer.scrubChoice = !viewer.scrubbing
                    }
                    Chip {
                        text: "Previous cut"
                        hint: "Go to the previous cut.  ↑"
                        onClicked: Studio.seekCut(-1)
                    }
                    Chip {
                        text: "Next cut"
                        hint: "Go to the next cut.  ↓"
                        onClicked: Studio.seekCut(1)
                    }
                }
                Heading { text: "Notes" }
                Chips {
                    Chip {
                        objectName: "addReviewMarker"
                        glyph: "marker"
                        iconSize: 13
                        // Reading the markers keeps this up to date.
                        text: Studio.markers.includes(viewer.player.position) ? "Remove marker" : "Add marker"
                        hint: "Mark this frame to come back to it.  M"
                        enabled: !Studio.readOnly && !Studio.busy
                        onClicked: Studio.markAt(viewer.player.position)
                    }
                    Chip {
                        text: "Previous"
                        hint: Theme.keys("Go to the previous marker.  ⌥M")
                        enabled: Studio.markers.length > 0
                        onClicked: Studio.seekMarker(-1)
                    }
                    Chip {
                        objectName: "nextMarker"
                        text: "Next"
                        hint: Theme.keys("Go to the next marker.  ⇧M")
                        enabled: Studio.markers.length > 0
                        onClicked: Studio.seekMarker(1)
                    }
                    Chip {
                        text: "Save still…"
                        hint: "Save the current frame as a picture, without guides."
                        onClicked: {
                            review.close();
                            viewer.shell.dialogs.saveStill();
                        }
                    }
                }
                Heading { text: "Display" }
                Chips {
                    Repeater {
                        model: [["timecode", "Timecode"], ["frames", "Frames"], ["seconds", "Seconds"]]
                        Chip {
                            required property var modelData
                            objectName: "unit-" + modelData[0]
                            text: modelData[1]
                            hint: "Show and type times as " + modelData[0] + "."
                            active: viewer.units === modelData[0]
                            onClicked: viewer.units = modelData[0]
                        }
                    }
                    Chip {
                        objectName: "clip-info"
                        text: "Clip info"
                        hint: "Name the clip and frame on the monitor. It is never exported."
                        active: viewer.clipInfo
                        onClicked: viewer.clipInfo = !viewer.clipInfo
                    }
                    Chip {
                        objectName: "surround"
                        text: "Surround: " + viewer.surrounds[viewer.surround][0]
                        hint: "Judge brightness against a dark, gray or white surround."
                        active: viewer.surround > 0
                        onClicked: viewer.surround = (viewer.surround + 1) % viewer.surrounds.length
                    }
                }
            }
        }
    }
}
