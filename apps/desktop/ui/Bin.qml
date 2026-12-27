pragma ComponentBehavior: Bound
import QtCore
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: bin
    objectName: "projectBin"
    required property var shell
    property bool floating: false
    property int tab: 0 // 0=Media, 1=Transitions
    readonly property color scrim: "#cf090b0e" // Keeps small print legible on any picture.
    property int scan: 0 // Goes up to look again for originals that moved.
    readonly property var sources: scan >= 0 ? Studio.library : []
    readonly property var known: {
        const files = ({});
        for (const file of sources)
            files[file.id] = file;
        return files;
    }
    readonly property var posters: {
        const images = ({})
        for (const take of Film.takes)
            if (take.kept && take.image)
                images[take.id] = take.image
        return images
    }
    // Where the current cut uses each file, in time order. A linked clip counts once.
    readonly property var uses: {
        const found = ({});
        for (const source of sources) {
            if (source.placements.length)
                found[source.id] = source.placements.slice().sort((a,b) => a.at - b.at);
        }
        return found;
    }
    readonly property var entries: sources.map((item, order) => ({
        item: item,
        order: order,
        uses: uses[item.id]?.length ?? 0,
        seconds: Number(item.seconds),
        tags: tagsOf(item).map(t => t.toLowerCase()),
        words: [item.name, item.bin, item.tags].join(" ").toLowerCase()
    }))
    // Kinds inside one group widen the list. Groups narrow each other.
    readonly property var facets: [
        { key: "use", name: "In this cut", kinds: [{ key: "used", name: "Used" }, { key: "unused", name: "Unused" }] },
        { key: "media", name: "Media", kinds: [{ key: "video", name: "Video + sound" }, { key: "silent", name: "Silent video" }, { key: "sound", name: "Sound only" }] },
        { key: "health", name: "Needs attention", kinds: [{ key: "missing", name: "Missing" }, { key: "duplicate", name: "Duplicate" }, { key: "unsorted", name: "No bin" }, { key: "untagged", name: "No tags" }] },
        { key: "stored", name: "Stored as", kinds: [{ key: "copied", name: "Copied" }, { key: "linked", name: "Linked" }, { key: "sample", name: "Sample" }] }
    ]
    readonly property var orders: [
        { key: "timeline", name: "Timeline order", forward: "first to last", backward: "last to first" },
        { key: "name", name: "Name", forward: "A to Z", backward: "Z to A" },
        { key: "length", name: "Length", forward: "longest first", backward: "shortest first" },
        { key: "uses", name: "Times used", forward: "most first", backward: "least first" },
        { key: "bin", name: "Bin", forward: "A to Z", backward: "Z to A" }
    ]
    property var picked: ({}) // Group → the kinds chosen in it.
    readonly property var tokens: [].concat(...facets.map(f => f.kinds.filter(k => picked[f.key]?.includes(k.key)).map(k => ({ facet: f.key, key: k.key, name: k.name }))))
    property string wantedBin: ""
    readonly property var bins: Array.from(new Set(sources.map(c => c.bin).filter(Boolean))).sort()
    readonly property string binNames: JSON.stringify(bins)
    readonly property string chosenBin: bins.includes(wantedBin) ? wantedBin : ""
    readonly property var terms: parse(query.text)
    readonly property bool narrowed: tokens.length > 0 || !!chosenBin || terms.length > 0
    readonly property bool searchable: sources.length >= 5 || sources.some(c => !!c.bin || !!c.tags)
    readonly property var filtered: ranked(entries.filter(e => matches(e, ""))).map(e => e.item)
    // The list only starts over when it shows other files, not after every edit.
    readonly property string shownKey: JSON.stringify(filtered.map(c => c.id))
    readonly property var shown: JSON.parse(shownKey)
    readonly property string question: JSON.stringify([picked, chosenBin, query.text, view.order, view.reverse])
    property string answered: ""
    readonly property int missing: sources.filter(c => c.missing).length
    property var marked: []
    property string anchor: ""
    property string cursor: ""
    // Files a filter hides are never acted on.
    readonly property var selection: shown.filter(id => marked.includes(id))
    readonly property bool writable: !Studio.readOnly && !Studio.busy
    readonly property string current: Studio.selectedSourceId
    onCurrentChanged: follow()
    onShownChanged: relist()
    onSearchableChanged: if (!searchable) query.clear()
    Component.onCompleted: relist()

    function tagsOf(item) {
        return (item.tags || "").split(",").map(t => t.trim()).filter(Boolean);
    }
    function duration(seconds) {
        if (seconds < 59.95)
            return Math.round(seconds * 10) / 10 + " s";
        const whole = Math.round(seconds), pad = n => String(n).padStart(2, "0");
        const hours = Math.floor(whole / 3600), minutes = Math.floor(whole / 60) % 60;
        return (hours ? hours + ":" + pad(minutes) : minutes) + ":" + pad(whole % 60);
    }
    function files(count) {
        return count + (count === 1 ? " file" : " files");
    }
    function fits(kind, e) {
        const item = e.item;
        switch (kind) {
        case "used": return e.uses > 0;
        case "unused": return e.uses === 0;
        case "video": return !item.audioOnly && item.audio;
        case "silent": return !item.audioOnly && !item.audio;
        case "sound": return item.audioOnly;
        case "missing": return item.missing;
        case "duplicate": return item.duplicate;
        case "unsorted": return !item.bin;
        case "untagged": return e.tags.length === 0;
        case "copied": return !item.linked && !item.sample;
        case "linked": return item.linked;
        case "sample": return item.sample;
        }
        return false;
    }
    // Words, "whole phrases", -without, name: bin: tag: is:unused, and lengths such as >5s.
    function parse(text) {
        const list = [];
        const pattern = /(-?)(?:(name|bin|tag|is):)?(?:"([^"]*)"?|(\S+))/g, asked = text.toLowerCase();
        for (let found = pattern.exec(asked); found; found = pattern.exec(asked)) {
            const [, minus, field, phrase, word] = found;
            const value = phrase ?? word;
            const length = !field && phrase === undefined && /^([<>])(\d+(?:\.\d+)?)s?$/.exec(value);
            if (length)
                list.push({ field: length[1], value: Number(length[2]), without: !!minus });
            else if (value && !/^(name|bin|tag|is):$/.test(value))
                list.push({ field: field || "", value: value, whole: phrase !== undefined, without: !!minus });
        }
        return list;
    }
    function meets(term, e) {
        const has = words => term.whole ? words === term.value : words.includes(term.value);
        switch (term.field) {
        case ">": return e.seconds > term.value;
        case "<": return e.seconds < term.value;
        case "name": return e.item.name.toLowerCase().includes(term.value);
        case "bin": return has(e.item.bin.toLowerCase());
        case "tag": return e.tags.some(has);
        case "is": return facets.some(f => f.kinds.some(k => k.key.startsWith(term.value) && fits(k.key, e)));
        }
        return e.words.includes(term.value);
    }
    function matches(e, except) {
        return (!chosenBin || e.item.bin === chosenBin) && terms.every(t => meets(t, e) !== t.without) &&
               facets.every(f => f.key === except || !picked[f.key]?.length || picked[f.key].some(k => fits(k, e)));
    }
    // How many files this choice would list next to the other groups.
    function count(facet, kind) {
        return entries.filter(e => matches(e, facet) && fits(kind, e)).length;
    }
    function toggle(facet, kind) {
        const now = picked[facet] || [];
        picked = Object.assign({}, picked, { [facet]: now.includes(kind) ? now.filter(k => k !== kind) : now.concat(kind) });
    }
    function showAll() {
        picked = ({});
        wantedBin = "";
        query.clear();
    }
    function showMissing() {
        showAll();
        picked = ({ health: ["missing"] });
    }
    function sortBy(key) {
        view.reverse = view.order === key && !view.reverse;
        view.order = key;
    }
    function ranked(list) {
        const natural = text => text.toLowerCase().replace(/\d+/g, d => d.padStart(12, "0"));
        const value = ({
            name: e => natural(e.item.name),
            length: e => -e.seconds,
            uses: e => -e.uses,
            bin: e => e.item.bin ? "0" + natural(e.item.bin) : "1"
        })[view.order] || (e => e.order);
        const turn = view.reverse ? -1 : 1;
        return list.map(e => ({ e: e, v: value(e) })).sort((a, b) => (a.v < b.v ? -turn : a.v > b.v ? turn : a.e.order - b.e.order)).map(r => r.e);
    }
    function relist() {
        const place = answered === question ? list.contentY : 0;
        answered = question;
        list.model = shown;
        list.forceLayout();
        list.contentY = Math.max(0, Math.min(place, list.contentHeight - list.height));
        follow();
    }
    function follow() {
        const at = shown.indexOf(current);
        if (at >= 0 && answered === question)
            list.positionViewAtIndex(at, ListView.Contain);
    }
    function step(by) {
        const at = shown.indexOf(cursor) + by;
        cursor = shown[Math.max(0, Math.min(at, shown.length - 1))] || "";
        list.positionViewAtIndex(Math.max(0, shown.indexOf(cursor)), ListView.Contain);
    }
    function mark(id, through) {
        const from = shown.indexOf(anchor), to = shown.indexOf(id);
        if (through && from >= 0)
            marked = Array.from(new Set(marked.concat(shown.slice(Math.min(from, to), Math.max(from, to) + 1))));
        else
            marked = marked.includes(id) ? marked.filter(m => m !== id) : marked.concat(id);
        anchor = id;
    }
    function visit(use) {
        Studio.selectClip(use.id);
        Studio.player.seek(use.at);
    }
    function visitNext(id) {
        visit(uses[id].find(u => u.at > Studio.player.position) ?? uses[id][0]);
    }
    function open(id) {
        if (uses[id])
            visit(uses[id][0]);
        else if (known[id])
            shell.dialogs.insert(known[id]);
    }
    function selectUses(id) {
        Studio.selectSourceClips(id);
    }
    function placeSelection() {
        if (writable) Studio.appendMedia(selection);
    }
    // Without a folder each file stays in its bin. Tags are added, or taken away with a minus.
    function organize(folder, words) {
        const edits = words.split(",").map(t => t.trim()).filter(Boolean);
        const gone = edits.filter(t => t.startsWith("-")).map(t => t.slice(1).trim().toLowerCase());
        const changes = [];
        for (const id of selection) {
            const item = known[id], before = tagsOf(item);
            const tags = before.filter(t => !gone.includes(t.toLowerCase()));
            for (const word of edits)
                if (!word.startsWith("-") && !tags.some(t => t.toLowerCase() === word.toLowerCase()))
                    tags.push(word);
            const change = { id: id, bin: folder ?? item.bin, tags: tags.join(", ") };
            if (change.tags.length > 500)
                return shell.tell("Shorten the tags of " + item.name);
            if (change.bin !== item.bin || change.tags !== before.join(", "))
                changes.push(change);
        }
        if (writable) Studio.organizeMedia(changes);
    }
    Settings {
        id: view
        category: "bin/v1"
        location: Studio.layoutFile
        property string order: "timeline"
        property bool reverse: false
        property bool dense: false
    }
    Connections {
        target: Application
        // A card can be ejected or plugged in while another app is in front.
        function onStateChanged() {
            if (Application.state === Qt.ApplicationActive && bin.sources.some(c => c.linked))
                bin.scan++;
        }
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: [StandardKey.Find]
        enabled: bin.shell.clearKeys && query.visible
        onActivated: {
            query.forceActiveFocus(Qt.ShortcutFocusReason);
            query.selectAll();
        }
    }
    component Drop: Popup {
        id: drop
        padding: 12
        margins: 8
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent
        onAboutToShow: Theme.openMenu = drop
        onAboutToHide: if (Theme.openMenu === drop)
            Theme.openMenu = null
        background: Rectangle {
            color: Theme.raised
            radius: 9
            border.color: Theme.line
        }
    }
    component Chip: Tool {
        small: true
        padding: 7
        implicitHeight: 24
        iconSize: 11
    }
    // A page name with a line of light under the open one.
    // How often the current cut uses a file. Pressing it goes to the next place.
    component UseMark: Tool {
        required property string file
        required property int count
        objectName: "binUses"
        visible: count > 0
        text: count + "×"
        padding: 6
        small: true
        quiet: true
        font.pixelSize: 11
        tint: Theme.gold
        hint: count > 1 ? "Used " + count + " times in this cut. Go to the next one." : "Go to where this cut uses it."
        onClicked: bin.visitNext(file)
    }
    component Caption: LabelText {
        color: Theme.secondary
        font.pixelSize: 11
        Layout.fillWidth: true
    }
    Menu {
        id: orderMenu
        width: 230
        onAboutToShow: Theme.openMenu = orderMenu
        onAboutToHide: if (Theme.openMenu === orderMenu)
            Theme.openMenu = null
        Instantiator {
            model: bin.orders
            delegate: MenuItem {
                required property var modelData
                readonly property bool on: view.order === modelData.key
                objectName: "sort-" + modelData.key
                text: modelData.name + (on ? "  ·  " + (view.reverse ? modelData.backward : modelData.forward) : "")
                font.weight: on ? Font.DemiBold : Font.Normal
                Hint { text: parent.on ? "Choose again to turn this order around." : "Sort the bin." }
                onTriggered: bin.sortBy(modelData.key)
            }
            onObjectAdded: (index, object) => orderMenu.insertItem(index, object)
            onObjectRemoved: (index, object) => orderMenu.removeItem(object)
        }
    }
    Menu {
        id: fileMenu
        width: 230
        property string file: ""
        readonly property var item: bin.known[file] ?? ({})
        readonly property bool picture: bin.writable && !item.audioOnly
        readonly property int uses: bin.uses[file]?.length ?? 0
        onAboutToShow: Theme.openMenu = fileMenu
        onAboutToHide: if (Theme.openMenu === fileMenu)
            Theme.openMenu = null
        MenuItem {
            text: fileMenu.item.audioOnly ? "Place at playhead" : "Add to end of film"
            enabled: bin.writable
            onTriggered: Studio.place(fileMenu.file, "append")
        }
        MenuItem {
            objectName: "insertHere"
            text: "Insert at playhead"
            Hint { text: "Later clips move aside." }
            enabled: fileMenu.picture
            onTriggered: Studio.place(fileMenu.file, "insert")
        }
        MenuItem {
            text: "Overwrite at playhead"
            Hint { text: "Replace what is there. Nothing moves." }
            enabled: fileMenu.picture
            onTriggered: Studio.place(fileMenu.file, "overwrite")
        }
        MenuItem {
            text: "Lay over on V2"
            enabled: fileMenu.picture
            onTriggered: Studio.place(fileMenu.file, "overlay")
        }
        MenuItem {
            text: "Only its sound at playhead"
            enabled: fileMenu.picture && !!fileMenu.item.audio
            onTriggered: Studio.place(fileMenu.file, "sound")
        }
        MenuItem {
            text: "Choose a range…"
            enabled: bin.writable
            onTriggered: bin.shell.dialogs.insert(fileMenu.item)
        }
        MenuSeparator {}
        MenuItem {
            objectName: "selectUses"
            text: "Select in timeline" + (fileMenu.uses > 1 ? "  ·  " + fileMenu.uses + " clips" : "")
            enabled: fileMenu.uses > 0
            onTriggered: bin.selectUses(fileMenu.file)
        }
        MenuItem {
            text: "Bin, tags and originals…"
            onTriggered: bin.shell.dialogs.workbench.show(0, fileMenu.file)
        }
    }
    Drop {
        id: filters
        parent: finding
        y: finding.height + 4
        width: finding.width
        ColumnLayout {
            width: parent.width
            spacing: 6
            Repeater {
                model: filters.visible ? bin.facets : []
                ColumnLayout {
                    id: facet
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 4
                    Caption { text: facet.modelData.name }
                    Flow {
                        Layout.fillWidth: true
                        spacing: 4
                        Repeater {
                            model: facet.modelData.kinds
                            Chip {
                                required property var modelData
                                readonly property int found: bin.count(facet.modelData.key, modelData.key)
                                objectName: "facet-" + facet.modelData.key + "-" + modelData.key
                                text: modelData.name + "  " + found
                                hint: "Show " + bin.files(found)
                                active: !!bin.picked[facet.modelData.key]?.includes(modelData.key)
                                enabled: active || found > 0
                                onClicked: bin.toggle(facet.modelData.key, modelData.key)
                            }
                        }
                    }
                }
            }
            Caption {
                Layout.topMargin: 4
                wrapMode: Text.Wrap
                text: "Search also reads  tag:hero   bin:beach   is:unused   >5s   -without"
            }
        }
    }
    Drop {
        id: organizer
        parent: selecting
        y: -height - 4
        width: selecting.width
        function apply(folder) {
            close();
            bin.organize(folder, tagWords.text);
        }
        onAboutToShow: {
            folderName.clear();
            tagWords.clear();
        }
        ColumnLayout {
            width: parent.width
            spacing: 8
            Caption { text: "Move to a bin" }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: organizer.visible ? bin.bins.concat("") : []
                    Chip {
                        required property string modelData
                        text: modelData || "No bin"
                        width: Math.min(implicitWidth, organizer.availableWidth)
                        hint: "Move " + bin.files(bin.selection.length) + " here"
                        onClicked: organizer.apply(modelData)
                    }
                }
            }
            Field {
                id: folderName
                objectName: "batchBin"
                Layout.fillWidth: true
                implicitHeight: 33
                padding: 8
                maximumLength: 80
                placeholderText: "New bin"
                Accessible.name: placeholderText
                onAccepted: confirm.click()
            }
            Caption { text: "Tags" }
            Field {
                id: tagWords
                objectName: "batchTags"
                Layout.fillWidth: true
                implicitHeight: 33
                padding: 8
                maximumLength: 500
                placeholderText: "Add, or -remove"
                Accessible.name: "Tags to add, or to remove with a minus"
                onAccepted: confirm.click()
            }
            Tool {
                id: confirm
                objectName: "applyOrganize"
                small: true
                primary: true
                Layout.fillWidth: true
                text: "Organize " + bin.files(bin.selection.length)
                enabled: bin.writable && !!(folderName.text.trim() || tagWords.text.trim())
                onClicked: organizer.apply(folderName.text.trim() || undefined)
            }
        }
    }
    color: Theme.tools
    radius: 10
    border.width: 1
    border.color: Theme.panelBorder
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10
        RowLayout {
            Layout.fillWidth: true
            Layout.rightMargin: -2
            spacing: 2
            LabelText {
                text: bin.width < 286 ? "Bin" : "Project bin"
                font.pixelSize: 15
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }
            Tool {
                small: true
                quiet: true
                glyph: "plus"
                hint: "Add video or sound  ⌘I"
                enabled: !Studio.readOnly && !Studio.busy
                onClicked: bin.shell.dialogs.pick(false)
            }
            Tool {
                small: true
                quiet: true
                glyph: "more"
                hint: "Organize bins, tag clips or reconnect a camera card."
                onClicked: bin.shell.dialogs.workbench.show(0,Studio.selectedSourceId)
            }
            PanelGrip {
                panelId: "bin"
                shell: bin.shell
            }
            Tool {
                objectName: "close-bin"
                visible: !bin.shell.floatingPanels.includes("bin")
                small: true
                quiet: true
                implicitWidth: 24
                implicitHeight: 24
                iconSize: 13
                glyph: "close"
                hint: "Close Project bin"
                Accessible.name: "Close Project bin"
                onClicked: bin.shell.togglePanel("bin")
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 0
            PageTab {
                objectName: "binMediaTab"
                active: bin.tab === 0
                text: "Media"
                Layout.fillWidth: true
                onClicked: bin.tab = 0
            }
            PageTab {
                objectName: "binTransitionsTab"
                active: bin.tab === 1
                text: "Transitions"
                Layout.fillWidth: true
                onClicked: bin.tab = 1
            }
        }
        ColumnLayout {
            visible: bin.tab === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10
        RowLayout {
            Layout.fillWidth: true
            spacing: 3
            Choice {
                id: cuts
                objectName: "cutPicker"
                Accessible.name: "Current edit"
                Layout.fillWidth: true
                Layout.preferredWidth: 100
                implicitHeight: 32
                model: Studio.sequenceList
                textRole: "title"
                valueRole: "id"
                currentIndex: Math.max(0, Studio.sequenceList.findIndex(c => c.id === Studio.sequenceId))
                enabled: !Studio.busy && !Studio.readOnly && count > 1
                onActivated: Studio.switchCut(currentValue)
            }
            Tool {
                glyph: "copy"
                hint: "Duplicate this cut"
                enabled: !Studio.readOnly
                small: true
                quiet: true
                onClicked: bin.shell.dialogs.duplicate()
            }
            Choice {
                id: collection
                objectName: "binGroups"
                Layout.fillWidth: true
                Layout.preferredWidth: 100
                implicitHeight: 32
                visible: count > 1
                Accessible.name: "Filter by bin"
                model: ["All bins"].concat(JSON.parse(bin.binNames))
                function sync() {
                    currentIndex = bin.bins.indexOf(bin.chosenBin) + 1;
                }
                onModelChanged: sync()
                onActivated: index => bin.wantedBin = index > 0 ? bin.bins[index - 1] : ""
                Connections {
                    target: bin
                    function onChosenBinChanged() { collection.sync(); }
                }
            }
        }
        RowLayout {
            id: finding
            visible: bin.searchable
            Layout.fillWidth: true
            spacing: 4
            Field {
                id: query
                objectName: "filterBin"
                Layout.fillWidth: true
                Layout.minimumWidth: 60
                Layout.preferredWidth: 120
                implicitHeight: 33
                padding: 8
                placeholderText: "Name, bin or tag"
                Accessible.name: placeholderText
                Accessible.description: "Arrow keys choose a file. Return shows it in the timeline."
                Keys.onEscapePressed: {clear(); bin.forceActiveFocus()}
                Keys.onDownPressed: bin.step(1)
                Keys.onUpPressed: bin.step(-1)
                Keys.onReturnPressed: event => accept(event)
                Keys.onEnterPressed: event => accept(event)
                function accept(event) {
                    const id = bin.shown.includes(bin.cursor) ? bin.cursor : bin.shown[0];
                    if (id && event.modifiers & Qt.ControlModifier)
                        bin.mark(id, false);
                    else if (id)
                        bin.open(id);
                }
            }
            Tool {
                objectName: "binFilter"
                small: true
                quiet: !active
                active: filters.visible || bin.tokens.length > 0
                glyph: "settings"
                hint: "Filter by use, media or condition"
                onClicked: filters.visible ? filters.close() : filters.open()
            }
        }
        Flow {
            visible: bin.tokens.length > 0
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: bin.tokens
                Chip {
                    required property var modelData
                    objectName: "token-" + modelData.facet + "-" + modelData.key
                    active: true
                    text: modelData.name
                    glyph: "close"
                    hint: "Remove this filter"
                    onClicked: bin.toggle(modelData.facet, modelData.key)
                }
            }
        }
        Chip {
            objectName: "binMissing"
            visible: bin.missing > 0
            quiet: true
            padding: 2
            glyph: "alert"
            iconSize: 14
            tint: Theme.gold
            text: bin.files(bin.missing) + " missing"
            hint: "List files whose originals moved or are on a card that is not connected."
            onClicked: bin.showMissing()
        }
        RowLayout {
            visible: bin.sources.length > 0 && (bin.searchable || bin.narrowed)
            Layout.fillWidth: true
            Layout.topMargin: -6
            Layout.bottomMargin: -6
            spacing: 0
            Caption {
                objectName: "binSummary"
                text: (bin.narrowed ? bin.filtered.length + " of " : "") + bin.files(bin.sources.length) + "  ·  " +
                      bin.duration(bin.filtered.reduce((sum, c) => sum + Number(c.seconds), 0))
            }
            Tool {
                objectName: "clearBinFilters"
                visible: bin.narrowed
                small: true
                quiet: true
                text: "Clear"
                hint: "Show every file again"
                onClicked: bin.showAll()
            }
            Tool {
                id: sorter
                readonly property var order: bin.orders.find(o => o.key === view.order) ?? bin.orders[0]
                objectName: "binSort"
                small: true
                quiet: true
                active: view.order !== "timeline" || view.reverse
                glyph: view.reverse ? "up" : "down"
                iconSize: 15
                hint: "Sort  ·  " + order.name + ", " + (view.reverse ? order.backward : order.forward)
                onClicked: orderMenu.popup(sorter, 0, sorter.height)
            }
            Tool {
                objectName: "binDensity"
                small: true
                quiet: true
                glyph: view.dense ? "image" : "text"
                iconSize: 15
                hint: view.dense ? "Show large pictures" : "Show a compact list"
                onClicked: view.dense = !view.dense
            }
        }
        LabelText {
            visible: bin.filtered.length === 0
            text: bin.sources.length ? "No matching files." : "Add a clip to get started."
            color: Theme.secondary
            Layout.fillWidth: true
        }
        Tool {
            objectName: "binEmptyClear"
            visible: bin.filtered.length === 0 && bin.sources.length > 0
            small: true
            text: "Show every file"
            hint: "Clear the search and filters"
            onClicked: bin.showAll()
        }
        ListView {
            id: list
            objectName: "binFiles"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: view.dense ? 1 : 8
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: card
                objectName: "binCard"
                required property string modelData
                readonly property var item: bin.known[modelData] ?? ({})
                readonly property string title: item.name ?? ""
                readonly property int uses: bin.uses[modelData]?.length ?? 0
                readonly property bool chosen: bin.marked.includes(modelData)
                readonly property bool current: bin.current === modelData
                readonly property bool sound: !!item.audioOnly
                readonly property var tags: view.dense ? [] : bin.tagsOf(item)
                readonly property int words: tags.length ? 68 : 44 // Under the picture.
                width: list.width - 3
                height: view.dense ? 44 : art.height + words
                radius: 6
                color: chosen ? Theme.selected : over.hovered ? Theme.hover : view.dense && current ? Theme.raised : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.feedbackMs } }
                Accessible.role: Accessible.ListItem
                Accessible.name: title
                HoverHandler { id: over }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    cursorShape: Qt.PointingHandCursor
                    Hint { text: "Select this media in the timeline, or open its insert options. ⌘-click or ⇧-click to select several. Right-click for more." }
                    onClicked: mouse => {
                        if (mouse.button === Qt.RightButton) {
                            fileMenu.file = card.modelData;
                            fileMenu.popup();
                        } else if (mouse.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))
                            bin.mark(card.modelData, !!(mouse.modifiers & Qt.ShiftModifier));
                        else
                            bin.open(card.modelData);
                    }
                }
                Item {
                    id: art
                    objectName: "binArt"
                    x: view.dense ? 6 : 0
                    y: view.dense ? 4 : 0
                    width: view.dense ? 64 : parent.width
                    height: view.dense ? 36 : Math.max(32, Math.min(card.sound ? 40 : width * 9 / 16, 260, list.height - card.words))
                    Rectangle {
                        anchors.fill: parent
                        color: card.sound ? Qt.alpha(Theme.teal, .12) : Theme.surround
                        radius: 5
                    }
                    Glyph {
                        anchors.centerIn: parent
                        name: card.sound ? "audio" : "film"
                        size: view.dense ? 18 : 24
                        ink: card.sound ? Theme.teal : Theme.muted
                    }
                    Image {
                        anchors.fill: parent
                        visible: source.toString().length > 0
                        source: bin.posters[card.modelData] || ""
                        sourceSize.width: 245
                        asynchronous: true
                        fillMode: Image.PreserveAspectFit
                    }
                    Picture {
                        objectName: "binThumbnail"
                        anchors.fill: parent
                        frame: Studio.thumbnail(card.item.id ?? "")
                        crop: false
                        radius: 5
                    }
                    Rectangle {
                        visible: card.current && !view.dense
                        anchors.fill: parent
                        color: "transparent"
                        radius: 5
                        border.width: 2
                        border.color: Theme.gold
                    }
                    Row {
                        visible: !view.dense
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: 6
                        spacing: 3
                        UseMark {
                            id: used
                            file: card.modelData
                            count: card.uses
                            implicitHeight: 20
                            background: Rectangle {
                                radius: 4
                                color: used.hovered ? Theme.hover : bin.scrim
                                border.width: used.visualFocus ? 2 : 0
                                border.color: Theme.focus
                            }
                        }
                        Rectangle {
                            color: bin.scrim
                            radius: 4
                            width: stamp.implicitWidth + 10
                            height: 20
                            LabelText {
                                id: stamp
                                anchors.centerIn: parent
                                font.family: Theme.mono
                                font.pixelSize: 11
                                text: bin.duration(Number(card.item.seconds))
                            }
                        }
                    }
                    Tool {
                        objectName: "binMark"
                        x: 4
                        y: 4
                        padding: 0
                        implicitWidth: 22
                        implicitHeight: 22
                        iconSize: 13
                        active: card.chosen
                        glyph: card.chosen ? "check" : ""
                        hint: card.chosen ? "Leave out of the selection" : "Select to place or organize several files"
                        opacity: card.chosen || over.hovered || visualFocus || bin.selection.length ? 1 : 0
                        onClicked: bin.mark(card.modelData, false)
                    }
                }
                Glyph {
                    id: kind
                    visible: !view.dense
                    x: 5
                    anchors.verticalCenter: heading.verticalCenter
                    name: card.sound ? "audio" : "film"
                    size: 13
                    ink: card.sound ? Theme.teal : Theme.ice
                }
                LabelText {
                    id: heading
                    x: view.dense ? art.x + art.width + 8 : kind.x + kind.width + 6
                    y: view.dense ? 6 : art.height + 5
                    width: controls.x - x - 4
                    font.weight: Font.DemiBold
                    font.pixelSize: view.dense ? 12 : 13
                    color: card.current ? Theme.gold : Theme.text
                    text: card.title
                }
                LabelText {
                    x: view.dense ? heading.x : kind.x
                    y: view.dense ? 23 : art.height + 23
                    width: controls.x - x - 4
                    text: [card.item.missing ? "Missing" : "", view.dense ? bin.duration(Number(card.item.seconds)) : "", card.item.bin,
                           card.item.missing || view.dense && card.item.bin ? "" : card.item.sample ? "Sample" : card.item.linked ? "Linked" : "Copied",
                           card.item.duplicate ? "duplicate" : "", !view.dense && !card.sound && !card.item.audio ? "silent" : ""].filter(Boolean).join(" · ")
                    color: card.item.missing ? Theme.gold : Theme.secondary
                    font.pixelSize: 11
                }
                Item {
                    visible: card.tags.length > 0
                    x: 4
                    y: art.height + 43
                    width: parent.width - 8
                    height: 20
                    clip: true
                    Row {
                        spacing: 4
                        Repeater {
                            model: card.tags
                            Chip {
                                required property string modelData
                                objectName: "binTag"
                                implicitHeight: 20
                                font.pixelSize: 11
                                text: modelData
                                hint: "Show everything tagged " + modelData
                                onClicked: query.text = "tag:\"" + modelData.replace(/"/g, "") + "\""
                            }
                        }
                    }
                }
                Row {
                    id: controls
                    anchors.right: parent.right
                    y: view.dense ? 8 : art.height + 7
                    Tool {
                        objectName: "binRepair"
                        visible: !!card.item.missing
                        glyph: "alert"
                        tint: Theme.gold
                        iconSize: 15
                        small: true
                        quiet: true
                        implicitWidth: 28
                        implicitHeight: 28
                        hint: "Reconnect this original"
                        onClicked: bin.shell.dialogs.workbench.show(0, card.modelData)
                    }
                    UseMark {
                        visible: view.dense && count > 0
                        file: card.modelData
                        count: card.uses
                        implicitHeight: 28
                    }
                    Tool {
                        glyph: "plus"
                        small: true
                        iconSize: 15
                        quiet: true
                        implicitWidth: 28
                        implicitHeight: 28
                        enabled: bin.writable
                        hint: card.sound ? "Place sound at the playhead" : "Add to end of film"
                        onClicked: Studio.place(card.modelData, "append")
                    }
                    Tool {
                        visible: !view.dense
                        glyph: "more"
                        quiet: true
                        small: true
                        iconSize: 16
                        implicitWidth: 28
                        implicitHeight: 28
                        hint: "Choose how to insert"
                        enabled: bin.writable
                        onClicked: bin.shell.dialogs.insert(card.item)
                    }
                }
                // The open file in the compact list, and the file the arrow keys are on.
                Rectangle {
                    visible: view.dense && card.current
                    width: 2
                    height: parent.height
                    color: Theme.gold
                }
                Rectangle {
                    visible: bin.cursor === card.modelData && query.activeFocus
                    anchors.fill: parent
                    color: "transparent"
                    radius: 6
                    border.width: 2
                    border.color: Theme.focus
                }
            }
        }
        RowLayout {
            id: selecting
            visible: bin.selection.length > 0
            Layout.fillWidth: true
            spacing: 0
            LabelText {
                objectName: "binSelection"
                Layout.fillWidth: true
                Layout.minimumWidth: 20
                font.pixelSize: 12
                font.weight: Font.DemiBold
                text: bin.selection.length + " selected"
            }
            Tool {
                objectName: "selectShown"
                small: true
                quiet: true
                text: "All"
                hint: "Select every file listed"
                enabled: bin.selection.length < bin.shown.length
                onClicked: bin.marked = Array.from(new Set(bin.marked.concat(bin.shown)))
            }
            Tool {
                objectName: "placeSelection"
                small: true
                quiet: true
                glyph: "plus"
                hint: "Add movies to the end of the film in this order, and sounds at the playhead."
                enabled: bin.writable
                onClicked: bin.placeSelection()
            }
            Tool {
                objectName: "organizeSelection"
                small: true
                quiet: !active
                active: organizer.visible
                glyph: "folder"
                hint: "Move to a bin or change tags"
                enabled: bin.writable
                onClicked: organizer.visible ? organizer.close() : organizer.open()
            }
            Tool {
                objectName: "clearSelection"
                small: true
                quiet: true
                glyph: "close"
                iconSize: 14
                hint: "Clear the selection"
                onClicked: bin.marked = []
            }
        }
        }
        TransitionsTray {
            visible: bin.tab === 1
            horizontal: false
            shell: bin.shell
            linkHandles: bin.shell.linkFadeHandles
            onLinkHandlesToggled: linked => bin.shell.linkFadeHandles = linked
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.line
        }
        RowLayout {
            readonly property bool exported: !!Studio.lastExport.movie
            Layout.fillWidth: true
            Layout.topMargin: -4
            Layout.bottomMargin: -4
            spacing: 0
            Tool {
                text: parent.exported ? "" : "Project folder"
                glyph: "folder"
                small: true
                quiet: true
                hint: "Project folder. " + Theme.actionHints["Project folder"]
                onClicked: Qt.openUrlExternally(Studio.folder)
            }
            Item {
                Layout.fillWidth: true
            }
            Tool {
                visible: parent.exported
                text: "Export r" + (Studio.lastExport.revision || 0)
                glyph: "export"
                iconSize: 15
                small: true
                quiet: true
                hint: "Show the latest export folder"
                onClicked: Qt.openUrlExternally(Studio.movieFolder(Studio.lastExport.movie))
            }
            Tool {
                visible: parent.exported
                text: "YouTube…"
                small: true
                quiet: true
                hint: "Share the last export on YouTube"
                onClicked: bin.shell.dialogs.shareLast()
            }
        }
    }
}
