pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: picker
    property bool forEdit: false
    readonly property string service: choice.currentValue || ""
    readonly property string modelName: modelEntry.text.trim()
    readonly property bool compatible: !!service && (service !== "ollama" || (Film.online && !!modelName))
    property alias choice: choice
    Layout.fillWidth: true
    spacing: 7
    Choice {
        id: choice
        objectName: picker.forEdit ? "editWriter" : "writer"
        Layout.fillWidth: true
        Accessible.name: "Writing method"
        textRole: "name"
        valueRole: "id"
        function refresh() {
            model = Film.writers.map(option => picker.forEdit && option.id === "quick"
                                               ? { id: "quick", name: "Built in · no AI" } : option);
            currentIndex = Math.max(0, model.findIndex(row => row.id === Film.defaults.writer));
        }
        Component.onCompleted: refresh()
        onActivated: Film.prefer("writer", currentValue)
        Connections {
            target: Film
            function onConnectionsChanged() { choice.refresh(); }
        }
    }
    Field {
        id: modelEntry
        Layout.fillWidth: true
        visible: picker.service === "ollama"
        placeholderText: "Installed local model name"
        Accessible.name: placeholderText
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 7
        // A lock where the words stay on this device, a link where another app reads them.
        Glyph {
            readonly property bool stays: ["", "quick", "apple"].includes(picker.service)
            name: stays ? "locked" : "link"
            ink: stays ? Theme.teal : Theme.violet
            size: 13
            Layout.alignment: Qt.AlignTop
            Layout.topMargin: 2
        }
        LabelText {
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            maximumLineCount: 4
            lineHeight: 1.15
            color: Theme.secondary
            font.pixelSize: 12
            text: {
                if (picker.service === "apple")
                    return "Uses Apple’s model on this device. No text leaves your Mac.";
                if (picker.service === "ollama")
                    return Film.online ? "Review the text before sending it to your local Ollama server." : "Enable connections first. Ollama needs a local server.";
                if (picker.service.startsWith("web."))
                    return "Copy a prompt to the app, then paste its reply here for review.";
                if (picker.service === "chatgpt" || picker.service === "claude")
                    return "You’ll review the text first. Your subscription limits apply.";
                if (picker.forEdit)
                    return "Understands common requests in English, on this device. Choose an assistant for anything else.";
                return "Organizes your own words on this device. No account or AI credits needed.";
            }
        }
    }
}
