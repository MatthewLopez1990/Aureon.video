pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// What every shot of the film has in common. Each one is made on its own, so it is told again.
Sheet {
    id: sheet
    title: "Same look and sound"
    readonly property bool valid: look.text.length <= 320 && !look.text.includes("@")
    function openShared() {
        const now = Film.sharedDirection;
        look.text = now.look || "";
        narrator.text = now.narrator || "";
        ownMusic.checked = !!now.music;
        open();
    }
    ColumnLayout {
        width: parent.width
        spacing: sheet.compactSheet ? 9 : 12
        SetupNote {
            text: "Goes with every new shot, whichever model makes it, so the shots match when you cut them together. Everyone and everything a shot names is described from its card too."
        }
        LabelText { text: "Look"; font.weight: Font.DemiBold }
        TextBox {
            id: look
            objectName: "sharedLook"
            Layout.fillWidth: true
            Layout.preferredHeight: sheet.compactSheet ? 66 : 84
            name: "The look of every shot"
            placeholder: "Try “Soft amber light, shallow focus, fine film grain.”"
        }
        SetupNote {
            visible: !sheet.valid
            text: look.text.includes("@") ? "Attach images on the shots themselves." : "Shorten the look to 320 characters."
            color: Theme.caution
        }
        LabelText { text: "Narrator"; font.weight: Font.DemiBold }
        Field {
            id: narrator
            objectName: "sharedNarrator"
            Layout.fillWidth: true
            maximumLength: 160
            Accessible.name: "The narrator’s voice"
            placeholderText: "Calm, measured, close to the microphone"
        }
        SetupNote {
            text: "Added to the shots that ask for narration. Say who it is, such as “a warm British man in his sixties”: the more exact, the closer the voices match."
        }
        Tick {
            id: ownMusic
            objectName: "sharedMusic"
            text: "Let shots bring their own music"
            Hint { text: "Off, every shot is asked for its natural sound and no score, so one shot never has music while the next has none." }
        }
        SetupNote {
            text: ownMusic.checked ? "Each shot may get different music, or none."
                                   : "Shots come with natural sound only. Make one score for the whole cut in Sound."
        }
    }
    sheetFooter: RowLayout {
        width: parent.width
        spacing: 8
        Item { Layout.fillWidth: true }
        Tool { text: "Cancel"; quiet: true; hint: "Close without changes."; onClicked: sheet.close() }
        Tool {
            objectName: "saveShared"
            text: "Save"
            primary: true
            enabled: sheet.valid && !Studio.busy && !Studio.readOnly
            hint: "Use this for every shot made from now on."
            onClicked: {
                Film.shareDirection(look.text, narrator.text, ownMusic.checked);
                sheet.close();
            }
        }
    }
}
