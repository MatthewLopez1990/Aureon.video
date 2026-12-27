pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtCore

ColumnLayout {
    id: grade
    required property var shell
    readonly property var part: Studio.selectedPart
    readonly property bool picture: Studio.selected && !!part.picture
    readonly property bool editable: picture && Studio.canTrim && !Studio.busy
    property string page: "Basic"
    property bool fine: false
    property bool comparing: false
    // Per control: property, label, bounds, neutral value and optional unit.
    readonly property var controls: [
        ["exposure", "Exposure", -4, 4, 0, " EV"],
        ["contrast", "Contrast", 0, 3, 1],
        ["warmth", "Temperature", -1, 1, 0],
        ["saturation", "Saturation", 0, 3, 1],
        ["midtones", "Midtone curve", -1, 1, 0],
        ["shadows", "Shadows", -1, 1, 0],
        ["highlights", "Highlights", -1, 1, 0],
        ["blacks", "Black level", -1, 1, 0],
        ["whites", "White level", -1, 1, 0],
        ["tint", "Tint · green to magenta", -1, 1, 0]
    ]
    readonly property var neutral: legal({})
    readonly property var current: legal(part)
    readonly property bool graded: key(current) !== key(neutral)
    readonly property var starters: [
        ["Soft film", { contrast: .88, saturation: .88, blacks: .35, highlights: -.2, warmth: .06 }],
        ["Golden hour", { exposure: .1, warmth: .32, saturation: 1.1, shadows: .1, tint: .03 }],
        ["Moonlit", { exposure: -.55, contrast: 1.08, warmth: -.32, saturation: .72 }],
        ["Punch", { contrast: 1.2, saturation: 1.22, blacks: -.2, whites: .15 }],
        ["Bleach", { contrast: 1.3, saturation: .42, highlights: .12 }],
        ["Mono", { contrast: 1.12, saturation: 0 }]
    ]
    // For each clip this session: the look that strength scales, and versions A and B.
    property var memory: ({})
    property var base: neutral
    property string version: "A"
    property var copied: null
    // Looks kept between projects.
    readonly property int lookLimit: 24
    property var looks: []
    property var forgotten: null
    // Measuring needs a finished frame of this clip on screen.
    readonly property bool aimed: picture && Studio.ready && Studio.player.position >= part.at
                                  && Studio.player.position < part.at + part.frames
    readonly property bool measurable: aimed && editable && !comparing
    spacing: 8

    // A complete grade, with anything missing or impossible replaced.
    function legal(values) {
        const result = {};
        for (const [name, , low, high, plain] of controls) {
            const value = values?.[name];
            result[name] = typeof value === "number" && isFinite(value) ?
                        Math.round(Math.max(low, Math.min(high, value)) * 10000) / 10000 : plain;
        }
        return result;
    }
    function key(values) {
        return controls.map(control => values[control[0]]).join("|");
    }
    function blend(look, amount) {
        const result = {};
        for (const [name, , , , plain] of controls)
            result[name] = plain + (look[name] - plain) * amount;
        return legal(result);
    }
    function changes(from, to) {
        return controls.slice(from, to).filter(control => current[control[0]] !== control[4]).length;
    }
    function commit(values) {
        const next = legal(values);
        if (editable && key(next) !== key(current))
            Studio.setGrade(part.id, next);
    }
    function apply(name, value) {
        commit(Object.assign({}, current, { [name]: value }));
    }
    function reset() {
        commit(neutral);
    }

    // Undo, redo and other panels also change the grade, so recognize where it has been.
    function follow() {
        if (comparing)
            compare(false);
        if (!picture)
            return;
        const look = legal(part);
        const now = key(look);
        const kept = memory[part.id] || { base: look, amounts: {}, versions: {}, active: "A" };
        if (kept.amounts[now] === undefined) {
            kept.base = look;
            kept.amounts = { [now]: 100 };
        }
        const other = kept.active === "A" ? "B" : "A";
        const active = kept.versions[kept.active];
        if (active && key(active) !== now && kept.versions[other] && key(kept.versions[other]) === now)
            kept.active = other;
        else
            kept.versions[kept.active] = look;
        memory[part.id] = kept;
        base = kept.base;
        version = kept.active;
        strength.value = kept.amounts[now];
    }
    function setStrength(percent) {
        const next = blend(base, percent / 100);
        memory[part.id].amounts[key(next)] = percent;
        commit(next);
    }
    function useVersion(name) {
        const kept = memory[part.id];
        if (!editable || kept.active === name)
            return;
        kept.versions[name] = kept.versions[name] || current;
        kept.active = version = name;
        commit(kept.versions[name]);
    }

    function compare(before) {
        if (before === comparing || (before && !aimed))
            return;
        comparing = before;
        if (before)
            Studio.previewEdge(Studio.player.position - part.at);
        else
            Studio.player.seek(Studio.player.position);
    }

    function readLooks() {
        try {
            const list = JSON.parse(saved.looks);
            looks = list.filter(look => look && typeof look.name === "string" && look.name)
                        .slice(0, lookLimit).map(look => ({ name: look.name, grade: legal(look.grade) }));
        } catch (problem) {
            looks = [];
        }
    }
    function keepLooks(list) {
        looks = list;
        saved.looks = JSON.stringify(list);
    }
    function saveLook(wanted) {
        let name = wanted.trim();
        for (let i = 1; !name; ++i)
            if (!looks.some(look => look.name === "Look " + i))
                name = "Look " + i;
        const at = looks.findIndex(look => look.name.toLowerCase() === name.toLowerCase());
        const list = looks.slice();
        if (at < 0 && list.length >= lookLimit)
            return shell.tell("Remove a saved look to make room for another.");
        list.splice(at < 0 ? list.length : at, at < 0 ? 0 : 1, { name, grade: current });
        keepLooks(list);
        forgotten = null;
        lookName.clear();
        lookName.focus = false; // Give the editing keys back.
        shell.tell((at < 0 ? "Saved look " : "Updated look ") + name);
    }
    function forget(index) {
        forgotten = { index, look: looks[index] };
        keepLooks(looks.filter((look, i) => i !== index));
    }
    function restore() {
        const list = looks.slice();
        list.splice(forgotten.index, 0, forgotten.look);
        keepLooks(list);
        forgotten = null;
    }

    // Solve for the settings that move what the scopes read now to the target. The contrast, exposure,
    // temperature and tint steps mirror the ones the picture goes through.
    function solve(seen, target, light, color) {
        const next = Object.assign({}, current);
        const bound = (value, low, high) => Math.max(low, Math.min(high, value));
        let gain = 1;
        if (light && current.contrast > .05 && seen.high - seen.low > 8) {
            const low = (seen.low - 127.5) / current.contrast + 127.5;
            const high = (seen.high - 127.5) / current.contrast + 127.5;
            const stretch = (target.high - target.low) / (high - low);
            next.contrast = bound((low * stretch - target.low + 127.5) / 127.5, .5, 2);
            const lift = (target.low + target.high - 255 + 255 * next.contrast) / (Math.max(8, low + high) * next.contrast);
            next.exposure = bound(current.exposure + Math.log2(bound(lift, .25, 4)), -4, 4);
            gain = next.contrast / current.contrast * Math.pow(2, next.exposure - current.exposure);
        }
        if (color && current.saturation > .05) {
            const warm = 76 * current.saturation, magenta = 48 * current.saturation;
            next.warmth = (target.warm - (seen.warm - warm * current.warmth) * gain) / warm;
            next.tint = (target.magenta - (seen.magenta - magenta * current.tint) * gain) / magenta;
        }
        return next;
    }
    function correct(light, color, reference) {
        const player = Studio.player;
        player.pause();
        const settled = player.presented === player.position || player.presented === player.position + Studio.first;
        const bins = scopes.currentBins();
        const [seen, target] = reference ? scopes.measurePair(bins, reference) :
                                           [scopes.measure(bins), { low: 14, high: 238, warm: 0, magenta: 0 }];
        if (!measurable || !settled || !seen)
            return shell.tell("Wait for this frame to appear, then try again.");
        const next = legal(solve(seen, target, light, color));
        if (key(next) === key(current))
            return shell.tell("This frame already matches.");
        commit(next);
    }

    onPartChanged: follow()
    onVisibleChanged: if (!visible)
                          compare(false)
    onPageChanged: scroll.contentItem.contentY = 0
    Component.onCompleted: {
        readLooks();
        follow();
    }
    Connections {
        target: Studio.player
        // Seeking and playing already bring back the graded picture.
        function onMoved() {
            grade.comparing = false;
        }
    }
    Settings {
        id: saved
        category: "color/v1"
        location: Studio.layoutFile
        property string looks: "[]"
    }

    // A page name with a line of light under the open one.
    component PageTool: PageTab {
        required property string name
        property int changed: 0
        text: name + (changed ? " · " + changed : "")
        padding: 6
        Layout.fillWidth: true
        active: grade.page === name
        onClicked: grade.page = name
    }
    component Small: Tool {
        small: true
        padding: 7
        enabled: grade.editable
    }
    component Line: RowLayout {
        id: line
        required property string title
        Layout.fillWidth: true
        spacing: 4
        LabelText {
            text: line.title
            color: Theme.muted
            font.pixelSize: 11
            Layout.preferredWidth: 44
        }
    }

    RowLayout {
        Layout.fillWidth: true
        LabelText {
            Layout.fillWidth: true
            text: grade.picture ? Studio.sourceName : "No picture selected"
            color: grade.picture ? Theme.text : Theme.secondary
            font.pixelSize: 12
            font.weight: Font.Medium
        }
        Tool {
            objectName: "compareGrade"
            text: "Before"
            small: true
            enabled: grade.aimed && !Studio.busy
            active: grade.comparing
            hint: grade.comparing ? "Return to the graded picture." :
                                    "Show this frame of the original in the viewer, before color, motion and graphics."
            onClicked: grade.compare(!grade.comparing)
        }
        Tool {
            text: "Scopes"
            objectName: "showScopes"
            glyph: "color"
            small: true
            active: grade.shell.isShown("scopes")
            onClicked: grade.shell.togglePanel("scopes")
        }
    }
    LivePanel {
        id: scopesPanel
        shell: grade.shell
        panelId: "scopes"
        ownHeader: true
        Layout.fillWidth: true
        Layout.preferredHeight: Math.min(180, Math.max(104, grade.height - 319))
        visible: !detached && grade.shell.prefs.scopes
        Scopes {
            id: scopes
            anchors.fill: parent
            shell: grade.shell
        }
    }
    SetupNote {
        visible: !grade.picture || !Studio.canTrim
        text: grade.picture ? "Unlock the picture track to change this clip." :
                              "Select a video clip in the timeline to adjust its color."
    }
    RowLayout {
        visible: grade.picture
        Layout.fillWidth: true
        spacing: 0
        PageTool {
            objectName: "basicColor"
            name: "Basic"
            changed: grade.changes(0, 5)
            hint: "Exposure, contrast, temperature, saturation and midtones. The number counts changed controls."
        }
        PageTool {
            objectName: "advancedColor"
            name: "Advanced"
            changed: grade.changes(5, 10)
            hint: "Shadows, highlights, black and white levels and tint. The number counts changed controls."
        }
        PageTool {
            objectName: "looksColor"
            name: "Looks"
            hint: "Ready-made and saved looks, strength, versions and matching between shots."
        }
        Tool {
            objectName: "fineColor"
            text: "Fine"
            small: true
            quiet: true
            padding: 6
            Layout.leftMargin: 4
            active: grade.fine
            hint: "Move every slider ten times more precisely around its current value."
            onClicked: grade.fine = !grade.fine
        }
    }
    ScrollView {
        id: scroll
        readonly property bool tight: height < 253
        ScrollBar.vertical.policy: contentHeight > availableHeight ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded
        Layout.fillHeight: true
        Layout.fillWidth: true
        contentWidth: availableWidth
        clip: true
        ColumnLayout {
            width: scroll.availableWidth - 8
            spacing: scroll.tight ? 3 : 8
            visible: grade.picture
            Repeater {
                model: grade.controls
                Item {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property string key: modelData[0]
                    readonly property real reach: (modelData[3] - modelData[2]) / 20
                    // The value fine mode is centered on.
                    property real center: modelData[4]
                    property bool typing: false
                    visible: grade.page === (index < 5 ? "Basic" : "Advanced")
                    Layout.fillWidth: true
                    implicitHeight: title.height + knob.height
                    readonly property bool changed: grade.current[key] !== modelData[4]
                    // What each direction does to the picture. Fine mode shows too little of the range to say.
                    readonly property var shades: grade.fine ? null : ({
                        exposure: ["#33363D", "#85888E", "#D8D9DC"],
                        warmth: ["#5B8DD0", "#85888E", "#DFA25A"],
                        saturation: ["#85888E", "#A3837A", "#C97B66"],
                        tint: ["#5FA873", "#85888E", "#BE6FAE"]
                    })[key] ?? null
                    function sync() {
                        center = grade.part[key] ?? modelData[4];
                        knob.value = center;
                    }
                    // Accept a plain number, with or without the control's unit.
                    function enter(text) {
                        const number = text.replace(String(modelData[5] || "").trim(), "").replace(",", ".").trim();
                        if (!/^[+-]?(\d+\.?\d*|\.\d+)$/.test(number))
                            return grade.shell.tell("Type a number from " + modelData[2] + " to " + modelData[3] + ".");
                        typing = false;
                        grade.apply(key, Number(number));
                    }
                    onVisibleChanged: typing = false
                    Component.onCompleted: sync()
                    Connections {
                        target: Studio
                        function onChanged() {
                            row.typing = false;
                            row.sync();
                        }
                    }
                    LabelText {
                        id: title
                        width: parent.width - number.width - plain.width
                        height: 16
                        text: row.modelData[1]
                        font.pixelSize: 12
                        color: row.changed ? Theme.text : Theme.secondary
                    }
                    Slider {
                        id: knob
                        objectName: "color-" + row.key
                        readonly property string hint: Theme.adjustments[row.modelData[1]] + " Drag or use the arrow keys."
                        readonly property real origin: (row.modelData[4] - from) / (to - from)
                        anchors.top: title.bottom
                        width: parent.width
                        height: scroll.tight ? 18 : 24
                        from: grade.fine ? Math.max(row.modelData[2], row.center - row.reach) : row.modelData[2]
                        to: grade.fine ? Math.min(row.modelData[3], row.center + row.reach) : row.modelData[3]
                        stepSize: (row.key === "exposure" ? .05 : .01) / (grade.fine ? 10 : 1)
                        enabled: grade.editable
                        Accessible.name: row.modelData[1]
                        Accessible.description: hint
                        Hint { text: knob.hint; preferBelow: true }
                        onMoved: if (!pressed)
                                     saveKeys.restart()
                        onPressedChanged: if (!pressed) {
                                              saveKeys.stop();
                                              grade.apply(row.key, value);
                                          }
                        Timer {
                            id: saveKeys
                            interval: 180
                            onTriggered: grade.apply(row.key, knob.value)
                        }
                        background: Item {
                            x: knob.leftPadding
                            y: knob.height / 2 - 2
                            width: knob.availableWidth
                            height: 4
                            opacity: knob.enabled ? 1 : .38
                            Rectangle {
                                anchors.fill: parent
                                radius: 2
                                color: Theme.grip
                                gradient: row.shades ? shading : null
                                Gradient {
                                    id: shading
                                    orientation: Gradient.Horizontal
                                    GradientStop { position: 0; color: row.shades?.[0] ?? Theme.grip }
                                    GradientStop { position: .5; color: row.shades?.[1] ?? Theme.grip }
                                    GradientStop { position: 1; color: row.shades?.[2] ?? Theme.grip }
                                }
                            }
                            // From the untouched value to here, so the length is the size of the change.
                            Rectangle {
                                readonly property real start: Math.max(0, Math.min(1, knob.origin))
                                visible: !row.shades
                                x: parent.width * Math.min(start, knob.visualPosition)
                                width: parent.width * Math.abs(knob.visualPosition - start)
                                height: 4
                                radius: 2
                                color: Theme.gold
                            }
                            Rectangle {
                                visible: knob.origin >= 0 && knob.origin <= 1
                                x: Math.round(parent.width * knob.origin)
                                y: -3
                                width: 1
                                height: 10
                                color: Theme.muted
                            }
                        }
                        handle: Rectangle {
                            x: knob.leftPadding + knob.visualPosition * (knob.availableWidth - width)
                            y: (knob.height - height) / 2
                            width: 12
                            height: 12
                            radius: 6
                            color: knob.pressed || knob.hovered ? Theme.gold : knob.enabled ? Theme.text : Theme.muted
                            border.width: knob.visualFocus ? 3 : 2
                            border.color: knob.visualFocus ? Theme.focus : Theme.tools
                        }
                    }
                    AbstractButton {
                        id: plain
                        objectName: "neutral-" + row.key
                        anchors.right: number.left
                        width: 18
                        height: 16
                        visible: !row.typing && row.changed
                        enabled: grade.editable
                        focusPolicy: Qt.TabFocus
                        Accessible.name: "Reset " + row.modelData[1]
                        onClicked: grade.apply(row.key, row.modelData[4])
                        Hint { text: "Reset " + row.modelData[1] + " and keep the other controls." }
                        contentItem: Glyph {
                            name: "undo"
                            size: 11
                            ink: plain.hovered || plain.visualFocus ? Theme.gold : Theme.secondary
                        }
                    }
                    AbstractButton {
                        id: number
                        objectName: "value-" + row.key
                        anchors.right: parent.right
                        width: 62
                        height: 16
                        visible: !row.typing
                        enabled: grade.editable
                        focusPolicy: Qt.TabFocus
                        Accessible.name: "Type a value for " + row.modelData[1]
                        onClicked: row.typing = true
                        Hint { text: "Click to type an exact value." }
                        HoverHandler { cursorShape: Qt.IBeamCursor }
                        background: Rectangle {
                            visible: number.hovered || number.visualFocus
                            color: "transparent"
                            radius: 4
                            border.color: number.visualFocus ? Theme.focus : Theme.line
                        }
                        contentItem: LabelText {
                            horizontalAlignment: Text.AlignRight
                            rightPadding: 3
                            text: knob.value.toFixed(grade.fine ? 3 : 2) + (row.modelData[5] || "")
                            font.family: Theme.mono
                            font.pixelSize: 11
                            color: row.changed ? Theme.gold : Theme.secondary
                        }
                    }
                    Loader {
                        active: row.typing
                        anchors.right: parent.right
                        width: 84
                        height: 20
                        z: 1
                        sourceComponent: Field {
                            objectName: "entry-" + row.key
                            numeric: true
                            padding: 3
                            topPadding: 1
                            bottomPadding: 1
                            font.pixelSize: 11
                            horizontalAlignment: TextInput.AlignRight
                            maximumLength: 10
                            text: String(Math.round(knob.value * 1000) / 1000)
                            Accessible.name: row.modelData[1] + " value"
                            Component.onCompleted: {
                                forceActiveFocus();
                                selectAll();
                            }
                            onAccepted: row.enter(text)
                            Keys.onTabPressed: row.enter(text)
                            onActiveFocusChanged: if (!activeFocus)
                                                      row.typing = false
                        }
                    }
                }
            }
            SetupNote {
                font.pixelSize: 12
                visible: grade.page !== "Looks" && scroll.height >= 285
                text: "Release a slider to apply it, or click its number to type one. Undo steps back one change."
            }
            ColumnLayout {
                visible: grade.page === "Looks"
                Layout.fillWidth: true
                spacing: 7
                GridLayout {
                    Layout.fillWidth: true
                    columns: 3
                    uniformCellWidths: true
                    columnSpacing: 3
                    rowSpacing: 3
                    Repeater {
                        model: grade.starters
                        Small {
                            required property var modelData
                            Layout.fillWidth: true
                            padding: 4
                            objectName: "starter-" + modelData[0]
                            text: modelData[0]
                            hint: "Replace this clip's color with " + modelData[0] + ". Undo brings yours back."
                            active: grade.key(grade.base) === grade.key(grade.legal(modelData[1]))
                            onClicked: grade.commit(modelData[1])
                        }
                    }
                }
                Adjust {
                    id: strength
                    label: "Look strength"
                    controlName: "color-strength"
                    compact: scroll.tight
                    from: 0
                    to: 200
                    step: 5
                    value: 100
                    unit: "%"
                    enabled: grade.editable && grade.key(grade.base) !== grade.key(grade.neutral)
                    onReleased: position => grade.setStrength(position)
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    Field {
                        id: lookName
                        objectName: "lookName"
                        Layout.fillWidth: true
                        implicitHeight: 30
                        padding: 7
                        font.pixelSize: 12
                        dictatable: false
                        maximumLength: 40
                        placeholderText: "Name this look"
                        Accessible.name: "Look name"
                        onAccepted: if (save.enabled)
                                        grade.saveLook(text)
                    }
                    Small {
                        id: save
                        objectName: "saveLook"
                        text: "Save look"
                        enabled: grade.picture && grade.graded
                        hint: "Keep this clip's color for any project. An existing name is updated."
                        onClicked: grade.saveLook(lookName.text)
                    }
                }
                Repeater {
                    model: grade.looks
                    RowLayout {
                        id: entry
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        spacing: 4
                        Button {
                            id: pick
                            objectName: "look-" + entry.modelData.name
                            Layout.fillWidth: true
                            implicitHeight: 28
                            enabled: grade.editable
                            hoverEnabled: true
                            focusPolicy: Qt.TabFocus
                            readonly property bool active: grade.key(grade.base) === grade.key(entry.modelData.grade)
                            Accessible.name: "Apply look " + entry.modelData.name
                            opacity: enabled ? 1 : .38
                            onClicked: grade.commit(entry.modelData.grade)
                            contentItem: LabelText {
                                text: entry.modelData.name
                                font.pixelSize: 12
                                leftPadding: 8
                                font.weight: pick.active ? Font.DemiBold : Font.Normal
                                color: pick.active ? Theme.gold : Theme.text
                            }
                            background: Rectangle {
                                radius: 6
                                color: pick.hovered ? Theme.hover : pick.active ? Theme.selected : "transparent"
                                border.width: pick.visualFocus ? 2 : 0
                                border.color: Theme.focus
                                Rectangle {
                                    visible: pick.active
                                    width: 2
                                    height: parent.height
                                    color: Theme.gold
                                }
                            }
                        }
                        Tool {
                            objectName: "forget-" + entry.modelData.name
                            small: true
                            quiet: true
                            implicitWidth: 28
                            implicitHeight: 28
                            iconSize: 13
                            glyph: "close"
                            hint: "Remove look " + entry.modelData.name + ". Clips that use it keep their color."
                            onClicked: grade.forget(entry.index)
                        }
                    }
                }
                Tool {
                    objectName: "restoreLook"
                    visible: !!grade.forgotten
                    Layout.maximumWidth: parent.width
                    small: true
                    quiet: true
                    glyph: "undo"
                    iconSize: 14
                    text: "Bring back removed look"
                    hint: "Restore " + (grade.forgotten?.look.name ?? "")
                    onClicked: grade.restore()
                }
                Line {
                    title: "Version"
                    Repeater {
                        model: ["A", "B"]
                        Small {
                            required property string modelData
                            objectName: "version" + modelData
                            text: modelData
                            Layout.fillWidth: true
                            Layout.maximumWidth: 60
                            active: grade.version === modelData
                            hint: "Work on version " + modelData + " of this clip's color. Both are kept until you quit."
                            onClicked: grade.useVersion(modelData)
                        }
                    }
                }
                Line {
                    title: "Share"
                    Small {
                        objectName: "copyGrade"
                        Layout.fillWidth: true
                        text: "Copy"
                        enabled: grade.picture
                        hint: "Copy this clip's color."
                        onClicked: {
                            grade.copied = grade.current;
                            grade.shell.tell("Color copied");
                        }
                    }
                    Small {
                        objectName: "pasteGrade"
                        Layout.fillWidth: true
                        text: "Paste"
                        enabled: grade.editable && !!grade.copied
                        hint: "Use the copied color on this clip."
                        onClicked: grade.commit(grade.copied)
                    }
                    Small {
                        objectName: "gradeAll"
                        Layout.fillWidth: true
                        text: "All clips"
                        enabled: grade.editable && Studio.selectedIds.length === 1
                        hint: "Give every unlocked clip this color as one edit. This also copies the clip."
                        onClicked: {
                            Studio.copySelected();
                            Studio.pasteGrade(true);
                        }
                    }
                }
                Line {
                    title: "Auto"
                    Small {
                        objectName: "autoLevels"
                        Layout.fillWidth: true
                        text: "Levels"
                        enabled: grade.measurable
                        hint: "Set exposure and contrast so this frame runs from near black to near white."
                        onClicked: grade.correct(true, false, null)
                    }
                    Small {
                        objectName: "autoBalance"
                        Layout.fillWidth: true
                        text: "Balance"
                        enabled: grade.measurable
                        hint: "Set temperature and tint so this frame averages to neutral gray."
                        onClicked: grade.correct(false, true, null)
                    }
                }
                Line {
                    title: "Match"
                    Small {
                        objectName: "holdReference"
                        Layout.fillWidth: true
                        text: scopes.reference ? "Release" : "Hold shot"
                        enabled: grade.aimed && !grade.comparing || !!scopes.reference
                        active: !!scopes.reference
                        hint: scopes.reference ? "Forget the held frame and clear its line from the scopes." :
                                                 "Remember this frame's light and color, and outline it in the histograms."
                        onClicked: scopes.reference ? scopes.release() : scopes.hold()
                    }
                    Small {
                        objectName: "matchReference"
                        Layout.fillWidth: true
                        text: "Match to it"
                        enabled: grade.measurable && !!scopes.reference
                        hint: "Set exposure, contrast, temperature and tint so this frame is close to the held one."
                        onClicked: grade.correct(true, true, scopes.reference)
                    }
                }
            }
        }
    }
    RowLayout {
        visible: grade.picture
        Layout.fillWidth: true
        Tool {
            objectName: "applyWarm"
            text: "Warmer"
            small: true
            enabled: grade.editable && grade.part.warmth < 1
            onClicked: grade.apply("warmth", Math.min(1, grade.part.warmth + .2))
        }
        Tool {
            objectName: "autoColor"
            text: "Auto"
            small: true
            enabled: grade.measurable
            hint: "Correct the light and color of this frame. Undo or Look strength eases it back."
            onClicked: grade.correct(true, true, null)
        }
        Item {
            Layout.fillWidth: true
        }
        Tool {
            objectName: "resetGrade"
            small: true
            text: "Reset color"
            enabled: grade.editable
            glyph: "undo"
            onClicked: grade.reset()
        }
    }
}
