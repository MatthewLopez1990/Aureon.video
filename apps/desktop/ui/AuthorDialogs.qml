pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: author
    required property var shell
    anchors.fill: parent
    readonly property bool opened: modelSheet.visible || beatEditor.visible || proposal.visible || edits.visible || suggest.visible || assembly.visible || local.visible
    readonly property bool canMatch: Film.online && Film.videoCatalog.some(r => r.ready && r.known)
    function match(scope, id, sound) {
        shell.raise();
        shell.requestActivate();
        modelSheet.review(scope, id, sound);
    }
    property string editMode: ""
    readonly property var request: Film.writingReview
    function edit() {
        Studio.player.pause();
        edits.open();
        prompt.input.forceActiveFocus();
        prompt.input.selectAll();
    }
    Connections {
        target: Film
        function onShowRoom(name) {
            author.shell.go(name);
        }
        function onWritingReviewChanged() {
            if (Film.writingReview.service)
                local.open();
            else
                local.close();
        }
        function onSuggestionChanged() {
            if (Film.suggestion.kind) {
                rewrite.text = Film.suggestion.text || "";
                suggest.open();
            } else
                suggest.close();
        }
        function onChangeChanged() {
            if (Film.change.action) {
                edits.close();
                duplicate.checked = false;
                value.text = String(Film.change.seconds);
                proposal.open();
            } else
                proposal.close();
        }
        function onAssemblyChanged() {
            if (Film.assembly.shots) {
                illustrated.checked = !!Film.assembly.winter;
                assembly.open();
            } else
                assembly.close();
        }
    }
    component Note: LabelText {
        Layout.fillWidth: true
        color: Theme.secondary
        wrapMode: Text.Wrap
        lineHeight: 1.16
    }
    component Caption: RowLayout {
        id: caption
        property string text
        property string detail
        property color tone: Theme.secondary
        Layout.fillWidth: true
        LabelText {
            text: caption.text
            Layout.fillWidth: true
            color: caption.tone
            font.pixelSize: 12
            font.weight: Font.DemiBold
        }
        LabelText {
            visible: !!caption.detail
            text: caption.detail
            color: Theme.muted
            font.pixelSize: 11
        }
    }
    function length(text) {
        return (text || "").length.toLocaleString(Qt.locale("en_US"), "f", 0) + " characters";
    }
    component Emblem: Rectangle {
        property alias glyph: emblem.name
        property color tone: Theme.violet
        implicitWidth: 34
        implicitHeight: 34
        radius: 8
        color: Qt.alpha(tone, .1)
        border.color: Qt.alpha(tone, .28)
        Glyph { id: emblem; anchors.centerIn: parent; ink: parent.tone; size: 17 }
    }
    // A film drawn to scale: each shot is as wide as it is long.
    component Reel: Row {
        id: reel
        property var shots: []
        readonly property real whole: shots.reduce((sum, shot) => sum + Number(shot.seconds || 5), 0) || 1
        visible: shots.length > 1
        Layout.fillWidth: true
        Layout.preferredHeight: 6
        spacing: 3
        Repeater {
            model: reel.visible ? reel.shots : []
            Rectangle {
                required property var modelData
                required property int index
                width: Math.max(1, (reel.width - reel.spacing * (reel.shots.length - 1)) * Number(modelData.seconds || 5) / reel.whole)
                height: 6
                radius: 2
                color: Qt.alpha(Theme.gold, index % 2 ? .42 : .8)
            }
        }
    }
    Sheet {
        id: local
        readonly property bool manual: !!author.request.manual
        readonly property bool ollama: author.request.service === "ollama"
        readonly property string name: author.request.title || ""
        title: manual ? "Use " + name + " in your browser" : "Review writing request"
        width: Math.min(640, parent.width - 36)
        onRejected: Film.discardWriting()
        onClosed: reply.text = ""
        ColumnLayout {
            width: parent.width
            spacing: local.compactSheet ? 9 : 12
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Emblem { Layout.alignment: Qt.AlignVCenter; glyph: local.manual ? "copy" : "spark" }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    LabelText {
                        visible: !local.manual
                        Layout.fillWidth: true
                        text: local.ollama ? "Ollama" : local.name
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Note {
                        text: local.manual ? "Copy the prompt, paste it into " + local.name + " and send it there. Paste the full reply below." :
                              local.ollama ? "127.0.0.1:11434   ·   " + (author.request.model || "") :
                              author.request.service === "chatgpt" ? "Sent through Codex" : "Sent through Claude Code"
                        color: local.manual ? Theme.text : Theme.secondary
                        font.pixelSize: local.manual ? 14 : 12
                    }
                }
            }
            Caption {
                visible: !local.manual && !!(author.request.instruction || "")
                text: "Writing instructions"
                detail: author.length(author.request.instruction)
            }
            TextBox {
                id: instructions
                objectName: "writingInstructions"
                visible: !local.manual && !!(author.request.instruction || "")
                name: "Writing instructions"
                text: author.request.instruction || ""
                readOnly: true
                textSize: 13
                Layout.fillWidth: true
                Layout.preferredHeight: local.compactSheet ? 112 : 156
            }
            Caption {
                text: local.manual ? "Prompt to copy" : "Material sent"
                detail: author.length(author.request.prompt)
            }
            TextBox {
                id: material
                objectName: "writingMaterial"
                name: local.manual ? "Prompt to copy" : "Material sent"
                text: author.request.prompt || ""
                readOnly: true
                textSize: 13
                Layout.fillWidth: true
                Layout.preferredHeight: local.manual ? (local.compactSheet ? 82 : 95) : (local.compactSheet ? 96 : 128)
            }
            Tool {
                visible: local.manual
                objectName: "copyPrompt"
                hint: "Copy the passage and instructions to the clipboard and open the writing service."
                text: "Copy prompt & open " + local.name
                glyph: "pop"
                onClicked: {
                    material.input.selectAll();
                    material.input.copy();
                    material.input.deselect();
                    Qt.openUrlExternally(author.request.app);
                }
            }
            Caption {
                visible: local.manual
                text: "Assistant reply"
            }
            TextBox {
                id: reply
                visible: local.manual
                objectName: "pastedReply"
                name: "Assistant reply"
                placeholder: "Paste the full reply here"
                textSize: 13
                Layout.fillWidth: true
                Layout.preferredHeight: local.compactSheet ? 82 : 95
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 9
                Glyph { Layout.alignment: Qt.AlignTop; name: "locked"; size: 15 }
                Note {
                    font.pixelSize: 12
                    text: local.manual ? "Only the prompt goes to your clipboard. You decide what to share." :
                          local.ollama ? "Only continue if you trust this server and its model runs locally." :
                          "Only this text and writing instructions go to the client. Plan limits and any extra usage you enable apply. You’ll review the result before it changes your project."
                }
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            spacing: 8
            Item { Layout.fillWidth: true }
            Tool {
                text: "Cancel"
                objectName: "cancelWriting"
                hint: "Cancel this request. No text is sent."
                quiet: true
                onClicked: Film.discardWriting()
            }
            Tool {
                text: local.manual ? "Review reply" : local.ollama ? "Send to Ollama" :
                      author.request.service === "chatgpt" ? "Send to ChatGPT" : "Send to Claude"
                objectName: "sendWriting"
                hint: local.manual ? "Read the reply as a suggestion without changing your project." : "Send only this text and the displayed instructions to the selected writer."
                enabled: !Studio.busy && (!local.manual || !!reply.text.trim())
                primary: true
                onClicked: Film.approveWriting(reply.text)
            }
        }
    }
    Sheet {
        id: suggest
        readonly property string kind: Film.suggestion.kind || ""
        readonly property bool shots: kind === "shots"
        readonly property bool assets: kind === "assets"
        readonly property bool polishing: kind === "imagePrompt" || kind === "videoPrompt"
        readonly property int quantity: shots ? (Film.suggestion.shots || []).length : (Film.suggestion.images || 0)
        readonly property string route: shots ? (Film.defaults.motion || "") : (Film.defaults.image || "")
        title: shots ? "Plan " + quantity + (quantity === 1 ? " shot" : " shots") + "  ·  " + (Film.suggestion.seconds || 0) + " s"
               + (Film.suggestion.aspectRatio ? "  ·  " + Film.suggestion.aspectRatio : "")
               : assets ? "Prepare your references" : polishing ? kind === "imagePrompt" ? "Review image prompt" : "Review video prompt"
               : kind === "outline" ? "Story outline" : "Review your scene"
        width: Math.min(710, parent.width - 58)
        onRejected: Film.discardSuggestion()
        GenerationQuote {
            id: quote
            modelId: suggest.route
            count: suggest.quantity
            seconds: Film.suggestion.seconds || 0
        }
        ColumnLayout {
            width: parent.width
            spacing: 11
            Caption {
                visible: !suggest.shots && !suggest.assets
                text: "Original"
            }
            TextBox {
                text: Film.suggestion.source || ""
                name: "Original passage"
                visible: !suggest.shots && !suggest.assets
                readOnly: true
                textSize: 13
                Layout.fillWidth: true
                Layout.preferredHeight: 76
            }
            LabelText {
                objectName: "shotSourceContext"
                visible: suggest.shots
                Layout.fillWidth: true
                color: Theme.gold
                text: "From Story  ·  " + (Film.suggestion.source || "").replace(/\s+/g, " ")
                Hint { text: (Film.suggestion.source || "").slice(0, 420) }
            }
            Caption {
                visible: !suggest.shots && !suggest.assets
                text: suggest.polishing ? "Suggested prompt" : "Suggestion"
                tone: Theme.violet
            }
            TextBox {
                id: rewrite
                visible: !suggest.shots && !suggest.assets
                Layout.fillWidth: true
                Layout.preferredHeight: 181
                name: suggest.polishing ? "Suggested prompt" : "Suggested story"
            }
            Note {
                text: suggest.shots ? (suggest.route === "local.story" ? "Make free storyboard cards with your text and images. Choose a connected model for AI video." : "Choose Shots only to save directions, or generate one video for each shot now.")
                      : suggest.assets ? (suggest.route === "chatgpt.image" ? "One image per angle. Codex uses each new front image to match the character in later views."
                         : suggest.route === "local.study" ? "See the views with sample artwork. Choose a connected image model to create original pictures from these descriptions."
                         : "Each angle becomes a separate image. You can edit a description, replace a view or delete a picture later.")
                      : suggest.polishing ? "Edit the wording, then return it to your draft." :
                        "Edit this suggestion before saving. Your original remains in History."
            }
            Reel {
                id: running
                shots: suggest.shots ? (Film.suggestion.shots || []) : []
            }
            ListView {
                id: ideas
                visible: suggest.shots || suggest.assets
                Layout.fillWidth: true
                implicitHeight: Math.max(76, Math.min(author.height - (draftBudget.blocked ? 410 : 340)
                                                       - (suggest.shots && Film.suggestion.startFrameWarning ? 64 : 0) - (running.visible ? 17 : 0),
                                                       contentHeight, 340))
                clip: true
                spacing: 7
                model: suggest.shots ? (Film.suggestion.shots || []) : (Film.suggestion.assets || [])
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    id: idea
                    required property var modelData
                    required property int index
                    width: ideas.width - 7
                    height: row.implicitHeight + 24
                    radius: 9
                    color: Theme.raised
                    border.color: Theme.line
                    ColumnLayout {
                        id: row
                        width: parent.width - 26
                        anchors.centerIn: parent
                        spacing: 6
                        RowLayout {
                            Layout.fillWidth: true
                            LabelText {
                                text: suggest.shots ? String(idea.index + 1).padStart(2, "0") : idea.modelData.type || ""
                                color: Theme.gold
                                font.family: suggest.shots ? Theme.mono : suggest.font.family
                                font.pixelSize: suggest.shots ? 13 : 12
                                Layout.rightMargin: 4
                            }
                            LabelText {
                                text: idea.modelData.name || ""
                                Layout.fillWidth: true
                                Layout.minimumWidth: 60
                                font.weight: Font.DemiBold
                                font.pixelSize: 14
                            }
                            LabelText {
                                visible: suggest.shots && !!(idea.modelData.scene || "")
                                text: idea.modelData.scene || ""
                                color: Theme.secondary
                                font.pixelSize: 11
                                Layout.maximumWidth: 160
                            }
                            Tool {
                                small: true
                                quiet: true
                                text: "Edit"
                                visible: suggest.shots
                                objectName: "editBeat-" + idea.index
                                hint: "Refine this shot’s action before generating."
                                onClicked: {
                                    beatEditor.index = idea.index;
                                    beatEditor.problem = "";
                                    beatName.text = idea.modelData.name;
                                    beatScene.text = idea.modelData.scene || "";
                                    beatLength.text = String(idea.modelData.seconds);
                                    beatText.text = idea.modelData.action;
                                    beatEditor.open();
                                }
                            }
                            Field {
                                objectName: "draftShotSeconds-" + idea.index
                                visible: suggest.shots
                                numeric: true
                                Layout.preferredWidth: 52
                                implicitHeight: 30
                                topPadding: 0
                                bottomPadding: 0
                                leftPadding: 8
                                rightPadding: 8
                                Accessible.name: "Duration for shot " + (idea.index + 1)
                                text: String(idea.modelData.seconds || 5)
                                validator: IntValidator { bottom: 1; top: 30 }
                                onEditingFinished: {
                                    if (acceptableInput) {
                                        const next = Number(text);
                                        if (next !== (idea.modelData.seconds || 5))
                                            Film.setDraftShotSeconds(idea.index, next);
                                    }
                                    text = Qt.binding(() => String(idea.modelData.seconds || 5));
                                }
                            }
                            LabelText {
                                visible: suggest.shots
                                text: "s"
                                color: Theme.secondary
                            }
                        }
                        Note {
                            text: idea.modelData.action || idea.modelData.notes || ""
                        }
                        Note {
                            text: idea.modelData.advice || ""
                            visible: !!text
                            color: Theme.gold
                        }
                        Refs {
                            visible: suggest.shots && (idea.modelData.refs || []).length > 0
                            model: suggest.shots ? (idea.modelData.refs || []) : []
                        }
                    }
                }
            }
            Rectangle {
                objectName: "draftStartFrameWarning"
                visible: suggest.shots && !!Film.suggestion.startFrameWarning
                Layout.fillWidth: true
                implicitHeight: draftWarning.implicitHeight + 18
                radius: 7
                color: Qt.alpha(Theme.caution, .09)
                border.color: Qt.alpha(Theme.caution, .3)
                RowLayout {
                    id: draftWarning
                    width: parent.width - 22
                    anchors.centerIn: parent
                    spacing: 10
                    LabelText {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Theme.caution
                        font.pixelSize: 12
                        text: "Start-frame models animate the attached image directly, keeping its background. Switch to a Reference model to place your assets into a brand-new scene."
                    }
                    Tool {
                        objectName: "draftSwitchToReferenceModel"
                        visible: !!Film.referenceRoute.id && Film.referenceRoute.id !== suggest.route
                        small: true
                        text: "Use " + (Film.referenceRoute.name || "")
                        hint: "Switch to a reference-capable video model for these shots."
                        enabled: !Studio.readOnly
                        onClicked: Film.prefer("motion", Film.referenceRoute.id)
                    }
                }
            }
            RowLayout {
                visible: suggest.assets || suggest.shots
                Layout.fillWidth: true
                ModelPicker {
                    task: "image"
                    visible: suggest.assets
                    Accessible.name: "Model to create the reference set"
                    Layout.preferredWidth: 205
                }
                ModelPicker {
                    visible: suggest.shots
                    objectName: "suggestionVideoModel"
                    task: "motion"
                    Accessible.name: "Video model for these shots"
                    Layout.preferredWidth: 226
                }
                Tool {
                    objectName: "fitDraftLengths"
                    visible: suggest.shots && !!Film.suggestion.durationMismatch
                    small: true
                    text: "Fit lengths to model"
                    hint: "Adjust every suggested shot to the nearest duration supported by the selected video model."
                    onClicked: Film.fitDraftLengths()
                }
                Note {
                    text: !suggest.quantity ? "These assets are already in your library." : Film.suggestion.issue || (draftBudget.blocked ? "Choose a limit or a free option below." : quote.label)
                    color: Film.suggestion.issue || (quote.issue && !quote.manual) ? Theme.caution : Theme.secondary
                }
            }
            BudgetControl {
                id: draftBudget
                task: suggest.shots ? "motion" : "image"
                modelId: suggest.route
                count: suggest.quantity
                seconds: Film.suggestion.seconds || 0
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            spacing: 8
            Tool {
                text: "Discard"
                objectName: "discardSuggestion"
                hint: "Discard this suggestion and keep the original project."
                quiet: true
                onClicked: Film.discardSuggestion()
            }
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "acceptSuggestion"
                hint: suggest.shots ? "Add editable directions. Your story stays intact and no video is purchased." : suggest.assets ? "Add the names and notes without ordering images." : "Use this text in the original field."
                text: suggest.shots ? "Shots only" : suggest.assets ? "Add without images" : suggest.polishing ? "Use prompt" : "Save story"
                primary: !generate.visible || !generate.enabled
                enabled: !Studio.busy && (suggest.shots || suggest.assets || !!rewrite.text.trim())
                onClicked: Film.acceptSuggestion(rewrite.text)
            }
            Tool {
                objectName: "matchDraft"
                visible: suggest.shots && author.canMatch
                enabled: !Studio.busy && !Studio.readOnly && !Film.working
                text: "Match models…"
                hint: "Compare connected models for each shot and review the full cost."
                onClicked: author.match("draft", "", false)
            }
            Tool {
                id: generate
                objectName: "generateDraft"
                hint: Film.suggestion.issue || quote.issue || "Save the list and start every item shown. " + quote.label
                visible: (suggest.shots || suggest.assets) && !quote.manual && suggest.quantity > 0
                primary: true
                enabled: quote.ready && !Film.suggestion.issue
                text: (quote.info.unknown ? "Unpriced · " : "") + (suggest.route.startsWith("local.") ? "Make " : "Generate ")
                      + suggest.quantity + (suggest.shots ? suggest.route === "local.story" ? (suggest.quantity === 1 ? " storyboard" : " storyboards") : (suggest.quantity === 1 ? " video" : " videos")
                        : suggest.route === "local.study" ? " samples" : " images")
                glyph: "spark"
                onClicked: Film.generateSuggestion(suggest.route)
            }
        }
    }
    VideoMatches { id: modelSheet }
    Sheet {
        id: beatEditor
        property int index
        property string problem
        title: "Direct shot " + (index + 1)
        width: Math.min(560, parent.width - 36)
        ColumnLayout {
            width: parent.width
            spacing: 12
            GridLayout {
                Layout.fillWidth: true
                columns: 3
                columnSpacing: 9
                rowSpacing: 6
                Caption { text: "Shot name" }
                Caption { text: "Scene" }
                Caption { text: "Seconds"; Layout.fillWidth: false }
                Field { id: beatName; objectName: "beatName"; maximumLength: 100; Layout.fillWidth: true; placeholderText: "Shot name" }
                Field { id: beatScene; objectName: "beatScene"; maximumLength: 100; Layout.fillWidth: true; placeholderText: "Scene" }
                Field {
                    id: beatLength
                    numeric: true
                    Accessible.name: "Shot seconds"
                    Layout.preferredWidth: 64
                    validator: IntValidator { bottom: 1; top: 30 }
                }
            }
            Caption { text: "Direction" }
            TextBox {
                id: beatText
                objectName: "beatDirection"
                name: "Shot direction"
                Layout.fillWidth: true
                Layout.preferredHeight: 166
                onEdited: beatEditor.problem = ""
            }
            Note { font.pixelSize: 12; text: "Edit the full direction. Only the images you leave attached will be used." }
            ShotInputs { editor: beatText }
            Note { visible: !!beatEditor.problem; text: beatEditor.problem; color: Theme.caution }
        }
        sheetFooter: Tool {
            objectName: "saveBeat"
            text: "Update direction"
            width: parent.width
            primary: true
            enabled: !Studio.busy && !!beatText.text.trim() && !!beatName.text.trim() && beatLength.acceptableInput
            onClicked: {
                beatEditor.problem = Film.editDraftShot(beatEditor.index, beatName.text, beatScene.text, beatText.text, Number(beatLength.text));
                if (!beatEditor.problem)
                    beatEditor.close();
            }
        }
    }
    Sheet {
        id: edits
        title: "Ask Aureon"
        width: Math.min(620, parent.width - 52)
        readonly property bool offline: method.service === "quick"
        readonly property bool canAsk: Studio.ready && !Studio.busy && !Studio.readOnly && !!prompt.text.trim() && method.compatible
        function ask() {
            if (canAsk)
                Film.assist("edit", prompt.text, method.service, method.modelName);
        }
        ColumnLayout {
            width: parent.width
            spacing: 13
            Note {
                text: "Say what to change in this cut—crossfades, audio leveling, keyframes, color or motion graphics. Review every step before applying."
            }
            TextBox {
                id: prompt
                objectName: "askText"
                name: "What to change"
                placeholder: "Level audio, add crossfades between clips, match color and zoom in on clip 1"
                Layout.fillWidth: true
                Layout.preferredHeight: edits.compactSheet ? 74 : 92
                submits: true
                onSubmitted: edits.ask()
            }
            Flow {
                Layout.fillWidth: true
                spacing: 7
                Repeater {
                    model: ["Remove the pauses and ums", "Dissolve between every clip", "Make it vertical with captions",
                        "Lower the music under the voices"]
                    Tool {
                        required property string modelData
                        required property int index
                        objectName: "askExample" + index
                        hint: "Use this request, or change its words."
                        text: modelData
                        small: true
                        onClicked: {
                            prompt.text = modelData;
                            prompt.input.forceActiveFocus();
                        }
                    }
                }
            }
            WriterPicker {
                id: method
                forEdit: true
            }
            Rectangle {
                visible: quick.visible
                Layout.fillWidth: true
                implicitHeight: 1
                color: Theme.line
            }
            LabelText {
                visible: quick.visible
                text: "Quick changes to " + Studio.sourceName
                Layout.fillWidth: true
                elide: Text.ElideMiddle
                font.weight: Font.DemiBold
            }
            GridLayout {
                id: quick
                visible: Studio.canTrim
                columns: 3
                columnSpacing: 7
                rowSpacing: 7
                Layout.fillWidth: true
                Repeater {
                    model: [["lead", "Sound starts earlier"], ["tail", "Sound continues"], ["fade", "Fade sound out"],
                        ["shorten", "Shorten by ½ s"], ["warm", "Warmer picture"], ["brighten", "Brighter picture"]]
                    Tool {
                        required property var modelData
                        objectName: modelData[0] + "Choice"
                        hint: "Preview this change before applying it to the cut."
                        text: modelData[1]
                        small: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 170
                        enabled: ["lead", "tail", "fade"].includes(modelData[0]) ? !!Studio.selectedPart.sound :
                                 modelData[0] === "shorten" || !!Studio.selectedPart.picture
                        onClicked: Film.previewChange(modelData[0], .5)
                    }
                }
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            spacing: 8
            Item {
                Layout.fillWidth: true
            }
            Tool {
                text: "Cancel"
                quiet: true
                hint: "Close without requesting an edit."
                onClicked: edits.close()
            }
            Tool {
                objectName: "askButton"
                text: edits.offline ? "Show changes" : "Ask"
                hint: "Turn the request into steps you can review.  Return"
                glyph: "spark"
                primary: true
                enabled: edits.canAsk
                onClicked: edits.ask()
            }
        }
    }
    Sheet {
        id: proposal
        readonly property bool asked: Film.change.action === "ask"
        width: Math.min(610, parent.width - 58)
        title: asked ? "Review changes" : Film.change.summary || "Review edit"
        onRejected: Film.discardChange()
        ColumnLayout {
            width: parent.width
            spacing: 13
            Note {
                visible: !proposal.asked
                text: "Affected clips   ·   " + (Film.change.changes || []).join(", ")
                maximumLineCount: 3
            }
            ListView {
                objectName: "askedSteps"
                visible: proposal.asked
                Layout.fillWidth: true
                implicitHeight: Math.min(contentHeight, proposal.compactSheet ? 110 : 190)
                clip: true
                spacing: 9
                model: proposal.asked ? Film.change.steps : []
                ScrollBar.vertical: ScrollBar {}
                delegate: RowLayout {
                    id: change
                    required property string modelData
                    required property int index
                    width: ListView.view.width - 10
                    spacing: 11
                    Rectangle {
                        Layout.alignment: Qt.AlignTop
                        implicitWidth: 22
                        implicitHeight: 22
                        radius: 11
                        color: Qt.alpha(Theme.gold, .12)
                        LabelText {
                            anchors.centerIn: parent
                            text: change.index + 1
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            color: Theme.gold
                        }
                    }
                    LabelText {
                        text: change.modelData
                        font.pixelSize: 14
                        wrapMode: Text.Wrap
                        Layout.fillWidth: true
                    }
                }
            }
            Rectangle {
                visible: proposal.asked && Film.change.skipped.length > 0
                Layout.fillWidth: true
                implicitHeight: skipped.implicitHeight + 20
                radius: 8
                color: Qt.alpha(Theme.caution, .07)
                RowLayout {
                    id: skipped
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 12
                    spacing: 10
                    Glyph { Layout.alignment: Qt.AlignTop; name: "alert"; ink: Theme.caution; size: 15 }
                    Note {
                        objectName: "askSkipped"
                        text: proposal.asked && Film.change.skipped.length ? "Left out   ·   " + Film.change.skipped.join("  ") : ""
                        color: Theme.caution
                        maximumLineCount: 5
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Repeater {
                    model: 2
                    Rectangle {
                        id: side
                        required property int index
                        Layout.fillWidth: true
                        Layout.preferredWidth: 230
                        implicitHeight: Math.max(118, words.implicitHeight + 28)
                        color: index ? Theme.selected : Theme.surround
                        border.color: index ? Theme.selectedEdge : Theme.line
                        radius: 10
                        ColumnLayout {
                            id: words
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 5
                            LabelText {
                                text: side.index ? "After" : "Before"
                                color: side.index ? Theme.gold : Theme.secondary
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }
                            Note {
                                text: (side.index ? Film.change.after : Film.change.before) || ""
                                color: Theme.text
                                font.pixelSize: 14
                                verticalAlignment: Text.AlignTop
                                Layout.fillHeight: true
                            }
                            Tool {
                                text: "Preview"
                                hint: "Watch this version without changing the cut."
                                glyph: "play"
                                small: true
                                onClicked: Film.tryChange(side.index === 1)
                            }
                        }
                    }
                }
            }
            RowLayout {
                visible: !["warm", "brighten", "replace", "ask"].includes(Film.change.action)
                LabelText {
                    text: "Seconds"
                }
                Field {
                    id: value
                    numeric: true
                    Layout.preferredWidth: 95
                    Accessible.name: "Adjustment in seconds"
                }
                Tool {
                    text: "Adjust"
                    hint: "Recalculate the preview using the new number of seconds."
                    enabled: Number(value.text) > 0 && Number(value.text) <= 10
                    onClicked: Film.previewChange(Film.change.action, Number(value.text))
                }
            }
            Note {
                visible: Film.change.action === "replace"
                text: "Only the picture from your chosen take will be used. Undo restores the previous version."
            }
            Tick {
                id: duplicate
                text: "Apply to a new copy of this cut"
                Hint { text: "Keep this cut available while you try an alternate edit." }
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            spacing: 8
            Item {
                Layout.fillWidth: true
            }
            Tool {
                text: "Discard"
                quiet: true
                hint: "Close the preview and leave your edit as it was."
                onClicked: Film.discardChange()
            }
            Tool {
                objectName: "applyChange"
                hint: "Commit the selected edit. Undo remains available."
                text: proposal.asked && Film.change.steps.length > 1 ? "Apply all" : "Apply edit"
                primary: true
                enabled: !Studio.busy && Number(value.text) === Film.change.seconds
                onClicked: Film.applyChange(duplicate.checked)
            }
        }
    }
    Sheet {
        id: assembly
        title: "Make a starter cut"
        width: Math.min(640, parent.width - 46)
        onRejected: Film.discardAssembly()
        ColumnLayout {
            width: parent.width
            spacing: 13
            Note {
                text: "This creates a separate editable version. Kept takes use the ranges below. Your current edit stays intact."
            }
            Reel { shots: Film.assembly.shots || [] }
            ListView {
                id: assemblyList
                Layout.fillWidth: true
                implicitHeight: Math.max(96, Math.min(contentHeight, Math.min(274, author.height - 404)))
                clip: true
                spacing: 5
                model: Film.assembly.shots || []
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    id: beat
                    required property var modelData
                    required property int index
                    width: assemblyList.width - 6
                    implicitHeight: 61
                    radius: 9
                    color: Theme.raised
                    border.color: Theme.line
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 13
                        LabelText {
                            text: String(beat.index + 1).padStart(2, "0")
                            color: Theme.gold
                            font.family: Theme.mono
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            LabelText {
                                text: beat.modelData.name
                                Layout.fillWidth: true
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            Note {
                                text: beat.modelData.placeholder ? (illustrated.checked ? "First Snow  ·  sample animation" :
                                                                                          "Local storyboard card") : (
                                                                       beat.modelData.old ? "Earlier kept take" : "Kept take")
                                                                   + "  ·  Frames " + beat.modelData.start + "–" + (
                                                                       beat.modelData.start + beat.modelData.frames - 1) + (
                                                                       beat.modelData.short ? "  ·  Shorter than planned" : "")
                                font.pixelSize: 12
                            }
                        }
                        LabelText {
                            text: beat.modelData.seconds + " s"
                            font.family: Theme.mono
                            font.pixelSize: 12
                            color: Theme.secondary
                        }
                    }
                }
            }
            Tick {
                id: illustrated
                objectName: "illustratedSample"
                Hint { text: "Fill these three shots with First Snow sample animation instead of text cards." }
                visible: !!Film.assembly.winter
                text: "Use the First Snow sample film"
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 9
                Glyph { name: "check"; ink: Theme.teal; size: 15 }
                Note {
                    text: (Film.assembly.length || 0) + " seconds  ·  Made on this device  ·  Free"
                    color: Theme.teal
                }
            }
            Note {
                visible: Film.assembly.previews > 0
                text: illustrated.checked
                      ? "Preview three shots from First Snow. Turn this off to use your written directions instead." :
                        "Shots without a take will use your text and approved pictures as animated storyboard cards."
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            spacing: 8
            Item {
                Layout.fillWidth: true
            }
            Tool {
                text: "Cancel"
                quiet: true
                hint: "Keep your current cut without creating another one."
                onClicked: Film.discardAssembly()
            }
            Tool {
                objectName: "approveAssembly"
                hint: "Put the shot list on a new timeline. Keep the original cut."
                text: "Create new cut"
                primary: true
                enabled: !Studio.busy
                onClicked: Film.createAssembly(illustrated.visible && illustrated.checked)
            }
        }
    }
}
