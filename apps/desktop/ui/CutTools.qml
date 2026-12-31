pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs as File

Item {
    id: tools
    required property var shell
    anchors.fill: parent
    readonly property bool opened: levels.visible || quick.visible || picker.visible || music.visible || narrator.visible
    property url logo
    property bool removeLogo: false
    readonly property var chat: Film.subscriptions.find(row => row.id === "chatgpt")
    function openLevels() {
        Studio.player.pause();
        const c = Studio.selectedPart;
        fadeEditor.mode = (c.picture && c.sound) ? "both" : c.picture ? "video" : "audio";
        fadeEditor.linked = true;
        fadeEditor.loadValues(c.picture ? c.frames : 0,
                              c.sound ? (c.soundEnd - c.soundFirst) : 0,
                              c.pictureIn || 0, c.pictureOut || 0,
                              c.fadeIn || 0, c.fadeOut || 0);
        gain.value = Math.round((c.gain ?? 1) * 100);
        levels.openForClip();
    }
    function openQuick() {
        Studio.player.pause();
        logo = "";
        removeLogo = false;
        brief.text = "";
        lengthField.text = "";
        pace.currentIndex = 0;
        quick.keep = false;
        // Generated shots bring their own scraps of music. Filmed footage may not want any.
        oneScore.checked = !!Film.score.title || Film.shots.length > 0;
        quick.base = Studio.revision;
        quick.cut = Studio.sequenceId;
        quick.project = Studio.folder.toString();
        shell.raise();
        shell.requestActivate();
        quick.open();
    }
    function openPolish() {
        openQuick();
        quick.keep = true;
    }
    function openScore() {
        music.openScore();
    }
    function openNarrator() {
        narrator.openNarrator();
    }
    ScoreSheet {
        id: music
        shell: tools.shell
        width: Math.min(560, tools.width - 36)
    }
    NarratorSheet {
        id: narrator
        shell: tools.shell
        width: Math.min(700, tools.width - 36)
    }
    component Note: LabelText {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.secondary
        lineHeight: 1.18
    }
    ClipSheet {
        id: levels
        shell: tools.shell
        title: "Fades & volume"
        width: Math.min(540, tools.width - 36)
        ColumnLayout {
            width: parent.width
            spacing: 12
            Note { text: Studio.sourceName }
            RowLayout {
                visible: !!Studio.selectedPart.picture && !!Studio.selectedPart.sound
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: [["both", "Both A/V"], ["video", "Video only"], ["audio", "Audio only"]]
                    Tool {
                        required property var modelData
                        small: true
                        quiet: !active
                        active: fadeEditor.mode === modelData[0]
                        text: modelData[1]
                        Layout.fillWidth: true
                        onClicked: fadeEditor.mode = modelData[0]
                    }
                }
            }
            RowLayout {
                spacing: 8
                Tool {
                    small: true
                    text: "No fades"
                    onClicked: fadeEditor.loadValues(fadeEditor.videoFrames, fadeEditor.audioFrames, 0, 0, 0, 0)
                }
                Tool {
                    objectName: "softEdges"
                    small: true
                    text: "½ s both ends"
                    onClicked: {
                        const vN = Math.min(Math.floor(fadeEditor.videoFrames / 2), Math.round(0.5 * Studio.fps));
                        const aN = Math.min(Math.floor(fadeEditor.audioFrames / 2), Math.round(0.5 * Studio.fps));
                        fadeEditor.loadValues(fadeEditor.videoFrames, fadeEditor.audioFrames, vN, vN, aN, aN);
                    }
                }
                Tool {
                    small: true
                    text: "1 s both ends"
                    onClicked: {
                        const vN = Math.min(Math.floor(fadeEditor.videoFrames / 2), Math.round(1.0 * Studio.fps));
                        const aN = Math.min(Math.floor(fadeEditor.audioFrames / 2), Math.round(1.0 * Studio.fps));
                        fadeEditor.loadValues(fadeEditor.videoFrames, fadeEditor.audioFrames, vN, vN, aN, aN);
                    }
                }
            }
            FadeCurveEditor {
                id: fadeEditor
                compact: true
            }
            RowLayout {
                visible: !!Studio.selectedPart.sound
                spacing: 12
                Adjust {
                    id: gain
                    label: "Clip volume"
                    controlName: "quickGain"
                    step: 1
                    to: 400
                    unit: "%"
                }
                Tool { small: true; text: "Mute"; onClicked: gain.value = 0 }
                Tool { small: true; text: "100%"; onClicked: gain.value = 100 }
            }
            Note { text: "Drag curves or sliders directly. Changes apply when you click Apply fades & volume." }
        }
        sheetFooter: Tool {
            width: parent.width
            objectName: "applyLevels"
            text: "Apply fades & volume"
            hint: "Apply picture fades, audio fades and clip volume."
            primary: true
            enabled: levels.canApply
            onClicked: {
                levels.close();
                Studio.setLevels(fadeEditor.videoIn, fadeEditor.videoOut, fadeEditor.audioIn, fadeEditor.audioOut, gain.value / 100);
            }
        }
    }
    File.FileDialog {
        id: picker
        title: "Choose logo"
        nameFilters: ["Logo images (*.png *.jpg *.jpeg)"]
        onAccepted: {
            tools.logo = selectedFile;
            tools.removeLogo = false;
        }
    }
    component LogoRow: RowLayout {
        id: mark
        required property bool existing
        readonly property bool hasLogo: !!tools.logo.toString() || (existing && !tools.removeLogo)
        Tool {
            text: mark.hasLogo ? "Replace logo" : "Add logo"
            small: true
            onClicked: picker.open()
        }
        Note {
            text: tools.logo.toString() ? Studio.localPath(tools.logo).split("/").pop()
                  : mark.hasLogo ? "Current logo" : "PNG or JPEG  ·  top right"
            maximumLineCount: 1
        }
        Tool {
            visible: mark.hasLogo
            small: true
            text: "Remove"
            onClicked: { tools.logo = ""; tools.removeLogo = true; }
        }
    }
    Sheet {
        id: quick
        property int base
        property string cut
        property string project
        readonly property bool current: base === Studio.revision && cut === Studio.sequenceId && project === Studio.folder.toString()
        readonly property bool connected: Film.online && !!tools.chat?.connected && !!tools.chat?.installed
        onCurrentChanged: if (visible && !current) close()
        property bool keep: false
        readonly property bool valid: (keep || !lengthField.text || lengthField.acceptableInput) && brief.text.length <= 1600
        readonly property string pacing: ["story", "highlights", "dialogue"][pace.currentIndex] || "story"
        width: Math.min(590, tools.width - 36)
        title: "Quick Edit"
        ColumnLayout {
            width: parent.width
            spacing: quick.compactSheet ? 8 : 12
            RowLayout {
                spacing: 8
                Repeater {
                    model: [["Edit my footage", false, "fullEdit"], ["Keep my shots", true, "keepShots"]]
                    Tool {
                        required property var modelData
                        objectName: modelData[2]
                        text: modelData[0]
                        active: quick.keep === modelData[1]
                        quiet: !active
                        Layout.fillWidth: true
                        Layout.preferredWidth: 10
                        onClicked: quick.keep = modelData[1]
                    }
                }
            }
            Note {
                text: quick.keep ? "Your shots, their order and their trims stay. Astra works on what joins them: sound that arrives early or rings on, levels, dissolves, hidden pops and matching color."
                                 : "Astra watches and listens to every shot, then chooses, orders and trims them. It leads with sound, overlaps it, hides pops, dissolves where the story turns and matches color."
            }
            RowLayout {
                visible: !quick.keep
                Choice {
                    id: pace
                    objectName: "cutPace"
                    Accessible.name: "Pacing"
                    model: ["Story", "Tight highlights", "Dialogue"]
                    Layout.preferredWidth: 190
                }
                Item { Layout.fillWidth: true }
                LabelText { text: "Max length"; color: Theme.secondary }
                Field {
                    id: lengthField
                    objectName: "cutSeconds"
                    Accessible.name: "Maximum cut length in seconds"
                    numeric: true
                    validator: IntValidator { bottom: 1; top: 1800; locale: "C" }
                    placeholderText: "Auto"
                    Layout.preferredWidth: 80
                    implicitHeight: 36
                    topPadding: 0
                    bottomPadding: 0
                }
                LabelText { text: "sec"; color: Theme.secondary }
            }
            Tick {
                id: oneScore
                objectName: "oneScore"
                text: "One score for the whole film"
            }
            Note {
                Layout.leftMargin: 26
                Layout.topMargin: -6
                font.pixelSize: 12
                text: oneScore.checked ? "New music is written to the finished cut, and the music your shots came with "
                                         + (Film.scoring.canClear ? "is taken out. Voices, water, wind and rooms stay." : "steps aside.")
                                       : "Shots keep whatever sound and music they came with."
            }
            TextBox {
                id: brief
                objectName: "cutBrief"
                Layout.fillWidth: true
                Layout.preferredHeight: quick.compactSheet ? 72 : 96
                name: "Editing direction"
                placeholder: quick.keep ? "Anything to fix or protect? Try “Hide the pop when the leaf lands. Let the water run under the next shot.”"
                                        : "What matters most? Try “Open on the storm. Hold the rescue in one shot. End on the empty boat.”"
            }
            Note {
                visible: !quick.valid
                text: brief.text.length > 1600 ? "Shorten the direction to 1,600 characters." : "Enter 1–1,800 seconds or leave blank."
                color: Theme.caution
            }
            LogoRow { existing: false }
            Note {
                objectName: "cutDisclosure"
                text: quick.connected ? (oneScore.checked ? "Three" : "Two") + " requests to " + tools.chat.label
                      + ": one to edit, one to check the result" + (oneScore.checked ? " and one to compose" : "")
                      + ". They send frames and the sound of up to 64 visible shots, shot names and descriptions, the transcript, your direction and the saved story. File names and your logo stay on this device. It usually takes two to four minutes."
                      : "For AI editing, turn on online access and connect ChatGPT through Codex in Connections."
            }
            Note {
                font.pixelSize: 12
                text: "Without AI, your shots stay in order. Their sound is overlapped and leveled, color is matched and places are joined with a dissolve."
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Tool {
                objectName: "localCut"
                text: "Without AI"
                hint: "Edit on this device. Nothing is sent."
                enabled: quick.current && quick.valid && !Studio.busy
                onClicked: {
                    quick.close();
                    Film.quickEdit(brief.text, false, tools.logo, quick.pacing, quick.keep ? 0 : Number(lengthField.text), quick.keep, oneScore.checked);
                }
            }
            Tool {
                objectName: "astraCut"
                text: quick.keep ? "Send & polish my cut" : "Send & edit my film"
                primary: true
                Layout.fillWidth: true
                enabled: quick.current && quick.connected && quick.valid && !Studio.busy
                onClicked: {
                    quick.close();
                    Film.quickEdit(brief.text, true, tools.logo, quick.pacing, quick.keep ? 0 : Number(lengthField.text), quick.keep, oneScore.checked);
                }
            }
        }
    }
}
