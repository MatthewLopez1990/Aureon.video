pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// Say what is wrong with a shot, then repair its motion on this computer, change the picture with a
// video model, or make the shot again. It keeps its place, length and sound.
Item {
    id: host
    required property var shell
    anchors.fill: parent
    readonly property bool opened: fixSheet.visible || readySheet.visible

    property string clipId: ""
    property bool looking: false
    property var spots: []
    property var advice: ({})
    property string way: "smooth" // smooth, edit or remake
    property int scope: 0 // 0=whole shot, 1=around the playhead, 2=marked or suggested range
    property var customRange: [0, 0]
    property bool picked: false // The filmmaker chose a way, so typing no longer changes it.
    property bool newOpening: false
    property string advisedFor: "" // The request the written instructions answer.
    property var readyInfo: ({})
    property var versions: []

    readonly property var part: Studio.selectedPart
    readonly property int partStart: part.at || 0
    readonly property int partEnd: partStart + (part.frames || 0)
    readonly property bool canAsk: Film.online && !!Film.subscriptions.find(plan => plan.id === "chatgpt" && plan.connected)
    readonly property var models: !fixSheet.visible || way === "smooth" ? []
                                  : way === "remake" ? Film.remakeModels(newOpening) : Film.editModels()
    readonly property string modelId: modelChoice.currentRow?.id || ""
    readonly property var range: {
        if (scope === 1) {
            const half = Math.round(2 * Studio.fps);
            const middle = Math.max(partStart + half, Math.min(Studio.player.position, partEnd - half));
            return [Math.max(partStart, middle - half), Math.min(partEnd, middle + half)];
        }
        return scope === 2 ? customRange : [partStart, partEnd];
    }
    readonly property var quote: !fixSheet.visible || !modelId || !Film.spending ? ({})
                                 : way === "remake" ? Film.estimateRemake(clipId, modelId)
                                 : range[1] > range[0] ? Film.estimateShotEdit(clipId, range[0], range[1], modelId) : ({})
    readonly property bool worded: !!prompt.text.trim() || (way === "remake" && !!detail.text.trim())
    readonly property var making: Film.clipWork.find(row => row.clipId === clipId && (row.stage === "making" || row.stage === "waiting")) || null
    readonly property var ideas: [
        ["Smooth the motion", "The motion jumps or stutters. Keep it moving forward smoothly."],
        ["Remove something", "Remove the "],
        ["New light", "Change the light to "],
        ["New background", "Replace the background with "]
    ]

    function openFix(id) {
        Studio.player.pause();
        clipId = id || Studio.selectedId;
        prompt.text = "";
        spots = [];
        way = "smooth";
        picked = false;
        newOpening = false;
        forgetAdvice();
        scope = 0;
        const bench = shell.dialogs.workbench;
        const marked = [Math.max(partStart, bench.markIn), Math.min(partEnd, bench.markOut)];
        customRange = bench.markIn >= 0 && marked[1] > marked[0] ? marked : [0, 0];
        if (customRange[1])
            scope = 2;
        versions = Film.shotEdits(clipId);
        fixSheet.openForClip();
        if (fixSheet.visible) {
            looking = true;
            Studio.inspectShot(clipId);
        }
    }
    // Instructions written for one request never reach a model with another.
    function forgetAdvice() {
        advice = ({});
        advisedFor = "";
        detail.text = way === "remake" ? Film.shotStory(clipId) : "";
    }
    function choose(next) {
        picked = true;
        way = next;
    }
    onWayChanged: if (!advice.method) forgetAdvice()
    function directionEdited() {
        if (advice.method && prompt.text !== advisedFor)
            forgetAdvice();
        const opens = Film.changesOpening(prompt.text) && Film.remakeModels(true).length > 0;
        newOpening = opens;
        // Smoothing never reads the words, so a written request moves on to a way that does.
        if (!picked && prompt.text.trim().length > 3)
            way = opens ? "remake" : Film.editModels().length ? "edit" : Film.remakeModels(false).length ? "remake" : way;
    }
    function openReady(takeId) {
        const info = Film.shotEdits(Film.clipWork.find(row => row.takeId === takeId)?.clipId || "").find(row => row.takeId === takeId);
        if (info) {
            readyInfo = info;
            readySheet.open();
        }
    }
    function smooth() {
        const id = clipId, frames = spots;
        fixSheet.close();
        Studio.smoothShot(id, frames);
    }
    function change() {
        const id = clipId, from = range[0], to = range[1], model = modelId, text = prompt.text, more = detail.text;
        const again = way === "remake";
        fixSheet.close();
        if (again)
            Film.planRemake(id, model, text, more);
        else
            Film.planShotEdit(id, from, to, model, text, more);
    }
    onModelsChanged: {
        const wanted = way === "remake" ? Film.preferredRemake(clipId, newOpening) : "";
        modelChoice.currentIndex = Math.max(0, models.findIndex(row => row.id === wanted));
    }

    Connections {
        target: Studio
        function onShotInspected(report) {
            if (report.clipId !== host.clipId || !host.looking)
                return;
            host.looking = false;
            host.spots = report.glitches || [];
        }
    }
    Connections {
        target: Film
        function onShotAdvised(result) {
            if (result.clipId !== host.clipId || !fixSheet.visible)
                return;
            host.advice = result;
            host.advisedFor = prompt.text;
            host.picked = true;
            if (result.method === "smooth") {
                host.spots = result.glitches;
                host.way = "smooth";
            } else if (result.method === "remake") {
                host.newOpening = !!result.newOpening && Film.remakeModels(true).length > 0;
                host.way = "remake";
                detail.text = result.prompt;
            } else if (result.method === "edit") {
                host.customRange = [result.from, result.to];
                host.scope = 2;
                host.way = "edit";
                detail.text = result.prompt;
            }
        }
        function onShotEditReady(info) {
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
    component Segment: Tool {
        small: true
        quiet: !active
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Accessible.checkable: true
        Accessible.checked: active
    }

    ClipSheet {
        id: fixSheet
        objectName: "fixShotSheet"
        shell: host.shell
        title: "Fix or change this shot"
        width: Math.min(580, host.width - 36)
        onClosed: host.looking = false

        ColumnLayout {
            width: parent.width
            spacing: 12
            RowLayout {
                objectName: "shotInWork"
                visible: !!host.making
                Layout.fillWidth: true
                spacing: 9
                ActivityRing { implicitHeight: 18; tint: Theme.teal }
                Note { text: (host.making?.text || "") + ". You will see it on the clip when it is ready."; color: Theme.teal }
            }
            TextBox {
                id: prompt
                objectName: "fixPrompt"
                onEdited: host.directionEdited()
                Layout.fillWidth: true
                Layout.preferredHeight: 84
                name: "What should change"
                placeholder: "Say what is wrong or what you want, like “show the empty den first, then the fox looks out”"
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: host.ideas
                    Tool {
                        required property var modelData
                        required property int index
                        objectName: "fixIdea" + index
                        small: true
                        quiet: true
                        text: modelData[0]
                        hint: modelData[1]
                        onClicked: {
                            prompt.text = modelData[1];
                            host.choose(index > 0 ? "edit" : "smooth");
                            host.directionEdited();
                            prompt.input.forceActiveFocus();
                            prompt.input.cursorPosition = prompt.text.length;
                        }
                    }
                }
            }
            Tool {
                objectName: "askAboutShot"
                visible: host.canAsk
                Layout.fillWidth: true
                glyph: "spark"
                text: "Let ChatGPT watch the shot and decide"
                hint: "Send numbered frames and close-ups of this shot to ChatGPT, with your words if you wrote any. It picks the way that can show what you asked for and writes detailed instructions for the video model. Uses your plan. Nothing is ordered."
                primary: !!prompt.text.trim() && host.advisedFor !== prompt.text
                enabled: fixSheet.canApply && !host.looking
                onClicked: Film.askAboutShot(host.clipId, prompt.text, host.spots)
            }
            Note {
                visible: !!host.advice.note
                objectName: "shotAdvice"
                text: "ChatGPT: " + (host.advice.note || "")
                color: Theme.teal
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Segment {
                    objectName: "fixMotion"
                    active: host.way === "smooth"
                    glyph: "mend"
                    text: "Smooth it · Free"
                    hint: "Take out the frames that break the motion, on this computer."
                    onClicked: host.choose("smooth")
                }
                Segment {
                    objectName: "fixPicture"
                    active: host.way === "edit"
                    glyph: "spark"
                    text: "Change it"
                    hint: "A video model changes what you see and keeps the motion."
                    onClicked: host.choose("edit")
                }
                Segment {
                    objectName: "fixRemake"
                    active: host.way === "remake"
                    glyph: "film"
                    text: "Make it again"
                    hint: "A video model makes the whole shot new. For another action, another opening, or motion that smoothing cannot hide."
                    onClicked: host.choose("remake")
                }
            }

            ColumnLayout {
                visible: host.way === "smooth"
                Layout.fillWidth: true
                spacing: 6
                Note {
                    objectName: "motionReport"
                    text: host.looking ? "Checking every frame for steps back, held frames and flashes…"
                                       : host.spots.length ? "These frames break the motion. They are taken out and the motion around them closes the gap, on this computer. The shot keeps its length and sound."
                                                           : "No broken motion found in this shot."
                                                             + (host.canAsk ? " Let ChatGPT watch it, or choose Make it again." : " If you still see a jump, choose Make it again.")
                }
                Note {
                    objectName: "wordsUnused"
                    visible: !!prompt.text.trim() && !host.looking
                    text: "Smoothing only repairs motion. It does not follow what you wrote. Choose Change it or Make it again for that."
                    color: Theme.caution
                }
                Repeater {
                    model: host.spots.slice(0, 6)
                    RowLayout {
                        id: spot
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        spacing: 8
                        Glyph { name: "alert"; ink: Theme.caution; Layout.preferredWidth: 15; Layout.preferredHeight: 15 }
                        LabelText {
                            Layout.fillWidth: true
                            text: spot.modelData.text
                            font.pixelSize: 13
                        }
                        LabelText {
                            text: spot.modelData.time
                            font.family: Theme.mono
                            font.pixelSize: 11
                            color: Theme.secondary
                        }
                        Tool {
                            objectName: "showSpot" + spot.index
                            small: true
                            quiet: true
                            text: "Show"
                            hint: "Move the playhead to this moment."
                            onClicked: Studio.player.seek(spot.modelData.at)
                        }
                        Tool {
                            objectName: "skipSpot" + spot.index
                            small: true
                            quiet: true
                            glyph: "close"
                            iconSize: 13
                            hint: "Leave these frames as they are."
                            Accessible.name: "Leave these frames as they are"
                            onClicked: host.spots = host.spots.filter((_, i) => i !== spot.index)
                        }
                    }
                }
                Note {
                    visible: host.spots.length > 6
                    text: "and " + (host.spots.length - 6) + " more"
                }
            }

            ColumnLayout {
                visible: host.way !== "smooth"
                Layout.fillWidth: true
                spacing: 9
                RowLayout {
                    visible: host.way === "remake"
                    Layout.fillWidth: true
                    spacing: 6
                    Segment {
                        objectName: "sameOpening"
                        active: !host.newOpening
                        text: "Start on the same frame"
                        hint: "The new take continues from the first frame you have now."
                        onClicked: host.newOpening = false
                    }
                    Segment {
                        objectName: "newOpening"
                        active: host.newOpening
                        text: "Open differently"
                        hint: "The new take may begin another way. Your frame only guides the place, characters and look. Choose this when the start of the shot is wrong."
                        onClicked: host.newOpening = true
                    }
                }
                Note {
                    visible: host.way === "remake"
                    text: host.newOpening ? "The whole shot is made new and may begin another way. Your first frame guides its look. Its place, length, sound, title and color stay."
                                          : "The whole shot is made new from its first frame, so none of the old motion is left. Its place, length, sound, title and color stay."
                }
                LabelText {
                    visible: detail.visible
                    text: host.advice.method ? "Instructions ChatGPT wrote for the model" : "The shot as it was described"
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }
                TextBox {
                    id: detail
                    objectName: "fixDetail"
                    visible: host.way === "remake" || !!host.advice.method
                    Layout.fillWidth: true
                    Layout.preferredHeight: 112
                    name: "Description for the model"
                    placeholder: "Describe the shot from start to end, like “a fox steps out of its den and walks right through falling snow”"
                }
                Note {
                    objectName: "directionLeads"
                    visible: !!prompt.text.trim()
                    text: "Your words above are sent first and lead. " + (detail.visible ? "Where this description differs, the model is told to follow you."
                                                                                       : "The model is told to keep everything else the same.")
                }
                RowLayout {
                    visible: host.way === "edit"
                    Layout.fillWidth: true
                    spacing: 6
                    Segment {
                        objectName: "fixWhole"
                        active: host.scope === 0
                        text: "Whole shot"
                        onClicked: host.scope = 0
                    }
                    Segment {
                        objectName: "fixAround"
                        active: host.scope === 1
                        text: "Around the playhead"
                        onClicked: host.scope = 1
                    }
                    Segment {
                        visible: host.customRange[1] > 0
                        active: host.scope === 2
                        text: host.advice.method === "edit" ? "Suggested part" : "In to Out"
                        onClicked: host.scope = 2
                    }
                }
                RowLayout {
                    visible: host.models.length > 0
                    Layout.fillWidth: true
                    spacing: 6
                    ModelChoice {
                        id: modelChoice
                        objectName: "fixModel"
                        Layout.fillWidth: true
                        model: host.models
                        Accessible.name: host.way === "remake" ? "Video model for the new take" : "Video editing model"
                    }
                    Tool {
                        small: true
                        text: "Connections…"
                        onClicked: {
                            fixSheet.close();
                            host.shell.production.connectAccounts();
                        }
                    }
                }
                Note {
                    visible: host.models.length > 0
                    objectName: "fixQuote"
                    text: (host.modelId ? modelChoice.currentRow.format + "\n" : "")
                          + (host.quote.price ? host.quote.price + " for " + host.quote.seconds + " s of " + (host.way === "remake" ? "new video" : "footage") : "")
                          + (host.quote.issue ? (host.quote.price ? " · " : "") + host.quote.issue : "")
                    color: host.quote.issue ? Theme.caution : Theme.teal
                }
                Tool {
                    visible: !!host.quote.budgetBlocked && host.quote.suggestedLimit > 0
                    small: true
                    text: "Set $" + Number(host.quote.suggestedLimit || 0).toFixed(2) + " limit"
                    hint: "Raise the project limit to cover this estimate. This does not request media."
                    onClicked: Film.budget = host.quote.suggestedLimit
                }
                Note {
                    visible: !host.models.length
                    text: (host.way === "remake" ? "Making a shot again needs a video model that starts from a picture. Connect a video account in Connections."
                                                 : "Changing the picture needs a video editing model. Connect fal in Connections to use Kling or Grok.")
                          + " Smoothing the motion is free and needs no account."
                }
                Tool {
                    visible: !host.models.length
                    small: true
                    text: "Open Connections"
                    onClicked: {
                        fixSheet.close();
                        host.shell.production.connectAccounts();
                    }
                }
            }

            ColumnLayout {
                visible: host.versions.length > 0
                Layout.fillWidth: true
                spacing: 6
                LabelText { text: "Versions you already made"; font.pixelSize: 12; font.weight: Font.DemiBold }
                Repeater {
                    model: host.versions.slice(0, 3)
                    RowLayout {
                        id: made
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 8
                        LabelText {
                            Layout.fillWidth: true
                            text: made.modelData.prompt
                            elide: Text.ElideRight
                            font.pixelSize: 12
                            color: Theme.secondary
                        }
                        Tool {
                            small: true
                            quiet: true
                            glyph: "play"
                            text: "Preview"
                            onClicked: Film.compare(made.modelData.takeId, "")
                        }
                        Tool {
                            small: true
                            text: "Use"
                            enabled: fixSheet.canApply
                            onClicked: {
                                const take = made.modelData.takeId;
                                fixSheet.close();
                                Studio.applyShotEdit(take);
                            }
                        }
                    }
                }
            }
        }

        sheetFooter: RowLayout {
            width: parent.width
            Tool {
                text: "Cancel"
                quiet: true
                onClicked: fixSheet.close()
            }
            LabelText {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                wrapMode: Text.Wrap
                font.pixelSize: 12
                color: Theme.caution
                text: host.way === "smooth" ? "" : Film.working ? "Another clip is being made. You can order this one when it is done."
                                            : !host.worded ? "Say what should change first." : ""
            }
            Tool {
                objectName: "smoothShot"
                visible: host.way === "smooth"
                primary: true
                text: host.spots.length > 1 ? "Smooth " + host.spots.length + " places" : "Smooth it out"
                hint: "Repair these frames on this computer. Undo restores the original."
                enabled: fixSheet.canApply && host.spots.length > 0
                onClicked: host.smooth()
            }
            Tool {
                objectName: "changeShot"
                visible: host.way !== "smooth"
                primary: true
                text: host.way === "remake" ? "Review new take" : "Review change"
                hint: "See exactly what will be sent and its price. Nothing is ordered yet."
                enabled: fixSheet.canApply && host.worded && !!host.quote.seconds && !host.quote.issue
                         && !Film.working
                onClicked: host.change()
            }
        }
    }

    Sheet {
        id: readySheet
        objectName: "shotEditReadySheet"
        title: "New version ready"
        width: Math.min(480, host.width - 36)
        ColumnLayout {
            width: parent.width
            spacing: 12
            Note {
                text: "Your shot is unchanged until you use this version. "
                      + (host.readyInfo.remake ? "It fills the place of the whole shot and keeps the original sound."
                                               : "It replaces only the part you chose and keeps the original sound.")
            }
            Image {
                Layout.fillWidth: true
                Layout.preferredHeight: 190
                fillMode: Image.PreserveAspectFit
                source: host.readyInfo.poster || ""
                visible: status === Image.Ready
            }
            Tool {
                text: "Preview"
                glyph: "play"
                small: true
                enabled: !!host.readyInfo.takeId
                onClicked: Film.compare(host.readyInfo.takeId, "")
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Tool {
                text: "Keep the original"
                quiet: true
                hint: "The new version stays available in Fix or change this shot."
                onClicked: {
                    const job = Film.clipWork.find(row => row.takeId === host.readyInfo.takeId);
                    readySheet.close();
                    if (job)
                        Film.dismissWork(job.jobId);
                }
            }
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "useShotEdit"
                primary: true
                text: "Use in shot"
                enabled: !Studio.busy && !Studio.readOnly && !!host.readyInfo.takeId
                         && host.readyInfo.sequenceId === Studio.sequenceId
                onClicked: {
                    const take = host.readyInfo.takeId;
                    readySheet.close();
                    Studio.applyShotEdit(take);
                }
            }
        }
    }
}
