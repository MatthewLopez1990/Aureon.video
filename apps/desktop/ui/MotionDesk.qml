pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

Sheet {
    id: desk
    required property var shell
    objectName: "motionStudio"
    title: "Motion Studio"
    width: Math.min(1100, parent.width - 28)
    property var beats: []
    property var pictures: []
    property int beatIndex: 0
    property int seed: 1
    property int cursor: 0
    property double started: 0
    property int paintedFrame: -1
    property bool firstPicture: false
    property int initial: 0
    property var source: null
    property string problem: ""
    property string previewIssue: ""
    property string alternative: ""
    property string drafted: ""
    property bool needsDraft: false
    property var review: ({})
    closePolicy: Studio.busy ? Popup.NoAutoClose : Popup.CloseOnEscape
    property int seconds: 6
    property bool submitted: false
    property string baseline: ""
    property string advisory: ""
    property var history: []
    readonly property bool dirty: visible && baseline !== JSON.stringify(design())
    readonly property int frames: seconds * 24
    readonly property var beat: beats[beatIndex] || ({})
    readonly property string json: JSON.stringify({beats: beats})
    readonly property string previewJson: handover.visible && cleanFrames.checked ?
            JSON.stringify({beats: beats.map(beat => Object.assign({}, beat, {headline: "", detail: ""}))}) : json
    readonly property var parsed: visible ? Film.readMotionPlan(json, seconds) : ({})
    readonly property var times: parsed.boundaries || [0, frames]
    readonly property string beatSeconds: (((times[beatIndex+1] ?? frames) - (times[beatIndex] ?? 0))/24).toFixed(2)
    readonly property bool same: !!source && !source.outdated && source.prompt === prompt.text.trim() &&
                                 source.name === nameField.text.trim() && source.seconds === seconds
    readonly property bool valid: visible && !Studio.busy && !Studio.readOnly && !!nameField.text.trim() &&
                                  !!prompt.text.trim() && prompt.text.length <= 3500 && duration.acceptableInput &&
                                  !needsDraft && !problem && !previewIssue && !parsed.issue && beats.length > 0
    readonly property bool small: parent.height < 745
    // Where each beat sits along a strip of this width. Every beat keeps room for its number.
    function spans(width) {
        const count = beats.length;
        const timed = times.length === count + 1;
        const least = Math.min(26, width / Math.max(1, count));
        const lengths = beats.map((beat, i) => timed ? (times[i + 1] - times[i]) / frames : 1 / count);
        const exact = lengths.every(share => share * width >= least);
        let x = 0;
        return lengths.map(share => {
            const size = exact ? share * width : least + share * (width - least * count);
            const span = {x: x, width: size};
            x += size;
            return span;
        });
    }
    function beatPicture(beat) {
        return beat.picture > 0 ? pictures[beat.picture - 1]?.image || "" : beat.scene ? "qrc:/motion/" + beat.scene + ".webp" : "";
    }
    // One numbered beat, shown by its scene or its approved picture.
    component BeatTile: AbstractButton {
        id: tile
        required property int index
        readonly property var entry: desk.beats[index] || ({})
        readonly property bool active: index === desk.beatIndex
        property string note: ""
        focusPolicy: Qt.TabFocus
        hoverEnabled: true
        Accessible.name: "Beat " + (index + 1) + " · " + (entry.scene || "")
        Accessible.checkable: true
        Accessible.checked: active
        Hint { text: tile.Accessible.name + (tile.note ? " · " + tile.note : "") }
        onClicked: desk.selectBeat(index)
        background: Rectangle {
            radius: 5
            color: tile.visualFocus ? Theme.focus : tile.active ? Theme.gold : tile.hovered ? Theme.secondary : Theme.panelBorder
        }
        contentItem: Item {
            Image {
                anchors.fill: parent
                anchors.margins: 2
                source: desk.beatPicture(tile.entry)
                sourceSize.width: 320
                fillMode: Image.PreserveAspectCrop
                clip: true
                opacity: tile.active || tile.hovered ? 1 : .62
            }
            Rectangle {
                anchors.fill: parent
                anchors.margins: 2
                gradient: Gradient {
                    GradientStop { position: .2; color: "#0007080b" }
                    GradientStop { position: 1; color: "#f007080b" }
                }
            }
            Rectangle {
                x: 2
                y: 2
                width: parent.width - 4
                height: 2
                color: tile.entry.accent || "transparent"
            }
            RowLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: tile.width < 40 ? 4 : 8
                anchors.rightMargin: anchors.leftMargin
                anchors.bottomMargin: 5
                spacing: 6
                LabelText {
                    text: tile.width < 40 ? String(tile.index + 1) : String(tile.index + 1).padStart(2, "0")
                    color: tile.active ? Theme.gold : Theme.text
                    font.family: Theme.mono
                    font.weight: Font.Bold
                }
                LabelText {
                    visible: tile.width > 74
                    text: tile.entry.scene || ""
                    font.capitalization: Font.Capitalize
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                LabelText {
                    visible: tile.width > 122 && !!tile.note
                    text: tile.note
                    color: Theme.secondary
                    font.family: Theme.mono
                    font.pixelSize: 11
                }
            }
        }
    }
    readonly property var methods: [{id:"quick", name:"Local sketch"}].concat(
        Film.writers.filter(w => w.id === "claude" || w.id === "chatgpt").map(w =>
            ({id:w.id, name:w.id === "claude" ? "Claude Code" : "Codex"})))
    readonly property bool writing: writer.currentIndex > 0
    readonly property bool modalOpen: visible || consent.visible || handover.visible || code.visible
    function show(card, take) {
        if (!Studio.editing || Studio.readOnly || Studio.busy) return;
        Studio.player.pause();
        shell.raise();
        shell.requestActivate();
        source = card;
        const existing = take?.route === "local.canvas" && take.shot === card?.id;
        const text = card?.prompt || "Sunrise over the mountains → open ocean → neon city";
        const result = Film.motionPlan(text, existing ? take.id : "");
        submitted = false;
        history = Film.motionHistory();
        if (result.issue) {
            // A shot may use more pictures or separate directions than a local take allows.
            // Leave its original words available to edit, and keep Drafts accessible.
            const blank = Film.recoverMotion("new:motion");
            if (blank.issue) return shell.tell(blank.issue);
            source = null;
            restore(blank, null, true);
            prompt.text = text;
            nameField.text = card?.name || blank.name;
            duration.text = String(card?.seconds || blank.seconds);
            problem = result.issue;
            needsDraft = true;
            baseline = JSON.stringify(design());
        } else {
            restore(result, card, existing);
        }
        open();
    }
    function restore(result, card, existing) {
        loop.stop();
        writer.currentIndex = 0;
        prompt.text = result.brief;
        needsDraft = false;
        drafted = result.brief;
        nameField.text = result.name || card?.name || "First light";
        duration.text = String(existing ? result.seconds : card?.seconds || 6);
        seed = result.seed;
        pictures = result.pictures;
        problem = "";
        previewIssue = "";
        beats = result.beats;
        alternative = "";
        beatIndex = 0;
        cursor = 0;
        firstPicture = false;
        advisory = result.notice || "";
        baseline = JSON.stringify(design());
        if (visible) {
            selectBeat(0);
            invalidate();
        }
    }
    function recover(id) {
        loop.stop();
        if (dirty && !needsDraft) {
            Film.saveMotionDraft(design(), id);
            return;
        }
        resume(Film.recoverMotion(id));
    }
    function resume(prior) {
        if (prior.issue) { problem = prior.issue; return; }
        source = null;
        restore(prior, null, true);
    }
    function redraw() {
        if (!visible || needsDraft || !beats.length || parsed.issue) return;
        paintedFrame = -1;
        Film.requestMotionFrame(previewJson, cursor, seconds, seed);
    }
    onOpened: {
        selectBeat(0);
        redraw();
    }
    function invalidate() {
        if (!visible) return;
        paintedFrame = -1;
        Qt.callLater(desk.redraw);
    }
    onPreviewJsonChanged: invalidate()
    onSeedChanged: invalidate()
    onCursorChanged: if (visible) Qt.callLater(desk.redraw)
    onAboutToHide: {
        loop.stop();
        if (!submitted && !needsDraft && baseline && baseline !== JSON.stringify(design()) && beats.length && !parsed.issue)
            Film.saveMotionDraft(design());
    }
    onClosed: {
        loop.stop();
        consent.close();
        handover.close();
        code.close();
        Film.closeMotion();
        beats = [];
        pictures = [];
        review = ({});
    }
    onFramesChanged: if (visible) {
        loop.stop();
        invalidate();
        Qt.callLater(() => { if (desk.visible) desk.selectBeat(desk.beatIndex); });
    }
    function design() {
        return {brief: prompt.text.trim(), name: nameField.text.trim(), seconds: seconds, seed: seed,
                json: json, shot: same ? source.id : "", version: same ? source.number : 0};
    }
    function selectBeat(index) {
        loop.stop();
        beatIndex = index;
        const start = times[index] ?? 0;
        const end = times[index+1] ?? frames;
        cursor = Math.min(frames - 1, Math.floor((start + end)/2));
    }
    function seek(frame) {
        cursor = Math.max(0, Math.min(frames - 1, Math.round(frame)));
        let i = 0;
        while (i+1 < beats.length && cursor >= times[i + 1])
            ++i;
        beatIndex = i;
    }
    function replace(next, index = 0) {
        alternative = json;
        beats = next;
        selectBeat(index);
    }
    function patch(key, value) {
        const item = {};
        item[key] = value;
        change(item);
    }
    function change(item) {
        loop.stop();
        const copy = beats.slice();
        copy[beatIndex] = Object.assign({}, beat, item);
        beats = copy;
        if (item.weight) selectBeat(beatIndex);
        if ((item.join || item.curve) && times.length > beatIndex+1) {
            const begin = times[beatIndex], count = times[beatIndex+1] - begin;
            const offset = item.join ? Math.floor(Math.min(10, count/4)/2) : Math.floor(count/4);
            seek(begin + offset);
        }
    }
    function addBeat(duplicate) {
        if (beats.length >= 6) return;
        const copy = beats.slice();
        const scene = ["ridge", "ocean", "city", "orbit", "aurora", "ribbon"][copy.length];
        const item = duplicate ? {} : {scene: scene, headline: "", detail: "", picture: 0};
        copy.splice(beatIndex+1, 0, Object.assign({}, beat, item));
        replace(copy, beatIndex + 1);
    }
    function removeBeat() {
        if (beats.length <= 1) return;
        const copy = beats.slice();
        copy.splice(beatIndex, 1);
        replace(copy, Math.min(beatIndex, copy.length-1));
    }
    function swapBeat(direction) {
        const copy = beats.slice();
        copy.splice(beatIndex+direction, 0, copy.splice(beatIndex, 1)[0]);
        replace(copy, beatIndex+direction);
    }
    function refreshPictures() {
        const result = Film.updateMotionPictures(prompt.text, json);
        problem = result.issue || "";
        if (problem) return false;
        if (JSON.stringify(pictures) !== JSON.stringify(result.pictures)) {
            pictures = result.pictures;
            beats = result.beats;
            alternative = "";
            advisory = result.notice || "Pictures refreshed. Choose a picture for each beat.";
        }
        invalidate();
        return true;
    }
    function draft() {
        loop.stop();
        if (!writing) {
            const result = Film.motionPlan(prompt.text);
            problem = result.issue || "";
            if (problem) return;
            const samePictures = JSON.stringify(pictures) === JSON.stringify(result.pictures);
            pictures = result.pictures;
            drafted = prompt.text.trim();
            needsDraft = false;
            advisory = "";
            replace(result.beats);
            invalidate();
            if (!samePictures) alternative = "";
            return;
        }
        if (!refreshPictures()) return;
        review = Film.motionWriterReview(writer.currentValue, prompt.text.trim(), seconds, refine.checked ? json : "");
        problem = review.issue || "";
        if (!problem) consent.open();
    }
    function previewVideo() {
        loop.stop();
        handover.chosen = cursor;
        everyBeat.checked = false;
        cleanFrames.checked = false;
        shotDuration.text = String(seconds);
        direction.text = "Continue the movement from this frame. Keep the composition, colors and lighting consistent.";
        if (paintedFrame !== cursor) redraw();
        handover.open();
    }
    Connections {
        target: Film
        enabled: desk.visible
        function onMotionPreviewReady(frame, image) {
            if (!loop.running && frame !== desk.cursor) return;
            desk.previewIssue = "";
            preview.frame = image;
            desk.firstPicture = true;
            desk.paintedFrame = frame;
        }
        function onMotionPreviewFailed(message) {
            loop.stop();
            desk.firstPicture = false;
            desk.paintedFrame = -1;
            desk.previewIssue = message + (desk.pictures.length ? " Reconnect the image and refresh Pictures, or remove its @mention." : "");
        }
        function onMotionProposed(beats) {
            desk.drafted = prompt.text.trim();
            desk.needsDraft = false;
            desk.advisory = "";
            desk.replace(beats);
            desk.invalidate();
        }
        function onMotionRestored(design) { desk.resume(design); }
        function onMotionHistoryChanged() {
            desk.history = Film.motionHistory();
            desk.baseline = JSON.stringify(desk.design());
        }
        function onMotionSaved() { desk.submitted = true; desk.close(); }
    }
    Timer {
        id: loop
        interval: 66
        repeat: true
        running: false
        onTriggered: desk.seek((desk.initial + Math.floor((Date.now() - desk.started)*.024)) % desk.frames)
    }
    RowLayout {
        width: parent.width
        spacing: desk.small ? 14 : 22
        enabled: !Studio.busy
        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 495
            Layout.alignment: Qt.AlignTop
            spacing: desk.small ? 7 : 10
            RowLayout {
                Layout.fillWidth: true
                Field {
                    id: nameField
                    objectName: "motionName"
                    placeholderText: "Shot name"
                    Accessible.name: "Motion shot name"
                    maximumLength: 100
                    implicitHeight: 34
                    Layout.fillWidth: true
                    Layout.minimumWidth: 70
                }
                Field {
                    id: duration
                    objectName: "motionSeconds"
                    Accessible.name: "Shot duration in seconds"
                    numeric: true
                    validator: IntValidator { bottom: 1; top: 30; locale: "C" }
                    maximumLength: 2
                    onTextChanged: if (acceptableInput) desk.seconds = Number(text)
                    Layout.preferredWidth: 50
                    horizontalAlignment: TextInput.AlignHCenter
                    implicitHeight: 34
                }
                LabelText { text: "sec"; color: Theme.secondary }
                LabelText { text: Film.aspectRatio; color: Theme.secondary; font.family: Theme.mono; Layout.leftMargin: 6 }
            }
            Rectangle {
                Layout.fillWidth: true
                // The picture takes whatever height the controls below leave free.
                Layout.preferredHeight: Math.max(150, Math.min(width * .5625, (desk.parent?.height ?? 0) - (desk.small ? 452 : 530)))
                color: "#050608"
                radius: 8
                Picture {
                    id: preview
                    objectName: "motionPreview"
                    anchors.fill: parent
                    radius: 8
                    visible: desk.visible && desk.firstPicture && !desk.parsed.issue
                    Accessible.name: "Motion preview at frame " + desk.cursor
                }
                ActivityRing {
                    visible: desk.visible && !desk.needsDraft && !desk.firstPicture && !desk.parsed.issue && !desk.previewIssue
                    anchors.centerIn: parent
                }
                LabelText {
                    visible: desk.needsDraft
                    anchors.centerIn: parent
                    width: parent.width - 36
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignHCenter
                    color: Theme.secondary
                    text: "Adjust the direction and choose Draft, or open a saved design from Drafts."
                }
            }
            Item {
                id: strip
                readonly property var spans: desk.spans(width)
                readonly property var span: spans[desk.beatIndex] || ({x: 0, width: 0})
                Layout.fillWidth: true
                implicitHeight: ruler.height + (desk.small ? 44 : 58)
                Slider {
                    id: ruler
                    objectName: "motionScrub"
                    padding: 0
                    implicitHeight: 20
                    from: 0
                    to: desk.frames // The end of the last beat. Seeking stops on the last frame.
                    value: desk.cursor
                    stepSize: 1
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: -6
                    anchors.rightMargin: -6
                    Accessible.name: "Motion preview frame"
                    onMoved: { loop.stop(); desk.seek(value); }
                    background: Item {
                        Rectangle {
                            x: 6
                            y: (parent.height - height) / 2
                            width: parent.width - 12
                            height: 2
                            radius: 1
                            color: Theme.line
                        }
                    }
                    handle: Rectangle {
                        x: ruler.visualPosition * (ruler.width - width)
                        y: 2
                        width: 12
                        height: 16
                        radius: 4
                        color: ruler.pressed || ruler.hovered ? "#ffffff" : Theme.text
                        border.width: ruler.visualFocus ? 3 : 0
                        border.color: Theme.gold
                    }
                }
                Item {
                    id: track
                    anchors.fill: parent
                    anchors.topMargin: ruler.height
                    Repeater {
                        model: desk.beats.length
                        BeatTile {
                            objectName: "motionBeat" + (index + 1)
                            x: strip.spans[index]?.x ?? 0
                            width: Math.max(1, (strip.spans[index]?.width ?? 0) - (index + 1 < desk.beats.length ? 2 : 0))
                            height: parent?.height ?? 0
                            note: (((desk.times[index + 1] ?? desk.frames) - (desk.times[index] ?? 0)) / 24).toFixed(2) + " s"
                        }
                    }
                }
                Rectangle {
                    readonly property int begin: desk.times[desk.beatIndex] ?? 0
                    readonly property int end: desk.times[desk.beatIndex + 1] ?? desk.frames
                    visible: strip.span.width > 0
                    x: strip.span.x + strip.span.width * (desk.cursor - begin) / Math.max(1, end - begin) - 1
                    y: ruler.height
                    height: track.height
                    width: 2
                    color: Theme.text
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 3
                Tool {
                    objectName: "motionPlay"
                    enabled: !desk.needsDraft
                    glyph: loop.running ? "pause" : "play"
                    implicitHeight: 34
                    rounding: 17
                    hint: loop.running ? "Pause" : "Play the looping draft"
                    onClicked: {
                        desk.initial = desk.cursor;
                        desk.started = Date.now();
                        loop.running = !loop.running;
                    }
                }
                Tool {
                    small: true
                    quiet: true
                    glyph: "back"
                    hint: "Previous frame"
                    onClicked: { loop.stop(); desk.seek(desk.cursor - 1); }
                }
                Tool {
                    small: true
                    quiet: true
                    glyph: "forward"
                    hint: "Next frame"
                    onClicked: { loop.stop(); desk.seek(desk.cursor + 1); }
                }
                LabelText {
                    text: (desk.cursor/24).toFixed(2)
                    Layout.leftMargin: 7
                    font.family: Theme.mono
                    font.pixelSize: 17
                }
                LabelText {
                    text: "/ " + desk.seconds + " s"
                    Layout.leftMargin: 3
                    Layout.fillWidth: true
                    font.family: Theme.mono
                    font.pixelSize: 12
                    color: Theme.secondary
                }
                Tool {
                    small: true
                    glyph: "plus"
                    iconSize: 14
                    text: "Add beat"
                    hint: "Add a beat"
                    visible: desk.beats.length < 6
                    onClicked: desk.addBeat(false)
                }
            }
            TextBox {
                id: prompt
                objectName: "motionBrief"
                name: "Motion direction"
                placeholder: "Describe a scene, then another. Put titles in quotes."
                Layout.fillWidth: true
                Layout.preferredHeight: desk.small ? 62 : 80
                onEdited: {
                    desk.problem = "";
                    desk.advisory = "";
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Choice {
                    id: writer
                    objectName: "motionWriter"
                    Layout.fillWidth: true
                    implicitHeight: 32
                    Layout.preferredWidth: 116
                    model: desk.methods
                    textRole: "name"
                    valueRole: "id"
                    Accessible.name: "Motion designer"
                }
                Tool {
                    objectName: "motionRefreshPictures"
                    small: true
                    visible: prompt.text.includes("@") || desk.pictures.length > 0
                    text: desk.writing ? "" : "Pictures"
                    glyph: "clockwise"
                    hint: "Refresh approved pictures without replacing your beats."
                    onClicked: desk.refreshPictures()
                }
                Tick {
                    id: refine
                    visible: desk.writing
                    text: "Refine"
                    Hint { text: "Include the current design so this writer can revise it." }
                }
                Tool {
                    objectName: "motionDraft"
                    text: desk.writing ? "Review…" : "Draft"
                    glyph: "spark"
                    tint: desk.writing ? Theme.violet : Theme.text
                    small: true
                    enabled: !!prompt.text.trim() && duration.acceptableInput
                    hint: desk.writing ? "Review the exact text before sending." : "Sketch motion locally from scene words, quoted titles and @pictures."
                    onClicked: desk.draft()
                }
            }
            SetupNote {
                font.pixelSize: 12
                color: desk.problem || desk.previewIssue || desk.parsed.issue || !duration.acceptableInput ? Theme.caution : Theme.secondary
                text: desk.problem || desk.previewIssue || desk.parsed.issue || desk.advisory || (!duration.acceptableInput ? "Choose 1–30 seconds."
                      : desk.drafted !== prompt.text.trim() ? "Draft again to use this direction. Rendering keeps the beats above."
                      : desk.writing ? "The writer suggests editable beats. Only the text you review is sent."
                      : "Use “then” between scenes, quotes for titles and @name for approved pictures. Connect Codex or Claude Code for AI direction.")
            }
        }
        Rectangle {
            Layout.fillHeight: true
            implicitWidth: 1
            color: Theme.line
        }
        MotionControls {
            enabled: !desk.needsDraft
            studioPanel: desk
            Layout.preferredWidth: 365
            Layout.minimumWidth: 284
        }
    }
    sheetFooter: RowLayout {
        width: parent.width
        spacing: 7
        Tool {
            id: drafts
            objectName: "motionDrafts"
            text: "Drafts"
            glyph: "down"
            small: true
            hint: "Save the design or reopen a draft or previous render."
            enabled: !Studio.busy
            onClicked: {
                desk.history = Film.motionHistory();
                draftMenu.popup(drafts, 0, 0);
            }
            Menu {
                id: draftMenu
                width: Math.min(370, desk.width - 36)
                margins: 12
                MenuItem {
                    objectName: "saveMotionDraft"
                    text: "Save this draft"
                    enabled: !desk.needsDraft && !desk.parsed.issue && !Studio.busy && prompt.text.length <= 3500
                    onTriggered: Film.saveMotionDraft(desk.design())
                }
                MenuItem {
                    objectName: "newMotionDesign"
                    text: "Start a new design"
                    onTriggered: desk.recover("new:motion")
                }
                MenuItem {
                    objectName: "firstLightExample"
                    text: "Open example · First Light · 12 s"
                    onTriggered: desk.recover("example:first-light")
                }
                MenuItem {
                    objectName: "nightShiftExample"
                    text: "Open example · Night Shift · 8 s"
                    onTriggered: desk.recover("example:night-shift")
                }
                MenuSeparator {}
                Instantiator {
                    model: desk.history
                    delegate: MenuItem {
                        required property var modelData
                        required property int index
                        objectName: "resumeMotion" + index
                        text: modelData.status + " · " + modelData.seconds + " s · " + modelData.name
                        onTriggered: desk.recover(modelData.id)
                    }
                    onObjectAdded: (index, object) => draftMenu.insertItem(index + 5, object)
                    onObjectRemoved: (index, object) => draftMenu.removeItem(object)
                }
            }
        }
        Tool {
            text: "Recipe…"
            hint: "Copy, paste or inspect the editable JSON design."
            quiet: true
            onClicked: {
                loop.stop();
                recipeText.text = JSON.stringify({beats: desk.beats}, null, 2);
                code.open();
            }
        }
        Tool {
            text: "Swap draft"
            small: true
            visible: !!desk.alternative
            hint: "Compare with the previous beat list. Click again to switch back."
            onClicked: {
                const prior = Film.readMotionPlan(desk.alternative, desk.seconds);
                if (!prior.issue) desk.replace(prior.beats);
                else desk.problem = prior.issue;
            }
        }
        LabelText {
            text: width > 180 ? "Local render  ·  Silent  ·  24 fps" : ""
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            Layout.preferredWidth: 170
            color: Theme.muted
            font.pixelSize: 12
            horizontalAlignment: Text.AlignHCenter
        }
        Tool {
            objectName: "motionToVideo"
            glyph: "video"
            tint: Theme.ice
            text: desk.beats.length > 1 ? "Use frames…" : "Use frame…"
            enabled: desk.valid
            hint: "Save this frame or one per beat for an image-to-video model. No upload or purchase."
            onClicked: desk.previewVideo()
        }
        Tool {
            objectName: "motionRender"
            primary: true
            glyph: "film"
            text: desk.same ? "Render take" : "Render new shot"
            enabled: desk.valid
            hint: "Make a silent H.264 video locally. Your timeline stays unchanged."
            onClicked: { loop.stop(); Film.renderMotion(desk.design()); }
        }
    }
    Sheet {
        id: consent
        parent: desk.parent
        title: "Review writer request"
        width: Math.min(600, parent.width - 36)
        ColumnLayout {
            width: parent.width
            spacing: 10
            SetupNote { text: "Send these words to " + (desk.review.account || "your writer") + " to design a scene. No pictures, files or timeline frames are attached. Subscription limits apply." }
            TextBox {
                objectName: "motionWriterMaterial"
                readOnly: true
                name: "Text for writer"
                Layout.fillWidth: true
                Layout.preferredHeight: 200
                text: desk.review.material || ""
            }
            SetupNote { text: "The reply can change the draft. You choose whether to render it." }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Tool { text: "Cancel"; quiet: true; onClicked: consent.close() }
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "motionSend"
                text: "Send for design"
                primary: true
                enabled: Film.online && !Studio.busy && desk.visible
                onClicked: { consent.close(); Film.approveMotionWriter(desk.review.token); }
            }
        }
    }
    Sheet {
        id: handover
        parent: desk.parent
        property int chosen: 0
        title: everyBeat.checked ? "Prepare a shot for each beat" : "Start a video from this frame"
        width: Math.min(620, parent.width - 36)
        onAboutToHide: if (desk.visible) desk.seek(chosen)
        ColumnLayout {
            width: parent.width
            spacing: desk.small ? 6 : 10
            RowLayout {
                Layout.fillWidth: true
                Tick {
                    id: everyBeat
                    objectName: "motionUseAll"
                    enabled: desk.beats.length > 1
                    text: "One shot per beat"
                    onClicked: {
                        if (checked) desk.selectBeat(desk.beatIndex);
                        else desk.seek(handover.chosen);
                        shotDuration.text = String(checked ? 5 : desk.seconds);
                    }
                }
                Tick {
                    id: cleanFrames
                    objectName: "motionCleanFrames"
                    text: "Leave out titles"
                    Hint { text: "Keep the type in this design and omit it from the images a video model will see." }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: desk.small ? 130 : 214
                color: "#050608"
                radius: 7
                Picture {
                    anchors.fill: parent
                    frame: preview.frame
                    visible: desk.paintedFrame === desk.cursor
                    radius: 7
                    Accessible.name: "Chosen frame"
                }
                ActivityRing {
                    anchors.centerIn: parent
                    visible: desk.paintedFrame !== desk.cursor && !desk.previewIssue
                }
            }
            RowLayout {
                visible: everyBeat.checked
                Layout.fillWidth: true
                spacing: 5
                Repeater {
                    model: desk.beats.length
                    BeatTile {
                        objectName: "motionStartBeat" + (index + 1)
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        implicitHeight: 48
                    }
                }
            }
            SetupNote {
                text: desk.previewIssue || (everyBeat.checked ?
                      "Each beat’s midpoint becomes an approved picture and a new shot. Check each frame above and give the shots a shared direction below." :
                      "Frame " + desk.cursor + " at " + (desk.cursor / 24).toFixed(2) + " s will become an approved reference in Assets and a new shot.")
            }
            TextBox {
                id: direction
                objectName: "motionContinuation"
                name: "Video direction"
                Layout.fillWidth: true
                Layout.preferredHeight: desk.small ? 66 : 80
            }
            RowLayout {
                Layout.fillWidth: true
                LabelText { text: everyBeat.checked ? "Seconds per shot" : "Shot length (s)" }
                Field {
                    id: shotDuration
                    objectName: "motionShotSeconds"
                    Accessible.name: "Seconds per shot"
                    numeric: true
                    maximumLength: 2
                    implicitHeight: 32
                    Layout.preferredWidth: 54
                    horizontalAlignment: TextInput.AlignHCenter
                    validator: IntValidator { bottom: 1; top: 30; locale: "C" }
                }
                LabelText {
                    Layout.fillWidth: true
                    color: Theme.secondary
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignRight
                    text: !shotDuration.acceptableInput ? "Choose 1–30 seconds." :
                          everyBeat.checked ? (desk.beats.length * Number(shotDuration.text)) + " s total" : ""
                }
            }
            SetupNote { text: "Nothing is sent. In Shots, review each direction, choose a model that accepts a start image and check the price before generating." }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Tool { text: "Cancel"; quiet: true; onClicked: handover.close() }
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "motionSaveFrame"
                text: everyBeat.checked ? "Create " + desk.beats.length + " shots" : "Create shot with frame"
                primary: true
                enabled: desk.valid && shotDuration.acceptableInput && desk.paintedFrame === desk.cursor &&
                         !!direction.text.trim() && direction.text.length <= 3400
                onClicked: {
                    const options = {frame: desk.cursor, everyBeat: everyBeat.checked,
                                     seconds: Number(shotDuration.text), omitTitles: cleanFrames.checked,
                                     direction: direction.text.trim()};
                    handover.close();
                    Film.motionStartFrames(desk.design(), options);
                }
            }
        }
    }
    Sheet {
        id: code
        parent: desk.parent
        title: "Motion recipe"
        width: Math.min(655, parent.width - 36)
        readonly property var parsed: visible ? Film.readMotionPlan(recipeText.text, desk.seconds) : ({})
        ColumnLayout {
            width: parent.width
            spacing: 9
            SetupNote { text: "Copy these instructions into another draft, or paste a design. Each numbered picture uses an approved @reference in your current direction." }
            TextBox {
                id: recipeText
                objectName: "motionJson"
                name: "Motion recipe JSON"
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(330, desk.parent.height*.38)
                input.font.family: Theme.mono
                textSize: 12
            }
            SetupNote {
                color: code.parsed.issue ? Theme.caution : Theme.teal
                text: code.parsed.issue || (code.parsed.beats || []).length + " beats  ·  Data only, no scripts."
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Tool {
                text: "Copy"
                glyph: "copy"
                onClicked: {
                    recipeText.input.selectAll();
                    recipeText.input.copy();
                }
            }
            Item { Layout.fillWidth: true }
            Tool { text: "Cancel"; quiet: true; onClicked: code.close() }
            Tool {
                objectName: "applyMotionJson"
                text: "Apply recipe"
                enabled: !code.parsed.issue && !!code.parsed.beats
                primary: true
                onClicked: {
                    desk.needsDraft = false;
                    desk.problem = "";
                    desk.replace(code.parsed.beats);
                    desk.invalidate();
                    code.close();
                }
            }
        }
    }
}
