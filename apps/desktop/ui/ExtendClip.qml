pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Item {
    id: host
    required property var shell
    anchors.fill: parent
    readonly property bool opened: extendSheet.visible || readySheet.visible

    property string clipId: ""
    property int scopeTarget: 2 // 0=video, 1=audio, 2=both
    property bool atStart: false
    property int extraSeconds: 2
    property int engineTab: 1 // 0=AI Model, 1=Local
    property int localVideoMode: 0 // 0=Flow, 1=Hold
    property bool includeAiAudio: false
    property bool emptyOpening: false
    readonly property bool leadIn: atStart && scopeTarget !== 1
    property var readyInfo: ({})

    readonly property var part: Studio.selectedPart
    readonly property bool hasPic: !!part.picture
    readonly property bool hasSnd: !!part.sound
    readonly property var models: extendSheet.visible ? Film.extensionModels(scopeTarget, clipId, atStart) : []
    property var modelPref: ({})
    function selectPreferredModel() {
        modelPref = Film.preferredExtensionModel(clipId, scopeTarget, atStart);
        const list = models;
        let idx = modelPref.routeId ? list.findIndex(m => m.id === modelPref.routeId) : -1;
        if (idx < 0)
            idx = list.findIndex(m => m.online);
        modelChoice.currentIndex = idx >= 0 ? idx : 0;
        syncDurationBounds();
    }
    function syncDurationBounds() {
        if (engineTab === 0 && activeModel.id) {
            const lo = Math.max(1, activeModel.minimum || 1);
            const hi = Math.max(lo, activeModel.maximum || 15);
            const step = Math.max(1, activeModel.durationStep || 1);
            const clamped = Math.max(lo, Math.min(hi, extraSeconds));
            const snapped = lo + Math.round((clamped - lo) / step) * step;
            extraSeconds = Math.max(lo, Math.min(hi, snapped));
            secondsSlider.value = extraSeconds;
        }
    }
    onModelsChanged: selectPreferredModel()
    readonly property var activeModel: models[modelChoice.currentIndex] || ({})
    onActiveModelChanged: syncDurationBounds()
    onEngineTabChanged: syncDurationBounds()
    readonly property bool hasRemoteAi: models.some(m => m.online)
    readonly property real fps: Math.max(1, Studio.fps || 24)
    readonly property int extraFrames: Math.max(1, Math.round(extraSeconds * fps))
    readonly property var priceQuote: (engineTab === 0 && activeModel.id)
                                      ? Film.estimateExtension(activeModel.id, clipId, extraSeconds, includeAiAudio && !!activeModel.audioToggle)
                                      : ({})
    readonly property int sliderMin: engineTab === 0 && activeModel.minimum ? activeModel.minimum : 1
    readonly property int sliderMax: engineTab === 0 && activeModel.maximum ? activeModel.maximum : 15
    readonly property int sliderStep: engineTab === 0 && activeModel.durationStep ? activeModel.durationStep : 1

    function openExtend(id, target, startEdge, requestedFrames) {
        Studio.player.pause();
        const c = Studio.selectedPart;
        clipId = id || Studio.selectedId;
        if (target >= 0 && target <= 2)
            scopeTarget = target;
        else
            scopeTarget = (c.picture && c.sound) ? 2 : c.picture ? 0 : 1;
        if (!c.picture && scopeTarget !== 1)
            scopeTarget = 1;
        if (!c.sound && scopeTarget !== 0)
            scopeTarget = 0;
        atStart = !!startEdge;
        const sec = requestedFrames > 0 ? Math.max(1, Math.min(30, Math.round(requestedFrames / fps))) : 2;
        extraSeconds = sec;
        secondsSlider.value = sec;
        promptBox.text = "";
        includeAiAudio = false;
        emptyOpening = false;
        const remote = Film.extensionModels(scopeTarget, clipId, atStart).some(m => m.online);
        engineTab = remote ? 0 : 1;
        extendSheet.openForClip();
        selectPreferredModel();
    }

    Connections {
        target: Film
        function onExtensionReady(info) {
            host.readyInfo = info;
            readySheet.open();
        }
    }

    component Note: LabelText {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.secondary
        font.pixelSize: 12
        lineHeight: 1.18
    }

    ClipSheet {
        id: extendSheet
        objectName: "extendClipSheet"
        shell: host.shell
        title: "Extend clip footage"
        width: Math.min(560, host.width - 36)

        ColumnLayout {
            width: parent.width
            spacing: 12
            Note {
                text: "Add extra video or ambient sound before or after your clip. Your original file stays untouched, and Undo restores your previous cut."
            }

            RowLayout {
                visible: host.hasPic && host.hasSnd
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: [[2, "Video + Audio"], [0, "Video only"], [1, "Audio only"]]
                    Tool {
                        required property var modelData
                        objectName: "extendScope" + modelData[0]
                        small: true
                        active: host.scopeTarget === modelData[0]
                        quiet: !active
                        text: modelData[1]
                        Layout.fillWidth: true
                        onClicked: host.scopeTarget = modelData[0]
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Tool {
                    small: true
                    active: !host.atStart
                    quiet: !active
                    text: "Extend end"
                    Layout.fillWidth: true
                    onClicked: host.atStart = false
                }
                Tool {
                    objectName: "extendStart"
                    small: true
                    active: host.atStart
                    quiet: !active
                    text: "Extend start"
                    Layout.fillWidth: true
                    onClicked: host.atStart = true
                }
            }

            Adjust {
                id: secondsSlider
                controlName: "extendSeconds"
                label: "Extra duration"
                from: host.sliderMin
                to: host.sliderMax
                step: host.sliderStep
                value: host.extraSeconds
                unit: " s  ·  +" + Math.round(secondsSlider.value * host.fps) + " f"
                onReleased: pos => host.extraSeconds = Math.round(pos)
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Tool {
                    objectName: "extendTabAI"
                    small: true
                    active: host.engineTab === 0
                    quiet: !active
                    glyph: "spark"
                    text: "AI Model"
                    Layout.fillWidth: true
                    onClicked: host.engineTab = 0
                }
                Tool {
                    objectName: "extendTabLocal"
                    small: true
                    active: host.engineTab === 1
                    quiet: !active
                    glyph: "extend"
                    text: "Local (Instant · Free)"
                    Layout.fillWidth: true
                    onClicked: host.engineTab = 1
                }
            }

            ColumnLayout {
                visible: host.engineTab === 0
                Layout.fillWidth: true
                spacing: 9
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    ModelChoice {
                        id: modelChoice
                        objectName: "extendModelChoice"
                        Layout.fillWidth: true
                        model: host.models
                        Accessible.name: "AI extension model"
                    }
                    Tool {
                        small: true
                        text: "Connections…"
                        onClicked: {
                            extendSheet.close();
                            host.shell.production.connectAccounts();
                        }
                    }
                }
                Tick {
                    objectName: "emptyOpening"
                    visible: host.leadIn
                    text: "Open on an empty scene"
                    checked: host.emptyOpening
                    onToggled: host.emptyOpening = checked
                    Hint { text: "The subject is fully out of sight at first, then comes into view. Use this for a den, a doorway or an empty road." }
                }
                TextBox {
                    id: promptBox
                    objectName: "extendPrompt"
                    Layout.fillWidth: true
                    Layout.preferredHeight: 68
                    name: host.leadIn ? "How the shot opens" : "Continuation prompt"
                    placeholder: host.scopeTarget === 1
                                 ? "Describe ambient sound to continue (e.g. steady rain and wind)…"
                                 : (host.atStart ? "What is on screen when the shot opens? For example: only the dark den in the snow, no fox in sight."
                                                 : "Describe what happens smoothly after the last frame…")
                }
                Note {
                    visible: host.leadIn
                    text: "Describe the opening, not the action. The new footage is made backward from your first frame, so it runs straight into your clip. Falling snow or smoke can drift the wrong way."
                }
                RowLayout {
                    visible: host.scopeTarget !== 1 && !!host.activeModel.audioToggle
                    Layout.fillWidth: true
                    Tool {
                        small: true
                        active: host.includeAiAudio
                        text: active ? "AI audio included" : "Include AI audio"
                        onClicked: host.includeAiAudio = !host.includeAiAudio
                    }
                    Item { Layout.fillWidth: true }
                }
                Note {
                    visible: !!host.activeModel.id && !!host.modelPref.matched && host.activeModel.id === host.modelPref.routeId
                    color: Theme.teal
                    text: "Matched to clip’s model · " + (host.modelPref.originName || host.activeModel.name)
                          + (host.activeModel.id === "fal.muse2-start" && (host.atStart || (host.modelPref.clipSeconds || 0) < 4)
                             ? " (using Start image — Continue video works when extending the end of a clip that is at least 4 seconds long)"
                             : "")
                }
                Note {
                    visible: host.scopeTarget !== 1 && !!host.activeModel.format && host.activeModel.format.includes("native sound")
                    color: Theme.teal
                    text: "Native sound included automatically with this model."
                }
                Note {
                    visible: !!host.activeModel.id
                    text: (host.hasRemoteAi ? "" : "No online model is connected. Use a free local preview below, or connect a provider in Connections. ")
                          + (host.priceQuote.price ? "Estimated cost: " + host.priceQuote.price : "")
                          + (host.priceQuote.inputSeconds > 0 ? " (includes " + host.priceQuote.inputSeconds + " s input video)" : "")
                          + (host.priceQuote.issue ? " · " + host.priceQuote.issue : "")
                    color: host.priceQuote.issue ? Theme.caution : Theme.teal
                }
            }

            ColumnLayout {
                visible: host.engineTab === 1
                Layout.fillWidth: true
                spacing: 8
                RowLayout {
                    visible: host.scopeTarget !== 1
                    Layout.fillWidth: true
                    spacing: 6
                    Tool {
                        small: true
                        active: host.localVideoMode === 0
                        quiet: !active
                        text: "Smooth motion flow"
                        Layout.fillWidth: true
                        onClicked: host.localVideoMode = 0
                    }
                    Tool {
                        objectName: "extendModeHold"
                        small: true
                        active: host.localVideoMode === 1
                        quiet: !active
                        text: "Hold edge frame"
                        Layout.fillWidth: true
                        onClicked: host.localVideoMode = 1
                    }
                }
                Note {
                    text: host.scopeTarget === 1
                          ? "Seamlessly extends the clip’s ambient sound on this Mac (free, works offline)."
                          : host.localVideoMode === 0
                          ? "Generates smooth extra motion frames from the clip’s edge on this Mac (free, works offline)."
                          : "Holds the edge frame cleanly as a freeze-frame extension (free, works offline)."
                }
            }
        }

        sheetFooter: RowLayout {
            width: parent.width
            Tool {
                text: "Cancel"
                quiet: true
                onClicked: extendSheet.close()
            }
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "reviewAiExtend"
                visible: host.engineTab === 0
                primary: true
                text: "Review AI extension"
                hint: "Generate a continuation shot or ambient audio take to review before stitching."
                enabled: extendSheet.canApply && !!host.activeModel.id && !Film.working
                onClicked: {
                    const id = host.clipId;
                    const target = host.scopeTarget;
                    const start = host.atStart;
                    const secs = host.extraSeconds;
                    const routeId = host.activeModel.id || modelChoice.currentValue || "";
                    const text = promptBox.text;
                    const audio = host.includeAiAudio;
                    const empty = host.leadIn && host.emptyOpening;
                    extendSheet.close();
                    Film.planClipExtension(id, target, start, secs, routeId, text, audio, empty);
                }
            }
            Tool {
                objectName: "applyLocalExtend"
                visible: host.engineTab === 1
                primary: true
                text: "Extend footage"
                hint: "Add extra frames or ambient sound locally without modifying the original media."
                enabled: extendSheet.canApply
                onClicked: {
                    const id = host.clipId;
                    const target = host.scopeTarget;
                    const start = host.atStart;
                    const frames = host.extraFrames;
                    const mode = host.localVideoMode;
                    const rip = host.shell.ripple;
                    extendSheet.close();
                    Studio.extendClipLocally(id, target, start, frames, mode, rip);
                }
            }
        }
    }

    Sheet {
        id: readySheet
        objectName: "extensionReadySheet"
        title: "Extension ready"
        width: Math.min(480, host.width - 36)
        ColumnLayout {
            width: parent.width
            spacing: 12
            Note {
                text: (host.readyInfo.name || "Generated continuation") + " is ready to stitch onto the "
                      + (host.readyInfo.atStart ? "start" : "end") + " of your clip (+"
                      + Studio.seconds(host.readyInfo.frames || 0) + " s)."
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Tool {
                    text: "Preview"
                    glyph: "play"
                    small: true
                    enabled: !!host.readyInfo.takeId
                    onClicked: Film.compare(host.readyInfo.takeId, "")
                }
                Item { Layout.fillWidth: true }
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Tool {
                text: "Dismiss"
                quiet: true
                onClicked: readySheet.close()
            }
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "stitchExtension"
                primary: true
                text: "Stitch onto clip"
                enabled: !Studio.busy && !Studio.readOnly && !!host.readyInfo.takeId
                         && host.readyInfo.sequenceId === Studio.sequenceId
                onClicked: {
                    const id = host.readyInfo.clipId;
                    const takeId = host.readyInfo.takeId;
                    const target = host.readyInfo.target;
                    const start = !!host.readyInfo.atStart;
                    const frames = host.readyInfo.frames || 24;
                    const rip = host.shell.ripple;
                    readySheet.close();
                    Studio.applyClipExtension(id, takeId, target, start, frames, rip);
                }
            }
        }
    }
}
