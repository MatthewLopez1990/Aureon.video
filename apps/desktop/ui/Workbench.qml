pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs as File

Sheet {
    id: desk
    required property var shell
    property int page: 0
    readonly property var pages: ["Media library", "Dialogue dip", "Interview", "Fill a range", "Shot variants", "Vertical review"]
    title: pages[page]
    width: Math.min(660, parent.width - 32)
    property string sequence: ""
    property int markIn: -1
    property int markOut: -1
    property string gapId: ""
    property bool planning: false
    readonly property int a: Number(start.text)
    readonly property int b: Number(stop.text)
    readonly property bool valid: start.acceptableInput && stop.acceptableInput && b > a && b <= Studio.duration
    readonly property bool writable: !Studio.busy && !Studio.readOnly
    readonly property var selected: Studio.selectedPart
    readonly property var footage: Studio.library.filter(c => !c.audioOnly)
    readonly property var cameras: footage.filter(c => c.audio)
    readonly property var tracks: Studio.library.filter(c => c.audio)
    readonly property var movies: Film.takes.filter(c => !c.sound)
    readonly property var picks: gapId ? movies.filter(c => c.shot === gapId) : movies
    readonly property var assets: Film.assets.filter(c => c.approved > 0)
    readonly property var subject: assets[asset.currentIndex]
    readonly property var angles: subject ? Film.views(subject.id).filter(v => v.inUse > 0) : []
    readonly property var angle: angles[view.currentIndex]
    readonly property string pin: still.active && subject && angle ? "@" + subject.alias + "." + angle.name.toLowerCase() : ""
    readonly property string direction: gapText.text.trim() + (pin ? "\n"+pin : "")
    readonly property int seconds: Math.ceil((b-a)/Math.max(1,Studio.fps))
    readonly property var sourceShot: Film.shots[shot.currentIndex]
    readonly property var compareShot: Film.shots[other.currentIndex]
    readonly property bool wantsRange: [1,2,3].includes(page)
    function mark(first) {
        if (sequence !== Studio.sequenceId) {
            sequence = Studio.sequenceId;
            markIn = markOut = -1;
        }
        if (first) markIn = Studio.player.position;
        else markOut = Studio.player.position + 1;
        shell.tell((first ? "In  " : "Out  ") + Studio.timecode(Studio.player.position));
    }
    function clearMarks() {
        markIn = -1;
        markOut = -1;
        shell.tell("Cleared In & Out");
    }
    function show(n, id) {
        Studio.player.pause();
        if (sequence !== Studio.sequenceId) {
            sequence = Studio.sequenceId;
            markIn = markOut = -1;
            gapId = "";
            gapText.text = "";
        }
        page = n;
        start.text = String(markIn >= 0 ? markIn : Studio.player.position);
        stop.text = String(markOut > a ? markOut : Math.min(Studio.duration,a+Math.round(Studio.fps*3)));
        if (page === 0) {
            media.currentIndex = Math.max(0,Studio.library.findIndex(c => c.id === (id || Studio.selectedSourceId)));
            readTags();
        }
        if (page === 1 && selected.sound) {
            start.text = String(Math.max(a, selected.soundAt));
            stop.text = String(Math.min(b,selected.soundAt+selected.soundEnd-selected.soundFirst));
        }
        if (page === 2 && cameras.length > 1) cameraB.currentIndex = 1;
        if (page === 4) {
            shot.currentIndex = Math.max(0,Film.shots.findIndex(s => s.id === id));
            other.currentIndex = Math.max(0, Film.shots.length - 1);
            readVariant();
        }
        open();
    }
    function readTags() {
        const value = Studio.library[media.currentIndex];
        bin.text = value?.bin || "";
        tags.text = value?.tags || "";
    }
    function readVariant() {
        nameField.text = (sourceShot?.name || "") + " · alternate";
        words.text = sourceShot?.prompt || "";
    }
    function rateFor(s) {
        if (!s) return "";
        const take = s.id === sourceShot?.id ? takeA.currentValue : takeB.currentValue;
        const job = Film.jobs.find(j => j.id === take || j.id === movies.find(t => t.id === take)?.operation) ||
                    Film.jobs.find(j => j.shot === s.id);
        return job ? job.route + " · " + (job.charged || job.estimate) :
                     "Estimate · " + (Film.estimate(Film.defaults.motion,1,s.seconds,false).price || "Unavailable");
    }
    function changedWords(s, vs) {
        const reference = new Set((vs?.prompt || "").split(/\s+/));
        return (s?.prompt || "").split(/\s+/).filter(w => !reference.has(w)).join(" ");
    }
    Connections {
        target: Film
        function onFocusShot(id) {
            if (desk.planning) {
                desk.gapId = id;
                desk.planning = false;
            }
        }
        function onTakeReady(id) {
            const take = Film.takes.find(t => t.id === id || t.operation === id);
            if (desk.gapId && take?.shot === desk.gapId && desk.sequence === Studio.sequenceId)
                Qt.callLater(() => {
                    if (!Studio.busy && !desk.visible && !desk.shell.dialogs.modalOpen)
                        Film.compare(take.id,desk.picks.find(t => t.id !== take.id)?.id || "");
                });
        }
    }
    Connections { target: Studio; function onErrorChanged() { if (Studio.error) desk.planning = false; } }
    File.FolderDialog {
        id: folder
        title: "Search this camera card or folder"
        onAccepted: { desk.close(); Studio.relinkCard(selectedFolder); }
    }
    component Pick: Choice {
        Layout.fillWidth: true
        textRole: "name"
        valueRole: "id"
    }
    component NumberBox: Field {
        numeric: true
        Layout.preferredWidth: 94
        validator: IntValidator { bottom: 0; top: 100000000 }
    }
    component Setting: Adjust {
        to: 100
        step: 1
        unit: "%"
        compact: true
    }
    component Section: LabelText {
        color: Theme.teal
        font.weight: Font.DemiBold
        Layout.fillWidth: true
    }
    ColumnLayout {
        width: parent.width
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            visible: desk.wantsRange
            LabelText { text: "In" }
            NumberBox { id: start; objectName: "rangeIn"; Accessible.name: "First timeline frame" }
            LabelText { text: "Out" }
            NumberBox { id: stop; objectName: "rangeOut"; Accessible.name: "Exclusive end frame" }
            LabelText {
                Layout.fillWidth: true
                color: desk.valid ? Theme.gold : Theme.secondary
                text: desk.valid ? (desk.b-desk.a)+" frames  ·  "+Studio.seconds(desk.b-desk.a)+" s" : "Check frame range"
            }
            Tool { small: true; text: "Whole cut"; onClicked: {start.text = "0";stop.text = String(Studio.duration);} }
        }
        ColumnLayout {
            Layout.fillWidth: true
            visible: desk.page === 0
            spacing: 12
            Pick { id: media; model: Studio.library; Accessible.name: "Original"; onActivated: desk.readTags() }
            SetupNote {
                readonly property var item: Studio.library[media.currentIndex] || ({})
                text: [item.linked ? "Linked" : "In project", item.duplicate ? "Duplicate content" : "", item.missing ? "Missing" : ""].filter(Boolean).join(" · ")
            }
            Field { id: bin; objectName: "mediaBin"; Layout.fillWidth: true; placeholderText: "Bin · e.g. Interview A"; maximumLength: 80 }
            Field { id: tags; objectName: "mediaTags"; Layout.fillWidth: true; placeholderText: "Tags · e.g. close-up, exterior"; maximumLength: 500 }
            Tool {
                text: "Save bin and tags"
                primary: true
                enabled: desk.writable && !!media.currentValue
                onClicked: { Studio.catalogue(media.currentValue,bin.text,tags.text); desk.close(); }
            }
            Section { text: "Reconnect originals" }
            SetupNote { text: "Scan a folder and its subfolders to reconnect missing or moved files. Only exact matches are relinked." }
            Tool { text: "Search camera card…"; enabled: desk.writable; onClicked: folder.open() }
            Repeater {
                model: Studio.library.filter(c => c.missing || c.duplicate)
                LabelText {
                    required property var modelData
                    Layout.fillWidth: true
                    color: Theme.gold
                    text: (modelData.missing ? "Missing" : "Duplicate") + "  ·  " + modelData.name
                }
            }
        }
        ColumnLayout {
            visible: desk.page === 1
            Layout.fillWidth: true
            SetupNote { text: "Set the full start and end of the volume dip, including the fade down and fade back up. Keyframes outside this range stay unchanged." }
            Setting { id: depth; label: "Hold level"; value: 25 }
            Setting { id: ramp; label: "Ramp length"; from: 1; value: 6; unit: " fr" }
            Tool {
                primary: true
                text: "Add volume dip"
                enabled: desk.valid && desk.writable && Studio.canTrim && !!desk.selected.sound
                onClicked: {Studio.dip(desk.a-desk.selected.soundAt,desk.b-desk.selected.soundAt,ramp.value,depth.value/100);desk.close();}
            }
        }
        ColumnLayout {
            visible: desk.page === 2
            Layout.fillWidth: true
            spacing: 10
            Section { text: "Synchronize by recorded sound" }
            SetupNote { text: "Pick two cameras with recorded audio and one master audio track. Aureon aligns them by sound (starts must be within 30 seconds) and drops a marker at the end if sync drift is detected." }
            Pick { id: cameraA; Accessible.name: "Camera A"; model: desk.cameras }
            Pick { id: cameraB; Accessible.name: "Camera B"; model: desk.cameras }
            Section { text: "Master audio" }
            Pick { id: master; Accessible.name: "Master recorder"; model: desk.tracks }
            Tool {
                primary: true
                text: "Create synchronized cut"
                enabled: desk.writable && !!master.currentValue && cameraA.currentValue !== cameraB.currentValue
                onClicked: { Studio.interview(cameraA.currentValue,cameraB.currentValue,master.currentValue);desk.close(); }
            }
            Section { text: "Switch angles" }
            SetupNote { text: "Camera A plays on V1 and master audio stays on A1. Mark a range to cut to Camera B above the other pictures, or select any Camera B clip to switch that section back." }
            RowLayout {
                Tool { text: "Show B in range"; enabled: desk.valid && desk.writable; onClicked: {Studio.switchAngle(desk.a,desk.b);desk.close();} }
                Tool { text: "Revert selected switch"; enabled: desk.writable && Studio.selected && !!desk.selected.picture && !desk.selected.sound && Studio.sourceName==="Angle B"; onClicked: {Studio.removeSelected(false);desk.close();} }
            }
        }
        ColumnLayout {
            visible: desk.page === 3
            Layout.fillWidth: true
            spacing: 10
            Section { text: "Picture only · preserve the soundtrack" }
            Pick { id: local; model: desk.footage; Accessible.name: "Local source or kept take" }
            RowLayout {
                Tool { text: "Fill empty V1"; enabled: desk.valid && desk.writable && !!local.currentValue; onClicked: {Studio.fillRange(local.currentValue,desk.a,desk.b,false);desk.close();} }
                Tool { text: "Overlay on V2"; enabled: desk.valid && desk.writable && !!local.currentValue; onClicked: {Studio.fillRange(local.currentValue,desk.a,desk.b,true);desk.close();} }
            }
            Section { text: "Generate an alternative" }
            TextBox { id: gapText; objectName: "gapPrompt"; name: "Range prompt"; Layout.fillWidth: true; Layout.preferredHeight: 88; placeholder: "Describe a cutaway…" }
            RowLayout {
                Tool { text: "Text only"; small: true; active: !still.active; onClicked: still.active=false }
                Tool { id: still; text: "Start from a still"; small: true; onClicked: active=true }
            }
            RowLayout {
                visible: still.active
                Pick { id: asset; model: desk.assets; Accessible.name: "Approved asset" }
                Choice { id: view; Layout.fillWidth: true; textRole: "name"; model: desk.angles; Accessible.name: "Approved angle" }
            }
            SetupNote { visible: still.active && !desk.pin; text: "Approve a picture in Assets to use as your opening frame." }
            Refs { model: desk.pin ? Film.resolve(desk.pin).refs || [] : [] }
            ModelPicker { id: route; task: "motion"; Layout.fillWidth: true; Accessible.name: "Generation model" }
            SetupNote {
                readonly property bool fits: route.local || route.selected.referenceMode === (still.active ? "start" : "none")
                readonly property string issue: !fits ? (still.active ? "Choose a start-frame model." : "Choose a text model.") :
                    desk.visible && desk.page===3 && !!route.routeId ? Film.shotIssueFor(route.routeId,desk.direction,desk.seconds) : ""
                id: modelNote
                text: (route.selected.minimum||1)+"–"+(route.selected.maximum||30)+" s · "+desk.seconds+" s requested · "+
                      (issue || Film.estimate(route.routeId,1,desk.seconds,false).price || "Check rate")
                color: issue ? Theme.gold : Theme.secondary
            }
            Tool {
                objectName: "reviewGap"
                text: "Save shot & review request"
                primary: true
                enabled: desk.writable && desk.valid && !!gapText.text.trim() && !gapText.text.includes("@") && (!still.active || !!desk.pin) &&
                         !Film.working && !!route.routeId && !modelNote.issue
                onClicked: {
                    desk.markIn=desk.a; desk.markOut=desk.b;
                    desk.planning=true;
                    Film.gapShot(desk.direction,desk.seconds,route.routeId);
                    desk.close();
                }
            }
            SetupNote { text: "Use the still picker above if you want a starting image. You’ll review the prompt and price before generating, then preview and insert the result when ready." }
            Repeater {
                model: desk.page===3 ? desk.picks : []
                RowLayout {
                    required property var modelData
                    LabelText { text: parent.modelData.name; Layout.fillWidth: true }
                    Tool { text: "Preview"; small: true; onClicked: { Film.compare(parent.modelData.id,"");desk.close(); } }
                    Tool { text: "Keep"; small: true; visible: !parent.modelData.kept; enabled: desk.writable; onClicked: Film.keep(parent.modelData.id,"") }
                    Tool { text: "Use on V2"; small: true; visible: !!parent.modelData.kept; enabled: desk.writable && desk.valid; onClicked: {Studio.fillRange(parent.modelData.id,desk.a,desk.b,true);desk.close();} }
                }
            }
        }
        ColumnLayout {
            visible: desk.page === 4
            Layout.fillWidth: true
            spacing: 10
            RowLayout {
                Pick { id: shot; Accessible.name: "Original shot"; model: Film.shots; onActivated: desk.readVariant() }
                Pick { id: other; Accessible.name: "Compare with"; model: Film.shots }
            }
            RowLayout {
                Layout.fillWidth: true
                Repeater {
                    model: desk.page===4 ? [desk.sourceShot || {},desk.compareShot || {}] : []
                    ColumnLayout {
                        id: side
                        required property var modelData
                        required property int index
                        Layout.preferredWidth: 260
                        Layout.fillWidth: true
                        Section { text: desk.rateFor(side.modelData) }
                        SetupNote { text: side.modelData.prompt || ""; maximumLineCount: 5 }
                        SetupNote { color: Theme.gold; text: "Changed words · "+ (desk.changedWords(side.modelData, side.index ? desk.sourceShot : desk.compareShot) || "—") }
                        Refs { model: side.modelData.refs || [] }
                    }
                }
            }
            RowLayout {
                Pick { id: takeA; model: desk.movies.filter(t=>t.shot===desk.sourceShot?.id); Accessible.name: "First take" }
                Pick { id: takeB; model: desk.movies.filter(t=>t.shot===desk.compareShot?.id); Accessible.name: "Second take" }
                Tool {
                    text: "Compare"
                    small: true
                    enabled: !!takeA.currentValue && !!takeB.currentValue && takeA.currentValue!==takeB.currentValue && !Studio.busy
                    onClicked: {Film.compare(takeA.currentValue,takeB.currentValue);desk.close();}
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Refs { model: desk.movies.find(t=>t.id===takeA.currentValue)?.refs || [] }
                Refs { model: desk.movies.find(t=>t.id===takeB.currentValue)?.refs || [] }
            }
            Section { text: "Duplicate the left direction" }
            Field { id: nameField; Layout.fillWidth: true; maximumLength: 100; placeholderText: "Variant name" }
            TextBox { id: words; objectName: "variantPrompt"; Layout.fillWidth: true; name: "Variant direction"; placeholder: "Change the action or camera…"; Layout.preferredHeight: 106 }
            ShotInputs { editor: words }
            RowLayout {
                Tool { id: lock; small: true; active: true; text: active ? "Angles locked" : "Angles unlocked"; onClicked: active=!active }
                Item { Layout.fillWidth: true }
                Tool {
                    text: "Create variant"
                    primary: true
                    enabled: desk.writable && !!desk.sourceShot && !!words.text.trim() && !!nameField.text.trim()
                    onClicked: { Film.variant(desk.sourceShot.id,nameField.text,words.text,lock.active);desk.close(); }
                }
            }
            SetupNote { text: "When locked, the new variant reuses the same approved reference images and angles. Your original shot and current cut stay unchanged." }
        }
        ColumnLayout {
            visible: desk.page === 5
            Layout.fillWidth: true
            spacing: 12
            Section { text: "9:16 · duplicate and check framing" }
            SetupNote { text: "Creates a vertical 9:16 copy of your cut and checks the start, middle and end of each clip for cropped faces or titles near the edge. Play through the copy to check motion in between." }
            Tool { primary: true; text: "Make vertical copy"; enabled: desk.writable && Studio.ready; onClicked: {Studio.verticalCut();desk.close();} }
            Repeater {
                model: Studio.cropWarnings
                Tool {
                    required property var modelData
                    text: Studio.timecode(modelData.frame)+" · "+modelData.reason
                    quiet: true
                    onClicked: {Studio.player.seek(modelData.frame);desk.close();}
                }
            }
        }
    }
    sheetFooter: RowLayout {
        width: parent.width
        Tool { objectName: "closeTools"; text: "Close"; quiet: true; onClicked: desk.close() }
        Item { Layout.fillWidth: true }
        Choice {
            objectName: "toolPage"
            model: desk.pages
            Accessible.name: "Editing tools"
            currentIndex: desk.page
            onActivated: desk.show(currentIndex,"")
        }
    }
}
