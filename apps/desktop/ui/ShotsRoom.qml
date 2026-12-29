pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: board
    required property var shell
    property string activeId: ""
    property string takeId: ""
    property bool allTakes: false
    readonly property var shotList: Film.shots
    readonly property var takeList: Film.takes
    readonly property var jobList: Film.jobs
    readonly property var jobsByShot: {
        const latest = ({});
        for (const job of jobList) {
            if (!job.shot)
                continue;
            const key = job.shot + ":" + job.revision;
            if (!latest[key] || (job.blocked && !latest[key].blocked))
                latest[key] = job;
        }
        return latest;
    }
    function jobFor(shot) {
        return shot ? jobsByShot[shot.id + ":" + shot.number] : null;
    }
    readonly property var currentJob: jobFor(card)
    readonly property var blockedJob: missing.map(s => jobFor(s)).find(j => j?.blocked)
    readonly property bool hasAssets: Film.assets.some(a => a.approved > 0)
    // The newest usable take of each shot version.
    readonly property var newest: {
        const found = ({});
        for (const t of takeList)
            if (!t.sound && !t.late && !t.cancelled)
                found[t.shot + ":" + t.revision] = found[t.shot + ":" + t.revision] || t;
        return found;
    }
    readonly property var missing: shotList.filter(s => !newest[s.id + ":" + s.number])
    readonly property bool sound: nativeSound.visible && nativeSound.checked
    // The chosen model never changes on its own. This says how it treats the shot's pictures.
    readonly property var advice: card ? Film.modelAdvice(modelChoice.routeId, words, card.seconds) : ({})
    readonly property int picturesUnseen: missing.filter(x => !!x.refs?.length && modelChoice.selected.online && modelChoice.selected.limit === 0).length
    readonly property string batchIssue: {
        if (blockedJob)
            return blockedJob.name + " · " + blockedJob.status + ". Review this job before ordering the batch again.";
        if (missing.length < 2 || !modelChoice.routeId || allCost.issue)
            return "";
        for (const item of missing) {
            const reason = item.outdated ? "Refresh its reference images first."
                                         : Film.shotIssueFor(modelChoice.routeId, item.prompt, item.seconds);
            if (reason)
                return item.name + " · " + reason;
        }
        return "";
    }
    GenerationQuote {
        id: takeCost
        modelId: modelChoice.routeId
        count: board.card ? 1 : 0
        seconds: board.card?.seconds || 0
        sound: board.sound
    }
    GenerationQuote {
        id: allCost
        modelId: modelChoice.routeId
        count: board.missing.length
        seconds: board.missing.reduce((total, shot) => total + shot.seconds, 0)
        sound: board.sound
    }
    readonly property var card: shotList.find(s => s.id === activeId) || shotList[0] || null
    readonly property var available: takeList.filter(t => !t.sound && (allTakes || !card || t.shot === card.id))
    readonly property var selected: available.find(t => t.id === takeId) || available[0] || null
    readonly property bool narrow: width < 1100
    readonly property bool wide: Film.aspectRatio === "16:9" || Film.aspectRatio === "21:9"
    readonly property var takeNumbers: { // Oldest first within each shot, however the list is filtered.
        const counts = ({}), numbers = ({});
        for (const take of takeList.filter(t => !t.sound).reverse()) {
            counts[take.shot] = (counts[take.shot] || 0) + 1;
            numbers[take.id] = String(counts[take.shot]).padStart(2, "0");
        }
        return numbers;
    }
    // The frame of a shot or take. A tall frame is shown whole, not cut to a wide slot.
    component Frame: Rectangle {
        property alias source: photo.source
        color: "#050608"
        radius: 5
        Glyph {
            anchors.centerIn: parent
            visible: photo.status !== Image.Ready
            name: "film"
            ink: Theme.grip
            size: 20
        }
        Image {
            id: photo
            anchors.fill: parent
            fillMode: board.wide ? Image.PreserveAspectCrop : Image.PreserveAspectFit
            clip: true
            sourceSize.width: 480
            asynchronous: true
        }
    }
    // The words on screen, saved or not. Prices, models and takes follow them.
    readonly property string words: directionBox.changed ? directionBox.text : card?.prompt || ""
    property bool shaping: false // One take fills the room, to trim, frame and color it.
    readonly property bool workHidden: shell.isHidden("direction") && shell.isHidden("takes")
    function shapeTake() {
        if (!modalOpen)
            shaping = true;
    }
    readonly property bool hasStory: !!Film.script.trim() || !!shell.desk?.storyDirty
    property bool waitingForStory: false
    function openBoard() {
        if (shell.room !== "Shots")
            shell.go("Shots");
        if (!shell.active) {
            shell.raise();
            shell.requestActivate();
        }
    }
    function openPlanner() {
        if (modalOpen || !Studio.editing || Studio.readOnly || Studio.error) {
            waitingForStory = false;
            return;
        }
        if (shell.desk?.storyDirty) {
            waitingForStory = true;
            shell.desk.saveStory();
            return;
        }
        waitingForStory = false;
        openBoard();
        if (Film.script.trim())
            planner.start();
        else
            shell.tell("Write a story first, or choose New shot.");
    }
    Connections {
        target: Studio
        function onJobsChanged() {
            if (!Studio.busy && board.waitingForStory)
                Qt.callLater(board.resumePlanning);
        }
        function onErrorChanged() {
            if (Studio.error)
                board.waitingForStory = false;
        }
    }
    function resumePlanning() {
        if (waitingForStory)
            openPlanner();
    }
    readonly property bool modalOpen: planner.visible || shotBox.visible || direction.visible || archiveBox.visible || picking.visible || takeActions.opened || tweakBox.opened
                                      || versions.visible

    TakeActions {
        id: takeActions
        board: board
    }
    TweakTake {
        id: tweakBox
        shell: board.shell
    }
    property string editId: ""
    property var resolved: ({
                                refs: [],
                                error: ""
                            })
    function nearestLength(length, limits) {
        const cfg = limits || ({});
        const start = cfg.minimum || 1;
        const end = cfg.maximum || 30;
        const step = cfg.durationStep || 1;
        const nearest = start + step * Math.ceil((length - start) / step - 0.5);
        return Math.max(start, Math.min(end, nearest));
    }
    readonly property int inlineFitting: board.card && modelChoice.routeId ? nearestLength(board.card.seconds, modelChoice.selected) : (board.card?.seconds || 5)
    readonly property bool inlineUnsupported: !!board.card && !!modelChoice.routeId && board.card.seconds !== inlineFitting
    // How the chosen model treats this shot's pictures, and a model that would use them. Yours to pick.
    component PictureAdvice: ColumnLayout {
        id: note
        required property var advice
        visible: !!advice.reason
        Layout.fillWidth: true
        spacing: 6
        SetupNote {
            text: note.advice.reason || ""
            color: note.advice.blocking ? Theme.caution : Theme.secondary
            font.pixelSize: 12
        }
        Tool {
            objectName: note.objectName + "Switch"
            visible: !!note.advice.id
            small: true
            text: "Switch to " + (note.advice.name || "")
            hint: "Use this model from now on. It stays until you choose another one."
            enabled: !Studio.readOnly
            onClicked: Film.prefer("motion", note.advice.id)
        }
    }
    component StartFrameBanner: Rectangle {
        id: banner
        required property string routeId
        property string buttonObjectName: ""
        property bool compact: false
        Layout.fillWidth: true
        implicitHeight: inner.implicitHeight + (compact ? 16 : 20)
        radius: 7
        color: Theme.selected
        ColumnLayout {
            id: inner
            width: parent.width - 22
            anchors.centerIn: parent
            spacing: banner.compact ? 6 : 8
            LabelText {
                text: "Start-frame models animate the attached image directly, keeping its background. Switch to a Reference model to place your assets into a brand-new scene."
                color: Theme.gold
                font.pixelSize: banner.compact ? 12 : 13
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            Tool {
                objectName: banner.buttonObjectName
                visible: !!Film.referenceRoute.id && Film.referenceRoute.id !== banner.routeId
                text: "Use " + (Film.referenceRoute.name || "")
                hint: "Switch to a reference-capable video model to compose a new scene using your assets."
                small: true
                enabled: !Studio.readOnly
                onClicked: Film.prefer("motion", Film.referenceRoute.id)
            }
        }
    }
    color: Theme.surround
    function editShot(update) {
        if (modalOpen)
            return;
        openBoard();
        editId = update ? card.id : "";
        titleField.text = update ? card.name : "Shot " + (Film.shots.length + 1);
        sceneField.text = update ? (card.scene || "") : "";
        shotText.text = update ? words : shell.newShotText;
        shell.newShotText = "";
        timeField.custom = update;
        timeField.text = String(update ? card.seconds : shotBox.closest(5));
        resolved = Film.resolve(shotText.text, manualModel.routeId);
        shotBox.open();
    }
    function routeId() {
        return modelChoice.currentValue || "local.story";
    }
    function choose(id) {
        activeId = id;
        allTakes = false;
        takeId = "";
    }
    function useTake() {
        if (!selected || !card)
            return;
        const local = Studio.library.find(m => m.id === selected.id);
        const target = Math.round(Studio.fps * card.seconds);
        if (local && local.frames !== target && !selected.timed) {
            picking.open();
            return;
        }
        Film.insert(selected.id, "append");
    }
    function openPendingShot() {
        if (shell.room === "Shots" && shell.newShotText)
            editShot(false);
    }
    Component.onCompleted: Qt.callLater(openPendingShot)
    Connections {
        target: board.shell
        function onRoomChanged() { Qt.callLater(board.openPendingShot); }
        function onNewShotTextChanged() { Qt.callLater(board.openPendingShot); }
    }
    Connections {
        target: Film
        function onInserted() {
            board.shaping = false;
        }
        function onFocusShot(id) {
            board.choose(id);
            if (shotBox.visible)
                shotBox.close();
        }
        function onTakeReady(id) {
            if (board.available.some(t => t.id === id))
                board.takeId = id;
        }
    }
    Sheet {
        id: planner
        objectName: "passagePlanner"
        title: "Plan from Story"
        width: Math.min(670, parent.width - 36)
        property var sections: []
        property bool syncing: false
        readonly property string highlight: (sourceText.input.selectedText || "").trim()
        readonly property string selection: highlight || sourceText.text.trim()
        readonly property bool current: Film.script.trim() === sections[0]?.text
        readonly property bool tooLong: author.service !== "quick" && selection.length > 7500
        readonly property bool countsValid: sceneCount.acceptableInput && shotCount.acceptableInput
                                            && Number(shotCount.text) >= Number(sceneCount.text)
        readonly property bool ready: current && !!selection && !tooLong && author.compatible && countsValid
                                      && (flexibleLength.checked || clipSeconds.acceptableInput)
                                      && !Studio.busy && !Studio.readOnly
        function syncCounts() {
            syncing = true;
            const counts = Film.suggestCounts(selection, !highlight && section.currentIndex === 0);
            sceneCount.text = String(counts.scenes || 1);
            shotCount.text = String(counts.shots || 1);
            syncing = false;
        }
        function start() {
            syncing = true;
            sections = Film.storySections();
            section.currentIndex = 0;
            sourceText.input.deselect();
            flexibleLength.checked = false;
            clipSeconds.text = String(shotBox.closest(5));
            syncCounts();
            open();
        }
        function request(skip) {
            const input = selection;
            if (!ready)
                return;
            if (skip)
                Film.textPlan = true;
            close();
            Film.planShots(input, author.service, author.modelName,
                           Number(sceneCount.text), Number(shotCount.text),
                           flexibleLength.checked ? 0 : Number(clipSeconds.text));
        }
        ColumnLayout {
            width: parent.width
            spacing: board.height < 565 ? 8 : 10
            SetupNote {
                text: "Choose the full outline, a section, or highlight a few words below. Story stays unchanged."
            }
            Choice {
                id: section
                objectName: "storySection"
                Accessible.name: "Story section to plan"
                model: planner.sections
                textRole: "label"
                Layout.fillWidth: true
                Layout.minimumWidth: 140
                onCurrentIndexChanged: {
                    if (!planner.visible || planner.syncing)
                        return;
                    sourceText.input.deselect();
                    planner.syncCounts();
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 8
                Row {
                    spacing: 6
                    LabelText { text: "Scenes"; anchors.verticalCenter: parent.verticalCenter }
                    Field {
                        id: sceneCount
                        objectName: "planScenes"
                        numeric: true
                        width: 54
                        implicitHeight: 34
                        topPadding: 0
                        bottomPadding: 0
                        leftPadding: 8
                        rightPadding: 8
                        Accessible.name: "Number of scenes, from 1 to 24"
                        validator: IntValidator { bottom: 1; top: 24 }
                        onTextChanged: {
                            if (planner.visible && !planner.syncing && acceptableInput
                                    && (!shotCount.acceptableInput || Number(text) > Number(shotCount.text)))
                                shotCount.text = text;
                        }
                    }
                }
                Row {
                    spacing: 6
                    LabelText { text: "Shots"; anchors.verticalCenter: parent.verticalCenter }
                    Field {
                        id: shotCount
                        objectName: "planShots"
                        numeric: true
                        width: 54
                        implicitHeight: 34
                        topPadding: 0
                        bottomPadding: 0
                        leftPadding: 8
                        rightPadding: 8
                        Accessible.name: "Number of shots, from 1 to 48"
                        validator: IntValidator { bottom: 1; top: 48 }
                    }
                }
                Row {
                    spacing: 6
                    LabelText { text: "Clip length"; anchors.verticalCenter: parent.verticalCenter }
                    Field {
                        id: clipSeconds
                        objectName: "planClipSeconds"
                        numeric: true
                        enabled: !flexibleLength.checked
                        text: String(shotBox.closest(5))
                        width: 54
                        implicitHeight: 34
                        topPadding: 0
                        bottomPadding: 0
                        leftPadding: 8
                        rightPadding: 8
                        Accessible.name: "Clip length in seconds, from 1 to 30"
                        validator: IntValidator { bottom: 1; top: 30 }
                    }
                    LabelText { text: "s"; color: Theme.secondary; anchors.verticalCenter: parent.verticalCenter }
                }
                Tick {
                    id: flexibleLength
                    objectName: "planFlexibleLength"
                    text: "Vary length per shot"
                    Hint { text: "Let the writer choose a different duration for each shot instead of a fixed clip length." }
                }
            }
            TextBox {
                id: sourceText
                objectName: "storyPassage"
                name: "Saved story passage. Highlight text here to plan only that selection."
                text: planner.sections[section.currentIndex]?.text || ""
                readOnly: true
                input.persistentSelection: true
                Layout.fillWidth: true
                Layout.preferredHeight: board.height < 565 ? 72 : 124
            }
            RowLayout {
                Layout.fillWidth: true
                LabelText {
                    Layout.fillWidth: true
                    color: !planner.current || planner.tooLong || !planner.countsValid ? Theme.caution : Theme.teal
                    text: !planner.current ? "The story changed. Reopen the planner to use the latest version."
                          : planner.tooLong ? "Select up to 7,500 characters or use Quick plan."
                          : sceneCount.acceptableInput && shotCount.acceptableInput && Number(shotCount.text) < Number(sceneCount.text)
                            ? "Use at least as many shots as scenes."
                          : planner.highlight ? "Only highlighted text · " + planner.highlight.length + " characters"
                          : section.currentIndex > 0 ? "Selected section only" : "Using the full story"
                }
                Tool {
                    text: "Clear selection"
                    small: true
                    visible: !!planner.highlight
                    hint: "Use all the text from this section."
                    onClicked: sourceText.input.deselect()
                }
            }
            WriterPicker {
                id: author
                choice.objectName: "passageWriter"
            }
            RowLayout {
                visible: Film.canPlanShots
                Layout.fillWidth: true
                Tool { objectName: "planTextOnly"; text: "Text only"; small: true; active: Film.textPlan; hint: "Plan from the story’s words. No pictures are attached."; onClicked: Film.textPlan = true }
                Tool { objectName: "planWithAssets"; text: "Match assets"; small: true; active: !Film.textPlan; hint: "Match subjects to approved pictures when the video model can use them."; onClicked: Film.textPlan = false }
                ModelPicker {
                    objectName: "passageVideoModel"
                    task: "motion"
                    Accessible.name: "Video model for these shots"
                    Layout.fillWidth: true
                }
            }
            SetupNote {
                visible: Film.canPlanShots && !Film.textPlan && Film.forecast.referenceMode === "none" && Film.assets.length > 0
                text: (Film.forecast.model || "This model") + " works from words, so your assets are named in the shots and their pictures stay out."
            }
            SetupNote {
                color: Film.canPlanShots ? Theme.secondary : Theme.gold
                text: Film.canPlanShots ? "Review the suggested shots next. Videos only start when you ask for them."
                      : "You can prepare pictures in Assets first, or skip them and plan with text."
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            spacing: 8
            Tool {
                objectName: "closePassage"
                text: "Cancel"
                small: true
                quiet: true
                hint: "Close the planner and leave the shot board unchanged."
                onClicked: planner.close()
            }
            Item { Layout.fillWidth: true }
            Tool {
                visible: !Film.canPlanShots
                text: "Go to Assets"
                glyph: "layers"
                small: true
                hint: "Prepare reference pictures before creating shots."
                onClicked: {
                    planner.close();
                    board.shell.go("Assets");
                }
            }
            Tool {
                objectName: "skipAssets"
                visible: !Film.canPlanShots
                text: "Plan with text only"
                small: true
                enabled: planner.ready
                hint: "Suggest shots without waiting for images. You can add references later."
                onClicked: planner.request(true)
            }
            Tool {
                objectName: "planPassage"
                visible: Film.canPlanShots
                text: "Plan shots"
                glyph: "film"
                primary: true
                enabled: planner.ready
                hint: "Ask the selected writer for shot ideas using only the chosen passage."
                onClicked: planner.request(false)
            }
        }
    }
    Sheet {
        id: versions
        title: "Shot history"
        width: Math.min(650, parent.width - 55)
        property var entries: []
        onAboutToShow: entries = Film.shotHistory(board.card.id)
        ColumnLayout {
            width: parent.width
            spacing: 12
            LabelText {
                text: "Restore a description and its exact references as a new version. Your existing takes and timeline stay the same."
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: Theme.secondary
            }
            ListView {
                id: revisions
                Layout.fillWidth: true
                implicitHeight: Math.max(120, Math.min(360, board.height - 230))
                clip: true
                spacing: 8
                model: versions.entries
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    id: old
                    required property int index
                    required property var modelData
                    width: revisions.width - 10
                    height: contents.implicitHeight + 22
                    color: Theme.raised
                    border.color: Theme.line
                    radius: 9
                    ColumnLayout {
                        id: contents
                        anchors.centerIn: parent
                        width: parent.width - 26
                        spacing: 8
                        RowLayout {
                            Layout.fillWidth: true
                            LabelText {
                                text: "v" + old.modelData.number
                                color: Theme.gold
                            }
                            LabelText {
                                text: old.modelData.title
                                Layout.fillWidth: true
                                font.weight: Font.DemiBold
                            }
                            LabelText {
                                text: old.modelData.seconds + " s"
                                color: Theme.secondary
                            }
                            Tool {
                                objectName: "restoreVersion" + old.modelData.number
                                visible: old.index > 0
                                small: true
                                text: "Restore"
                                hint: "Use this earlier prompt and its reference versions as a new shot revision."
                                enabled: !Studio.readOnly && !Studio.busy
                                onClicked: {
                                    versions.close();
                                    Film.restoreShot(board.card.id, old.modelData.number);
                                }
                            }
                            LabelText {
                                visible: old.index === 0
                                text: "Current"
                                color: Theme.teal
                            }
                        }
                        LabelText {
                            text: old.modelData.text
                            wrapMode: Text.Wrap
                            Layout.fillWidth: true
                        }
                        Refs {
                            model: old.modelData.refs
                        }
                    }
                }
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Item { Layout.fillWidth: true }
            Tool {
                text: "Done"
                hint: "Close shot history without changes."
                onClicked: versions.close()
            }
        }
    }
    SharedSheet { id: shared; width: Math.min(520, parent.width - 36) }
    Sheet {
        id: direction
        width: Math.min(575, parent.width - 40)
        title: "What the video model receives"
        property var details: ({})
        property string provider: ""
        property string limit: ""
        function inspect(text, picker) {
            direction.details = Film.resolve(text, picker.routeId, board.sound);
            direction.provider = picker.currentText;
            direction.limit = String(picker.selected.promptLimit || "");
            direction.open();
        }
        ColumnLayout {
            width: parent.width
            spacing: 12
            SetupNote { text: direction.provider }
            Refs {
                objectName: "directionInputs"
                model: direction.details.sent || []
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(200, direction.parent.height * .3)
                contentWidth: availableWidth
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                TextArea {
                    objectName: "modelDirection"
                    readOnly: true
                    selectByMouse: true
                    text: direction.details.direction || direction.details.error || ""
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                    color: Theme.text
                    padding: 12
                    font.pixelSize: 14
                    background: Rectangle { color: Theme.surround; radius: 6 }
                }
            }
            SetupNote {
                text: (direction.details.direction || "").length + " / " + direction.limit + " characters  ·  "
                      + (direction.details.aspectRatio || Film.aspectRatio) + "  ·  "
                      + (direction.details.sent?.length ? "Pictures follow the order shown above." : "Only text. No reference pictures attached.")
            }
            SetupNote {
                text: "Give one subject one clear action. Describe how the camera moves and what stays still. This preview stays on your device."
                font.pixelSize: 12
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "closeDirection"
                text: "Done"
                hint: "Return to the shot without sending a request."
                onClicked: direction.close()
            }
        }
    }
    Sheet {
        id: shotBox
        width: Math.min(590, parent.width - 44)
        title: board.editId ? "Edit shot" : "New shot"
        readonly property bool compact: board.height < 570
        readonly property var advice: visible ? Film.modelAdvice(manualModel.routeId, shotText.text, manualCost.seconds) : ({})
        function closest(length) {
            return board.nearestLength(length, manualModel.selected);
        }
        readonly property int fitting: closest(Number(timeField.text) || 5)
        readonly property bool unsupported: timeField.acceptableInput && Number(timeField.text) !== fitting
        onOpened: shotText.input.forceActiveFocus()
        GenerationQuote {
            id: manualCost
            modelId: manualModel.routeId
            count: 1
            seconds: timeField.acceptableInput ? Number(timeField.text) : 0
        }
        readonly property string issue: visible && !board.resolved.error && !manualCost.issue ?
            Film.shotIssueFor(manualModel.routeId, shotText.text, manualCost.seconds) : ""
        ColumnLayout {
            width: parent.width
            spacing: shotBox.compact ? 6 : 10
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Field {
                    id: titleField
                    objectName: "shotTitle"
                    Layout.fillWidth: true
                    Layout.preferredWidth: 200
                    placeholderText: "Shot name"
                    maximumLength: 100
                    Accessible.name: "Shot name"
                }
                Field {
                    id: sceneField
                    objectName: "shotScene"
                    Layout.fillWidth: true
                    Layout.preferredWidth: 150
                    placeholderText: "Scene (optional)"
                    maximumLength: 100
                    Accessible.name: "Scene"
                }
                Field {
                    id: timeField
                    objectName: "shotSeconds"
                    property bool custom: false
                    onTextEdited: custom = true
                    numeric: true
                    Layout.preferredWidth: 58
                    Accessible.name: "Shot seconds"
                    validator: IntValidator {
                        bottom: 1
                        top: 30
                    }
                }
                LabelText {
                    text: "s"
                    color: Theme.secondary
                }
                Tool {
                    objectName: "useFittingLength"
                    visible: shotBox.unsupported
                    text: "Use " + shotBox.fitting + " s"
                    hint: "Snap to the closest length this model supports (picks the shorter option if tied)."
                    small: true
                    onClicked: {
                        timeField.custom = true;
                        timeField.text = String(shotBox.fitting);
                    }
                }
            }
            TextBox {
                id: shotText
                objectName: "shotPrompt"
                name: "Shot description"
                Layout.fillWidth: true
                Layout.preferredHeight: shotBox.compact ? 78 : 160
                placeholder: "What should we see? Describe the action and camera movement."
                onTextChanged: board.resolved = text.includes("@") ? Film.resolve(text, manualModel.routeId) : ({refs: [], error: ""})
            }
            ShotInputs { editor: shotText }
            LabelText {
                visible: !!board.resolved.error
                text: board.resolved.error || ""
                color: Theme.gold
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
            }
            RowLayout {
                Layout.fillWidth: true
                ModelPicker {
                    id: manualModel
                    objectName: "shotCreatorModel"
                    seconds: manualCost.seconds
                    direction: shotText.text
                    onSelectedChanged: {
                        if (shotBox.visible) {
                            if (!timeField.custom && selected.id)
                                timeField.text = String(shotBox.closest(5));
                            board.resolved = shotText.text.includes("@") ? Film.resolve(shotText.text, routeId) : ({refs: [], error: ""});
                        }
                    }
                    task: "motion"
                    Accessible.name: "Model for this shot"
                    Layout.preferredWidth: 212
                }
                SetupNote {
                    text: shotBox.unsupported ? "This model needs a different length. Try " + shotBox.fitting + " seconds." :
                          shotBox.issue || (manualBudget.blocked ? "Choose a limit or a storyboard below." : manualModel.routeId === "local.canvas" ? "Local motion from scene words and quoted titles. Open Motion Studio for beat controls." : manualModel.local ? "Free storyboard cards with your text and images. No AI video." : manualCost.label)
                    color: shotBox.issue || manualCost.issue ? Theme.caution : Theme.secondary
                    font.pixelSize: 12
                }
                Tool {
                    objectName: "previewNewPrompt"
                    glyph: "info"
                    small: true
                    visible: !manualModel.local
                    enabled: !!shotText.text.trim() && !board.resolved.error
                    hint: "Preview the prompt and reference images this model will receive. Nothing is sent."
                    onClicked: direction.inspect(shotText.text, manualModel)
                }
            }
            PictureAdvice {
                objectName: "shotModelAdvice"
                advice: shotBox.advice
            }
            StartFrameBanner {
                objectName: "shotStartFrameWarning"
                buttonObjectName: "shotSwitchToReferenceModel"
                routeId: manualModel.routeId
                compact: true
                visible: (board.resolved.refs || []).length > 0 && manualModel.selected.referenceMode === "start"
            }
            BudgetControl {
                id: manualBudget
                task: "motion"
                modelId: shotBox.unsupported ? "" : manualModel.routeId
                seconds: manualCost.seconds
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            spacing: 6
            PromptHelper {
                kind: "videoPrompt"
                objectName: "polishVideo"
                small: true
                field: shotText
            }
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "cancelShot"
                small: true
                text: "Cancel"
                hint: "Discard the unsaved shot changes."
                quiet: true
                onClicked: shotBox.close()
            }
            Tool {
                objectName: "saveShot"
                id: saveOnly
                small: true
                primary: !makeVideo.enabled
                text: "Save only"
                hint: "Save this shot to the board without generating a video."
                enabled: !Studio.busy && !Studio.readOnly && !!titleField.text.trim() && !!shotText.text.trim() && !board.resolved.error && timeField.acceptableInput
                onClicked: Film.storeShot(board.editId, titleField.text, shotText.text, Number(timeField.text), sceneField.text)
            }
            Tool {
                id: makeVideo
                objectName: "createShotVideo"
                text: manualModel.routeId === "local.canvas" ? "Save & render motion" : manualModel.local ? "Save & make storyboard" : "Save & generate video"
                hint: shotBox.issue || manualCost.issue || "Save this direction and make one take now. " + manualCost.label
                glyph: "spark"
                small: true
                primary: true
                enabled: saveOnly.enabled && manualCost.ready && !shotBox.issue && !shotBox.unsupported
                onClicked: Film.createShotVideo(board.editId, titleField.text, shotText.text, manualCost.seconds, manualModel.routeId, sceneField.text)
            }
        }
    }
    Sheet {
        id: archiveBox
        title: "Archive this shot?"
        ColumnLayout {
            width: parent.width
            spacing: 14
            LabelText {
                text: "The card leaves this board. Existing takes and edits stay available."
                wrapMode: Text.WordWrap
                Layout.fillWidth: true
                color: Theme.secondary
            }
            RowLayout {
                Item {
                    Layout.fillWidth: true
                }
                Tool {
                    text: "Cancel"
                    hint: "Keep this shot in your board."
                    quiet: true
                    onClicked: archiveBox.close()
                }
                Tool {
                    text: "Archive shot"
                    hint: "Remove this shot from the board without removing its takes or timeline edits."
                    onClicked: {
                        archiveBox.close();
                        Film.archive(board.card.id);
                    }
                }
            }
        }
    }
    Sheet {
        id: picking
        title: "Choose how much to use"
        readonly property int actual: Studio.library.find(m => m.id === board.selected?.id)?.frames || 0
        readonly property int planned: board.card ? Math.round(board.card.seconds * Studio.fps) : 0
        ColumnLayout {
            width: parent.width
            spacing: 13
            LabelText {
                text: "This take is " + Studio.seconds(picking.actual) + " seconds. The shot was planned for " + Studio.seconds(
                          picking.planned) + " seconds. Your other clips won’t be retimed."
                color: Theme.secondary
                wrapMode: Text.Wrap
                Layout.fillWidth: true
            }
            Tool {
                Layout.fillWidth: true
                primary: true
                text: "Use the full take"
                hint: "Add the complete take to the end of your edit."
                onClicked: {
                    picking.close();
                    Film.insert(board.selected.id, "append");
                }
            }
            Tool {
                Layout.fillWidth: true
                text: "Choose a frame range…"
                hint: "Set the start and end of the footage to insert."
                onClicked: {
                    const item = Studio.library.find(m => m.id === board.selected.id);
                    picking.close();
                    board.shell.dialogs.insert(item);
                }
            }
            Tool {
                Layout.alignment: Qt.AlignRight
                text: "Pick another take"
                hint: "Return to your takes without changing the edit."
                quiet: true
                onClicked: picking.close()
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 5
        PanelTab { shell: board.shell; panelId: "shots" }
        LivePanel {
            id: listPanel
            shell: board.shell
            panelId: "shots"
            Layout.preferredWidth: listBar.size
            Layout.fillHeight: true
            Rectangle {
                anchors.fill: parent
                radius: 10
                color: Theme.tools
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 13
                    spacing: 11
                    Tool {
                        objectName: "planFromStory"
                        text: "Plan from Story"
                        glyph: board.narrow ? "" : "spark"
                        hint: "Turn the whole story or one selected passage into editable shot directions."
                        visible: board.hasStory
                        Layout.fillWidth: true
                        small: true
                        primary: !board.shotList.length
                        enabled: !Studio.readOnly && !Studio.busy
                        onClicked: board.openPlanner()
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: width >= 218 ? 2 : 1
                        columnSpacing: 6
                        rowSpacing: 7
                        Tool {
                            objectName: "addShot"
                            primary: !board.hasStory && !board.shotList.length
                            hint: "Write one shot yourself. You can save the direction or generate a take."
                            text: "New shot"
                            Layout.fillWidth: true
                            glyph: "plus"
                            iconSize: 14
                            small: true
                            enabled: !Studio.readOnly
                            onClicked: board.editShot(false)
                        }
                        Tool {
                            objectName: "openMotionStudio"
                            text: "Motion Studio"
                            hint: "Create a local video from animated scenes, titles and pictures. Open a motion take to edit its design."
                            glyph: board.narrow ? "" : "layers"
                            iconSize: 15
                            small: true
                            Layout.fillWidth: true
                            enabled: !Studio.readOnly && !Studio.busy
                            onClicked: board.shell.dialogs.openMotion(board.card, board.selected)
                        }
                    }
                    ListView {
                        id: cards
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 7
                        model: board.shotList
                        ScrollBar.vertical: ScrollBar {}
                        delegate: Button {
                            id: row
                            required property var modelData
                            required property int index
                            width: cards.width
                            objectName: "shot" + index
                            padding: 5
                            readonly property var job: board.jobFor(modelData) || ({})
                            readonly property bool current: board.card?.id === modelData.id
                            readonly property bool making: !!job.active || !!job.waiting
                            readonly property bool attention: !making && (!!job.blocked || !!job.failed || !!modelData.outdated)
                            readonly property string state: job.active ? "Generating…" : job.waiting ? "Waiting" :
                                                            job.blocked ? job.status + " · Open job" :
                                                            job.failed ? "Failed · details" :
                                                            job.cancelled && !job.sent ? "Not sent" :
                                                            modelData.outdated ? "Review images" : modelData.choice ? "Ready"
                                                            : board.missing.some(item => item.id === modelData.id) ? "No take yet" : "In takes"
                            readonly property color stateInk: making ? Theme.ice : attention ? Theme.caution : modelData.choice ? Theme.teal : Theme.muted
                            // A roomy board shows each shot as a frame. A short or slim one keeps more shots in view.
                            readonly property bool large: width >= 210 && cards.height >= 380
                            Accessible.name: "Shot " + (index + 1) + " " + modelData.name
                            Accessible.description: state
                            Accessible.checked: current
                            Hint { text: "Select shot " + (row.index + 1) + " to view its direction and takes." }
                            onClicked: board.choose(modelData.id)
                            background: Rectangle {
                                radius: 8
                                color: row.current ? Theme.selected : row.hovered ? Theme.hover : Theme.well
                                border.width: row.visualFocus ? 2 : 1
                                border.color: row.visualFocus ? Theme.focus : row.current ? Theme.gold : Theme.panelBorder
                            }
                            contentItem: GridLayout {
                                columns: row.large ? 1 : 2
                                rowSpacing: 0
                                columnSpacing: 9
                                Frame {
                                    Layout.fillWidth: row.large
                                    Layout.preferredWidth: row.large ? 1 : row.width < 160 ? 56 : board.narrow ? 72 : 104
                                    Layout.preferredHeight: row.large ? Math.round(Math.min(170, (row.width - 10) * .5625)) : board.narrow ? 54 : 62
                                    source: String(row.modelData.image || "") || board.newest[row.modelData.id + ":" + row.modelData.number]?.image || ""
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    Layout.margins: row.large ? 6 : 0
                                    Layout.topMargin: row.large ? 7 : 0
                                    spacing: 9
                                    LabelText {
                                        visible: row.large
                                        text: String(row.index + 1).padStart(2, "0")
                                        color: row.current ? Theme.gold : Theme.secondary
                                        font.family: Theme.mono
                                        font.pixelSize: 22
                                    }
                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6
                                            LabelText {
                                                visible: !row.large
                                                text: String(row.index + 1).padStart(2, "0")
                                                color: row.current ? Theme.gold : Theme.secondary
                                                font.family: Theme.mono
                                                font.weight: Font.Bold
                                            }
                                            LabelText {
                                                visible: row.large
                                                text: row.modelData.name
                                                Layout.fillWidth: true
                                                font.weight: Font.DemiBold
                                            }
                                            Item { visible: !row.large; Layout.fillWidth: true }
                                            LabelText {
                                                text: row.modelData.seconds + " s"
                                                color: Theme.secondary
                                                font.family: Theme.mono
                                                font.pixelSize: 12
                                            }
                                        }
                                        LabelText {
                                            visible: !row.large
                                            text: row.modelData.name
                                            Layout.fillWidth: true
                                            font.weight: Font.DemiBold
                                        }
                                        LabelText {
                                            visible: !row.large && !!row.modelData.scene
                                            text: row.modelData.scene || ""
                                            Layout.fillWidth: true
                                            maximumLineCount: 1
                                            color: Theme.secondary
                                            font.pixelSize: 11
                                        }
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: 6
                                            Rectangle {
                                                visible: row.large
                                                implicitWidth: 6
                                                implicitHeight: 6
                                                radius: 3
                                                color: row.stateInk
                                            }
                                            LabelText {
                                                text: row.state
                                                Layout.fillWidth: true
                                                wrapMode: row.large ? Text.NoWrap : Text.Wrap
                                                maximumLineCount: row.large ? 1 : 2
                                                color: row.stateInk
                                                font.pixelSize: 12
                                            }
                                            LabelText {
                                                visible: row.large && !!row.modelData.scene
                                                text: row.modelData.scene || ""
                                                Layout.maximumWidth: row.width * .4
                                                color: Theme.secondary
                                                font.pixelSize: 12
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                    SetupNote {
                        visible: board.missing.length > 1 && !allCost.videoBusy
                        objectName: "missingVideoIssue"
                        text: board.batchIssue || (allCost.info.model || "") + "  ·  " + allCost.label
                        color: board.batchIssue ? Theme.caution : Theme.secondary
                        font.pixelSize: 11
                    }
                    SetupNote {
                        objectName: "picturesUnseen"
                        visible: board.missing.length > 1 && !allCost.videoBusy && !board.batchIssue && board.picturesUnseen > 0
                        text: "This model works from words. It won’t see the pictures on " + board.picturesUnseen + (board.picturesUnseen === 1 ? " shot." : " shots.")
                        font.pixelSize: 11
                    }
                    Tool {
                        visible: board.missing.length > 1 && !allCost.videoBusy &&
                                 !!allCost.info.budgetBlocked && allCost.info.suggestedLimit > 0
                        objectName: "allowVideoSet"
                        text: "Set $" + Number(allCost.info.suggestedLimit || 0).toFixed(2) + " limit"
                        hint: "Set the project allowance to cover all the missing videos. No generation starts yet."
                        Layout.fillWidth: true
                        small: true
                        enabled: !Studio.busy && !Studio.readOnly
                        onClicked: Film.budget = allCost.info.suggestedLimit
                    }
                    Tool {
                        visible: board.missing.length > 1 && !allCost.videoBusy && !!allCost.info.budgetBlocked
                        objectName: "useFreeVideoSet"
                        text: "Free storyboard"
                        hint: "Switch to local storyboard cards for all missing shots without API charges."
                        Layout.fillWidth: true
                        small: true
                        enabled: !Studio.busy && !Studio.readOnly
                        onClicked: Film.prefer("motion", "local.story")
                    }
                    Tool {
                        objectName: "openBlockingJob"
                        visible: !!board.blockedJob && !allCost.videoBusy
                        text: "Review blocked job"
                        Layout.fillWidth: true
                        small: true
                        onClicked: board.shell.production.showJobs(board.blockedJob.id)
                    }
                    Tool {
                        objectName: "matchAssets"
                        visible: board.hasAssets && board.missing.some(s => !s.refs.length) && board.shell.authoring.canMatch
                        text: "Match with assets…"
                        hint: "Find approved images named in missing shots and review new versions, models and costs before ordering."
                        Layout.fillWidth: true
                        small: true
                        enabled: !Studio.readOnly && !Studio.busy && !Film.working
                        onClicked: board.shell.authoring.match("assets", "", board.sound)
                    }
                    Tool {
                        objectName: "matchMissing"
                        text: "Match & link shots…"
                        small: true
                        Layout.fillWidth: true
                        visible: board.missing.length > 1 && board.shell.authoring.canMatch
                        enabled: !Studio.readOnly && !Studio.busy && !Film.working
                        hint: "Review one model, a shared style and scene continuity for all missing shots."
                        onClicked: board.shell.authoring.match("missing", "", board.sound)
                    }
                    Tool {
                        objectName: "generateMissingVideos"
                        hint: allCost.issue || board.batchIssue || "Fill every shot with no current take. " + allCost.label
                        Layout.fillWidth: true
                        visible: board.missing.length > 1 && !allCost.videoBusy
                        enabled: allCost.ready && !board.batchIssue
                        primary: true
                        text: (modelChoice.local ? "Make " : "Generate ") + allCost.count + (modelChoice.routeId === "local.story" ? " storyboards" : " videos")
                        glyph: board.narrow ? "" : "spark"
                        small: board.narrow
                        onClicked: Film.generateVideos(modelChoice.routeId, "", "", board.sound)
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: !!board.card && !Studio.readOnly
                        Tool {
                            text: "Earlier"
                            hint: "Move this shot one place earlier on the board."
                            small: true
                            quiet: true
                            enabled: board.card?.id !== board.shotList[0]?.id
                            onClicked: Film.moveShot(board.card.id, -1)
                        }
                        Tool {
                            text: "Later"
                            hint: "Move this shot one place later on the board."
                            small: true
                            quiet: true
                            enabled: board.card?.id !== board.shotList[board.shotList.length - 1]?.id
                            onClicked: Film.moveShot(board.card.id, 1)
                        }
                        Item {
                            Layout.fillWidth: true
                        }
                        Tool {
                            small: true
                            quiet: true
                            glyph: "trash"
                            hint: "Archive shot"
                            onClicked: archiveBox.open()
                        }
                    }
                }
            }
        }
        ResizeBar {
            id: listBar
            shell: board.shell
            key: "shots.list"
            what: "Shot list and Shot details"
            visible: listPanel.visible
            standard: board.width < 900 ? 171 : board.narrow ? 194 : 252
            least: 160
            most: board.width - 560
        }
        ShapeTake {
            objectName: "shapeDesk"
            visible: board.shaping
            shell: board.shell
            take: board.shaping ? board.selected : null
            others: board.available
            Layout.fillWidth: true
            Layout.fillHeight: true
            onLeave: {
                board.shaping = false;
                Film.closeShape();
            }
            onAnother: id => board.takeId = id
            onTweak: words => tweakBox.openFor(board.selected, words)
            onToEdit: Film.sendToEdit(board.selected.id, board.selected.shot || board.card?.id || "")
        }
        Rectangle {
            visible: board.workHidden && !board.shaping
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: 10
            color: Theme.tools
            border.color: Theme.panelBorder
            ColumnLayout {
                anchors.centerIn: parent
                width: Math.min(420, parent.width - 40)
                spacing: 12
                LabelText {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: "Shot details and Takes are closed"
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                }
                LabelText {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    color: Theme.secondary
                    text: "Open them to change a shot, make takes and shape them before the edit."
                }
                Tool {
                    objectName: "showShotTools"
                    Layout.alignment: Qt.AlignHCenter
                    primary: true
                    glyph: "layout"
                    text: "Show the shot tools"
                    hint: "Open Shot details and Takes again."
                    onClicked: {
                        for (const id of ["direction", "takes"]) {
                            board.shell.returnPanel(id);
                            board.shell.hidePanel(id, false);
                        }
                    }
                }
            }
        }
        PanelTab { shell: board.shell; panelId: "direction"; visible: board.shell.isHidden("direction") && !board.shaping }
        LivePanel {
            id: detailPanel
            shell: board.shell
            panelId: "direction"
            visible: !detached && !board.shell.isHidden("direction") && !board.shaping
            Layout.fillWidth: !takesPanel.visible
            Layout.preferredWidth: detailBar.size
            Layout.fillHeight: true
            Rectangle {
                anchors.fill: parent
                radius: 10
                color: Theme.tools
                ScrollView {
                    id: details
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: makeTake.visible ? makeTake.top : parent.bottom
                    anchors.margins: board.narrow ? 14 : 22
                    contentWidth: availableWidth
                    clip: true
                    ColumnLayout {
                        visible: !!board.card
                        width: details.availableWidth
                        spacing: 14
                        RowLayout {
                            Layout.fillWidth: true
                            RoomHeader {
                                title: board.card?.name || ""
                                caption: "Shot\u00a0" + String(board.shotList.findIndex(s => s.id === board.card?.id) + 1).padStart(2, "0")
                                         + "\u00a0\u00a0·  v" + (board.card?.number || 1)
                                         + "\u00a0\u00a0·  " + (board.card?.seconds || 0) + "\u00a0s"
                                         + (board.card?.scene ? "\u00a0\u00a0·  " + board.card.scene : "")
                            }
                            Tool {
                                objectName: "shotHistory"
                                visible: board.card?.number > 1
                                glyph: "clock"
                                hint: "Shot history"
                                quiet: true
                                small: true
                                onClicked: versions.open()
                            }
                            Tool {
                                objectName: "shotVariants"
                                glyph: "copy"
                                hint: "Create a shot variant or compare references, wording, costs and takes."
                                small: true
                                onClicked: board.shell.dialogs.workbench.show(4,board.card.id)
                            }
                            Tool {
                                objectName: "editSavedShot"
                                text: "Edit shot"
                                hint: "Change the shot name, scene, images, model and length in one window."
                                small: true
                                enabled: !Studio.readOnly
                                onClicked: board.editShot(true)
                            }
                        }
                        DirectionBox {
                            id: directionBox
                            objectName: "directionBox"
                            shell: board.shell
                            shot: board.card
                            covered: board.modalOpen
                        }
                        Rectangle {
                            visible: !!board.card?.outdated
                            Layout.fillWidth: true
                            implicitHeight: warning.implicitHeight + 22
                            radius: 7
                            color: Theme.selected
                            ColumnLayout {
                                id: warning
                                width: parent.width - 22
                                anchors.centerIn: parent
                                spacing: 9
                                LabelText {
                                    text: "A reference changed. Existing takes stay as they were."
                                    color: Theme.gold
                                    wrapMode: Text.WordWrap
                                    Layout.fillWidth: true
                                }
                                Tool {
                                    objectName: "refreshShot"
                                    text: "Use updated references"
                                    hint: "Pin the newest selected images as a new version of this shot."
                                    small: true
                                    enabled: !Studio.readOnly
                                    onClicked: Film.storeShot(board.card.id, board.card.name, board.card.prompt, board.card.seconds, board.card.scene || "")
                                }
                            }
                        }
                        Rectangle {
                            implicitHeight: 1
                            Layout.fillWidth: true
                            color: Theme.line
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Glyph { visible: details.availableWidth > 250; name: "video"; ink: Theme.ice; size: 19 }
                            LabelText {
                                Layout.fillWidth: true
                                text: "Make a take"
                                font.pixelSize: 17
                                font.weight: Font.DemiBold
                            }
                            Tool {
                                objectName: "shotConnections"
                                hint: "Connect a video account or manage a project spending limit."
                                glyph: "link"
                                small: true
                                quiet: true
                                text: Film.accounts.length ? "Connections" : "Add service"
                                onClicked: board.shell.production.connectAccounts()
                            }
                        }
                        SetupNote {
                            visible: !!board.currentJob && (board.currentJob.blocked || board.currentJob.failed) && !board.currentJob.active
                            text: (board.currentJob?.status || "") + " · " + (board.currentJob?.route || "") + "\n" +
                                  (board.currentJob?.issue || "Open Jobs to check this request.")
                            color: Theme.gold
                        }
                        RowLayout {
                            visible: !!board.currentJob && (board.currentJob.blocked || board.currentJob.failed) && !board.currentJob.active
                            Tool {
                                text: "Open job"
                                small: true
                                onClicked: board.shell.production.showJobs(board.currentJob.id)
                            }
                            Tool {
                                objectName: "resumeShot"
                                text: "Resume"
                                visible: !!board.currentJob?.canResume
                                enabled: !Studio.busy && !Film.working && (Film.online || !board.currentJob?.online)
                                small: true
                                primary: true
                                onClicked: Film.resumeJob(board.currentJob.id)
                            }
                        }
                        ModelPicker {
                            id: modelChoice
                            task: "motion"
                            direction: board.words
                            shot: board.card?.id || ""
                            Accessible.name: "Video model"
                            objectName: "videoModel"
                            Layout.fillWidth: true
                        }
                        PictureAdvice {
                            objectName: "modelAdvice"
                            advice: board.advice
                        }
                        SetupNote {
                            visible: board.hasAssets && !!board.card && !board.card.refs.length && !modelChoice.local && modelChoice.selected.limit === 0
                            text: "No reference images attached yet. Use Match with assets to link approved pictures before generating."
                            color: Theme.gold
                        }
                        Tool {
                            visible: board.shell.authoring.canMatch && !!board.card
                            enabled: !Studio.readOnly && !Studio.busy && !Film.working && !board.card?.outdated
                            objectName: "matchShot"
                            text: "Match model to shot…"
                            small: true
                            Layout.fillWidth: true
                            hint: "Compare suitable connected models without changing your default."
                            onClicked: board.shell.authoring.match("shot", board.card.id, board.sound)
                        }
                        GridLayout {
                            Layout.fillWidth: true
                            columns: details.availableWidth >= 390 && !board.inlineUnsupported ? 2 : 1
                            columnSpacing: 18
                            rowSpacing: 10
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                LabelText {
                                    text: board.narrow ? "Clip length" : "Length"
                                    color: Theme.secondary
                                }
                                Field {
                                    id: shotLength
                                    // The typed length is saved shortly after typing stops, so the price and
                                    // the request always use the number on screen.
                                    readonly property bool unsaved: !!board.card && Number(text) !== board.card.seconds
                                    onTextEdited: settle.restart()
                                    Timer {
                                        id: settle
                                        interval: 700
                                        onTriggered: if (shotLength.unsaved && shotLength.acceptableInput)
                                        Film.setShotSeconds(board.card.id, Number(shotLength.text))
                                    }
                                    objectName: "inlineShotSeconds"
                                    numeric: true
                                    Layout.preferredWidth: 54
                                    implicitHeight: 32
                                    topPadding: 0
                                    bottomPadding: 0
                                    leftPadding: 8
                                    rightPadding: 8
                                    Accessible.name: "Clip length in seconds"
                                    validator: IntValidator { bottom: 1; top: 30 }
                                    text: board.card ? String(board.card.seconds) : ""
                                    enabled: !!board.card && !Studio.readOnly && !Studio.busy
                                    onEditingFinished: {
                                        if (acceptableInput && board.card && Number(text) !== board.card.seconds)
                                            Film.setShotSeconds(board.card.id, Number(text));
                                        text = Qt.binding(() => board.card ? String(board.card.seconds) : "");
                                    }
                                }
                                LabelText {
                                    text: "s"
                                    color: Theme.secondary
                                }
                                Item { visible: board.inlineUnsupported; Layout.fillWidth: true }
                                Tool {
                                    objectName: "fitInlineShotSeconds"
                                    visible: board.inlineUnsupported
                                    small: true
                                    text: "Fit " + board.inlineFitting + " s"
                                    hint: "Update this shot to the nearest length supported by the selected video model."
                                    enabled: !!board.card && !Studio.readOnly && !Studio.busy
                                    onClicked: Film.setShotSeconds(board.card.id, board.inlineFitting)
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                LabelText {
                                    text: board.narrow ? "Aspect ratio" : "Frame"
                                    color: Theme.secondary
                                }
                                Choice {
                                    objectName: "shotsAspectRatio"
                                    Accessible.name: "Aspect ratio"
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 100
                                    implicitHeight: 32
                                    model: Film.aspectRatios
                                    textRole: "label"
                                    valueRole: "id"
                                    currentIndex: Math.max(0, Film.aspectRatios.findIndex(r => r.id === Film.aspectRatio))
                                    enabled: !Studio.readOnly
                                    onActivated: {
                                        Film.aspectRatio = String(currentValue);
                                        currentIndex = Qt.binding(() => Math.max(0, Film.aspectRatios.findIndex(r => r.id === Film.aspectRatio)));
                                    }
                                }
                            }
                        }
                        StartFrameBanner {
                            objectName: "startFrameWarning"
                            buttonObjectName: "switchToReferenceModel"
                            routeId: modelChoice.routeId
                            visible: !!board.card && (board.card.refs || []).length > 0 && modelChoice.selected.referenceMode === "start"
                        }
                        LabelText {
                            visible: modelChoice.local
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: Theme.secondary
                            lineHeight: 1.2
                            text: modelChoice.routeId === "local.canvas" ? "Local motion video. Try “ridge then neon city” or open Motion Studio to direct each beat."
                                  : "Free storyboard cards built from your text and images. No AI video or API charge."
                        }
                        Tick {
                            id: nativeSound
                            visible: !!modelChoice.selected.audioToggle
                            text: "Generate sound with the video"
                            Hint { text: "Include synchronized audio in this generation. Check the updated price before starting." }
                        }
                        Tick {
                            objectName: "autoLevelShots"
                            text: "Even out the sound of new shots"
                            checked: Film.autoLevelAudio
                            onToggled: Film.autoLevelAudio = checked
                            Hint { text: "Shots with a voice are set to −16 LUFS and the rest to −24, so voices stay in front. The picture is not touched." }
                        }
                        Tool {
                            objectName: "openShared"
                            visible: !modelChoice.local
                            Layout.fillWidth: true
                            small: true
                            glyph: "link"
                            text: Film.sharedDirection.look ? "Same look and sound in every shot" : "Set one look and sound…"
                            hint: (Film.sharedDirection.look ? "Look: " + Film.sharedDirection.look + ". " : "")
                                  + (Film.sharedDirection.music ? "Shots may bring their own music." : "Shots come with natural sound and no music.")
                            onClicked: shared.openShared()
                        }
                    }
                }
                // Always in view, however long the shot's words and settings are, with what it costs or why it can't start.
                ColumnLayout {
                    id: makeTake
                    visible: !!board.card
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.margins: board.narrow ? 14 : 22
                    spacing: 8
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 1
                        color: Theme.line
                    }
                    LabelText {
                        visible: !singleBudget.blocked && !!text
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        color: make.wordsIssue ? Theme.caution : Theme.text
                        text: make.wordsIssue || (modelChoice.local ? "" : takeCost.label)
                    }
                    BudgetControl {
                        id: singleBudget
                        task: "motion"
                        modelId: modelChoice.routeId
                        count: board.card ? 1 : 0
                        seconds: board.card?.seconds || 0
                        sound: board.sound
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Tool {
                            id: make
                            objectName: "generateShot"
                            hint: shotLength.unsaved ? "Enter a clip length from 1 to 30 seconds." :
                                  wordsIssue || takeCost.issue || "Make one new take for this shot. " + takeCost.label
                            Layout.fillWidth: true
                            readonly property bool edited: directionBox.changed
                            readonly property string wordsIssue: !edited ? modelChoice.issue : !directionBox.text ? "Describe the shot first."
                                                                         : directionBox.problem || Film.shotIssueFor(modelChoice.routeId, directionBox.text, board.card.seconds)
                            primary: (!board.selected || edited) && (Studio.clipCount > 0 || Film.shots.length === 1 || edited)
                            text: takeCost.videoBusy ? "Generating…" : modelChoice.routeId === "local.canvas" ? (edited ? "Save & render motion" : "Render motion") : (edited ? "Save & " : "") + (edited ? (modelChoice.local ? "make storyboard" : "generate video")
                                                                                                      : modelChoice.local ? "Make storyboard" : "Generate video")
                            glyph: "spark"
                            tint: primary ? Theme.ink : modelChoice.local ? Theme.text : Theme.violet
                            enabled: !!board.card && !board.currentJob?.blocked && (edited || !board.card.outdated) && !wordsIssue && takeCost.ready && !shotLength.unsaved
                            onClicked: {
                                if (edited)
                                    Film.createShotVideo(board.card.id, board.card.name, directionBox.text, board.card.seconds, board.routeId(), board.card.scene || "", board.sound);
                                else
                                    Film.generateVideos(board.routeId(), board.card.id, "", board.sound);
                            }
                        }
                        Tool {
                            objectName: "previewSavedPrompt"
                            visible: !modelChoice.local && !!board.card
                            glyph: "info"
                            enabled: !board.card?.outdated
                            hint: board.card?.outdated ? "Update the references before previewing this request."
                                                      : "Preview the prompt and images this model will receive. Nothing is sent."
                            onClicked: direction.inspect(board.words, modelChoice)
                        }
                    }
                }
                ColumnLayout {
                    visible: !board.card
                    anchors.centerIn: parent
                    width: parent.width - 46
                    spacing: 16
                    RoomHeader {
                        title: board.hasStory ? "Your story" : "Your first shot"
                        caption: board.hasStory ? "Choose Plan from Story to select a passage."
                                 : "One shot is a continuous view from a camera."
                    }
                    LabelText {
                        Layout.fillWidth: true
                        color: Theme.secondary
                        text: board.hasStory ? Film.script : "Choose New shot and describe who is in the frame, what they do and how the camera moves."
                        maximumLineCount: 6
                        lineHeight: 1.15
                        wrapMode: Text.Wrap
                    }
                    LabelText { text: "Video model"; font.weight: Font.DemiBold }
                    ModelPicker {
                        objectName: "planVideoModel"
                        task: "motion"
                        Accessible.name: "Video model"
                        Layout.fillWidth: true
                    }
                    Tool {
                        text: board.hasStory ? "Review story" : "Write a story"
                        hint: "Open the story outline. You can return to Shots without changing it."
                        glyph: "back"
                        small: true
                        Layout.fillWidth: true
                        onClicked: board.shell.go("Story")
                    }
                }
            }
        }
        ResizeBar {
            id: detailBar
            shell: board.shell
            key: "shots.details"
            what: "Shot details and Takes"
            visible: detailPanel.visible && takesPanel.visible
            standard: board.width < 900 ? 244 : board.narrow ? 316 : Math.min(460, board.width * .34)
            least: 230
            most: board.width - 300 - (listPanel.visible ? listPanel.width : 0)
        }
        PanelTab { shell: board.shell; panelId: "takes"; visible: board.shell.isHidden("takes") && !board.shaping }
        LivePanel {
            id: takesPanel
            shell: board.shell
            panelId: "takes"
            visible: !detached && !board.shell.isHidden("takes") && !board.shaping
            Layout.fillHeight: true
            Layout.fillWidth: true
            Rectangle {
                anchors.fill: parent
                radius: 10
                color: Theme.tools
                ColumnLayout {
                    id: takeStack
                    anchors.fill: parent
                    anchors.margins: board.narrow ? 12 : 18
                    spacing: board.height < 640 ? 7 : 11
                    RowLayout {
                        Layout.fillWidth: true
                        Tool {
                            objectName: "importShot"
                            text: board.narrow ? "Import" : "Import take"
                            glyph: "import"
                            small: true
                            enabled: !!board.card && !Studio.readOnly && !Studio.busy
                            hint: "Import a video as a take for this shot"
                            onClicked: takeActions.importVideo()
                        }
                        Item { Layout.fillWidth: true }
                        Tool {
                            small: true
                            quiet: true
                            active: board.allTakes
                            text: board.allTakes ? "Show this shot" : "All takes"
                            hint: board.allTakes ? "See only takes for the selected shot." : "See video options from every shot in the project."
                            onClicked: {
                                board.takeId = "";
                                board.allTakes = !board.allTakes;
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 115
                        color: "#050608"
                        radius: 8
                        clip: true
                        Image {
                            id: takeStill
                            objectName: "takePoster"
                            anchors.fill: parent
                            source: board.selected?.image || ""
                            sourceSize.width: 1280
                            sourceSize.height: 720
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                        }
                        ActivityRing {
                            visible: takeStill.status === Image.Loading
                            anchors.centerIn: parent
                            tint: Theme.ice
                            Accessible.name: "Loading take preview"
                        }
                        LabelText {
                            visible: !!board.selected && (takeStill.status === Image.Error || takeStill.status === Image.Null)
                            anchors.centerIn: parent
                            color: Theme.muted
                            text: "Preview unavailable"
                        }
                        ColumnLayout {
                            visible: !board.selected
                            anchors.centerIn: parent
                            width: parent.width - 38
                            spacing: 9
                            Glyph {
                                name: "film"
                                size: 26
                                ink: Theme.muted
                                Layout.alignment: Qt.AlignHCenter
                            }
                            LabelText {
                                text: board.card ? "Choose a video for this shot" : "Start with a shot"
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                            }
                            LabelText {
                                text: board.card ? "Import footage, make a storyboard or connect a video service. Compare takes before choosing one." :
                                                   "Describe what you want to see in the picture."
                                color: Theme.secondary
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                maximumLineCount: 3
                            }
                        }
                        Tool {
                            visible: !!board.selected
                            anchors.left: parent.left
                            anchors.bottom: makingTake.visible ? makingTake.top : parent.bottom
                            anchors.margins: 11
                            glyph: "play"
                            iconSize: 20
                            hint: "Preview take"
                            implicitHeight: 44
                            rounding: 22
                            onClicked: Film.compare(board.selected.id, "")
                        }
                        Rectangle {
                            id: makingTake
                            objectName: "makingTake"
                            readonly property var job: board.currentJob?.blocked && (board.currentJob.active || board.currentJob.waiting) ? board.currentJob : null
                            property double now: Date.now()
                            readonly property int elapsed: job ? Math.max(0, Math.round((now - Date.parse(job.time)) / 1000)) : 0
                            visible: !!job
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 38
                            color: "#E60F1517"
                            Timer {
                                interval: 1000
                                repeat: true
                                running: makingTake.visible
                                triggeredOnStart: true
                                onTriggered: makingTake.now = Date.now()
                            }
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 9
                                ActivityRing { implicitHeight: 17; tint: Theme.ice }
                                LabelText {
                                    Layout.fillWidth: true
                                    text: makingTake.job?.waiting ? "Next in line" : "Making a new take"
                                    font.weight: Font.DemiBold
                                    font.pixelSize: 13
                                }
                                LabelText {
                                    visible: !makingTake.job?.waiting
                                    text: Math.floor(makingTake.elapsed / 60) + ":" + String(makingTake.elapsed % 60).padStart(2, "0")
                                    color: Theme.ice
                                    font.family: Theme.mono
                                    font.pixelSize: 12
                                }
                            }
                        }
                        Rectangle {
                            visible: !!board.selected?.sample
                            x: 10
                            y: 10
                            height: 24
                            width: 67
                            radius: 5
                            color: "#dc161719"
                            LabelText {
                                anchors.centerIn: parent
                                text: "Sample"
                                font.pixelSize: 11
                                color: Theme.gold
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: !!board.selected
                        LabelText {
                            text: board.takeNumbers[board.selected?.id] || ""
                            color: Theme.gold
                            font.family: Theme.mono
                            font.pixelSize: 25
                            Layout.rightMargin: 5
                            Accessible.name: "Take " + text
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            LabelText {
                                Layout.fillWidth: true
                                text: board.selected?.name || "No take selected"
                                font.weight: Font.DemiBold
                                font.pixelSize: 15
                            }
                            LabelText {
                                Layout.fillWidth: true
                                color: board.selected?.late || board.selected?.cancelled ? Theme.caution : Theme.secondary
                                text: !board.selected ? "" : board.selected.imported ? "Imported video  ·  " + board.selected.frames + " frames" :
                                                                                       board.selected.cancelled
                                                                                       ? "Completed after cancel. Review before using." :
                                                                                         board.selected.late
                                                                                         ? "From an earlier version. Review before using." :
                                                                                           "Shot v" + board.selected.revision + "  ·  "
                                                                                           + board.selected.frames + " frames"
                                wrapMode: Text.WordWrap
                            }
                        }
                        Tool {
                            objectName: "deleteTake"
                            glyph: "trash"
                            quiet: true
                            small: true
                            enabled: !!board.selected && !Film.videoWorking && !Studio.busy && !Studio.readOnly
                            hint: "Remove this take from the board. Keep existing edits."
                            onClicked: Film.removeTake(board.selected.id)
                        }
                        Tool {
                            objectName: "compareTakes"
                            hint: "Watch two takes side by side to choose the one to keep."
                            text: "Compare"
                            glyph: "layers"
                            small: true
                            enabled: board.available.length > 1
                            onClicked: takeActions.compare()
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: !!board.selected
                        Tool {
                            objectName: "shapeTake"
                            Layout.fillWidth: true
                            glyph: "trim"
                            text: "Shape this take"
                            hint: "Trim it, change its speed, reframe it and set its color and volume before it goes to the edit. Free, and the take stays as it was."
                            onClicked: board.shapeTake()
                        }
                        Tool {
                            objectName: "tweakTake"
                            visible: !!board.selected && !!board.selected.shot
                            Layout.fillWidth: true
                            glyph: "spark"
                            tint: Theme.violet
                            text: "Tweak with AI…"
                            hint: "Say what should be different. Change this take, or make another one that keeps its look. This take stays."
                            enabled: !Studio.readOnly && !Studio.busy && !board.currentJob?.blocked
                            onClicked: tweakBox.openFor(board.selected)
                        }
                    }
                    ResizeBar {
                        id: takeBar
                        shell: board.shell
                        key: "shots.takes"
                        what: "the picture and the list of takes"
                        stacked: true
                        after: true
                        visible: results.visible
                        standard: Math.min(192, Math.max(74, board.height * .19))
                        least: 58
                        most: takeStack.height - 390
                    }
                    ListView {
                        id: results
                        visible: !!board.selected
                        Layout.fillWidth: true
                        Layout.preferredHeight: takeBar.size
                        clip: true
                        spacing: 4
                        model: board.available
                        ScrollBar.vertical: ScrollBar {}
                        delegate: Button {
                            id: take
                            required property var modelData
                            required property int index
                            objectName: "take" + index
                            height: 54
                            width: results.width
                            Accessible.name: modelData.name + " " + (modelData.sample ? "Sample" : "Take")
                            Hint { text: "Select this version to preview it or add it to the edit." }
                            onClicked: board.takeId = modelData.id
                            Accessible.checked: current
                            readonly property bool current: board.selected?.id === modelData.id
                            padding: 5
                            background: Rectangle {
                                radius: 7
                                color: take.current ? Theme.selected : take.hovered ? Theme.hover : Theme.well
                                border.width: take.visualFocus ? 2 : 1
                                border.color: take.visualFocus ? Theme.focus : take.current ? Theme.gold : Theme.panelBorder
                            }
                            contentItem: RowLayout {
                                spacing: 10
                                Frame {
                                    Layout.preferredWidth: 78
                                    Layout.fillHeight: true
                                    source: take.modelData.image
                                }
                                LabelText {
                                    text: board.takeNumbers[take.modelData.id] || ""
                                    color: take.current ? Theme.gold : Theme.secondary
                                    font.family: Theme.mono
                                    font.pixelSize: 16
                                }
                                LabelText {
                                    Layout.fillWidth: true
                                    text: take.modelData.name
                                }
                                LabelText {
                                    text: (take.modelData.shaped ? "Shaped  ·  " : "") + (take.modelData.kept ? "Kept" : "Review")
                                    font.pixelSize: 12
                                    color: take.modelData.kept ? Theme.teal : Theme.secondary
                                    Layout.rightMargin: 6
                                }
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: !!board.selected
                        Tool {
                            objectName: "keepTake"
                            hint: "Select this take for the shot and store it in your bin."
                            primary: !board.selected?.kept
                            text: board.selected?.kept && board.card?.choice === board.selected?.id ? "Kept" : "Keep"
                            glyph: "check"
                            tint: primary ? Theme.ink : Theme.teal
                            Layout.fillWidth: true
                            enabled: !!board.selected && !Studio.readOnly && !Studio.busy && !(board.selected.kept && board.card?.choice
                                                                                               === board.selected.id)
                            onClicked: Film.keep(board.selected.id, board.card?.id || "")
                        }
                        Tool {
                            objectName: "insertTake"
                            hint: "Append the selected take to your current timeline."
                            text: "Insert"
                            glyph: "arrow"
                            Layout.fillWidth: true
                            primary: !!board.selected?.kept
                            enabled: !!board.selected?.kept && !Studio.readOnly && !Studio.busy
                            onClicked: board.useTake()
                        }
                    }
                    Tool {
                        objectName: "insertMotionScenes"
                        visible: board.selected?.route === "local.canvas" && !!board.selected?.kept
                        enabled: !Studio.readOnly && !Studio.busy
                        small: true
                        Layout.fillWidth: true
                        glyph: "split"
                        text: "Insert as scenes"
                        hint: "Append the visible beats as separate clips on V1 with named markers. Undo restores the previous cut."
                        onClicked: Film.insert(board.selected.id, "scenes")
                    }
                    Tool {
                        objectName: "replacePicture"
                        hint: Studio.selectedPart.picture ? "Preview this take in place of the selected timeline clip." :
                                                            "Select the picture to replace in Edit first."
                        visible: !!board.selected?.kept && Studio.clipCount > 0 && Studio.selectedPart.source !== board.selected?.id

                        enabled: Studio.canTrim && !!Studio.selectedPart.picture && !Studio.busy
                        text: "Replace selected picture…"
                        small: true
                        quiet: true
                        Layout.fillWidth: true
                        onClicked: takeActions.replacePicture()
                    }
                    LabelText {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Theme.muted
                        font.pixelSize: 12
                        text: !board.selected ? (board.card ? "For a quick first draft, make a starter cut from your shot descriptions." :
                                                              "Add one shot or choose Plan from Story in the shot list.") : board.selected?.kept
                                                ? "Insert adds this take to the end of your film." :
                                                  "Keep adds a take to the bin. Your film stays unchanged."
                    }
                }
            }
        }
    }
}
