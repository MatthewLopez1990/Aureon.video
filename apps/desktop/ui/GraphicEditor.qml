pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs as File
import QtQuick.Layouts

// Everything inside the selected graphic: its words, colors, parts, movement and keyframes.
ColumnLayout {
    id: editor
    required property var shell
    readonly property var item: Graphics.selected
    readonly property var parts: item.parts ?? []
    readonly property var words: parts.filter(p => p.shape === "text")
    readonly property var part: parts.find(p => p.id === Graphics.part) ?? null
    readonly property bool writable: !!item.id && !Studio.readOnly
    readonly property bool working: Graphics.designing.id === item.id && !!item.id
    readonly property var choices: Graphics.choices
    // Seconds into the animation at the playhead.
    readonly property real clock: Math.max(0, (Studio.player.position - origin) / Studio.fps)
    // Where the animation starts. After a split, that is before the graphic does.
    readonly property int origin: (item.start ?? 0) - (item.skip ?? 0)
    // Sliders sit in pairs while there is room for their names.
    readonly property int pairs: width < 290 ? 1 : 2
    readonly property int animatedPairs: width < 340 ? 1 : 2
    readonly property string partTitle: part ? titleOf(part) : ""
    readonly property var shapeNames: ({ text: "Text", rect: "Box", ellipse: "Circle", ring: "Ring", line: "Line", path: "Drawing", image: "Picture", particles: "Particles" })
    readonly property var shapeGlyphs: ({ text: "text", rect: "box", ellipse: "circle", ring: "circle", line: "line", path: "path", image: "image", particles: "particles" })
    spacing: 9

    function pretty(word) {
        return word.charAt(0).toUpperCase() + word.slice(1);
    }
    function titleOf(p) {
        return p.name || (p.shape === "text" ? p.text : shapeNames[p.shape]) || "";
    }
    // Start and length in seconds. Leave one out to keep it.
    function schedule(id, start, seconds) {
        const row = Graphics.items.find(g => g.id === id);
        if (!row)
            return;
        const first = start === undefined ? row.start : Math.round(start * Studio.fps);
        const size = seconds === undefined ? row.end - row.start : Math.max(1, Math.round(seconds * Studio.fps));
        Graphics.place(id, first, first + size, row.track);
    }
    // Seconds into the animation. A negative time counts back from its end.
    function secondsOf(key) {
        return key.at < 0 ? item.seconds + key.at : key.at;
    }
    // The color itself, from a place in the palette.
    function inkOf(code) {
        return code?.startsWith("@") ? item.palette?.[Number(code.slice(1))] ?? "" : code === "none" ? "" : code ?? "";
    }
    // To the keyframe before or after the playhead, of any setting.
    function jump(way) {
        const times = part.keys.map(k => origin + Math.round(secondsOf(k) * Studio.fps))
                               .filter(f => f >= item.start && f < item.end && (f - Studio.player.position) * way > 0)
                               .sort((a, b) => (a - b) * way);
        if (times.length)
            Studio.player.seek(times[0]);
    }
    function edit(changes) {
        if (part)
            Graphics.editPart(item.id, part.id, changes);
    }
    function keysOf(prop) {
        return (part?.keys ?? []).filter(k => k.prop === prop)
                                 .map(k => ({ at: secondsOf(k), value: k.value }))
                                 .sort((a, b) => a.at - b.at);
    }
    // What a setting is at the playhead, with its keyframes.
    function current(prop, base) {
        const keys = keysOf(prop);
        if (!keys.length)
            return base;
        const after = keys.findIndex(k => k.at > clock + .001);
        if (after < 0)
            return keys[keys.length - 1].value;
        if (after === 0)
            return keys[0].value;
        const a = keys[after - 1], b = keys[after];
        return a.value + (b.value - a.value) * (clock - a.at) / (b.at - a.at);
    }
    // A setting with keyframes gets another one. Without them, it simply changes.
    function set(prop, value) {
        Graphics.adjust(item.id, part.id, prop, value);
    }
    function change() {
        const text = wish.text.trim();
        if (!text || Graphics.designing.phase)
            return;
        Graphics.redesign(item.id, text);
        if (working)
            wish.text = "";
    }
    // A layer opens below the list. Bring both into view.
    readonly property string partId: Graphics.part
    onPartIdChanged: if (partId)
        unfold.restart()
    Timer {
        id: unfold
        interval: 60 // The layer's settings are laid out first.
        onTriggered: {
            const pane = scroller.contentItem as Flickable;
            if (pane)
                pane.contentY = Math.max(0, Math.min(layerList.y - 4, pane.contentHeight - pane.height));
        }
    }
    File.FileDialog {
        id: picture
        title: "Choose a logo or picture"
        nameFilters: ["Pictures (*.png *.jpg *.jpeg *.webp)"]
        onAccepted: Graphics.addPicture(selectedFile)
    }
    File.ColorDialog {
        id: picker
        property int slot: 0
        title: "Choose a color"
        onAccepted: {
            const next = Array(slot).fill("");
            next.push(selectedColor.toString());
            Graphics.recolor(editor.item.id, next);
        }
    }

    // A slider that follows what is saved.
    component Dial: Adjust {
        property real saved
        compact: true
        onSavedChanged: value = saved
        Component.onCompleted: value = saved
    }
    // A slider for something that can be animated. The diamond keeps its value at the playhead.
    component Animated: RowLayout {
        id: animated
        property string prop
        property real base
        property alias label: dial.label
        property alias from: dial.from
        property alias to: dial.to
        property alias step: dial.step
        property alias decimals: dial.decimals
        readonly property var keys: editor.keysOf(prop)
        readonly property bool here: keys.some(k => Math.abs(k.at - editor.clock) < .6 / Studio.fps)
        Layout.fillWidth: true
        spacing: 3
        Dial {
            id: dial
            controlName: "part-" + animated.prop
            saved: editor.current(animated.prop, animated.base)
            onReleased: position => editor.set(animated.prop, position)
        }
        Tool {
            objectName: "key-" + animated.prop
            small: true
            quiet: true
            glyph: "diamond"
            iconSize: 13
            implicitWidth: 26
            active: animated.keys.length > 0
            tint: animated.here ? Theme.gold : animated.keys.length ? Theme.violet : Theme.muted
            hint: animated.keys.length ? animated.keys.length + (animated.keys.length > 1 ? " keyframes" : " keyframe") + ". Click to keep this value at the playhead."
                                       : "Animate " + animated.label.toLowerCase() + ": keep this value at the playhead, move the playhead, then change it."
            onClicked: Graphics.addKey(editor.item.id, editor.part.id, animated.prop, dial.value)
        }
        Tool {
            visible: animated.keys.length > 0
            small: true
            quiet: true
            glyph: "close"
            iconSize: 10
            implicitWidth: 22
            hint: "Remove these keyframes."
            onClicked: Graphics.removeKeys(editor.item.id, editor.part.id, animated.prop)
        }
    }
    component Pick: RowLayout {
        id: pick
        property string label
        property var words: []
        property var names: words.map(editor.pretty)
        property string saved
        signal picked(string word)
        Layout.fillWidth: true
        spacing: 6
        LabelText { text: pick.label; color: Theme.secondary; font.pixelSize: 12; Layout.preferredWidth: 62 }
        Choice {
            id: list
            objectName: "pick-" + pick.label.toLowerCase()
            Layout.fillWidth: true
            implicitHeight: 28
            font.pixelSize: 12
            Accessible.name: pick.label
            model: pick.names
            readonly property int picked: pick.words.indexOf(pick.saved)
            onPickedChanged: currentIndex = picked
            onModelChanged: currentIndex = picked
            onActivated: pick.picked(pick.words[currentIndex])
        }
    }
    // A group of settings that folds away.
    component Section: ColumnLayout {
        id: section
        property string title
        property string about // What it changes, when that can differ.
        property bool open: true
        default property alias body: inside.data
        Layout.fillWidth: true
        Layout.topMargin: 4
        spacing: 5
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
        Button {
            id: fold
            objectName: "section-" + section.title.toLowerCase().split(" ")[0]
            Layout.fillWidth: true
            implicitHeight: 26
            padding: 0
            focusPolicy: Qt.TabFocus
            Accessible.name: section.title + (section.open ? ", open" : ", closed")
            onClicked: section.open = !section.open
            background: Rectangle {
                radius: 5
                color: fold.hovered ? Theme.hover : "transparent"
                border.width: fold.visualFocus ? 2 : 0
                border.color: Theme.focus
            }
            contentItem: RowLayout {
                spacing: 6
                Glyph { name: section.open ? "down" : "forward"; size: 11; ink: Theme.muted }
                LabelText {
                    text: section.title
                    color: section.open || fold.hovered ? Theme.text : Theme.secondary
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    font.letterSpacing: .6
                    Layout.fillWidth: !section.about
                }
                LabelText {
                    visible: !!section.about
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    text: section.about
                    color: editor.part && section.about === editor.partTitle ? Theme.gold : Theme.violet
                    font.pixelSize: 11
                }
            }
        }
        ColumnLayout {
            id: inside
            visible: section.open
            Layout.fillWidth: true
            spacing: 6
        }
    }
    // A number to type. The up and down keys step it, ten times as far with Shift.
    component Exact: RowLayout {
        id: exact
        property string controlName
        property string label
        property string unit
        property real saved: 0
        property int decimals: 1
        property real step: 1
        property real least: -1000
        property real most: 1000
        property string nothing // What zero stands for, when it is not a size.
        // Typing belongs to what was selected when it began.
        readonly property string itemId: editor.item.id ?? ""
        readonly property string partId: Graphics.part
        property string typedItem
        property string typedPart
        property bool typed: false
        signal wanted(string item, string part, real value)
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        spacing: 5
        onSavedChanged: if (!typed)
            field.text = shown(saved)
        onDecimalsChanged: if (!typed)
            field.text = shown(saved)
        onItemIdChanged: save()
        onPartIdChanged: save()
        function shown(value) {
            return nothing && value === 0 ? nothing : value.toFixed(decimals);
        }
        function save() {
            later.stop();
            const value = nothing && field.text.trim() === nothing ? 0 : parseFloat(field.text.replace(",", "."));
            const next = Math.max(least, Math.min(most, value));
            const asked = typed && isFinite(next);
            const here = typedItem === itemId && typedPart === partId;
            typed = false;
            field.text = shown(asked && here ? next : saved);
            if (asked) {
                wanted(typedItem, typedPart, next);
                truth.restart();
            }
        }
        // A number that was not possible gives way to the one that is saved.
        Timer {
            id: truth
            interval: 1500
            onTriggered: if (!exact.typed)
                field.text = exact.shown(exact.saved)
        }
        function begin() {
            if (!typed) {
                typedItem = itemId;
                typedPart = partId;
            }
            typed = true;
        }
        LabelText { text: exact.label; color: Theme.secondary; font.pixelSize: 12; Layout.preferredWidth: 42 }
        Field {
            id: field
            objectName: exact.controlName
            numeric: true
            Layout.fillWidth: true
            Layout.minimumWidth: 44
            implicitHeight: 28
            padding: 6
            font.pixelSize: 12
            Component.onCompleted: text = exact.shown(exact.saved)
            Accessible.name: exact.label + ({ "%": ", percent", "s": ", seconds", "°": ", degrees" }[exact.unit] ?? "")
            onTextEdited: exact.begin()
            onEditingFinished: exact.save()
            onActiveFocusChanged: if (activeFocus)
                selectAll()
            function nudge(way, event) {
                exact.begin();
                const now = parseFloat(text.replace(",", ".")) || 0;
                text = exact.shown(Math.max(exact.least, Math.min(exact.most, now + way * exact.step * (event.modifiers & Qt.ShiftModifier ? 10 : 1))));
                later.restart();
            }
            Keys.onUpPressed: event => nudge(1, event)
            Keys.onDownPressed: event => nudge(-1, event)
            Timer { id: later; interval: 300; onTriggered: exact.save() }
        }
        LabelText { visible: !!exact.unit; text: exact.unit; color: Theme.muted; font.pixelSize: 11; Layout.preferredWidth: 10 }
    }
    // Two bars against a line, turned for the edge they stand for.
    component AlignTool: Tool {
        id: aligner
        required property string edge
        readonly property bool across: ["left", "center", "right"].includes(edge)
        readonly property int side: ["left", "top"].includes(edge) ? 0 : ["center", "middle"].includes(edge) ? 1 : 2
        objectName: "align-" + edge
        small: true
        Layout.fillWidth: true
        hint: (side === 1 ? "Center it " + (across ? "from left to right" : "from top to bottom") : "Move it to the " + edge)
              + (target.beside ? " of " + target.displayText + "." : side === 1 ? "." : ", inside the title-safe area.")
        onClicked: Graphics.align(editor.item.id, Graphics.part, edge, target.beside)
        contentItem: Item {
            implicitWidth: 16
            Item {
                anchors.centerIn: parent
                width: 16
                height: 16
                rotation: aligner.across ? 0 : 90
                Rectangle { x: [0, 7.25, 14.5][aligner.side]; width: 1.5; height: 16; color: Theme.muted }
                Repeater {
                    model: [11, 7]
                    Rectangle {
                        required property int modelData
                        required property int index
                        x: [3, 8 - width / 2, 13 - width][aligner.side]
                        y: 3 + index * 6
                        width: modelData
                        height: 4
                        radius: 1
                        color: aligner.tint
                    }
                }
            }
        }
    }
    // The graphic's own colors, for one part.
    component Inks: RowLayout {
        id: inks
        property string label
        property string saved
        property bool optional: true
        signal picked(string ink)
        spacing: 5
        Layout.fillWidth: true
        LabelText { text: inks.label; color: Theme.secondary; font.pixelSize: 12; Layout.preferredWidth: 62 }
        Repeater {
            model: (editor.item.palette ?? []).concat(inks.optional ? ["none"] : [])
            Button {
                id: ink
                required property string modelData
                required property int index
                readonly property string code: modelData === "none" ? "" : "@" + index
                readonly property bool chosen: inks.saved === code || (code === "" && inks.saved === "none")
                implicitWidth: 21
                implicitHeight: 21
                focusPolicy: Qt.TabFocus
                Accessible.name: inks.label + " " + (index + 1)
                onClicked: inks.picked(code || "none")
                background: Rectangle {
                    radius: 5
                    color: ink.modelData === "none" ? "transparent" : ink.modelData
                    border.width: ink.chosen || ink.visualFocus ? 2 : 1
                    border.color: ink.visualFocus ? Theme.focus : ink.chosen ? Theme.gold : Theme.line
                    Rectangle {
                        visible: ink.modelData === "none"
                        anchors.centerIn: parent
                        width: 18
                        height: 1.5
                        rotation: -45
                        color: "#E08070"
                    }
                }
            }
        }
        Item { Layout.fillWidth: true }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 2
        LabelText {
            objectName: "graphicName"
            Layout.fillWidth: true
            text: editor.item.name ?? ""
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }
        Tool {
            small: true
            quiet: true
            glyph: "play"
            hint: "Play this graphic from its start."
            onClicked: {
                Studio.player.pause();
                Studio.player.seek(editor.item.start);
                Studio.player.toggle();
            }
        }
        Tool { small: true; quiet: true; glyph: "copy"; hint: "Duplicate  ⌘D"; enabled: editor.writable; onClicked: Graphics.duplicate(editor.item.id) }
        Tool { objectName: "deleteGraphic"; small: true; quiet: true; glyph: "trash"; hint: "Delete this graphic"; enabled: editor.writable; onClicked: Graphics.remove(editor.item.id) }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        Field {
            id: wish
            objectName: "graphicChange"
            Layout.fillWidth: true
            implicitHeight: 34
            padding: 9
            font.pixelSize: 13
            enabled: !editor.working
            placeholderText: Graphics.canDesign ? "Change it with words: “slower, and in ice blue”" : "Connect ChatGPT to change it with words"
            Accessible.name: "Change this graphic with words"
            onAccepted: editor.change()
        }
        Tool {
            objectName: "changeGraphic"
            small: true
            primary: enabled && !editor.working
            glyph: editor.working ? "stop" : "spark"
            text: editor.working ? "Stop" : "Change"
            hint: editor.working ? "Keep the graphic as it is." : "AI changes what you ask for and keeps the rest."
            enabled: editor.working || (editor.writable && Graphics.canDesign && !!wish.text.trim() && !Graphics.designing.phase)
            onClicked: editor.working ? Graphics.stopDesign() : editor.change()
        }
    }
    LabelText {
        visible: editor.working || !!Graphics.note
        Layout.fillWidth: true
        text: editor.working ? Graphics.designing.phase + "…" : Graphics.note
        color: editor.working ? Theme.violet : Theme.secondary
        font.pixelSize: 12
        wrapMode: Text.Wrap
        maximumLineCount: 2
    }
    ScrollView {
        id: scroller
        objectName: "graphicControls"
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: availableWidth
        clip: true
        ColumnLayout {
            width: scroller.availableWidth - 8
            enabled: editor.writable
            spacing: 7
            component Name: LabelText { color: Theme.secondary; font.pixelSize: 12; Layout.preferredWidth: 62; Layout.maximumWidth: 62 }
            Repeater {
                model: editor.words.length
                RowLayout {
                    id: phrase
                    required property int index
                    Layout.fillWidth: true
                    spacing: 6
                    Name { text: line.word.name || "Words" }
                    Field {
                        id: line
                        readonly property int index: phrase.index
                        readonly property var word: editor.words[index] ?? ({})
                        objectName: "graphicWords" + index
                        Layout.fillWidth: true
                        implicitHeight: 34
                        padding: 9
                        font.pixelSize: 13
                        placeholderText: word.name ?? ""
                        Accessible.name: word.name ?? "Words"
                        // A line break stays visible while it is edited in one line.
                        readonly property string saved: (word.text ?? "").replace(/\n/g, " ⏎ ")
                        onSavedChanged: if (!activeFocus)
                            text = saved
                        Component.onCompleted: text = saved
                        function save() {
                            pause.stop();
                            const next = text.replace(/ ?⏎ ?/g, "\n");
                            if (word.id && next.trim() && next !== word.text)
                                Graphics.editPart(editor.item.id, word.id, { text: next });
                        }
                        onTextEdited: pause.restart()
                        onEditingFinished: save()
                        Timer { id: pause; interval: 500; onTriggered: line.save() }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 5
                Name { text: "Colors"; Layout.rightMargin: 1 }
                Repeater {
                    model: editor.item.palette ?? []
                    Button {
                        id: swatch
                        required property string modelData
                        required property int index
                        objectName: "graphicColor" + index
                        Layout.fillWidth: true
                        implicitWidth: 26
                        implicitHeight: 24
                        focusPolicy: Qt.TabFocus
                        Accessible.name: "Color " + (index + 1)
                        background: Rectangle {
                            radius: 6
                            color: swatch.modelData
                            border.width: swatch.visualFocus || swatch.hovered ? 2 : 1
                            border.color: swatch.visualFocus || swatch.hovered ? Theme.text : Theme.line
                        }
                        onClicked: {
                            picker.slot = index;
                            picker.selectedColor = modelData;
                            picker.open();
                        }
                        Hint { text: "Change this color everywhere in the graphic." }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 0
                Name { text: "Looks"; Layout.rightMargin: 5 }
                Repeater {
                    model: Graphics.palettes
                    PaletteDot {
                        required property var modelData
                        name: modelData.name
                        colors: modelData.colors
                        onClicked: Graphics.recolor(editor.item.id, modelData.colors)
                    }
                }
                Item { Layout.fillWidth: true }
            }
            Dial {
                controlName: "graphicScale"
                label: "Size of the whole graphic"
                from: .2
                to: 2.5
                step: .01
                saved: editor.item.scale ?? 1
                onReleased: position => Graphics.position(editor.item.id, editor.item.x, editor.item.y, position)
            }

            LabelText {
                id: layerList
                text: "LAYERS, FRONT FIRST"
                font.pixelSize: 11
                font.weight: Font.DemiBold
                font.letterSpacing: .6
                Layout.topMargin: 5
            }
            Repeater {
                model: editor.parts.length
                Rectangle {
                    id: row
                    required property int index
                    readonly property int place: editor.parts.length - 1 - index
                    readonly property var part: editor.parts[place] ?? ({})
                    readonly property bool chosen: Graphics.part === part.id && !!part.id
                    objectName: "graphicPart" + index
                    Layout.fillWidth: true
                    implicitHeight: 30
                    radius: 6
                    color: chosen ? Qt.tint(Theme.raised, Qt.alpha(Theme.gold, .12)) : over.hovered ? Theme.hover : Theme.raised
                    border.width: activeFocus ? 2 : chosen ? 1.5 : 0
                    border.color: activeFocus ? Theme.focus : Theme.gold
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: editor.titleOf(part)
                    Accessible.onPressAction: pick()
                    Keys.onReturnPressed: pick()
                    Keys.onSpacePressed: pick()
                    function pick() { Graphics.part = chosen ? "" : part.id; }
                    HoverHandler { id: over }
                    TapHandler { onTapped: row.pick() }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 9
                        anchors.rightMargin: 2
                        spacing: 7
                        Glyph { name: editor.shapeGlyphs[row.part.shape] ?? "box"; size: 13; ink: row.chosen ? Theme.gold : Theme.violet }
                        LabelText {
                            Layout.fillWidth: true
                            text: editor.titleOf(row.part)
                            font.pixelSize: 12
                            font.weight: row.chosen ? Font.DemiBold : Font.Normal
                        }
                        Glyph { visible: keyCount.visible; name: "diamond"; size: 10; ink: Theme.violet }
                        LabelText {
                            id: keyCount
                            visible: (row.part.keys ?? []).length > 0
                            text: (row.part.keys ?? []).length
                            color: Theme.violet
                            font.family: Theme.mono
                            font.pixelSize: 11
                        }
                        Rectangle {
                            readonly property string ink: editor.inkOf(row.part.fill)
                            visible: !!ink
                            implicitWidth: 12
                            implicitHeight: 12
                            radius: 3
                            color: ink || "transparent"
                            border.color: Theme.grip
                            Layout.rightMargin: 7
                        }
                        component RowTool: Tool {
                            visible: over.hovered || row.chosen
                            small: true
                            quiet: true
                            iconSize: 12
                            implicitWidth: 23
                            implicitHeight: 24
                        }
                        RowTool { glyph: "up"; hint: "Bring forward"; enabled: row.index > 0; onClicked: Graphics.raisePart(editor.item.id, row.part.id, 1) }
                        RowTool { glyph: "down"; hint: "Send backward"; enabled: row.place > 0; onClicked: Graphics.raisePart(editor.item.id, row.part.id, -1) }
                        RowTool { glyph: "copy"; hint: "Copy this layer"; onClicked: Graphics.copyPart(editor.item.id, row.part.id) }
                        RowTool { glyph: "trash"; hint: "Remove this layer"; enabled: editor.parts.length > 1; onClicked: Graphics.removePart(editor.item.id, row.part.id) }
                    }
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 1
                Repeater {
                    model: ["text", "rect", "ellipse", "ring", "line", "particles"]
                    Tool {
                        required property string modelData
                        objectName: "add-" + modelData
                        small: true
                        quiet: true
                        glyph: editor.shapeGlyphs[modelData]
                        iconSize: 13
                        text: editor.shapeNames[modelData]
                        font.pixelSize: 11
                        padding: 5
                        hint: "Add a layer: " + editor.shapeNames[modelData].toLowerCase() + "."
                        onClicked: Graphics.addPart(editor.item.id, modelData)
                    }
                }
                Tool { small: true; quiet: true; padding: 5; glyph: "image"; iconSize: 13; text: "Picture"; font.pixelSize: 11; hint: "Add a logo or picture to this graphic."; onClicked: picture.open() }
            }

            Section {
                title: "ARRANGE"
                about: editor.partTitle || "Whole graphic"
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Repeater {
                        model: ["left", "center", "right", "top", "middle", "bottom"]
                        AlignTool { required property string modelData; edge: modelData }
                    }
                }
                RowLayout {
                    visible: !!editor.part && editor.parts.length > 1
                    Layout.fillWidth: true
                    spacing: 6
                    LabelText { text: "Align to"; color: Theme.secondary; font.pixelSize: 12; Layout.preferredWidth: 62 }
                    Choice {
                        id: target
                        objectName: "alignTarget"
                        readonly property var others: editor.part ? editor.parts.filter(p => p.id !== Graphics.part) : []
                        readonly property string beside: visible && currentIndex > 0 ? others[currentIndex - 1]?.id ?? "" : ""
                        Layout.fillWidth: true
                        implicitHeight: 28
                        font.pixelSize: 12
                        Accessible.name: "Align to"
                        model: ["Frame"].concat(others.map(editor.titleOf))
                        // Another layer starts from the frame again.
                        readonly property string owner: Graphics.part
                        onOwnerChanged: currentIndex = 0
                    }
                }
                GridLayout {
                    id: exactPlace
                    // What can be seen of it, in parts of the frame.
                    readonly property var box: editor.item.id ? Graphics.box(editor.item.id, Graphics.part) : ({})
                    readonly property bool sized: !!editor.part && editor.part.shape !== "line"
                    Layout.fillWidth: true
                    columns: 2
                    columnSpacing: 10
                    rowSpacing: 5
                    Exact { controlName: "exact-left"; label: "Left"; unit: "%"; saved: (exactPlace.box.x ?? 0) * 100; onWanted: (item, part, v) => Graphics.placeAt(item, part, v / 100, Graphics.box(item, part).y) }
                    Exact { controlName: "exact-top"; label: "Top"; unit: "%"; saved: (exactPlace.box.y ?? 0) * 100; onWanted: (item, part, v) => Graphics.placeAt(item, part, Graphics.box(item, part).x, v / 100) }
                    Exact { visible: !!editor.part; controlName: "exact-width"; label: "Width"; unit: "%"; nothing: "auto"; least: 0; most: 400; saved: editor.current("w", editor.part?.w ?? 0) * 100; onWanted: (item, part, v) => Graphics.adjust(item, part, "w", v / 100) }
                    Exact { visible: exactPlace.sized; controlName: "exact-height"; label: "Height"; unit: "%"; nothing: "auto"; least: 0; most: 400; saved: editor.current("h", editor.part?.h ?? 0) * 100; onWanted: (item, part, v) => Graphics.adjust(item, part, "h", v / 100) }
                    Exact { visible: !!editor.part; controlName: "exact-turn"; label: "Turn"; unit: "°"; saved: editor.current("angle", editor.part?.angle ?? 0); onWanted: (item, part, v) => Graphics.adjust(item, part, "angle", v) }
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 3
                    component Small: Tool { small: true; quiet: true; padding: 6; font.pixelSize: 11 }
                    Small { objectName: "mirrorGraphic"; text: "Other side"; hint: "Mirror it to the other side of the frame. Words still read forwards."; onClicked: Graphics.mirror(editor.item.id, Graphics.part) }
                    Small { objectName: "partToFront"; visible: !!editor.part; text: "To front"; hint: "Put this layer in front of all others."; onClicked: Graphics.raisePart(editor.item.id, Graphics.part, 99) }
                    Small { objectName: "partToBack"; visible: !!editor.part; text: "To back"; hint: "Put this layer behind all others."; onClicked: Graphics.raisePart(editor.item.id, Graphics.part, -99) }
                    Small { objectName: "holdStyle"; visible: !!editor.part; text: "Copy style"; hint: "Copy the look and movement of this layer, for other layers and graphics."; onClicked: Graphics.hold(editor.item.id, Graphics.part) }
                    Small { objectName: "wearLook"; visible: !!editor.part && !!Graphics.held; text: "Paste look"; hint: "Give this layer the colors, light and type of " + Graphics.held + "."; onClicked: Graphics.wear(editor.item.id, Graphics.part, "look") }
                    Small { objectName: "wearMotion"; visible: !!editor.part && !!Graphics.held; text: "Paste movement"; hint: "Let this layer arrive, stay and leave like " + Graphics.held + "."; onClicked: Graphics.wear(editor.item.id, Graphics.part, "motion") }
                }
            }
            Section {
                title: "MOVEMENT"
                about: editor.partTitle || "All layers"
                GridLayout {
                    Layout.fillWidth: true
                    columns: editor.width < 340 ? 2 : 3
                    columnSpacing: 3
                    rowSpacing: 3
                    uniformCellWidths: true
                    Repeater {
                        model: Graphics.motions
                        Tool {
                            required property var modelData
                            objectName: "motion-" + modelData.id
                            Layout.fillWidth: true
                            small: true
                            implicitHeight: 27
                            padding: 4
                            font.pixelSize: 11
                            text: modelData.name
                            hint: modelData.hint
                            onClicked: Graphics.animate(editor.item.id, Graphics.part, modelData.id)
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    LabelText { text: "Speed"; color: Theme.secondary; font.pixelSize: 12; Layout.preferredWidth: 46 }
                    Tool { objectName: "motionFaster"; Layout.fillWidth: true; small: true; padding: 4; text: "Faster"; hint: "All movement takes a fifth less time."; onClicked: Graphics.retime(editor.item.id, Graphics.part, .8) }
                    Tool { objectName: "motionSlower"; Layout.fillWidth: true; small: true; padding: 4; text: "Slower"; hint: "All movement takes a quarter more time."; onClicked: Graphics.retime(editor.item.id, Graphics.part, 1.25) }
                }
                RowLayout {
                    visible: !editor.part && editor.parts.length > 1
                    Layout.fillWidth: true
                    spacing: 3
                    LabelText { text: "Arrive"; color: Theme.secondary; font.pixelSize: 12; Layout.preferredWidth: 46 }
                    Repeater {
                        model: [{ name: "Together", gap: 0 }, { name: "In turn", gap: .15 }, { name: "Slowly", gap: .4 }]
                        Tool {
                            required property var modelData
                            required property int index
                            objectName: "cascade" + index
                            Layout.fillWidth: true
                            small: true
                            padding: 4
                            text: modelData.name
                            hint: modelData.gap ? "Layers arrive one after another, " + modelData.gap + " seconds apart." : "All layers arrive at the same time."
                            onClicked: Graphics.cascade(editor.item.id, modelData.gap)
                        }
                    }
                }
            }
            Section {
                title: "TIMING"
                about: "Whole graphic"
                open: false
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Exact {
                        controlName: "exact-start"
                        label: "Start"
                        unit: "s"
                        decimals: 2
                        step: .1
                        least: 0
                        saved: (editor.item.start ?? 0) / Studio.fps
                        onWanted: (item, part, v) => editor.schedule(item, v)
                    }
                    Exact {
                        controlName: "exact-length"
                        label: "Lasts"
                        unit: "s"
                        decimals: 2
                        step: .1
                        least: 1 / Studio.fps
                        saved: ((editor.item.end ?? 0) - (editor.item.start ?? 0)) / Studio.fps
                        onWanted: (item, part, v) => editor.schedule(item, undefined, v)
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Tool { objectName: "fitClip"; Layout.fillWidth: true; small: true; padding: 4; text: "Fit clip"; hint: "Show it exactly as long as the clip below."; onClicked: Graphics.fit(editor.item.id, "clip") }
                    Tool { objectName: "fitFilm"; Layout.fillWidth: true; small: true; padding: 4; text: "Whole film"; hint: "Show it from the first frame to the last."; onClicked: Graphics.fit(editor.item.id, "film") }
                    Tool {
                        objectName: "moveToPlayhead"
                        Layout.fillWidth: true
                        small: true
                        padding: 4
                        text: "To playhead"
                        hint: "Start it at the playhead."
                        onClicked: editor.schedule(editor.item.id, Studio.player.position / Studio.fps)
                    }
                }
            }

            ColumnLayout {
                id: details
                objectName: "partDetails"
                visible: !!editor.part
                Layout.fillWidth: true
                spacing: 6
                readonly property var p: editor.part ?? ({})
                readonly property string shape: p.shape ?? ""
                readonly property bool type: shape === "text"
                readonly property bool counts: (p.text ?? "").includes("{n}")
                Field {
                    id: partName
                    objectName: "partName"
                    readonly property string partId: Graphics.part
                    readonly property string saved: details.p.name ?? ""
                    property string owner
                    Layout.fillWidth: true
                    Layout.topMargin: 3
                    implicitHeight: 30
                    padding: 7
                    font.pixelSize: 12
                    dictatable: false
                    placeholderText: "Name this layer"
                    Accessible.name: "Layer name"
                    text: saved
                    onTextEdited: owner = partId
                    function save() {
                        if (owner && text.trim() && text.trim() !== (editor.parts.find(p => p.id === owner)?.name ?? ""))
                            Graphics.editPart(editor.item.id, owner, { name: text.trim() });
                        owner = "";
                    }
                    onEditingFinished: save()
                    onPartIdChanged: {
                        save();
                        text = Qt.binding(() => saved);
                    }
                }
                Section {
                    title: "TYPE"
                    visible: details.type
                    Pick {
                        visible: details.type
                        label: "Font"
                        words: editor.choices.fonts
                        saved: details.p.font ?? ""
                        onPicked: word => editor.edit({ font: word })
                    }
                    RowLayout {
                        visible: details.type
                        Layout.fillWidth: true
                        spacing: 3
                        Repeater {
                            model: ["left", "center", "right"]
                            Tool {
                                required property string modelData
                                small: true
                                Layout.fillWidth: true
                                text: editor.pretty(modelData)
                                hint: "Align the words to the " + modelData + "."
                                active: details.p.align === modelData
                                onClicked: editor.edit({ align: modelData })
                            }
                        }
                        Tool { small: true; text: "AA"; hint: "Capital letters"; active: !!details.p.caps; onClicked: editor.edit({ caps: !details.p.caps }) }
                        Tool { small: true; text: "I"; font.italic: true; hint: "Italic"; active: !!details.p.italic; onClicked: editor.edit({ italic: !details.p.italic }) }
                    }
                    GridLayout {
                        visible: details.type
                        Layout.fillWidth: true
                        columns: editor.pairs
                        columnSpacing: 14
                        rowSpacing: 5
                        Dial { controlName: "part-size"; label: "Type size"; from: .02; to: .5; step: .002; decimals: 3; saved: details.p.size ?? .08; onReleased: v => editor.edit({ size: v }) }
                        Dial { label: "Weight"; from: 100; to: 900; step: 100; saved: details.p.weight ?? 700; onReleased: v => editor.edit({ weight: Math.round(v) }) }
                        Dial { label: "Letter spacing"; from: -.05; to: .5; step: .005; decimals: 3; saved: details.p.tracking ?? 0; onReleased: v => editor.edit({ tracking: v }) }
                        Dial { label: "Line spacing"; from: .7; to: 2; saved: details.p.leading ?? 1.12; onReleased: v => editor.edit({ leading: v }) }
                    }
                }
                Section {
                    title: "COUNTER"
                    visible: details.type
                    open: details.counts
                    Tool {
                        objectName: "makeCounter"
                        visible: !details.counts
                        Layout.fillWidth: true
                        small: true
                        text: "Turn into a counting number"
                        hint: "The words become a number that counts up. Write around {n} to add a unit."
                        onClicked: editor.edit({ text: "{n}", from: 0, to: 100 })
                    }
                    GridLayout {
                        visible: details.counts
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 10
                        rowSpacing: 5
                        Exact { controlName: "count-from"; label: "From"; decimals: details.p.decimals ?? 0; least: -1e9; most: 1e9; saved: details.p.from ?? 0; onWanted: (item, part, v) => Graphics.editPart(item, part, { from: v }) }
                        Exact { controlName: "count-to"; label: "To"; decimals: details.p.decimals ?? 0; least: -1e9; most: 1e9; saved: details.p.to ?? 100; onWanted: (item, part, v) => Graphics.editPart(item, part, { to: v }) }
                        Exact { controlName: "count-time"; label: "Takes"; unit: "s"; step: .1; least: .1; most: 60; saved: details.p.counting ?? 1.2; onWanted: (item, part, v) => Graphics.editPart(item, part, { counting: v }) }
                        Exact { controlName: "count-digits"; label: "Digits"; decimals: 0; least: 0; most: 4; saved: details.p.decimals ?? 0; onWanted: (item, part, v) => Graphics.editPart(item, part, { decimals: Math.round(v) }) }
                    }
                }
                Section {
                    title: "COLOR AND LIGHT"
                    Inks { label: "Fill"; saved: details.p.fill ?? ""; onPicked: ink => editor.edit({ fill: ink }) }
                    Inks { visible: details.shape !== "particles" && details.shape !== "image"; label: "Blend to"; saved: details.p.fill2 ?? ""; onPicked: ink => editor.edit({ fill2: ink === "none" ? "" : ink }) }
                    Inks { visible: details.shape !== "particles"; label: "Outline"; saved: details.p.stroke ?? ""; onPicked: ink => editor.edit({ stroke: ink === "none" ? "" : ink, line: details.p.line || .004 }) }
                    Inks { visible: details.type; label: "Plate"; saved: details.p.box ?? ""; onPicked: ink => editor.edit({ box: ink === "none" ? "" : ink }) }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: editor.pairs
                        columnSpacing: 14
                        rowSpacing: 5
                        Dial { visible: !!details.p.fill2 && details.shape !== "particles"; controlName: "part-slant"; label: "Blend angle"; from: -180; to: 180; step: 5; saved: details.p.slant ?? 90; onReleased: v => editor.edit({ slant: v }) }
                        Dial { visible: details.type && !!details.p.box; controlName: "part-pad"; label: "Plate margin"; to: 2; step: .05; saved: details.p.pad ?? .25; onReleased: v => editor.edit({ pad: v }) }
                        Dial { visible: details.type && !!details.p.box; label: "Plate corners"; to: .3; step: .002; decimals: 3; saved: details.p.radius ?? 0; onReleased: v => editor.edit({ radius: v }) }
                        Dial { label: "Glow"; saved: details.p.glow ?? 0; onReleased: v => editor.edit({ glow: v }) }
                        Dial { label: "Shadow"; saved: details.p.shadow ?? 0; onReleased: v => editor.edit({ shadow: v }) }
                        Dial { visible: ["rect", "ellipse"].includes(details.shape); label: "Glass"; saved: details.p.glass ?? 0; onReleased: v => editor.edit({ glass: v }) }
                        Dial { visible: ["rect", "ellipse"].includes(details.shape); label: "Soft edge"; saved: details.p.soft ?? 0; onReleased: v => editor.edit({ soft: v }) }
                        Dial { visible: details.shape === "rect" || details.shape === "image"; label: "Round corners"; to: .3; step: .002; decimals: 3; saved: details.p.radius ?? 0; onReleased: v => editor.edit({ radius: v }) }
                        Dial { visible: ["ring", "line", "path", "rect", "text", "ellipse"].includes(details.shape); label: "Line width"; to: .06; step: .001; decimals: 3; saved: details.p.line ?? 0; onReleased: v => editor.edit({ line: v }) }
                        Dial { visible: details.shape === "particles"; label: "How many"; from: 1; to: 300; step: 1; saved: details.p.amount ?? 60; onReleased: v => editor.edit({ amount: Math.round(v) }) }
                    }
                    Pick { visible: details.shape === "particles"; label: "Kind"; words: editor.choices.particles; saved: details.p.kind ?? ""; onPicked: word => editor.edit({ kind: word }) }
                    Pick { label: "Blend"; words: editor.choices.blends; saved: details.p.blend ?? ""; onPicked: word => editor.edit({ blend: word }) }
                    Pick {
                        readonly property var others: editor.parts.filter(p => p.id !== details.p.id && p.shape !== "particles")
                        visible: others.length > 0
                        label: "Inside"
                        words: [""].concat(others.map(p => p.id))
                        names: ["Everywhere"].concat(others.map(p => "Only inside " + editor.titleOf(p)))
                        saved: details.p.mask ?? ""
                        onPicked: id => editor.edit({ mask: id })
                    }

                }
                Section {
                    title: "PLACE AND KEYFRAMES"
                    // Every keyframe of the layer where it happens, with the playhead. Press one to go there.
                    Rectangle {
                        id: lane
                        objectName: "keyLane"
                        readonly property real unit: (width - 20) / Math.max(.01, editor.item.seconds ?? 4)
                        visible: (details.p.keys ?? []).length > 0
                        Layout.fillWidth: true
                        implicitHeight: 28
                        radius: 6
                        color: Theme.surround
                        border.color: Theme.line
                        clip: true
                        Rectangle { x: 10; width: parent.width - 20; height: 1; anchors.verticalCenter: parent.verticalCenter; color: Theme.grip }
                        Rectangle { x: 10 + Math.min(editor.clock, editor.item.seconds ?? 4) * lane.unit - .75; y: 1; width: 1.5; height: parent.height - 2; color: Theme.text }
                        Repeater {
                            model: details.p.keys ?? []
                            Rectangle {
                                id: mark
                                required property var modelData
                                readonly property real at: editor.secondsOf(modelData)
                                readonly property int frame: editor.origin + Math.round(at * Studio.fps)
                                readonly property bool here: Studio.player.position === frame
                                readonly property bool reachable: frame >= editor.item.start && frame < editor.item.end
                                x: 10 + at * lane.unit - width / 2
                                anchors.verticalCenter: parent.verticalCenter
                                width: 9
                                height: 9
                                rotation: 45
                                radius: 1
                                opacity: reachable ? 1 : .4
                                color: here ? Theme.gold : Theme.violet
                                border.color: Theme.surround
                                TapHandler { enabled: mark.reachable; margin: 4; onTapped: Studio.player.seek(mark.frame) }
                                Hint { text: editor.pretty(mark.modelData.prop) + " is " + Number(mark.modelData.value.toFixed(3)) + " at " + mark.at.toFixed(2) + " s" }
                            }
                        }
                    }
                    RowLayout {
                        visible: (details.p.keys ?? []).length > 0
                        Layout.fillWidth: true
                        spacing: 3
                        Tool { objectName: "previousKey"; small: true; quiet: true; glyph: "back"; iconSize: 13; hint: "Go to the keyframe before the playhead."; onClicked: editor.jump(-1) }
                        Tool { objectName: "nextKey"; small: true; quiet: true; glyph: "forward"; iconSize: 13; hint: "Go to the next keyframe."; onClicked: editor.jump(1) }
                        Choice {
                            id: keyFeel
                            objectName: "keyFeel"
                            // How values arrive, when every keyframe of the layer agrees.
                            readonly property var eases: (details.p.keys ?? []).map(k => k.ease ?? "inout")
                            readonly property int common: eases.every(e => e === eases[0]) ? editor.choices.eases.indexOf(eases[0]) : -1
                            Layout.fillWidth: true
                            implicitHeight: 28
                            font.pixelSize: 12
                            Accessible.name: "Feel of the keyframes"
                            model: editor.choices.eases.map(editor.pretty)
                            displayText: currentIndex < 0 ? "Mixed" : currentText
                            onCommonChanged: currentIndex = common
                            onModelChanged: currentIndex = common
                            onActivated: editor.edit({ keys: details.p.keys.map(k => Object.assign({}, k, { ease: editor.choices.eases[currentIndex] })) })
                        }
                        Tool { objectName: "clearKeys"; small: true; quiet: true; glyph: "trash"; iconSize: 13; hint: "Remove every keyframe of this layer."; onClicked: Graphics.removeKeys(editor.item.id, editor.part.id, "") }
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: editor.animatedPairs
                        columnSpacing: 10
                        rowSpacing: 5
                        Animated { prop: "x"; label: "Across"; from: -.2; to: 1.2; step: .005; decimals: 2; base: details.p.x ?? .5 }
                        Animated { prop: "y"; label: "Down"; from: -.2; to: 1.2; step: .005; decimals: 2; base: details.p.y ?? .5 }
                        Animated { prop: "w"; label: "Width"; to: 1.5; step: .005; decimals: 2; base: details.p.w ?? 0 }
                        Animated { prop: "h"; label: "Height"; to: 1.5; step: .005; decimals: 2; base: details.p.h ?? 0 }
                        Animated { prop: "scale"; label: "Scale"; to: 3; step: .01; decimals: 2; base: 1 }
                        Animated { prop: "angle"; label: "Turn"; from: -180; to: 180; step: 1; decimals: 0; base: details.p.angle ?? 0 }
                        Animated { prop: "opacity"; label: "Opacity"; step: .01; decimals: 2; base: details.p.opacity ?? 1 }
                        Animated { visible: details.shape === "ring"; prop: "value"; label: "Drawn"; step: .01; decimals: 2; base: details.p.value ?? 1 }
                    }

                }
                Section {
                    title: "ENTER"
                    Pick { label: "Style"; words: editor.choices.moves; saved: details.p.in?.style ?? ""; onPicked: word => editor.edit({ in: { style: word } }) }
                    Pick { visible: details.type && details.p.in?.style !== "none"; label: "One by one"; words: editor.choices.by; saved: details.p.in?.by ?? ""; onPicked: word => editor.edit({ in: { by: word } }) }
                    Pick { visible: details.p.in?.style !== "none"; label: "Feel"; words: editor.choices.eases; saved: details.p.in?.ease ?? ""; onPicked: word => editor.edit({ in: { ease: word } }) }
                    GridLayout {
                        visible: details.p.in?.style !== "none"
                        Layout.fillWidth: true
                        columns: editor.pairs
                        columnSpacing: 14
                        Dial { label: "Starts after"; to: Math.max(1, editor.item.seconds ?? 4); step: .05; saved: details.p.in?.at ?? 0; onReleased: v => editor.edit({ in: { at: v } }) }
                        Dial { label: "Takes"; from: .05; to: 3; step: .05; saved: details.p.in?.length ?? .6; onReleased: v => editor.edit({ in: { length: v } }) }
                        Dial { visible: details.type && details.p.in?.by !== "all"; label: "Between them"; to: .5; step: .005; decimals: 3; saved: details.p.in?.stagger ?? .04; onReleased: v => editor.edit({ in: { stagger: v } }) }
                    }
                }
                Section {
                    title: "LEAVE"
                    Pick { label: "Style"; words: editor.choices.moves; saved: details.p.out?.style ?? ""; onPicked: word => editor.edit({ out: { style: word } }) }
                    Dial { visible: details.p.out?.style !== "none"; label: "Takes"; from: .05; to: 3; step: .05; saved: details.p.out?.length ?? .35; onReleased: v => editor.edit({ out: { length: v } }) }
                }
                Section {
                    title: "KEEP MOVING"
                    Pick { label: "Loop"; words: editor.choices.loops; saved: details.p.loop?.style ?? ""; onPicked: word => editor.edit({ loop: { style: word } }) }
                    GridLayout {
                        visible: (details.p.loop?.style ?? "none") !== "none"
                        Layout.fillWidth: true
                        columns: editor.pairs
                        columnSpacing: 14
                        Dial { label: "Strength"; saved: details.p.loop?.amount ?? .5; onReleased: v => editor.edit({ loop: { amount: v } }) }
                        Dial { label: "Every"; from: .2; to: 10; step: .1; saved: details.p.loop?.period ?? 2; onReleased: v => editor.edit({ loop: { period: v } }) }
                    }
                }
            }
        }
    }
}
