pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// The words of one shot, changed right on the board. A saved change is a new version of the shot.
ColumnLayout {
    id: words
    required property var shell
    required property var shot
    property bool covered: false // A sheet with its own words is open.
    readonly property string text: box.text.trim()
    readonly property bool changed: !!shot && text !== shot.prompt
    readonly property string problem: changed && box.text.includes("@") ? Film.resolve(box.text).error || "" : ""
    property var drafts: ({}) // Unsaved words, kept for each shot while the project is open.
    property string shownId: ""
    property string shownPrompt: ""
    Layout.fillWidth: true
    spacing: 8

    readonly property var details: Theme.directionPhrases
    function detailIn(group) {
        return group[1].find(phrase => box.text.includes(phrase)) || "";
    }
    // One choice from each group. Choosing the same one again takes it out.
    function put(group, phrase) {
        const had = detailIn(group);
        let next = box.text;
        for (const old of group[1])
            next = next.split(old).join("");
        next = next.replace(/[ \t]{2,}/g, " ").trim();
        if (had !== phrase)
            next += (next && !/[.!?…]$/.test(next) ? ". " : next ? " " : "") + phrase;
        box.text = next;
    }
    function show() {
        shownId = shot?.id || "";
        shownPrompt = shot?.prompt || "";
        box.text = drafts[shownId] ?? shownPrompt;
    }
    function forget() {
        delete drafts[shot?.id || ""];
        show();
    }
    function save() {
        if (changed && text && !problem && !Studio.busy)
            Film.storeShot(shot.id, shot.name, text, shot.seconds, shot.scene || "");
    }
    // The shot list is rebuilt after every change in the project. Only another shot or other saved words
    // replace what is being typed.
    onShotChanged: {
        if ((shot?.id || "") !== shownId)
            show();
        else if (shot && shot.prompt !== shownPrompt)
            forget();
    }
    Component.onCompleted: show()
    TextBox {
        id: box
        objectName: "inlineDirection"
        name: "Shot direction"
        Layout.fillWidth: true
        Layout.preferredHeight: textBar.size
        placeholder: "What should we see? Describe the action and camera movement."
        readOnly: Studio.readOnly
        onTextChanged: if (words.shot && words.shownId === words.shot.id) {
            if (text.trim() !== words.shot.prompt)
                words.drafts[words.shownId] = text;
            else
                delete words.drafts[words.shownId];
        }
    }
    ResizeBar {
        id: textBar
        shell: words.shell
        key: "shots.words"
        what: "the direction"
        stacked: true
        standard: Math.max(104, Math.min(210, box.input.contentHeight + 30))
        least: 80
        most: 700
    }
    Flow {
        Layout.fillWidth: true
        spacing: 3
        visible: !Studio.readOnly
        Repeater {
            model: words.details
            Tool {
                id: group
                required property var modelData
                objectName: "detail" + modelData[0]
                small: true
                text: modelData[0]
                glyph: active ? "check" : "plus"
                iconSize: 12
                quiet: !active
                active: !!words.detailIn(modelData)
                hint: words.detailIn(modelData) || "Add a " + modelData[0].toLowerCase() + " direction to this shot."
                onClicked: choices.popup(group, 0, group.height)
                Menu {
                    id: choices
                    objectName: group.objectName + "Menu"
                    width: 330
                    Instantiator {
                        model: group.modelData[1]
                        delegate: MenuItem {
                            required property string modelData
                            objectName: "phrase-" + modelData
                            implicitHeight: 30
                            text: modelData
                            checkable: true
                            checked: words.detailIn(group.modelData) === modelData
                            onTriggered: words.put(group.modelData, modelData)
                        }
                        onObjectAdded: (index, object) => choices.insertItem(index, object)
                        onObjectRemoved: (index, object) => choices.removeItem(object)
                    }
                }
            }
        }
    }
    ShotInputs { editor: box; guided: true }
    SetupNote {
        visible: !!words.problem
        text: words.problem
        color: Theme.gold
    }
    RowLayout {
        visible: words.changed
        Layout.fillWidth: true
        spacing: 6
        Tool {
            objectName: "saveDirection"
            text: "Save direction"
            glyph: "check"
            small: true
            Layout.fillWidth: true
            hint: "Save these words as a new version of the shot. Existing takes stay. Nothing is generated."
            enabled: !!words.text && !words.problem && !Studio.busy && !Studio.readOnly
            onClicked: words.save()
        }
        Tool {
            objectName: "revertDirection"
            text: "Put back"
            small: true
            quiet: true
            hint: "Return to the saved words."
            onClicked: words.forget()
        }
        PromptHelper {
            kind: "videoPrompt"
            objectName: "polishDirection"
            small: true
            field: box
            listening: !words.covered
        }
    }
}
