pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as File

Item {
    id: actions
    required property var board
    anchors.fill: parent
    readonly property bool opened: picker.visible || otherTake.visible || replace.visible
    property string shot: ""
    property var proposed: ({})
    function importVideo() {
        shot = board.card.id;
        picker.open();
    }
    function compare() {
        if (board.available.length === 2) {
            const b = board.available.find(t => t.id !== board.selected.id);
            Film.compare(board.selected.id, b.id);
        } else
            otherTake.open();
    }
    function replacePicture() {
        proposed = Studio.library.find(m => m.id === board.selected.id) || {};
        offset.text = "0";
        closeGap.checked = false;
        replace.open();
    }
    File.FileDialog {
        id: picker
        objectName: "takePicker"
        title: "Import a copy for this shot"
        fileMode: File.FileDialog.OpenFile
        nameFilters: ["Movies (*.mov *.mp4 *.m4v *.mkv *.webm *.3gp *.3g2 *.mts *.m2ts *.ts *.avi *.mxf)"]
        onAccepted: Film.importTake(actions.shot, selectedFile)
    }
    Sheet {
        id: otherTake
        title: "Choose a second take"
        ColumnLayout {
            width: parent.width
            spacing: 12
            LabelText {
                text: "Compare with take " + (actions.board.takeNumbers[actions.board.selected?.id] || "") + "  ·  " + (actions.board.selected?.name || "")
                Layout.fillWidth: true
                color: Theme.secondary
            }
            ListView {
                id: choices
                Layout.fillWidth: true
                implicitHeight: Math.min(320, contentHeight)
                clip: true
                spacing: 6
                ScrollBar.vertical: ScrollBar {}
                model: actions.board.available.filter(t => t.id !== actions.board.selected?.id)
                delegate: Button {
                    id: option
                    required property var modelData
                    required property int index
                    objectName: "against" + index
                    width: choices.width - 8
                    height: 66
                    onClicked: {
                        otherTake.close();
                        Film.compare(actions.board.selected.id, modelData.id);
                    }
                    Accessible.name: "Compare with " + modelData.name + ", option " + (index + 1)
                    Hint { text: "Compare this take with " + option.modelData.name + " side by side." }
                    padding: 6
                    contentItem: RowLayout {
                        spacing: 11
                        Rectangle {
                            Layout.preferredWidth: 96
                            Layout.preferredHeight: 54
                            radius: 5
                            color: "#050608"
                            Image {
                                anchors.fill: parent
                                source: option.modelData.image
                                sourceSize.width: 480
                                fillMode: Image.PreserveAspectFit
                                asynchronous: true
                            }
                        }
                        LabelText {
                            text: actions.board.takeNumbers[option.modelData.id] || ""
                            color: Theme.secondary
                            font.family: Theme.mono
                            font.pixelSize: 18
                        }
                        ColumnLayout {
                            LabelText {
                                text: option.modelData.name
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }
                            LabelText {
                                Layout.fillWidth: true
                                text: (option.modelData.imported ? "Imported" : option.modelData.sample ? "Sample" : "Generated") + "  ·  Shot v"
                                      + option.modelData.revision + "  ·  " + option.modelData.frames + " frames"
                                font.pixelSize: 12
                                color: Theme.secondary
                            }
                        }
                        Glyph {
                            name: "arrow"
                            size: 16
                        }
                    }
                    background: Rectangle {
                        color: option.hovered ? Theme.hover : Theme.well
                        border.width: option.visualFocus ? 2 : 1
                        border.color: option.visualFocus ? Theme.focus : Theme.panelBorder
                        radius: 8
                    }
                }
            }
            Tool {
                text: "Cancel"
                Layout.alignment: Qt.AlignRight
                onClicked: otherTake.close()
            }
        }
    }
    Sheet {
        id: replace
        title: "Replace selected picture"
        readonly property int length: Studio.selectedPart.frames || 0
        readonly property int available: (actions.proposed.frames || 0) - Number(offset.text)
        readonly property bool shortTake: available < length
        ColumnLayout {
            width: parent.width
            spacing: 11
            LabelText {
                text: "In your cut"
                color: Theme.secondary
            }
            LabelText {
                text: Studio.sourceName + "  ·  " + replace.length + " frames"
                Layout.fillWidth: true
            }
            LabelText {
                text: "New picture"
                color: Theme.secondary
            }
            LabelText {
                text: (actions.proposed.name || "") + "  ·  " + (actions.proposed.frames || 0) + " frames"
                Layout.fillWidth: true
            }
            RowLayout {
                Layout.fillWidth: true
                LabelText {
                    text: "Start at source frame"
                    Layout.fillWidth: true
                }
                Field {
                    id: offset
                    Layout.preferredWidth: 104
                    Accessible.name: "First frame in new take"
                    numeric: true
                    validator: IntValidator {
                        bottom: 0
                        top: Math.max(0, (actions.proposed.frames || 0) - 1)
                        locale: "C"
                    }
                }
            }
            LabelText {
                Layout.fillWidth: true
                color: replace.shortTake ? Theme.gold : Theme.secondary
                wrapMode: Text.Wrap
                text: replace.shortTake
                      ? "The new picture is too short for this space. Use an earlier frame, choose another take or close the gap." :
                        "The shot keeps its length, position, color and motion. Sound from the new take stays out of the edit."
            }
            Tick {
                id: closeGap
                Hint { text: "Move later clips earlier to close the gap left by a shorter take." }
                visible: replace.shortTake
                text: "Shorten this shot and move later clips earlier"
            }
            LabelText {
                Layout.fillWidth: true
                visible: !!Studio.selectedPart.sound
                wrapMode: Text.Wrap
                color: Theme.secondary
                text: replace.shortTake ? "The linked sound will also be shortened and separated." :
                                          "The existing sound stays in place as a separate clip."
            }
            RowLayout {
                Layout.fillWidth: true
                Item {
                    Layout.fillWidth: true
                }
                Tool {
                    text: "Cancel"
                    quiet: true
                    onClicked: replace.close()
                }
                Tool {
                    objectName: "checkReplacement"
                    text: "Review replacement"
                    enabled: offset.acceptableInput && (!replace.shortTake || closeGap.checked) && !Studio.busy
                    primary: true
                    onClicked: {
                        Film.previewReplacement(actions.proposed.id, Number(offset.text), replace.shortTake && closeGap.checked);
                        if (Film.change.action === "replace")
                        replace.close();
                    }
                }
            }
        }
    }
}
