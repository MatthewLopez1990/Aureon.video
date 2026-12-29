pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// One piece of original music for the whole cut.
Sheet {
    id: sheet
    readonly property var current: Film.score
    readonly property var composer: Film.composers[who.currentIndex] ?? { id: "local", name: "" }
    readonly property bool revising: !!current.title && revise.checked
    readonly property bool valid: direction.text.length <= 1000
    title: current.title ? "Your score" : "Make a score"
    function openScore() {
        Studio.player.pause();
        direction.text = "";
        revise.checked = true;
        who.currentIndex = 0;
        open();
    }
    ColumnLayout {
        width: parent.width
        spacing: sheet.compactSheet ? 9 : 12
        SetupNote {
            text: "Original music for the whole cut, written to your picture and played by the orchestra built into Aureon. It gets its own track, changes on your cuts and makes room for voices."
        }
        Rectangle {
            visible: !!sheet.current.title
            Layout.fillWidth: true
            implicitHeight: about.implicitHeight + 22
            radius: 8
            color: Theme.well
            border.color: Theme.line
            ColumnLayout {
                id: about
                x: 12
                y: 11
                width: parent.width - 24
                spacing: 4
                LabelText {
                    objectName: "scoreTitle"
                    text: sheet.current.title || ""
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                SetupNote {
                    visible: !!sheet.current.about
                    text: sheet.current.about || ""
                }
                Tick {
                    id: revise
                    objectName: "reviseScore"
                    Layout.topMargin: 4
                    text: "Change this score instead of starting over"
                    checked: true
                }
            }
        }
        RowLayout {
            spacing: 10
            LabelText { text: "Composer"; color: Theme.secondary }
            Choice {
                id: who
                objectName: "scoreComposer"
                Accessible.name: "Composer"
                Layout.fillWidth: true
                textRole: "name"
                model: Film.composers
            }
        }
        TextBox {
            id: direction
            objectName: "scoreDirection"
            Layout.fillWidth: true
            Layout.preferredHeight: sheet.compactSheet ? 78 : 96
            name: "Direction for the music"
            placeholder: sheet.revising ? "What should change? Try “Slower and softer until the strike, then silence.”"
                                        : "How should it feel? Try “Calm and curious. Unsettling before the strike. End on one quiet piano note.”"
        }
        SetupNote {
            visible: !sheet.valid
            text: "Shorten the direction to 1,000 characters."
            color: Theme.caution
        }
        SetupNote {
            objectName: "scoreDisclosure"
            text: sheet.composer.id === "local" ? "Written on this device from your shots and cuts. Nothing is sent."
                  : "One request sends your direction, the saved story, what each shot shows, when it starts and when someone speaks"
                    + (sheet.composer.id === "chatgpt" ? ", with one small frame from every shot" : "")
                    + (sheet.revising ? sheet.composer.id === "chatgpt" ? ", the current score and the sound of your film" : ", and the current score" : "")
                    + ". It counts toward your plan’s limits and usually takes one to two minutes."
        }
        SetupNote {
            visible: Film.composers.length < 2
            font.pixelSize: 12
            text: "For music composed to your picture, turn on online access and connect ChatGPT or Claude in Connections."
        }
    }
    sheetFooter: RowLayout {
        width: parent.width
        Item { Layout.fillWidth: true }
        Tool {
            objectName: "makeScore"
            primary: true
            glyph: "audio"
            readonly property var words: sheet.revising ? ["Change score", "Send & change score"]
                                         : sheet.current.title ? ["Replace score", "Send & replace score"] : ["Make score", "Send & make score"]
            text: words[sheet.composer.id === "local" ? 0 : 1]
            Layout.minimumWidth: 190
            enabled: sheet.valid && Studio.ready && !Studio.busy && !Studio.readOnly
            onClicked: {
                sheet.close();
                Film.makeScore(direction.text, sheet.composer.id, sheet.revising);
            }
        }
    }
}
