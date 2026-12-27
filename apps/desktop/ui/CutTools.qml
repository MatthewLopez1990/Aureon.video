pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs as File

Item {
    id: tools
    required property var shell
    anchors.fill: parent
    readonly property bool opened: levels.visible || quick.visible || picker.visible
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
        method.currentIndex = 0;
        quick.base = Studio.revision;
        quick.cut = Studio.sequenceId;
        quick.project = Studio.folder.toString();
        shell.raise();
        shell.requestActivate();
        quick.open();
    }
    function openSweetener() {
        openQuick();
        pace.currentIndex = 3;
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
        readonly property bool detailed: method.currentIndex <= 1
        readonly property bool sweetenAfter: method.currentIndex === 1
        readonly property bool valid: (!lengthField.text || lengthField.acceptableInput) && brief.text.length <= 1600
        readonly property string pacing: ["story", "highlights", "dialogue", "sweetener"][pace.currentIndex] || "story"
        readonly property bool sweetenerMode: pacing === "sweetener"
        width: Math.min(590, tools.width - 36)
        title: "Quick Edit"
        ColumnLayout {
            width: parent.width
            spacing: quick.compactSheet ? 8 : 12
            Note {
                text: quick.sweetenerMode ? "Polishes your current cut in a new editable copy. Your original stays safe in the project bin."
                                          : "Builds a new cut from your visible video and linked audio. Your original stays intact in the project bin."
            }
            RowLayout {
                LabelText {
                    text: "GPT-6.3 Astra"
                    color: Theme.teal
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                Choice {
                    id: method
                    objectName: "cutMethod"
                    Accessible.name: "Astra editing passes"
                    enabled: !quick.sweetenerMode
                    model: ["Director’s cut · 2 passes", "Director’s cut + Sweetener · 3 passes", "Quick cut · 1 pass"]
                    Layout.preferredWidth: 274
                }
            }
            RowLayout {
                Choice {
                    id: pace
                    objectName: "cutPace"
                    Accessible.name: "Pacing"
                    model: ["Story", "Tight highlights", "Dialogue", "Sweetener"]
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
            Note {
                text: quick.sweetenerMode ? "Keeps your current cut and polishes audio levels, crossfades, color continuity, keyframes and optional motion graphics."
                      : quick.pacing === "dialogue" ? "Keeps longer performances and cuts at pauses. " + (Dialogue.wordCount ? "Uses the transcript to keep sentences whole."
                                                                                                                           : "Make a transcript in Words first to keep sentences whole.")
                      : quick.pacing === "highlights" ? "Favors decisive movement and a shorter runtime. Leaves room for the payoff."
                      : "Follows the action, removes repetition and holds the ending."
            }
            TextBox {
                id: brief
                objectName: "cutBrief"
                Layout.fillWidth: true
                Layout.preferredHeight: quick.compactSheet ? 78 : 100
                name: "Editing direction"
                placeholder: quick.sweetenerMode
                             ? "Polish notes? Try “Smooth audio drop-offs, add soft crossfades and match shot brightness.”"
                             : "What matters most? Try “Open on the storm. Hold the rescue in one shot. End on the empty boat.”"
            }
            Note {
                visible: !quick.valid
                text: brief.text.length > 1600 ? "Shorten the direction to 1,600 characters." : "Enter 1–1,800 seconds or leave blank."
                color: Theme.caution
            }
            RowLayout {
                Layout.fillWidth: true
                LogoRow { existing: false }
                Tool {
                    objectName: "addStoryToCut"
                    visible: !!Film.script.trim()
                    text: "Add story"
                    small: true
                    enabled: !brief.text.includes(Film.script.trim())
                    hint: "Add the saved story to the editable direction. Review it before sending."
                    onClicked: {
                        brief.text = (brief.text.trim() ? brief.text.trim() + "\n\n" : "") + Film.script.trim();
                        brief.input.forceActiveFocus();
                        brief.input.cursorPosition = 0;
                    }
                }
            }
            Note {
                text: quick.connected ? (quick.sweetenerMode ? "One request with sample frames plus audio level and color summaries for each clip."
                                         : quick.sweetenAfter ? "Three requests: selects shots, refines the cuts, then runs a full Sweetener polish."
                                         : quick.detailed ? "Two requests: selects the best shots, then reviews each cut point for smooth transitions."
                                                          : "One request with preview frames from each clip.")
                      + " Sends your notes, timing" + (Dialogue.wordCount ? ", transcript" : "") + " and raw preview frames from visible video tracks (including clips under overlays, up to 48 clips) to "
                      + tools.chat.label + ". Audio files and your logo stay on this Mac."
                      : "For AI editing, turn on online access and connect ChatGPT through Codex in Connections."
            }
            Note {
                font.pixelSize: 12
                text: quick.sweetenerMode ? "Offline sweeten balances audio levels, color and crossfades locally without AI."
                                          : "Offline cut uses up to 4 seconds from the middle of each clip without using AI."
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Tool {
                objectName: "localCut"
                text: quick.sweetenerMode ? "Offline sweeten" : "Offline cut"
                enabled: quick.current && !Studio.busy
                onClicked: { quick.close(); Film.quickEdit("", false, tools.logo, quick.pacing); }
            }
            Tool {
                objectName: "astraCut"
                text: quick.sweetenerMode ? "Send & sweeten cut"
                      : quick.sweetenAfter ? "Send & make director’s cut + sweeten"
                      : quick.detailed ? "Send & make director’s cut"
                      : "Send & make quick cut"
                primary: true
                Layout.fillWidth: true
                enabled: quick.current && quick.connected && quick.valid && !Studio.busy
                onClicked: {
                    quick.close();
                    Film.quickEdit(brief.text, true, tools.logo, quick.pacing, Number(lengthField.text), quick.detailed, quick.sweetenAfter);
                }
            }
        }
    }
}
