pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Sheet {
    id: pulse
    title: "Cut to the beat"
    required property var shell
    width: Math.min(660, parent.width - 28)
    property string sequence: ""
    property string selected: ""
    property real version: -1
    property int startFrame: 0
    property int endFrame: 0
    property string rhythm: "manual"
    property string action: "mark"
    property var taps: []
    property var scan: ({})
    property var sources: []
    readonly property var videos: Studio.library.filter(file => !file.audioOnly && !file.missing)
    readonly property int interval: Number(stride.currentText || 1)
    readonly property var hits: rhythm === "markers" ? Studio.markers : (scan[rhythm] || [])
    readonly property var setup: ({
        first: startFrame, end: endFrame, tempo: rhythm === "manual" ? Number(bpm.text) : 0,
        every: interval, offset: Math.max(0, offset.currentIndex), hits: hits, sequence: sequence,
        version: version, clip: selected, action: action, files: sources
    })
    readonly property var planned: visible ? Studio.rhythmGrid(setup) : ({})
    readonly property var points: planned.points || []
    readonly property int inner: points.filter(t => t > startFrame && t < endFrame).length
    readonly property int newMarks: {
        const existing = new Set(Studio.markers);
        return points.filter(frame => !existing.has(frame)).length;
    }
    readonly property bool current: Studio.sequenceId === sequence && Studio.revision === version
    readonly property bool clipReady: !!selected && Studio.selectedId === selected && Studio.canTrim
    readonly property int splits: clipReady ? points.filter(f => f > Studio.selectedPart.at &&
        f < Studio.selectedPart.at + Studio.selectedPart.frames).length : 0
    readonly property string montageIssue: {
        if (action !== "cover" || !sources.length) return "";
        const chosen = sources.map(id => videos.find(file => file.id === id));
        if (chosen.some(file => !file)) return "Select the video files again.";
        const edges = [startFrame].concat(points.filter(f => f > startFrame && f < endFrame), endFrame);
        for (let i = 0; i + 1 < edges.length; ++i) {
            const source = chosen[i % chosen.length];
            if (source.frames < edges[i+1] - edges[i])
                return source.name + " is too short for this section. Use closer beats or choose a longer clip.";
        }
        const video = Studio.tracks.filter(t => !t.audio);
        if (video.some(t => t.clips) && video.length >= Studio.pictureTracks)
            return "Free one video track for the montage.";
        if (!video.some(t => t.clips) && video.some(t => t.lane === 0 && (t.muted || t.locked)))
            return "Unlock and show V1 first.";
        return "";
    }
    readonly property string issue: !current ? "The cut changed. Reopen this tool."
        : rhythm === "manual" && !bpm.acceptableInput ? "Choose a tempo between 20 and 300 BPM."
        : planned.issue || (rhythm === "beats" && !scan.beats?.length ? "No steady pulse found. Try accents or tap a tempo."
        : !points.length ? "No hits here. Try the whole film, a smaller interval or a manual tempo."
        : action === "cover" && !sources.length ? "Pick at least one video for the montage."
        : action === "cover" && !inner ? "Choose a range with a beat inside it."
        : montageIssue ? montageIssue
        : action === "split" && !clipReady ? "Select one unlocked clip first."
        : action === "split" && !splits ? "No hits fall inside this clip."
        : action === "mark" && !newMarks ? "All of these frames already have markers." : "")
    function show() {
        if (!Studio.ready || Studio.readOnly) return shell.tell("Open an editable cut first.");
        Studio.player.pause();
        sequence = Studio.sequenceId;
        version = Studio.revision;
        selected = Studio.selectedCount === 1 ? Studio.selectedId : "";
        const range = shell.dialogs.workbench;
        const active = range.sequence === sequence && range.markIn >= 0 && range.markOut > range.markIn && range.markOut <= Studio.duration;
        startFrame = active ? range.markIn : 0;
        endFrame = active ? range.markOut : Studio.duration;
        scan = ({});
        taps = [];
        rhythm = "manual";
        action = "mark";
        stride.currentIndex = 0;
        offset.currentIndex = 0;
        bpm.text = "120";
        sources = videos.slice(0, 4).map(file => file.id);
        open();
    }
    function tap() {
        const now = Date.now();
        let recent = taps.filter(t => now - t < 10000).slice(-7);
        if (recent.length && now - recent[recent.length - 1] > 3100) recent = [];
        taps = recent.concat(now);
        if (recent.length) {
            const tempo = Math.round(60000 * recent.length / Math.max(1, now - recent[0]));
            bpm.text = String(Math.max(20, Math.min(300, tempo)));
        }
    }
    function pick(id) {
        sources = sources.includes(id) ? sources.filter(key => key !== id) : sources.concat(id);
    }
    Connections {
        target: Studio
        enabled: pulse.visible
        function onRhythmFound(report) {
            pulse.scan = report;
            pulse.rhythm = report.beats.length ? "beats" : "accents";
        }
    }
    ColumnLayout {
        width: parent.width
        spacing: pulse.compactSheet ? 8 : 12
        RowLayout {
            Layout.fillWidth: true
            LabelText {
                text: Studio.timecode(pulse.startFrame) + "  –  " + Studio.timecode(pulse.endFrame)
                font.family: Theme.mono
                Layout.fillWidth: true
            }
            Tool {
                small: true
                text: "Whole film"
                visible: pulse.startFrame !== 0 || pulse.endFrame !== Studio.duration
                onClicked: { pulse.startFrame = 0; pulse.endFrame = Studio.duration; pulse.scan = ({}); pulse.rhythm = "manual"; }
            }
            Tool {
                objectName: "listenPulse"
                small: true
                glyph: "audio"
                text: "Analyze mix"
                hint: "Find a steady beat and strong transients on this device, using the audible mix."
                enabled: Studio.hasAudio && !Studio.busy && pulse.current
                onClicked: Studio.detectRhythm(pulse.startFrame, pulse.endFrame)
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Repeater {
                model: [["manual", "Tempo"], ["beats", "Beats"], ["accents","Accents"], ["markers","Markers"]]
                Tool {
                    required property var modelData
                    objectName: modelData[0] + "Pulse"
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    text: modelData[1]
                    small: true
                    active: pulse.rhythm === modelData[0]
                    enabled: modelData[0] === "manual" || (modelData[0] === "markers" ? Studio.markers.length > 0 : !!pulse.scan.beats)
                    onClicked: pulse.rhythm = modelData[0]
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Field {
                id: bpm
                objectName: "pulseTempo"
                visible: pulse.rhythm === "manual"
                Layout.preferredWidth: 85
                numeric: true
                Accessible.name: "Beats per minute"
                validator: DoubleValidator { bottom: 20; top: 300; decimals: 2; notation: DoubleValidator.StandardNotation; locale: "C" }
                implicitHeight: 32
            }
            LabelText { text: "BPM"; visible: bpm.visible; color: Theme.secondary }
            Tool {
                small: true
                visible: bpm.visible
                text: "Tap"
                hint: "Tap in rhythm to set the tempo. Pause for three seconds to start over."
                onClicked: pulse.tap()
            }
            LabelText {
                visible: !bpm.visible
                Layout.fillWidth: true
                text: pulse.rhythm === "markers" ? "Use your existing cues" : pulse.scan.bpm > 0 ?
                    Number(pulse.scan.bpm).toFixed(1) + " BPM  ·  " + Math.round(pulse.scan.confidence * 100) + "% confidence" : "Individual hits"
                color: Theme.teal
            }
            Item { visible: bpm.visible; Layout.fillWidth: true }
            LabelText { text: "Every"; color: Theme.secondary }
            Choice {
                id: stride
                objectName: "beatInterval"
                Accessible.name: "Interval between edits in beats"
                model: [1,2,3,4,6,8,12,16,24,32]
                implicitHeight: 32
                Layout.preferredWidth: 68
                onActivated: offset.currentIndex = 0
            }
            LabelText { text: "Offset"; color: Theme.secondary }
            Choice {
                id: offset
                implicitHeight: 32
                Layout.preferredWidth: 68
                enabled: pulse.interval > 1
                model: pulse.interval
                Accessible.name: "Skip beats before the first edit"
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 65
            color: Theme.surround
            radius: 7
            Canvas {
                id: plot
                anchors.fill: parent
                anchors.margins: 9
                property var points: pulse.points
                onPointsChanged: requestPaint()
                onWidthChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d");
                    ctx.clearRect(0, 0, width, height);
                    const span = Math.max(1, pulse.endFrame - pulse.startFrame);
                    ctx.fillStyle = Theme.line;
                    ctx.fillRect(0, height/2, width, 1);
                    for (let i = 0; i < points.length; ++i) {
                        const x = Math.round((points[i]-pulse.startFrame) * (width-2) / span);
                        const h = i % 4 ? height * .50 : height * .88;
                        ctx.fillStyle = i % 4 ? Theme.teal : Theme.gold;
                        ctx.fillRect(x, (height-h)/2, 2, h);
                    }
                }
            }
            MouseArea {
                anchors.fill: plot
                enabled: !!pulse.points.length
                onClicked: event => {
                    const pos = pulse.startFrame + event.x / width * (pulse.endFrame-pulse.startFrame);
                    const point = pulse.points.reduce((a,b) => Math.abs(a-pos) <= Math.abs(b-pos) ? a : b);
                    Studio.player.seek(point);
                }
                Hint { text: "Click a hit to inspect that frame." }
            }
        }
        SetupNote {
            text: pulse.points.length + " hits  ·  " + (pulse.startFrame || pulse.endFrame !== Studio.duration ? "Marked range" : "Whole film")
                  + "  ·  Click a hit above to check it. Set In and Out on the timeline to limit the range."
        }
        RowLayout {
            Layout.fillWidth: true
            Repeater {
                model: [["mark", "Add markers"],["split", "Split selected"],["cover", "Make montage"]]
                Tool {
                    required property var modelData
                    objectName: "rhythm-" + modelData[0]
                    text: modelData[1]
                    active: modelData[0] === pulse.action
                    small: true
                    Layout.fillWidth: true
                    onClicked: pulse.action = modelData[0]
                }
            }
        }
        ListView {
            id: bin
            visible: pulse.action === "cover"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(138,contentHeight)
            clip: true
            model: pulse.videos
            ScrollBar.vertical: ScrollBar {}
            delegate: Tool {
                required property var modelData
                height: 32
                width: bin.width - 8
                small: true
                active: pulse.sources.includes(modelData.id)
                text: (active ? (pulse.sources.indexOf(modelData.id)+1) + "   " : "") + modelData.name.slice(0,45)
                hint: "Select videos in the order they should appear."
                onClicked: pulse.pick(modelData.id)
            }
        }
        SetupNote {
            color: pulse.issue ? Theme.caution : Theme.secondary
            text: pulse.issue || (pulse.action === "cover"
                ? (pulse.inner+1) + " picture-only clips, cycling through the selected videos in order. A separate cut keeps the original mix."
                : pulse.action === "mark" ? "Add " + pulse.newMarks + " markers in one step. Existing cues and names stay in place."
                : "Make " + pulse.splits + " cuts in the selection, keeping linked audio in sync. Undo restores the clip.")
        }
    }
    sheetFooter: RowLayout {
        width: parent.width
        Tool { text: "Cancel"; quiet: true; onClicked: pulse.close() }
        Item { Layout.fillWidth: true }
        Tool {
            objectName: "applyRhythm"
            enabled: !pulse.issue && !Studio.busy && !Studio.readOnly
            text: pulse.action === "cover" ? "Create new cut" : pulse.action === "mark" ? "Add markers" : "Split clip"
            primary: true
            onClicked: { const plan = pulse.setup; pulse.close(); Studio.applyRhythm(plan); }
        }
    }
}
