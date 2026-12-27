pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Dialogs as File

Item {
    id: sheets
    required property var shell
    anchors.fill: parent
    readonly property bool modalOpen: appearanceSheet.visible || precise.visible || markerDesk.visible || pulse.visible
                                      || motionDesk.modalOpen || handoff.visible || trackSheet.visible || workbench.visible || storageBox.visible || collectBox.visible || copyFolder.visible || copyResult.visible
                                      || tools.opened || actions.opened || extendBox.opened || fixBox.opened || checkBox.visible || createBox.visible || review.visible || trimBox.visible || exportBox.visible
                                      || result.visible || youtube.visible || failure.visible || shortcutsBox.visible || aboutBox.visible || confirmDeleteBox.visible
                                      || chooseFolder.visible || projectPicker.visible || moviePicker.visible
                                      || destinationPicker.visible || working.visible || frameBox.visible || stillPicker.visible
    property bool locating: false
    property int soundAt: -1
    property url base: Studio.home
    property bool chosenName: false
    property url destination
    property var sizes: []
    readonly property bool share: Studio.localPath(destination).toLowerCase().endsWith(".mp4")
    property url finishedMovie
    property int finishedRevision
    property int finishedCount
    Appearance { id: appearanceSheet; preferences: sheets.shell.prefs }
    function appearance() { appearanceSheet.open(); }
    PrecisionTrim { id: precise; shell: sheets.shell }
    MarkerDesk { id: markerDesk; shell: sheets.shell }
    RhythmDesk { id: pulse; shell: sheets.shell }
    function precision(mode = "slip") { precise.show(mode); }
    function fitDuration() { actions.fitDuration(); }
    function editMarker(frame = -1) { markerDesk.show(frame < 0 ? Studio.player.position : frame); }
    function rhythm() { pulse.show(); }
    function trackOptions(row) {
        shell.raise();
        shell.requestActivate();
        trackSheet.show(row);
    }
    TrackOptions { id: trackSheet }
    Handoff { id: handoff; shell: sheets.shell }
    function handOff() { handoff.show(); }
    MotionDesk { id: motionDesk; shell: sheets.shell }
    function openMotion(card = null, take = null) { motionDesk.show(card, take); }
    property alias workbench: workbench
    Workbench { id: workbench; shell: sheets.shell }
    property alias cutTools: tools
    CutTools {
        id: tools
        shell: sheets.shell
    }
    function soundEdges() {
        actions.soundEdges();
    }
    function moveClip() {
        actions.moveClip();
    }
    function duplicate() {
        actions.duplicate();
    }
    function insert(file) {
        actions.insert(file);
    }
    EditDialogs {
        id: actions
        shell: sheets.shell
    }
    ExtendClip {
        id: extendBox
        shell: sheets.shell
    }
    function extendClip(clipId = "", target = -1, atStart = false, extraFrames = 0) {
        extendBox.openExtend(clipId, target, atStart, extraFrames);
    }
    FixShot {
        id: fixBox
        shell: sheets.shell
    }
    FilmCheck {
        id: checkBox
        shell: sheets.shell
    }
    function checkFilm() {
        if (Studio.ready)
            checkBox.open();
        else
            shell.tell("Add a playable clip first.");
    }
    function fixShot(clipId = "") {
        if (Studio.canTrim && Studio.selectedPart.picture)
            fixBox.openFix(clipId);
        else
            shell.tell("Select an unlocked shot with a picture first.");
    }
    function reviewShot(takeId) {
        fixBox.openReady(takeId);
    }
    property bool idea: false
    function newProject(withIdea = true) {
        idea = !!withIdea;
        const prefix = idea ? "My story" : "Untitled film";
        let name = prefix;
        let n = 2;
        while (Studio.recent.some(item => item.title === name))
            name = prefix + " " + n++;
        nameInput.text = name;
        base = Studio.home;
        createBox.open();
    }
    property url copyTarget
    property url copiedProject
    function collect() {
        copyTarget = Studio.movieFolder(Studio.folder);
        collectBox.open();
    }
    function openProject() {
        projectPicker.open();
    }
    function pick(locate, at = -1) {
        soundAt = at;
        locating = locate;
        Studio.player.pause();
        moviePicker.open();
    }
    function frameShape() {
        Studio.player.pause();
        frameBox.open();
    }
    function saveStill() {
        Studio.player.pause();
        stillPicker.selectedFile = Studio.suggestedStill();
        stillPicker.open();
    }
    function exportDialog() {
        if (!Studio.ready || Studio.exporting)
            return;
        Studio.player.pause();
        chosenName = false;
        destination = Studio.availableMovie("mp4");
        sizes = Studio.exportSizes();
        movieSize.currentIndex = 0;
        exportBox.open();
    }
    function setFormat(extension) {
        destination = chosenName ? Studio.movieFormat(destination, extension) : Studio.availableMovie(extension);
    }
    function trim() {
        if (!Studio.canTrim)
            return;
        Studio.player.pause();
        inField.text = String(Studio.first);
        countField.text = String(Studio.end - Studio.first);
        secField.text = Studio.seconds(Studio.end - Studio.first);
        trimBox.openForClip();
    }
    function storage() {
        diskLimit.currentIndex = diskLimit.model.indexOf(Studio.cacheLimit);
        storageBox.open();
        Studio.inspectStorage();
    }
    function shortcuts() {
        shortcutsBox.open();
    }
    function about() {
        aboutBox.open();
    }

    component Body: LabelText {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        lineHeight: 1.18
        color: Theme.secondary
    }
    component Caption: LabelText {
        color: Theme.secondary
        font.pixelSize: 12
        font.weight: Font.Medium
    }
    component Footer: RowLayout {
        Layout.topMargin: 9
        Layout.fillWidth: true
        spacing: 8
        Item {
            Layout.fillWidth: true
        }
    }
    component PathBox: Rectangle {
        id: pathBox
        property url location
        signal change
        Layout.fillWidth: true
        implicitHeight: 49
        radius: 7
        color: Theme.surround
        border.color: Theme.line
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 6
            spacing: 9
            Glyph {
                name: "folder"
                size: 16
            }
            LabelText {
                text: Studio.localPath(pathBox.location)
                elide: Text.ElideMiddle
                Layout.fillWidth: true
                Hint {
                    text: Studio.localPath(pathBox.location)
                }
            }
            Tool {
                text: "Change…"
                small: true
                onClicked: pathBox.change()
            }
        }
    }
    Connections {
        target: Studio
        function onChanged() {
            if (Studio.editing) return;
            result.close();
            sheets.finishedMovie = "";
            sheets.finishedCount = 0;
            sheets.finishedRevision = 0;
            motionDesk.close();
            trackSheet.close();
            handoff.close();
            markerDesk.close();
            pulse.close();
        }
        function onErrorChanged() {
            if (Studio.error) {
                failure.open();
                sheets.Accessible.announce(Studio.error);
            } else
                failure.close();
        }
        function onReviewChanged() {
            if (Studio.importReady) {
                copyOriginal.checked = !Studio.locating;
                review.open();
            } else
                review.close();
        }
        function onCopyReady(project) {
            sheets.copiedProject = project;
            copyResult.open();
        }
        function onExportReady(movie, revision, frames) {
            sheets.finishedMovie = movie;
            sheets.finishedRevision = revision;
            sheets.finishedCount = frames;
            result.open();
            sheets.Accessible.announce("Movie exported. " + Studio.localPath(movie));
        }
    }

    File.FolderDialog {
        id: copyFolder
        title: "Where should the project copy go?"
        currentFolder: sheets.copyTarget
        onAccepted: sheets.copyTarget = selectedFolder
    }
    Sheet {
        id: collectBox
        title: "Make a portable copy"
        ColumnLayout {
            width: parent.width
            spacing: 13
            Body {
                text: "Save all your cuts, original files, references and takes together. Move the new .aureon folder to another computer to keep editing."
            }
            Body {
                text: "Account keys, preview files and window layout stay on this device."
            }
            LabelText {
                visible: linked.length > 0
                readonly property var linked: Studio.library.filter(f => f.linked)
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                text: linked.length === 1 ? "Includes 1 linked original." : "Includes " + linked.length + " linked originals."
                color: Theme.gold
            }
            Caption {
                text: "Save a new folder inside"
            }
            PathBox {
                location: sheets.copyTarget
                onChange: copyFolder.open()
            }
            Footer {
                Tool {
                    text: "Cancel"
                    quiet: true
                    onClicked: collectBox.close()
                }
                Tool {
                    objectName: "makePortable"
                    primary: true
                    text: "Make copy"
                    enabled: !!Studio.localPath(sheets.copyTarget) && !Studio.busy
                    onClicked: {
                        collectBox.close();
                        Studio.collectAt(sheets.copyTarget);
                    }
                }
            }
        }
    }
    Sheet {
        id: copyResult
        title: "Your copy is ready"
        ColumnLayout {
            width: parent.width
            spacing: 12
            Body {
                text: "The original project is still open. You can now move this folder."
            }
            Body {
                text: Studio.localPath(sheets.copiedProject)
                color: Theme.text
                wrapMode: Text.WrapAnywhere
            }
            Footer {
                Tool {
                    objectName: "finishCollect"
                    text: "Done"
                    quiet: true
                    onClicked: copyResult.close()
                }
                Tool {
                    text: "Show copy"
                    glyph: "folder"
                    primary: true
                    onClicked: Qt.openUrlExternally(sheets.copiedProject)
                }
            }
        }
    }
    File.FolderDialog {
        id: chooseFolder
        title: "Choose where to create the project"
        onAccepted: sheets.base = selectedFolder
    }
    File.FolderDialog {
        id: projectPicker
        title: "Open a .aureon project folder"
        currentFolder: Studio.home
        onAccepted: Studio.openProject(selectedFolder)
    }
    File.FileDialog {
        id: moviePicker
        objectName: "moviePicker"
        readonly property bool several: !sheets.locating && sheets.soundAt < 0
        title: sheets.locating ? "Locate the matching original" : sheets.soundAt >= 0 ? "Choose a sound file" :
                                                                                        "Choose video or sound files"

        fileMode: several ? File.FileDialog.OpenFiles : File.FileDialog.OpenFile
        nameFilters: sheets.soundAt >= 0 ? ["Audio (*.wav *.mp3 *.aac *.m4a *.flac *.ogg)"] :
                                           ["Video and sound (*.mov *.mp4 *.m4v *.mkv *.webm *.3gp *.3g2 *.mts *.m2ts *.ts *.avi *.mxf *.wav *.mp3 *.aac *.m4a *.flac *.ogg)",
                                            "All files (*)"]
        onAccepted: several ? Studio.dropAll(selectedFiles) : Studio.reviewImport(selectedFile, sheets.locating, sheets.soundAt)
    }
    File.FileDialog {
        id: stillPicker
        title: "Save this picture"
        fileMode: File.FileDialog.SaveFile
        nameFilters: ["PNG image (*.png)"]
        defaultSuffix: "png"
        onAccepted: Studio.saveFrame(selectedFile)
    }
    Sheet {
        id: frameBox
        objectName: "frameSheet"
        title: "Frame shape"
        readonly property bool changed: !!Studio.frame.width
        ColumnLayout {
            width: parent.width
            spacing: 13
            Body {
                text: "Choose the shape of the finished picture. Clips keep their full size, so you can change this at any time."
            }
            GridLayout {
                Layout.fillWidth: true
                columns: 3
                columnSpacing: 8
                rowSpacing: 8
                Repeater {
                    model: [[0, 0, "Original"], [16, 9, "Wide"], [9, 16, "Phone"], [1, 1, "Square"], [4, 5, "Portrait"], [21, 9, "Cinema"]]
                    Tool {
                        required property var modelData
                        objectName: "frame" + modelData[0] + "x" + modelData[1]
                        Layout.fillWidth: true
                        text: modelData[2] + (modelData[0] ? "  " + modelData[0] + ":" + modelData[1] : "")
                        hint: modelData[0] ? "Export and preview in " + modelData[0] + ":" + modelData[1] + "." : "Follow the first clip."
                        active: Studio.frame.width === modelData[0] && Studio.frame.height === modelData[1]
                        enabled: !Studio.busy && !Studio.readOnly
                        onClicked: Studio.setFrame(modelData[0], modelData[1], Studio.frame.fill)
                    }
                }
            }
            Caption {
                text: "Clips with a different aspect ratio"
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                Tool {
                    objectName: "fillFrame"
                    Layout.fillWidth: true
                    text: "Fill the frame"
                    hint: "Crop the edges so the picture covers the whole frame. Use Motion to choose what stays in view."
                    active: frameBox.changed && Studio.frame.fill
                    enabled: frameBox.changed && !Studio.busy && !Studio.readOnly
                    onClicked: Studio.setFrame(Studio.frame.width, Studio.frame.height, true)
                }
                Tool {
                    objectName: "fitFrame"
                    Layout.fillWidth: true
                    text: "Show it all"
                    hint: "Keep the entire picture and leave black bars."
                    active: frameBox.changed && !Studio.frame.fill
                    enabled: frameBox.changed && !Studio.busy && !Studio.readOnly
                    onClicked: Studio.setFrame(Studio.frame.width, Studio.frame.height, false)
                }
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Item { Layout.fillWidth: true }
            Tool {
                text: "Done"
                objectName: "closeFrame"
                primary: true
                onClicked: frameBox.close()
            }
        }
    }
    File.FileDialog {
        id: destinationPicker
        title: "Choose a new movie filename"
        fileMode: File.FileDialog.SaveFile
        nameFilters: sheets.share ? ["MPEG-4 movie (*.mp4)"] : ["QuickTime movie (*.mov)"]
        defaultSuffix: sheets.share ? "mp4" : "mov"
        options: File.FileDialog.DontConfirmOverwrite
        onAccepted: {
            sheets.chosenName = true;
            sheets.destination = selectedFile;
        }
    }

    Sheet {
        id: createBox
        title: sheets.idea ? "New project" : "Start in Edit"
        function submit() {
            if (!nameInput.text.trim())
                return;
            close();
            sheets.shell.incomingRoom = sheets.idea ? "Story" : "Edit";
            Studio.createProject(nameInput.text, sheets.base);
        }
        onOpened: {
            nameInput.forceActiveFocus();
            nameInput.selectAll();
        }
        ColumnLayout {
            width: parent.width
            spacing: 10
            Caption {
                text: "Project name"
            }
            Field {
                id: nameInput
                objectName: "projectName"
                Accessible.name: "Project name"
                Layout.fillWidth: true
                maximumLength: 100
                onAccepted: createBox.submit()
            }
            Caption {
                text: "Save in"
                Layout.topMargin: 5
            }
            PathBox {
                location: sheets.base
                onChange: chooseFolder.open()
            }
            Body {
                text: sheets.idea ? "Start with a story, prepare images, plan shots, then edit and add sound. You can skip any step." :
                                    "The first clip sets the frame rate and picture size. Edits save automatically in a new .aureon folder."
            }
            Footer {
                Tool {
                    text: "Cancel"
                    quiet: true
                    onClicked: createBox.close()
                }
                Tool {
                    objectName: "createProject"
                    text: "Create project"
                    primary: true
                    enabled: !!nameInput.text.trim()
                    onClicked: createBox.submit()
                }
            }
        }
    }

    Sheet {
        id: review
        title: Studio.locating ? "Locate original" : "Add a clip"
        onRejected: Studio.discardImport()
        ColumnLayout {
            width: parent.width
            spacing: 12
            LabelText {
                Layout.fillWidth: true
                text: Studio.importName
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Body {
                text: Studio.importSummary
            }
            RowLayout {
                visible: Studio.hdr
                Layout.fillWidth: true
                Repeater {
                    model: Studio.hdr ? 2 : 0
                    ColumnLayout {
                        required property int index
                        Layout.fillWidth: true
                        LabelText { text: parent.index ? "Converted (SDR)" : "Original (unmapped)" }
                        Picture {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 112
                            frame: parent.index ? Studio.mapped : Studio.untreated
                        }
                    }
                }
            }
            Tick {
                id: copyOriginal
                Hint { text: "Copying keeps footage with the project. Linking needs the original file in place." }
                text: "Copy the original into this project"
                focusPolicy: Qt.StrongFocus
                palette.text: Theme.text
            }
            Body {
                text: copyOriginal.checked ? "The project keeps its own copy. The source file stays untouched." :
                                             "The project links to this file. Keep it in the same location for playback and export."
            }
            Footer {
                Tool {
                    text: "Cancel"
                    quiet: true
                    onClicked: Studio.discardImport()
                }
                Tool {
                    objectName: "confirmImport"
                    primary: true
                    text: Studio.locating ? "Verify and relink" : "Add to timeline"
                    onClicked: Studio.acceptImport(copyOriginal.checked)
                }
            }
        }
    }

    ClipSheet {
        id: trimBox
        shell: sheets.shell
        title: "Trim clip"
        readonly property int fromFrame: inField.text === "" ? -1 : Number(inField.text)
        readonly property int frames: Number(countField.text)
        readonly property bool valid: fromFrame >= 0 && frames > 0 && fromFrame + frames <= Studio.total && secField.text.length > 0
                                      && Number(secField.text) > 0
        function apply() {
            if (!canApply || !valid)
                return;
            const start = fromFrame, stop = start + frames;
            close();
            Studio.trimRange(start, stop, trimBox.shell.ripple, original.version);
        }
        onOpened: {
            secField.forceActiveFocus();
            secField.selectAll();
        }
        ColumnLayout {
            width: parent.width
            spacing: 11
            Body {
                text: Studio.sourceName + "  ·  " + Studio.total + " source frames"
            }
            Caption {
                text: "Start at source frame"
            }
            Field {
                id: inField
                numeric: true
                Layout.fillWidth: true
                Accessible.name: "First source frame"
                validator: IntValidator {
                    bottom: 0
                    top: 9999999
                    locale: "C"
                }
                onAccepted: trimBox.apply()
            }
            RowLayout {
                spacing: 12
                ColumnLayout {
                    Layout.fillWidth: true
                    Caption {
                        text: "Duration in seconds"
                    }
                    Field {
                        id: secField
                        objectName: "trimSeconds"
                        numeric: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 180
                        Accessible.name: "Duration in seconds"
                        validator: RegularExpressionValidator {
                            regularExpression: /[0-9]{0,4}(\.[0-9]{0,5})?/
                        }
                        onTextEdited: countField.text = String(Math.round((Number(text) || 0) * Studio.fps))
                        onAccepted: trimBox.apply()
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Caption {
                        text: "Duration in frames"
                    }
                    Field {
                        id: countField
                        objectName: "trimFrames"
                        numeric: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 180
                        Accessible.name: "Duration in frames"
                        validator: IntValidator {
                            bottom: 1
                            top: 9999999
                            locale: "C"
                        }
                        onTextEdited: secField.text = Studio.seconds(Number(text))
                        onAccepted: trimBox.apply()
                    }
                }
            }
            Body {
                color: trimBox.valid ? Theme.secondary : Theme.gold
                text: trimBox.valid ? "Keeps frames " + trimBox.fromFrame + " through " + (trimBox.fromFrame + trimBox.frames - 1) + ((
                                                                                                                                          Studio.selectedPart.sound
                                                                                                                                          && Studio.selectedPart.picture)
                                                                                                                                      ? " with linked audio." :
                                                                                                                                        ".") : "Keep at least one frame inside the original clip."
            }
            Footer {
                Tool {
                    objectName: "cancelTrim"
                    text: "Cancel"
                    quiet: true
                    onClicked: trimBox.close()
                }
                Tool {
                    objectName: "applyTrim"
                    text: "Apply trim"
                    hint: "Keep this frame range in the selected clip. The original file stays intact."
                    primary: true
                    enabled: trimBox.canApply && trimBox.valid
                    onClicked: trimBox.apply()
                }
            }
        }
    }

    Sheet {
        id: exportBox
        onOpened: {
            writeMovie.forceActiveFocus(Qt.TabFocusReason);
            Studio.checkFilm();
        }
        title: "Save your movie"
        ColumnLayout {
            width: parent.width
            spacing: 12
            LabelText {
                Layout.fillWidth: true
                text: Studio.title
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }
            Body {
                text: Studio.seconds(Studio.duration) + " seconds  ·  " + Studio.duration + " frames  ·  Revision " + Studio.revision
            }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: Theme.line
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 9
                Tool {
                    Layout.fillWidth: true
                    objectName: "movOption"
                    text: "QuickTime MOV"
                    glyph: active ? "check" : ""
                    active: !sheets.share
                    Accessible.checkable: true
                    Accessible.checked: active
                    onClicked: sheets.setFormat("mov")
                }
                Tool {
                    objectName: "shareOption"
                    Layout.fillWidth: true
                    text: "Share MP4"
                    glyph: active ? "check" : ""
                    active: sheets.share
                    Accessible.checkable: true
                    Accessible.checked: active
                    onClicked: sheets.setFormat("mp4")
                }
            }
            Caption {
                text: "Picture size"
            }
            Choice {
                id: movieSize
                objectName: "movieSize"
                Accessible.name: "Exported picture size"
                Layout.fillWidth: true
                model: sheets.sizes.map(size => size.label)
            }
            Body {
                visible: Studio.captions.on && Dialogue.wordCount > 0
                text: "Captions will be part of the picture. Turn them off in Transcript to export without them."
            }
            Body {
                text: Studio.format + "  ·  H.264  ·  SDR Rec. 709\n" + (Studio.hasAudio ? (sheets.share
                                                                                            ? "Stereo AAC  ·  192 kb/s  ·  48 kHz" :
                                                                                              "Stereo PCM  ·  48 kHz") :
                                                                                           "No audio track")
            }
            RowLayout {
                visible: !!checkBox.summary
                Layout.fillWidth: true
                spacing: 8
                Glyph {
                    visible: !Studio.filmCheck.running
                    name: checkBox.findings.length ? "alert" : "check"
                    ink: checkBox.findings.length ? Theme.gold : Theme.teal
                    size: 16
                }
                LabelText {
                    objectName: "exportCheck"
                    Layout.fillWidth: true
                    text: checkBox.summary
                    font.pixelSize: 13
                    color: checkBox.findings.length ? Theme.gold : Studio.filmCheck.running ? Theme.secondary : Theme.teal
                }
                Tool {
                    objectName: "reviewFindings"
                    visible: checkBox.findings.length > 0
                    small: true
                    text: "Review…"
                    hint: "See each problem and where it is. You can export without fixing them."
                    onClicked: {
                        exportBox.close();
                        checkBox.open();
                    }
                }
            }
            Caption {
                text: "Destination"
            }
            PathBox {
                location: sheets.destination
                onChange: {
                    destinationPicker.currentFile = sheets.destination;
                    destinationPicker.open();
                }
            }
            Body {
                text: sheets.share ? "MP4 is easy to share. Existing files stay untouched." :
                                     "MOV keeps uncompressed audio when available."
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            spacing: 8
            Tool {
                objectName: "openHandoff"
                text: "Hand off…"
                hint: "Save a multitrack timeline, EDL, cue sheet, chapters, clip or media list, or review page."
                small: true
                onClicked: {
                    exportBox.close();
                    sheets.handOff();
                }
            }
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "cancelMovie"
                text: "Cancel"
                quiet: true
                onClicked: exportBox.close()
            }
            Tool {
                id: writeMovie
                objectName: "startExport"
                text: "Export movie"
                glyph: "export"
                primary: true
                onClicked: {
                    exportBox.close();
                    Studio.exportMovie(sheets.destination, sheets.sizes[movieSize.currentIndex]?.side ?? 0);
                }
            }
        }
    }
    function shareLast() {
        youtube.movie = Studio.lastExport.movie;
        youtube.open();
    }
    YouTubeSheet {
        id: youtube
        onConnectRequested: sheets.shell.production.connectAccounts()
    }
    Sheet {
        id: result
        onOpened: finishButton.forceActiveFocus(Qt.TabFocusReason)
        title: "Movie exported"
        ColumnLayout {
            width: parent.width
            spacing: 13
            Body {
                text: sheets.finishedCount + " frames verified  ·  Revision " + sheets.finishedRevision
            }
            Body {
                text: Studio.localPath(sheets.finishedMovie)
                color: Theme.text
                wrapMode: Text.WrapAnywhere
            }
            Tool {
                objectName: "publishYouTube"
                Layout.fillWidth: true
                text: "Publish to YouTube…"
                hint: "Review your export, sign in and choose visibility. Opening this sends nothing."
                onClicked: {
                    result.close();
                    youtube.movie = sheets.finishedMovie;
                    youtube.open();
                }
            }
            Footer {
                Tool {
                    id: finishButton
                    objectName: "doneExport"
                    text: "Done"
                    quiet: true
                    onClicked: result.close()
                }
                Tool {
                    objectName: "showExport"
                    text: "Show in folder"
                    glyph: "folder"
                    onClicked: Qt.openUrlExternally(Studio.movieFolder(sheets.finishedMovie))
                }
                Tool {
                    objectName: "playExport"
                    text: "Play movie"
                    glyph: "play"
                    primary: true
                    onClicked: Qt.openUrlExternally(sheets.finishedMovie)
                }
            }
        }
    }
    Sheet {
        id: failure
        title: Studio.errorJob ? "Generation already requested" : "Couldn’t finish that action"
        onClosed: if (Studio.error)
        Studio.clearError()
        ColumnLayout {
            width: parent.width
            spacing: 12
            Body {
                text: Studio.error
                Accessible.role: Accessible.AlertMessage
                Accessible.name: text
                wrapMode: Text.Wrap
            }
            Body {
                visible: Studio.canRecover
                text: "A saved backup is available. Open it as a separate project and leave this folder as it is."
            }
            Footer {
                Tool {
                    visible: !!Studio.errorJob
                    text: "Open job"
                    primary: true
                    onClicked: {
                        const id = Studio.errorJob;
                        failure.close();
                        sheets.shell.production.showJobs(id);
                    }
                }
                Tool {
                    objectName: "dismissError"
                    text: Studio.canRecover ? "Cancel" : "OK"
                    primary: !Studio.canRecover && !Studio.errorJob
                    onClicked: failure.close()
                }
                Tool {
                    objectName: "recoverProject"
                    text: "Restore a copy"
                    primary: true
                    visible: Studio.canRecover
                    onClicked: Studio.recoverBackup()
                }
            }
        }
    }
    Sheet {
        id: working
        visible: Studio.busy && Studio.job.length > 0
        closePolicy: Popup.NoAutoClose
        title: Studio.job
        ColumnLayout {
            width: parent.width
            spacing: 12
            Body {
                visible: Studio.job === "Astra is cutting your footage"
                text: Studio.progress < 28 ? "Checking frames and preparing the contact sheets…"
                      : Studio.progress < 72 ? "Selecting moments and planning the sequence…"
                      : Studio.progress < 95 ? "Reviewing the cuts for timing and continuity…" : "Building the editable timeline…"
            }
            ProgressBar {
                Layout.fillWidth: true
                from: 0
                to: 100
                value: Studio.progress
                indeterminate: Studio.progress === 0
                Accessible.name: Studio.job
            }
            Footer {
                visible: Studio.cancellable
                Tool {
                    text: "Cancel"
                    onClicked: Studio.cancel()
                }
            }
        }
    }
    Sheet {
        id: storageBox
        title: "Preview storage"
        ColumnLayout {
            width: parent.width
            spacing: 14
            Body {
                text: "Previews make scrubbing faster. You can remove unused previews without changing any original, take or exported movie."
            }
            Body {
                text: Studio.busy ? "Checking…" : (Studio.cacheBytes / 1048576).toFixed(1) + " MB used on this device"
                font.weight: Font.DemiBold
                color: Theme.text
            }
            RowLayout {
                Layout.fillWidth: true
                LabelText {
                    text: "Limit in GiB"
                    Layout.fillWidth: true
                }
                Choice {
                    id: diskLimit
                    objectName: "cacheLimit"
                    Accessible.name: "Preview storage limit in GB"
                    Layout.preferredWidth: 93
                    model: [1, 2, 4, 8, 16, 32]
                }
                Tool {
                    objectName: "saveCacheLimit"
                    text: "Apply limit"
                    enabled: !Studio.busy && diskLimit.currentValue !== Studio.cacheLimit
                    onClicked: Studio.setCacheLimit(diskLimit.currentValue)
                }
            }
            Body {
                text: "Open projects keep the previews they are using, even if that temporarily goes over the limit."
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            spacing: 8
            Tool {
                objectName: "clearUnused"
                text: "Clear unused previews"
                enabled: !Studio.busy && Studio.cacheBytes > 0
                onClicked: Studio.clearUnused()
            }
            Item {
                Layout.fillWidth: true
            }
            Tool {
                objectName: "closeStorage"
                primary: true
                text: "Done"
                onClicked: storageBox.close()
            }
        }
    }
    function requestDelete(ripple) {
        if (!Studio.canRemoveSelected || Studio.busy)
            return;
        if (!sheets.shell.prefs.confirmDelete) {
            Studio.removeSelected(ripple);
            return;
        }
        confirmDeleteBox.deleteRipple = ripple;
        confirmDeleteBox.deleteCount = Studio.selectedCount;
        confirmDeleteBox.open();
    }
    Sheet {
        id: confirmDeleteBox
        objectName: "confirmDeleteSheet"
        property bool deleteRipple: true
        property int deleteCount: 1
        title: deleteCount === 1 ? "Delete clip?" : "Delete " + deleteCount + " clips?"
        width: Math.min(410, parent.width - 36)
        onOpened: confirmDeleteYes.forceActiveFocus(Qt.TabFocusReason)
        function confirm() {
            if (!visible)
                return;
            const rip = deleteRipple;
            close();
            Studio.removeSelected(rip);
        }
        Shortcut {
            context: Qt.ApplicationShortcut
            sequences: ["Return", "Enter"]
            enabled: confirmDeleteBox.visible
            onActivated: confirmDeleteBox.confirm()
        }
        ColumnLayout {
            width: parent.width
            spacing: 12
            Body {
                text: (confirmDeleteBox.deleteRipple
                       ? "Later clips will shift left to close the gap."
                       : "An empty gap will be left in its place.")
                      + " Press Return to confirm, or undo anytime with " + Theme.keys("⌘Z") + "."
            }
            Tick {
                objectName: "confirmDeletePref"
                text: "Ask before deleting clips"
                checked: sheets.shell.prefs.confirmDelete
                onToggled: sheets.shell.prefs.confirmDelete = checked
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Tool {
                objectName: "confirmDeleteNo"
                text: "Cancel"
                quiet: true
                onClicked: confirmDeleteBox.close()
            }
            Item { Layout.fillWidth: true }
            Tool {
                id: confirmDeleteYes
                objectName: "confirmDeleteYes"
                text: confirmDeleteBox.deleteCount === 1 ? "Delete" : "Delete " + confirmDeleteBox.deleteCount + " clips"
                primary: true
                onClicked: confirmDeleteBox.confirm()
            }
        }
    }
    Sheet {
        id: shortcutsBox
        title: "Keyboard shortcuts"
        ColumnLayout {
            width: parent.width
            spacing: sheets.height < 760 ? 3 : 6
            Repeater {
                model: [
                    ["Playback & Shuttle"],
                    ["Play / pause", "Space  /  K"],
                    ["Shuttle reverse / forward (1× · 2× · 4×)", "J  /  L"],
                    ["Previous / next frame", "←  /  →"],
                    ["Move by one second", "⇧←  /  ⇧→"],
                    ["Previous / next cut", "↑  /  ↓"],
                    ["First / last frame", "Home  /  End"],
                    ["Mute / unmute preview", "U"],
                    ["Hold or release reference frame", "H"],
                    ["Show held / current frame", "X"],
                    ["Zoom monitor in / reset", "Z"],
                    ["Tools & Selection"],
                    ["Select tool", "A  /  V"],
                    ["Blade / razor tool", "B  /  C"],
                    ["Select all clips / deselect", "⌘A  /  ⇧⌘A"],
                    ["Multi-select / range select", "⌘-click  /  ⇧-click"],
                    ["Split at playhead", "S  /  ⌘B"],
                    ["Audio & keyframes inspector", "G"],
                    ["Editing & Nudge"],
                    ["Delete / ripple delete", "Delete  /  ⌘⌫  /  ⇧⌫"],
                    ["Trim clip dialog", "T"],
                    ["Slip, slide or roll", "⇧T"],
                    ["Cut to the beat", "⇧B"],
                    ["Fix or change a shot", "P"],
                    ["Trim start / end to playhead", "Q  /  W"],
                    ["Nudge clip ±1 / ±10 frames", ",  /  .   (⇧ for 10f)"],
                    ["Move clip track up / down", "⌥↑  /  ⌥↓"],
                    ["A/V dissolve / audio crossfade", "⌘T  /  ⇧⌘T"],
                    ["Link / unlink audio & video", "⌘L  /  ⌥⌘L"],
                    ["Toggle snapping / ripple edit", "N  /  R"],
                    ["Taller / shorter / fitted tracks", "⌥+  /  ⌥−  /  ⌥0"],
                    ["Copy / cut / paste / duplicate", "⌘C  /  ⌘X  /  ⌘V  /  ⌘D"],
                    ["Undo / redo", "⌘Z  /  ⇧⌘Z"],
                    ["Markers & Ranges"],
                    ["Name or move a marker", "⌥⌘M"],
                    ["Add or remove marker", "M"],
                    ["Next / previous marker", "⇧M  /  ⌥M"],
                    ["Mark In / Out / clear range", "I  /  O  /  ⌥X"],
                    ["View & Rooms"],
                    ["Zoom in / out", "+  /  −   (⌘+  /  ⌘−)"],
                    ["Zoom to fit", "⇧Z  /  \\  /  ⌘0"],
                    ["Focus viewer", "F"],
                    ["Rooms (Story … Sound)", "⌘1  –  ⌘6"],
                    ["Mixer / bring panels back", "⇧⌘M  /  ⇧⌘0"],
                    ["Project & Help"],
                    ["Find a tool", "⌘K"],
                    ["Ask Aureon", "⌘J"],
                    ["Import video / sound", "⌘I"],
                    ["Save recovery copy / export", "⌘S  /  ⌘E"],
                    ["New / open project", "⌘N  /  ⌘O"],
                    ["Interactive tours / connections", "⇧⌘G  /  ⌘,"],
                    ["Keyboard shortcuts", "⌘/"],
                    ["Return to projects", "⇧⌘W"]
                ]
                RowLayout {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool heading: modelData.length === 1
                    Layout.fillWidth: true
                    Layout.topMargin: heading && index > 0 ? 6 : 0
                    LabelText {
                        text: row.modelData[0]
                        color: row.heading ? Theme.teal : Theme.secondary
                        font.weight: row.heading ? Font.DemiBold : Font.Normal
                        Layout.fillWidth: true
                    }
                    LabelText {
                        visible: !row.heading
                        text: row.heading ? "" : Theme.keys(row.modelData[1])
                        font.weight: Font.DemiBold
                    }
                }
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Item { Layout.fillWidth: true }
            Tool {
                text: "Done"
                objectName: "closeShortcuts"
                onClicked: shortcutsBox.close()
            }
        }
    }
    Sheet {
        id: aboutBox
        objectName: "aboutDialog"
        title: "Aureon.video beta"
        ColumnLayout {
            width: parent.width
            spacing: 12
            Body {
                objectName: "installedVersion"
                text: "Desktop editor  ·  Version " + Updates.currentVersion
            }
            Body {
                text: "Plan shots, compare takes, edit picture and sound, then export. Connections are optional. Only send files you approve."
            }
            Body {
                text: "© 2026 Matthew Lopez. Aureon.video is MIT licensed. Includes Qt under LGPLv3 and separate FFmpeg tools with x264 under GPLv2 or later."
            }
            Footer {
                Tool {
                    text: "Done"
                    objectName: "closeAbout"
                    onClicked: aboutBox.close()
                }
            }
        }
    }
}
