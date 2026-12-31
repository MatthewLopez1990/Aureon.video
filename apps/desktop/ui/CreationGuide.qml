pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Rectangle {
    id: guide
    required property var shell
    required property var story
    readonly property string room: shell.room
    readonly property bool storyStep: room === "Story"
    readonly property bool assetStep: room === "Assets"
    readonly property bool shotsStep: room === "Shots"
    readonly property bool textReady: story ? story.hasText : !!Film.script.trim()
    readonly property var run: Film.batch
    readonly property bool generating: !!run.running
    readonly property bool compact: width < 1040
    readonly property int step: storyStep ? 1 : assetStep ? 2 : shotsStep ? 3 : room === "Edit" ? 4 : 5
    readonly property bool editable: !Studio.busy && !Studio.readOnly && !Film.videoWorking
    readonly property bool touring: shell.tutorial.active
    // Keep the real Skip assets and Build starter cut actions available to the tour.
    // Only one walkthrough should show a step counter or ask for the next action.
    visible: generating || (touring ? assetStep || (shotsStep && Film.shots.length > 0)
                                    : storyStep || assetStep || shotsStep || room === "Sound"
                                      || (room === "Edit" && shell.filmJourney && !shell.focusedViewer))
    implicitHeight: compact ? 44 : 52
    color: Theme.tools
    gradient: Gradient {
        orientation: Gradient.Horizontal
        GradientStop { position: 0; color: Qt.tint(Theme.tools, Qt.alpha(guide.generating ? Theme.teal : Theme.gold, .075)) }
        GradientStop { position: .45; color: Theme.tools }
        GradientStop { position: 1; color: Theme.tools }
    }
    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: Theme.panelBorder
    }
    RowLayout {
        visible: !guide.generating
        anchors.fill: parent
        anchors.leftMargin: guide.compact ? 13 : 22
        anchors.rightMargin: anchors.leftMargin
        spacing: guide.compact ? 8 : 14
        Row {
            visible: !guide.touring && !guide.compact
            spacing: 4
            Repeater {
                model: 5
                Rectangle {
                    required property int index
                    width: index + 1 === guide.step ? 18 : 7
                    height: 7
                    radius: 3.5
                    color: index + 1 === guide.step ? Theme.gold : index < guide.step ? Qt.alpha(Theme.gold, .55) : Theme.grip
                    Behavior on width { NumberAnimation { duration: Theme.feedbackMs } }
                }
            }
        }
        LabelText {
            visible: !guide.touring
            color: Theme.gold
            font.weight: Font.DemiBold
            text: "Step " + guide.step + " of 5"
        }
        Rectangle { visible: !guide.touring; implicitWidth: 1; implicitHeight: 18; color: Theme.line }
        LabelText {
            Layout.fillWidth: true
            font.pixelSize: guide.compact ? 12 : 13
            text: guide.storyStep ? "Write a rough outline and pick your aspect ratio, then build assets or head to Shots."
                  : guide.assetStep ? "Create character & environment references so scenes stay consistent."
                  : guide.shotsStep ? Film.shots.length ? "Review the takes, then build a new cut." : "Choose how many scenes and shots to plan, or add shots one by one."
                  : guide.room === "Edit" ? "Refine the cut, add titles in Graphics and mix in Sound."
                  : "Choose a sound, then export your film."
            color: Theme.secondary
        }
        Tool {
            objectName: "skipToEdit"
            visible: !guide.touring && guide.room !== "Edit"
            text: guide.room === "Sound" ? "Back to Edit" : "Skip to Edit"
            hint: "Go to the timeline now. Your story, references and shots stay available."
            quiet: true
            small: true
            enabled: !Studio.busy
            onClicked: {
                guide.shell.filmJourney = false;
                guide.shell.editGuideSelected = true;
                guide.shell.go("Edit");
            }
        }
        Tool {
            visible: guide.room === "Edit"
            text: "Finish guide"
            hint: "Hide this walkthrough and keep editing your film."
            quiet: true
            small: true
            onClicked: guide.shell.filmJourney = false
        }
        Tool {
            visible: guide.room === "Edit"
            text: "Graphics"
            small: true
            quiet: true
            onClicked: guide.shell.go("Graphics")
        }
        Tool {
            objectName: "nextSound"
            visible: guide.room === "Edit"
            text: "Next · Sound"
            hint: "Place music and audio cues alongside the picture."
            glyph: "arrow"
            small: guide.compact
            primary: true
            onClicked: guide.shell.go("Sound")
        }
        Tool {
            objectName: "skipStory"
            visible: guide.storyStep && !guide.textReady
            text: "Skip story"
            hint: "Add reference images first. Write your story later if needed."
            quiet: true
            small: true
            onClicked: guide.shell.go("Assets")
        }
        Tool {
            objectName: "storyToShots"
            visible: guide.storyStep && !guide.touring && (guide.textReady || Film.assets.length > 0)
            text: Film.textPlan ? "Plan text shots" : "Go to Shots"
            primary: Film.textPlan
            quiet: !Film.textPlan
            small: true
            hint: "Jump straight to Shots to plan scenes and shots from this outline."
            onClicked: guide.shell.go("Shots")
        }
        Tool {
            objectName: "findAssets"
            visible: guide.storyStep && !Film.textPlan
            text: Film.assets.length ? "Open assets" : "Find assets"
            hint: Film.assets.length ? "Open your saved images." : "Suggest characters, places and props from this outline. You choose whether to generate images."
            primary: true
            small: guide.compact
            glyph: "arrow"
            enabled: !Studio.busy && (guide.textReady || Film.assets.length > 0)
            onClicked: {
                if (guide.textReady && !Film.assets.length && !Studio.readOnly)
                    guide.story.request("assets");
                else
                    guide.shell.go("Assets");
            }
        }
        Tool {
            objectName: "goToShots"
            visible: guide.assetStep
            glyph: "arrow"
            primary: Film.canPlanShots || Film.shots.length > 0
            small: guide.compact
            text: Film.canPlanShots || Film.shots.length || Studio.readOnly ? "Next · Shots" : "Skip assets"
            hint: Film.canPlanShots ? "Open the shot board. You can plan a section or write one shot yourself."
                                    : "Go to Shots without pictures. Opening the board never starts a generation."
            enabled: !Studio.busy
            onClicked: {
                if (!Film.canPlanShots && !Film.shots.length && !Studio.readOnly)
                    Film.skipAssets();
                guide.shell.go("Shots");
            }
        }
        Tool {
            objectName: "assemble"
            text: "Build starter cut"
            hint: "Create a new timeline from the shot board. Your earlier cut stays available."
            glyph: "film"
            primary: true
            small: guide.compact
            visible: guide.shotsStep && Film.shots.length > 0
            enabled: guide.editable
            onClicked: Film.planAssembly(true)
        }
    }
    RowLayout {
        objectName: "batchProgress"
        visible: guide.generating
        anchors.fill: parent
        anchors.leftMargin: 15
        anchors.rightMargin: 15
        spacing: 12
        ActivityRing {
            tint: Theme.teal
            implicitWidth: 24
            implicitHeight: 24
        }
        LabelText {
            objectName: "batchSummary"
            color: Theme.teal
            font.weight: Font.DemiBold
            text: {
                const images = guide.run.activeImages || 0;
                const videos = guide.run.activeVideos || 0;
                if (guide.run.activeScores && !images && !videos)
                    return "Playing your score";
                if (guide.run.activeVoices && !images && !videos)
                    return "Recording " + (guide.run.total || 0) + (guide.run.total === 1 ? " line" : " lines");
                if (images && videos)
                    return images + (images === 1 ? " image" : " images") + " · "
                            + videos + (videos === 1 ? " video" : " videos");
                if (images > 1)
                    return images + " images in progress";
                if (videos > 1)
                    return videos + " videos in progress";
                return (guide.run.image ? "Image " : "Video ") + (guide.run.index || 0)
                       + " of " + (guide.run.total || 0);
            }
            Hint { text: "Shows requests running at the same time. Open Jobs for individual results and cancellations." }
        }
        LabelText {
            text: guide.run.name || ""
            Layout.fillWidth: true
        }
        LabelText {
            text: (guide.run.ready || 0) + " ready  ·  " + (guide.run.waiting || 0) + " waiting"
            color: Theme.secondary
        }
        Tool {
            text: "Jobs"
            hint: "See the current requests, completed results and usage."
            small: true
            onClicked: guide.shell.production.showJobs()
        }
        Tool {
            objectName: "stopGeneration"
            visible: !!guide.run.canStop
            text: !guide.run.canCancel ? "Stop remaining" : guide.run.active + guide.run.waiting > 1 ? "Stop all" : "Stop"
            hint: "Cancel all waiting and cancellable work. A provider may still finish and charge for an active request."
            glyph: "close"
            small: true
            enabled: !Studio.busy
            onClicked: Film.stopBatch()
        }
    }
    Rectangle {
        visible: guide.generating
        anchors.bottom: parent.bottom
        height: 3
        color: Theme.teal
        width: parent.width * ((guide.run.ready || 0) + Math.min(1, Film.progress / 100)) / Math.max(1, guide.run.total || 1)
        Behavior on width { NumberAnimation { duration: Theme.feedbackMs } }
    }
}
