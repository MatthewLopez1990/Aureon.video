pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Tool {
    id: mic
    required property var field
    required property string subject
    property string fieldId
    property bool permitted: true
    readonly property bool mine: Dictation.target === field
    objectName: "dictate-" + (fieldId || subject)
    visible: permitted && Dictation.supported && !field.readOnly
    enabled: !Dictation.target || mine
    glyph: "mic"
    small: true
    quiet: true
    tint: mine || hovered ? Theme.gold : Theme.secondary
    hint: "Dictate " + (subject || "text")
    onClicked: {
        Studio.player.pause();
        Dictation.begin(field);
    }
    onVisibleChanged: if (!visible && mine) Dictation.cancel()
    onEnabledChanged: if (!enabled && mine) Dictation.cancel()
    Connections {
        target: Dictation
        function onInsertText(destination, first, last, text) {
            if (mic.field !== destination)
                return;
            if (first !== last)
                mic.field.remove(first, last);
            mic.field.insert(first, text);
            mic.field.cursorPosition = first + text.length;
            mic.field.forceActiveFocus();
        }
    }
    onMineChanged: {
        if (mine) {
            dialog.active = true;
            (dialog.item as Sheet)?.open();
        } else
            (dialog.item as Sheet)?.close();
    }
    Loader {
        id: dialog
        active: false
        sourceComponent: Component {
            Sheet {
                id: listening
                parent: Overlay.overlay
                readonly property bool recording: Dictation.state === "listening"
                readonly property bool failed: Dictation.state === "error"
                readonly property bool waiting: Dictation.state === "starting" || Dictation.state === "finishing"
                width: parent ? Math.min(480, parent.width - 26) : 420
                title: failed ? "Dictation unavailable" : recording ? "Listening…" :
                       Dictation.state === "finishing" ? "Finishing dictation…" : "Starting dictation…"
                enter: Transition {}
                exit: Transition {}
                onClosed: Qt.callLater(() => {
                    if (!mic.mine)
                        dialog.active = false;
                })
                onRejected: if (mic.mine) Dictation.cancel()
                ColumnLayout {
                    width: parent.width
                    spacing: 15
                    RowLayout {
                        visible: !listening.failed
                        Layout.fillWidth: true
                        ActivityRing {
                            visible: listening.waiting
                            implicitWidth: 18
                            implicitHeight: 18
                        }
                        Glyph { visible: listening.recording; name: "mic"; size: 19; ink: Theme.gold }
                        LabelText {
                            Layout.fillWidth: true
                            text: mic.subject
                            color: Theme.secondary
                        }
                        Row {
                            visible: listening.recording
                            spacing: 3
                            Layout.preferredHeight: 25
                            Repeater {
                                model: 12
                                Rectangle {
                                    required property int index
                                    anchors.verticalCenter: parent.verticalCenter
                                    radius: 2
                                    width: 3
                                    height: 4 + Math.min(1, Dictation.level * (1 + (index * 7 % 9) / 4)) * 20
                                    color: Theme.teal
                                    Behavior on height { NumberAnimation { duration: 75 } }
                                }
                            }
                        }
                        LabelText {
                            visible: listening.recording
                            text: Dictation.seconds + " / 60 s"
                            color: Theme.gold
                            font.family: Theme.mono
                        }
                    }
                    LabelText {
                        objectName: "speechDraft"
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        maximumLineCount: 7
                        elide: Text.ElideRight
                        font.pixelSize: 16
                        lineHeight: 1.2
                        text: Dictation.words || (listening.recording ? "Speak naturally. Your words will appear here." :
                                                     "Allow microphone and speech recognition access when macOS asks.")
                    }
                    SetupNote {
                        visible: !listening.failed
                        text: "Transcribed on this Mac. Stop to insert the words, or cancel to keep your original text."
                        font.pixelSize: 12
                    }
                    RowLayout {
                        Item { Layout.fillWidth: true }
                        Tool {
                            objectName: "cancelDictation"
                            text: listening.failed ? "Done" : "Cancel"
                            quiet: !listening.failed
                            onClicked: Dictation.cancel()
                        }
                        Tool {
                            visible: listening.recording
                            objectName: "stopDictation"
                            text: "Stop & insert"
                            glyph: "stop"
                            primary: true
                            onClicked: Dictation.stop()
                        }
                    }
                }
            }
        }
    }
}
