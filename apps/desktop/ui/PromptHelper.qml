pragma ComponentBehavior: Bound
import QtQuick

Tool {
    id: helper
    required property string kind
    required property TextBox field
    property bool listening: true // Another field with the same task can be open on top.
    readonly property string writer: Film.defaults.writer || ""
    visible: writer === "chatgpt" || writer === "claude" || writer.startsWith("web.")
    property string original: "" // My words before the last refinement.
    property string refined: ""
    readonly property bool undoing: !!refined && field.text === refined
    text: undoing ? "Undo refine" : "Refine prompt"
    glyph: undoing ? "undo" : "spark"
    enabled: !Studio.busy && !!field.text.trim()
    hint: undoing ? "Put back the words you had before this refinement." : "Review this description with your selected writer before saving"
    onClicked: {
        if (undoing)
            write(original);
        else
            Film.assist(kind, field.text, writer, "");
    }
    // Edits through the text cursor stay in the field's own undo history.
    function write(text) {
        const box = field.input;
        box.remove(0, box.length);
        box.insert(0, text);
        box.forceActiveFocus();
    }
    Connections {
        target: Film
        function onPromptAccepted(task, text) {
            if (task === helper.kind && helper.visible && helper.listening) {
                helper.original = helper.field.text;
                helper.write(text);
                helper.refined = helper.field.text;
            }
        }
    }
}
