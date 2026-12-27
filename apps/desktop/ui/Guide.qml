pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Rectangle {
    id: guide
    required property var shell
    readonly property int step: Studio.guideStep
    readonly property bool teachingClip: step === 1 && Studio.clipCount === 1 && Studio.isSample &&
        Studio.sourceName === "Golden Hour.mov" && Studio.duration === 240 && Studio.total === 240 && Studio.fps === 24
    readonly property bool met: step === 0 ? Studio.occupied : step === 1 && (Studio.duration < Studio.total || Studio.clipCount>1)
    implicitHeight: 46
    radius: 8
    gradient: Gradient {
        orientation: Gradient.Horizontal
        GradientStop { position: 0; color: Theme.selected }
        GradientStop { position: .46; color: Theme.tools }
        GradientStop { position: 1; color: Theme.tools }
    }
    border.color: Theme.panelBorder
    RowLayout {
        visible: !Studio.player.playing && !guide.shell.typing && !Studio.exporting && !guide.shell.dialogs.modalOpen
        anchors.fill: parent
        anchors.leftMargin: 15
        anchors.rightMargin: grip.width + 18
        spacing: guide.width < 660 ? 5 : 11
        Glyph { name: "guide"; ink: Theme.gold; size: 17 }
        LabelText { text: (guide.step+1) + " / 3"; color: Theme.gold; font.weight: Font.DemiBold }
        Rectangle { color: Theme.selectedEdge; implicitWidth: 1; implicitHeight: 18; Layout.leftMargin: 4; Layout.rightMargin: 4 }
        LabelText {
            visible: guide.width >= 605
            text: ["Add a clip", "Make it shorter", "Save your movie"][guide.step]
            Hint { text: Theme.panelHints.guide }
            font.weight: Font.DemiBold
            font.pixelSize: 14
        }
        LabelText {
            Layout.fillWidth: true
            text: guide.width < 605 ? "" : guide.met ? "You’ve already done this step."
                  : guide.step === 0 ? "Choose a local video or try the sample."
                  : guide.step === 1 ? (Studio.videoLocked || (Studio.audioLocked && Studio.hasAudio)
                      ? "Unlock the tracks to trim." : guide.teachingClip ? "Drag the right edge left or try this two-second trim." :
                        "Drag the right edge left or enter a duration.")
                  : "Review the format and choose where to save."
            color: Theme.secondary
        }
        Tool { visible: guide.step > 0; small: true; quiet: true; objectName: "guideBack"; text: "Back"; onClicked: Studio.guideBack() }
        Tool { small: true; quiet: true; objectName: "guideSkip"; text: "Skip"; onClicked: Studio.skipGuide() }
        Tool {
            objectName: "guideAction"
            hint: guide.met ? "Move forward without repeating the last edit." : Theme.actionHints[text] || text
            small: true
            text: guide.met ? "Next" : guide.teachingClip ? "Trim to 8 seconds" :
                  ["Add a clip", "Set duration", "Save your movie"][guide.step]
            enabled: !Studio.busy && (guide.met || guide.step!==1 || (!Studio.videoLocked && !(Studio.hasAudio && Studio.audioLocked)))
            tint: Theme.gold
            active: true
            onClicked: {
                if (guide.met) Studio.nextHint()
                else if (guide.step === 0) guide.shell.dialogs.pick(false)
                else if (guide.teachingClip) { Studio.select(true); Studio.trim(0,192,Studio.revision) }
                else if (guide.step === 1) { Studio.select(true); guide.shell.dialogs.trim() }
                else guide.shell.dialogs.exportDialog()
            }
        }
    }
    PanelGrip {
        id: grip
        shell: guide.shell
        panelId: "guide"
        anchors.right: parent.right
        anchors.rightMargin: 9
        anchors.verticalCenter: parent.verticalCenter
    }
    LabelText {
        visible: Studio.player.playing || Studio.exporting
        anchors.centerIn: parent
        text: Studio.exporting ? "Exporting revision " + Studio.renderRevision + "  ·  " + Studio.renderProgress + "%" :
              (Studio.player.audible ? "Playing with audio" : "Playing silently")
        color: Theme.secondary
    }
}
