pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Sheet {
    id: sheet
    title: scope === "assets" ? "Match with approved assets" : "Match video models"
    width: Math.min(670, parent.width - 36)
    property string scope
    property string shot
    readonly property var styles: Film.assets.filter(a => a.type === "Style" && a.approved > 0)
    property var plan: ({})
    readonly property int count: (plan.rows || []).length
    function review(where, id, audio) {
        scope = where;
        shot = id;
        sound.checked = audio;
        strategy.currentIndex = 0;
        oneModel.checked = where !== "shot";
        sharedStyle.currentIndex = 0;
        guide.text = Studio.editing ? Film.continuityGuide : "";
        refresh();
        open();
    }
    function refresh() {
        plan = Film.matchVideos(scope, shot, sound.checked, strategy.currentIndex === 1, oneModel.checked, oneModel.checked ? guide.text : "",
            oneModel.checked && sharedStyle.currentIndex > 0 ? styles[sharedStyle.currentIndex - 1].id : "");
        list.positionViewAtBeginning();
    }
    onClosed: {
        Film.discardMatches();
        plan = {};
    }
    Connections {
        target: Film
        function onPlanningChanged() { if (sheet.visible) sheet.close(); }
        function onSuggestionChanged() { if (sheet.visible) sheet.close(); }
    }
    component Note: LabelText {
        Layout.fillWidth: true
        font.pixelSize: 12
        color: Theme.secondary
        wrapMode: Text.Wrap
        lineHeight: 1.15
    }
    ColumnLayout {
        width: parent.width
        spacing: 10
        Note {
            text: "Matches each shot to a connected model with known pricing while keeping your shot lengths, framing and approved images. Review each shot’s provider and cost before generating."
        }
        Note {
            visible: !!sheet.plan.revised
            text: "Generating saves " + (sheet.plan.revised || 0) + (sheet.plan.revised === 1 ? " new shot version." : " new shot versions.") + " Check the suggested images below. Earlier versions stay available."
        }
        Note {
            visible: !!sheet.plan.previousOrders
            color: Theme.caution
            text: "An earlier version of a shot still has an unfinished job. Generating here starts a new billed request—open Jobs first to resume the original."
        }
        RowLayout {
            Choice {
                id: strategy
                objectName: "matchStrategy"
                model: ["Prefer detail", "Lowest cost"]
                Accessible.name: "Model selection"
                onActivated: sheet.refresh()
            }
            Tick {
                id: oneModel
                objectName: "oneModel"
                Layout.fillWidth: false
                text: "One model"
                onClicked: sheet.refresh()
            }
            Tick {
                id: sound
                Layout.fillWidth: false
                text: "Require sound"
                onClicked: sheet.refresh()
            }
        }
        RowLayout {
            visible: oneModel.checked
            Layout.fillWidth: true
            Choice {
                id: sharedStyle
                objectName: "sharedStyle"
                Accessible.name: "Shared style reference"
                visible: sheet.styles.length > 0
                Layout.preferredWidth: 190
                model: ["Style image…"].concat(sheet.styles.map(style => style.name))
                onActivated: sheet.refresh()
                Hint { text: "Add one approved style image to all reviewed shots." }
            }
            Field {
                id: guide
                Layout.fillWidth: true
                objectName: "continuityGuide"
                placeholderText: "Shared direction, e.g. soft watercolor, pale winter light"
                Accessible.name: "Shared direction for every shot"
                maximumLength: 320
                onTextChanged: if (sheet.visible && oneModel.checked) sheet.refresh()
                onEditingFinished: if (Studio.editing) Film.continuityGuide = text
            }
        }
        Note {
            text: oneModel.checked ? "Uses one model across every shot, asks for sound effects without background music, and carries scene context from one shot to the next."
                  : strategy.currentIndex === 0
                  ? "Prioritizes multi-character reference support, higher resolution and Pro models within your budget (preferring your chosen provider on ties)."
                  : "Uses the least expensive compatible option for each shot."
        }
        ListView {
            id: list
            visible: count > 0
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(350, Math.max(148, sheet.parent.height - 380), contentHeight)
            clip: true
            spacing: 6
            model: sheet.plan.rows || []
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                width: list.width - 12
                height: details.implicitHeight + 20
                radius: 8
                color: Theme.raised
                ColumnLayout {
                    id: details
                    width: parent.width - 24
                    anchors.centerIn: parent
                    spacing: 6
                    RowLayout {
                        LabelText {
                            text: (row.index + 1) + "   " + row.modelData.title + "   ·   " + row.modelData.seconds + " s"
                            font.weight: Font.DemiBold
                            Layout.fillWidth: true
                        }
                        LabelText { text: row.modelData.price; color: Theme.teal }
                    }
                    Note {
                        text: row.modelData.provider + "  ·  " + row.modelData.name + (row.modelData.elo ? "  ·  Elo " + row.modelData.elo : "  ·  Unrated") + "  ·  " + row.modelData.account
                        color: Theme.gold
                    }
                    Note { text: row.modelData.reason }
                    Refs { visible: count > 0; model: row.modelData.references }
                    Note { text: row.modelData.prompt }
                }
            }
        }
        Note {
            visible: !!sheet.plan.issue
            color: Theme.caution
            text: sheet.plan.issue || ""
        }
    }
    sheetFooter: RowLayout {
        width: parent.width
        Tool {
            text: "Back"
            objectName: "backToModels"
            quiet: true
            onClicked: sheet.close()
        }
        Tool {
            visible: !!sheet.plan.jobId
            text: "Open job"
            onClicked: {
                const id = sheet.plan.jobId;
                sheet.close();
                Film.showGenerationJob(id);
            }
        }
        Item { Layout.fillWidth: true }
        LabelText {
            visible: !!sheet.plan.price
            text: "Est. " + (sheet.plan.price || "")
            color: Theme.teal
        }
        Tool {
            objectName: "approveModels"
            primary: true
            text: sheet.count === 1 ? "Generate video" : "Generate " + sheet.count + " videos"
            visible: sheet.count > 0
            enabled: !!sheet.plan.token && !Studio.readOnly && !Studio.busy && !Film.working
            hint: "Send the reviewed directions and images to the listed accounts."
            onClicked: {
                if (oneModel.checked) Film.continuityGuide = guide.text;
                Film.generateMatched(sheet.plan.token);
                sheet.close();
            }
        }
    }
}
