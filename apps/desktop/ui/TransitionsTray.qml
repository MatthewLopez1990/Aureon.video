pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: tray
    required property var shell
    property bool horizontal: true
    property real defaultSeconds: 0.5
    property bool linkHandles: false
    signal linkHandlesToggled(bool linked)

    readonly property int defaultFrames: Math.max(1, Math.round(defaultSeconds * Math.max(1, Studio.fps || 24)))
    readonly property var items: [
        { kind: "av-fade-in", label: "Fade In", sub: "A/V", group: "both", icon: "fadeIn" },
        { kind: "av-fade-out", label: "Fade Out", sub: "A/V", group: "both", icon: "fadeOut" },
        { kind: "av-fade-both", label: "Fade Both", sub: "A/V", group: "both", icon: "fadeBoth" },
        { kind: "av-dissolve", label: "Dissolve", sub: "A/V", group: "both", icon: "dissolve" },
        { kind: "video-fade-in", label: "Fade In", sub: "Video", group: "video", icon: "fadeIn" },
        { kind: "video-fade-out", label: "Fade Out", sub: "Video", group: "video", icon: "fadeOut" },
        { kind: "video-fade-both", label: "Fade Both", sub: "Video", group: "video", icon: "fadeBoth" },
        { kind: "video-dissolve", label: "Dissolve", sub: "Video", group: "video", icon: "dissolve" },
        { kind: "audio-fade-in", label: "Fade In", sub: "Audio", group: "audio", icon: "fadeIn" },
        { kind: "audio-fade-out", label: "Fade Out", sub: "Audio", group: "audio", icon: "fadeOut" },
        { kind: "audio-fade-both", label: "Fade Both", sub: "Audio", group: "audio", icon: "fadeBoth" },
        { kind: "audio-crossfade", label: "Crossfade", sub: "Audio", group: "audio", icon: "dissolve" }
    ]

    function accentFor(group) {
        return group === "audio" ? Theme.teal : group === "video" ? Theme.ice : Theme.text;
    }
    function applyOrWarn(kind) {
        if (!Studio.canTrim || Studio.busy)
            return tray.shell.tell("Select an unlocked clip to apply a fade or transition.");
        Studio.applyTransition(Studio.selectedId, kind, "", tray.defaultFrames);
    }

    color: horizontal ? Theme.well : "transparent"
    border.width: horizontal ? 1 : 0
    border.color: Theme.line
    radius: horizontal ? 0 : 8
    implicitHeight: horizontal ? 66 : 360

    component Card: Rectangle {
        id: card
        required property var spec
        property bool compactCard: false
        readonly property color accent: tray.accentFor(spec.group)
        objectName: "transition-" + spec.kind
        implicitWidth: compactCard ? 98 : 100
        implicitHeight: compactCard ? 44 : 34
        radius: 6
        color: mouse.pressed ? Theme.raised : mouse.containsMouse ? Theme.hover : "transparent"
        border.width: activeFocus ? 2 : 0
        border.color: Theme.focus
        Behavior on color { ColorAnimation { duration: Theme.feedbackMs } }
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: spec.label + ", " + spec.sub
        Accessible.onPressAction: tray.applyOrWarn(spec.kind)
        Keys.onReturnPressed: tray.applyOrWarn(spec.kind)
        Keys.onEnterPressed: tray.applyOrWarn(spec.kind)

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 6
            anchors.rightMargin: 3
            spacing: 6
            Canvas {
                Layout.preferredWidth: 26
                Layout.preferredHeight: 24
                onPaint: {
                    const ctx = getContext("2d");
                    ctx.clearRect(0, 0, width, height);
                    const icon = card.spec.icon;
                    const drawShape = (stroke, fill, yOff, h) => {
                        ctx.fillStyle = fill;
                        ctx.strokeStyle = stroke;
                        ctx.lineWidth = 1.6;
                        if (icon === "fadeIn") {
                            ctx.beginPath();
                            ctx.moveTo(1, yOff + h);
                            ctx.lineTo(width - 1, yOff);
                            ctx.lineTo(width - 1, yOff + h);
                            ctx.closePath();
                            ctx.fill();
                            ctx.beginPath();
                            ctx.moveTo(1, yOff + h);
                            ctx.lineTo(width - 1, yOff);
                            ctx.stroke();
                        } else if (icon === "fadeOut") {
                            ctx.beginPath();
                            ctx.moveTo(1, yOff);
                            ctx.lineTo(width - 1, yOff + h);
                            ctx.lineTo(1, yOff + h);
                            ctx.closePath();
                            ctx.fill();
                            ctx.beginPath();
                            ctx.moveTo(1, yOff);
                            ctx.lineTo(width - 1, yOff + h);
                            ctx.stroke();
                        } else if (icon === "fadeBoth") {
                            ctx.beginPath();
                            ctx.moveTo(1, yOff + h);
                            ctx.lineTo(width * 0.3, yOff);
                            ctx.lineTo(width * 0.7, yOff);
                            ctx.lineTo(width - 1, yOff + h);
                            ctx.closePath();
                            ctx.fill();
                            ctx.stroke();
                        } else {
                            ctx.beginPath();
                            ctx.moveTo(1, yOff + h);
                            ctx.lineTo(width - 1, yOff);
                            ctx.lineTo(width - 1, yOff + h);
                            ctx.lineTo(1, yOff);
                            ctx.closePath();
                            ctx.fill();
                            ctx.stroke();
                        }
                    };
                    const inks = card.spec.group === "both" ? [Theme.ice, Theme.teal] : [card.accent];
                    const tall = inks.length > 1 ? 9 : 18;
                    inks.forEach((ink, i) => drawShape(ink, Qt.alpha(ink, .24), 2 + 11 * i, tall));
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                LabelText {
                    text: card.spec.label
                    font.pixelSize: 11
                    font.weight: Font.Medium
                    Layout.fillWidth: true
                }
                LabelText {
                    visible: card.compactCard // The drawer names each group once instead.
                    text: card.spec.sub
                    font.pixelSize: 10
                    color: card.accent
                }
            }
        }

        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            preventStealing: true
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            property real startX: 0
            property real startY: 0
            property bool dragged: false
            onPressed: event => {
                startX = event.x;
                startY = event.y;
                dragged = false;
            }
            onPositionChanged: event => {
                if (!pressed)
                    return;
                if (!dragged && (Math.abs(event.x - startX) > 5 || Math.abs(event.y - startY) > 5)) {
                    dragged = true;
                    tray.shell.draggingTransition = {
                        kind: card.spec.kind,
                        label: card.spec.label,
                        sub: card.spec.sub,
                        group: card.spec.group,
                        icon: card.spec.icon,
                        frames: tray.defaultFrames
                    };
                }
                if (dragged) {
                    const pt = mapToItem(null, event.x, event.y);
                    tray.shell.transitionDragWindow = card.Window.window;
                    tray.shell.transitionDragScenePos = pt;
                    tray.shell.transitionDragGlobalPos = mapToGlobal(event.x, event.y);
                }
            }
            onReleased: event => {
                if (dragged) {
                    tray.shell.transitionDragWindow = card.Window.window;
                    tray.shell.transitionDragScenePos = mapToItem(null, event.x, event.y);
                    tray.shell.transitionDragGlobalPos = mapToGlobal(event.x, event.y);
                    tray.shell.finishTransitionDrag();
                    dragged = false;
                } else {
                    tray.applyOrWarn(card.spec.kind);
                }
            }
            onCanceled: {
                dragged = false;
                tray.shell.clearTransitionDrag();
            }
            Hint {
                enabled: !mouse.pressed
                text: "Drag onto a timeline clip or cut, or click to apply (" + tray.defaultSeconds + " s)."
            }
        }
    }

    // Horizontal docked strip right above timeline tracks.
    RowLayout {
        visible: tray.horizontal
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        spacing: 8

        ColumnLayout {
            spacing: 2
            Layout.fillWidth: false
            Layout.preferredWidth: 156
            Layout.maximumWidth: 156
            RowLayout {
                spacing: 3
                Repeater {
                    model: [[0.25, "¼"], [0.5, "½"], [1, "1"], [2, "2"]]
                    Tool {
                        required property var modelData
                        small: true
                        quiet: !active
                        active: Math.abs(tray.defaultSeconds - modelData[0]) < 0.01
                        text: modelData[1] + "s"
                        padding: 4
                        onClicked: tray.defaultSeconds = modelData[0]
                    }
                }
            }
            Tool {
                objectName: "linkFadeHandles"
                small: true
                quiet: !active
                active: tray.linkHandles
                glyph: active ? "link" : "unlink"
                iconSize: 12
                text: active ? "Handles linked" : "Separate handles"
                Layout.fillWidth: true
                hint: active ? "Dragging a clip fade corner changes both video and audio." : "Dragging a clip fade corner changes video or audio separately."
                onClicked: tray.linkHandlesToggled(!tray.linkHandles)
            }
        }

        Rectangle {
            Layout.preferredWidth: 1
            Layout.fillHeight: true
            Layout.topMargin: 8
            Layout.bottomMargin: 8
            color: Theme.line
        }

        Flickable {
            Layout.fillWidth: true
            Layout.minimumWidth: 100
            Layout.fillHeight: true
            contentWidth: stripRow.implicitWidth
            contentHeight: height
            clip: true
            interactive: contentWidth > width && !tray.shell.draggingTransition
            boundsBehavior: Flickable.StopAtBounds
            Row {
                id: stripRow
                anchors.verticalCenter: parent.verticalCenter
                spacing: 1
                Repeater {
                    model: tray.items
                    Card {
                        required property var modelData
                        spec: modelData
                        compactCard: true
                    }
                }
            }
        }
    }

    // Vertical categorized drawer (inside Project Bin Transitions tab).
    ScrollView {
        visible: !tray.horizontal
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true
        ColumnLayout {
            width: parent.width - 4
            spacing: 10
            LabelText {
                text: "Drag any fade or dissolve onto a clip edge or cut, or click to apply."
                color: Theme.secondary
                font.pixelSize: 11
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                LabelText { text: "Length"; font.pixelSize: 11; color: Theme.muted }
                Repeater {
                    model: [[0.25, "¼s"], [0.5, "½s"], [1, "1s"], [2, "2s"]]
                    Tool {
                        required property var modelData
                        small: true
                        quiet: !active
                        active: Math.abs(tray.defaultSeconds - modelData[0]) < 0.01
                        text: modelData[1]
                        Layout.fillWidth: true
                        onClicked: tray.defaultSeconds = modelData[0]
                    }
                }
            }
            Tool {
                small: true
                quiet: !active
                active: tray.linkHandles
                glyph: active ? "link" : "unlink"
                text: active ? "Link fade handles (A/V)" : "Separate fade handles"
                Layout.fillWidth: true
                onClicked: tray.linkHandlesToggled(!tray.linkHandles)
            }
            Repeater {
                model: [
                    { group: "both", heading: "Video and audio" },
                    { group: "video", heading: "Video" },
                    { group: "audio", heading: "Audio" }
                ]
                ColumnLayout {
                    id: section
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 3
                    LabelText {
                        text: section.modelData.heading
                        color: tray.accentFor(section.modelData.group)
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    GridLayout {
                        columns: 2
                        columnSpacing: 2
                        rowSpacing: 1
                        uniformCellWidths: true
                        Layout.fillWidth: true
                        Repeater {
                            model: tray.items.filter(it => it.group === section.modelData.group)
                            Card {
                                required property var modelData
                                spec: modelData
                                Layout.fillWidth: true
                            }
                        }
                    }
                }
            }
        }
    }
}
