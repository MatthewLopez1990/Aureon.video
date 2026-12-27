pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

// What a direction sends to the chosen model, with quick ways to complete and correct it.
ColumnLayout {
    id: inputs
    required property TextBox editor
    readonly property string motion: Film.defaults.motion || ""
    readonly property var route: motion ? Film.choices("motion").find(r => r.id === motion) || ({}) : ({})
    readonly property var resolved: editor.text.includes("@") ? Film.resolve(editor.text, motion) : ({})
    readonly property var refs: resolved.refs || []
    readonly property string words: editor.text.trim()
    readonly property string model: (route.name || "").split(" · ")[route.online ? 1 : 0] || "This model"
    readonly property bool writable: !Studio.readOnly && !editor.readOnly
    property bool guided: false // The shot board has its own direction menus.
    readonly property int excess: (resolved.direction || words).length - (route.promptLimit || Infinity)
    readonly property bool crowded: route.limit > 0 && refs.length > route.limit
    readonly property bool missing: !!words && !resolved.error && refs.length < (route.minRefs || 0)
    readonly property var notes: check(words)
    property string before: "" // The words a button replaced, until something else changes them.
    property string after: ""
    readonly property bool undoable: writable && before !== after && editor.text === after
    Layout.fillWidth: true
    spacing: 6

    readonly property var mentioned: ({
        "Camera": /\b(camera|handheld|tracking shot|dolly)\b/i,
        "Framing": /\b(wide|medium|long|full) shot\b|close-up|overhead|\b(low|high) angle\b|seen from/i,
        "Light": /light|\blit\b|sun|dusk|dawn|moon|lamp|shadow|night|overcast|neon/i,
        "Focus": /\b(focus|bokeh|depth of field|blur)\b/i,
        "Pace": /\b(slow|quick|fast|gentl|sudden|energetic|real-time)/i
    })
    readonly property var moves: [/\bpush(es|ing)? in\b/i, /\bpull(s|ing)? (back|out)\b/i, /\bpan(s|ning)? (left|right|up|down)\b/i,
        /\btilt(s|ing)? (up|down)\b/i, /\bzoom(s|ing)? (in|out)\b/i, /\bcamera (circles|orbits)\b/i,
        /\bcamera (rises|descends)\b/i, /\bcamera (follows|moves alongside)\b/i, /\bcamera (holds|stays)\b/i]
    function check(text) {
        const found = [];
        if (moves.filter(move => move.test(text)).length > 1)
            found.push("One camera move per clip is easiest to follow.");
        if (/\b(cuts? to|montage|next scene|scene changes)\b/i.test(text))
            found.push("A clip is one continuous shot. Make another shot for the cut.");
        if (/\b(no|without|don[’']t|never)\b/i.test(text))
            found.push("Say what is there. Models often add the thing you rule out.");
        return found.slice(0, 2);
    }
    function pictureCount(count) {
        return count + (count === 1 ? " picture" : " pictures");
    }
    readonly property string sends: {
        if (!words || !route.id || resolved.error)
            return "";
        if (excess > 0)
            return "Direction is " + excess + " characters too long for " + model + ".";
        if (missing)
            return "Attach a picture above, or choose a model that works from words.";
        if (!refs.length)
            return "";
        if (!route.limit)
            return "Sends words only  ·  " + pictureCount(refs.length) + (refs.length === 1 ? " stays here" : " stay here");
        if (crowded)
            return pictureCount(refs.length) + " attached  ·  room for " + route.limit;
        if (route.referenceMode === "start")
            return refs.length > 1 ? "#1 opens the shot and #2 closes it" : "#1 opens the shot";
        const room = route.limit - refs.length;
        return model + " uses " + (refs.length > 1 ? "#1–#" + refs.length : "#1") + (room ? "  ·  room for " + room + " more" : "");
    }
    // Change only the words that differ, so the text cursor's own undo history survives.
    function edit(next) {
        const old = editor.text, box = editor.input;
        let head = 0, tail = 0;
        while (head < Math.min(old.length, next.length) && old[head] === next[head])
            ++head;
        while (tail < Math.min(old.length, next.length) - head && old[old.length - 1 - tail] === next[next.length - 1 - tail])
            ++tail;
        box.remove(head, old.length - tail);
        box.insert(head, next.slice(head, next.length - tail));
        before = old;
        after = editor.text;
        box.forceActiveFocus();
        box.cursorPosition = box.length;
    }
    function undo() {
        edit(before);
        before = after;
    }
    // Lines that only name pictures stay at the end.
    function add(phrase) {
        const lines = editor.text.trim().split("\n");
        let at = lines.length - 1;
        while (at > 0 && /^\s*(@\w+(\.[A-Za-z]+)?\s*)*$/.test(lines[at]))
            --at;
        const line = lines[at].replace(/\s+$/, "");
        lines[at] = line + (!line ? "" : /[.!?…]$/.test(line) ? " " : ". ") + phrase;
        edit(lines.join("\n"));
    }
    function withView(text, alias, view) {
        return text.replace(new RegExp("(^|[^\\w@])@" + alias + "(?!\\w)(?:\\.[A-Za-z]+)?", "gi"),
                            (all, lead) => lead + "@" + alias + "." + view.toLowerCase());
    }
    function keepFirst(count) {
        const kept = refs.slice(0, count);
        let text = editor.text;
        for (const ref of refs)
            if (!kept.some(k => k.alias === ref.alias))
                text = Film.detachPictures(text, ref.alias);
        if ((Film.resolve(text, motion).refs || []).length > count)
            for (const alias of new Set(kept.map(k => k.alias)))
                text = withView(text, alias, kept.find(k => k.alias === alias).view);
        edit(text);
    }
    component Options: Menu {
        id: menu
        required property var entries
        property string prefix
        signal chosen(string value)
        implicitWidth: 320
        Instantiator {
            model: menu.entries
            delegate: MenuItem {
                required property string modelData
                objectName: menu.prefix + modelData
                implicitHeight: 30
                text: modelData
                onTriggered: menu.chosen(modelData)
            }
            onObjectAdded: (index, object) => menu.insertItem(index, object)
            onObjectRemoved: (index, object) => menu.removeItem(object)
        }
    }
    RowLayout {
        Layout.fillWidth: true
        LabelText {
            Layout.fillWidth: true
            color: inputs.resolved.error ? Theme.caution : Theme.secondary
            font.pixelSize: 12
            text: inputs.resolved.error ? "Check image references" : inputs.refs.length ? "Attached images · " + inputs.refs.length : "Text only · no images attached"
        }
        Tool {
            objectName: inputs.editor.objectName + "-undo"
            visible: inputs.undoable
            small: true
            quiet: true
            glyph: "undo"
            iconSize: 14
            text: "Undo"
            hint: "Take back the last change made with these buttons."
            onClicked: inputs.undo()
        }
        Tool {
            visible: inputs.editor.text.includes("@")
            enabled: inputs.writable
            small: true
            quiet: true
            text: "Use text only"
            hint: "Replace image references with names. Keep your original assets."
            onClicked: inputs.edit(Film.detachPictures(inputs.editor.text, ""))
        }
    }
    ListView {
        id: subjects
        Layout.fillWidth: true
        implicitHeight: count ? 42 : 0
        visible: count > 0
        clip: true
        spacing: 6
        orientation: ListView.Horizontal
        ScrollBar.horizontal: ScrollBar {}
        model: Film.assets.filter(a => a.approved > 0)
        delegate: Row {
            id: subject
            required property var modelData
            readonly property var shown: inputs.refs.filter(r => r.alias === modelData.alias)
            readonly property bool pinned: shown.length > 0
            spacing: 2
            Tool {
                objectName: inputs.editor.objectName + "-asset-" + subject.modelData.alias
                text: subject.modelData.name
                glyph: subject.pinned ? "close" : "plus"
                iconSize: 12
                active: subject.pinned
                enabled: inputs.writable
                small: true
                hint: subject.pinned ? "Detach all views of this subject." : "Attach a matching view. Choose another angle next to its name."
                onClicked: {
                    const text = inputs.editor.text.trim();
                    inputs.edit(subject.pinned ? Film.detachPictures(inputs.editor.text, subject.modelData.alias)
                                               : text + (text ? "\n" : "") + Film.pictureCue(subject.modelData.id, inputs.editor.text));
                }
            }
            Tool {
                id: angle
                objectName: inputs.editor.objectName + "-view-" + subject.modelData.alias
                visible: subject.pinned
                enabled: inputs.writable
                small: true
                quiet: true
                text: (subject.shown.length === 1 ? subject.shown[0].view : subject.shown.length + " views") + "  ▾"
                hint: "Choose the one angle of " + subject.modelData.name + " to send."
                onClicked: {
                    views.entries = Film.views(subject.modelData.id).filter(v => v.inUse > 0).map(v => v.name);
                    views.popup(angle, 0, angle.height);
                }
                Options {
                    id: views
                    width: 150
                    entries: []
                    prefix: angle.objectName + "-"
                    onChosen: view => inputs.edit(inputs.withView(inputs.editor.text, subject.modelData.alias, view))
                }
            }
        }
    }
    Refs { model: inputs.refs }
    RowLayout {
        visible: !!inputs.sends
        Layout.fillWidth: true
        SetupNote {
            objectName: inputs.editor.objectName + "-sends"
            text: inputs.sends
            color: inputs.excess > 0 || inputs.missing || inputs.crowded ? Theme.caution : Theme.secondary
            font.pixelSize: 12
        }
        Tool {
            objectName: inputs.editor.objectName + "-keep"
            visible: inputs.crowded && inputs.writable
            small: true
            text: inputs.route.limit === 1 ? "Keep #1" : "Keep first " + inputs.route.limit
            hint: "Detach the other pictures from this direction. Your assets stay."
            onClicked: inputs.keepFirst(inputs.route.limit)
        }
    }
    Flow {
        Layout.fillWidth: true
        spacing: 5
        visible: !inputs.guided && inputs.writable && !!inputs.words
        Repeater {
            model: Theme.directionPhrases
            Tool {
                id: detail
                required property var modelData
                objectName: inputs.editor.objectName + "-add-" + modelData[0]
                visible: !inputs.mentioned[modelData[0]].test(inputs.words)
                small: true
                quiet: true
                text: modelData[0]
                glyph: "plus"
                iconSize: 12
                hint: "This direction doesn’t mention " + modelData[0].toLowerCase() + " yet. Add a phrase."
                onClicked: phrases.popup(detail, 0, detail.height)
                Options {
                    id: phrases
                    entries: detail.modelData[1]
                    prefix: inputs.editor.objectName + "-phrase-"
                    onChosen: phrase => inputs.add(phrase)
                }
            }
        }
    }
    SetupNote {
        objectName: inputs.editor.objectName + "-check"
        visible: inputs.notes.length > 0
        text: inputs.notes.join(" ")
        font.pixelSize: 12
    }
}
