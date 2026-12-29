pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: timelineRoot
    objectName: "timelinePanel"
    required property var shell
    property bool floating: false
    radius: 10
    color: Theme.tools
    border.width: 1
    border.color: Theme.panelBorder
    property real zoom: 1
    property bool snapping: true
    property bool showTransitions: false
    property bool linkedEdit: true
    property bool independentEdge: false
    property var fadeDrag: null
    property var dissolveDrag: null
    property var volumeDrag: null
    property var motionKeyDrag: null
    property int extendFrames: 0
    property var dropHighlight: null
    readonly property bool ripple: shell.ripple
    property int lane: 0 // Where a dragged clip would land. One past the last makes a new track.
    property int gapFrame: -1 // The empty moment someone right-clicked.
    property var dragPart: null
    property int edge: 0
    property int delta: 0
    property real pointer: 0
    property int base: 0
    property int magnet: -1
    property var tiles: []
    property int loadedFrom: -1
    property int loadedTo: -1
    readonly property bool overview: tiles.length > 165
    readonly property real maxZoom: Math.max(128, Math.ceil(Studio.extent / 64))
    readonly property string dragId: dragPart ? dragPart.id : ""
    readonly property bool audioDrag: !!dragPart && dragPart.audio && dragPart.linked
    readonly property int inset: 14
    readonly property int gutter: width < 940 ? 122 : 144
    readonly property int rulerHeight: 32
    readonly property int headerInset: small ? 12 : 18 // Track names, codes and G1 share this edge.
    // The graphics tracks lie above the picture. There is always one, ready for the first graphic.
    readonly property int graphicHeight: 26
    readonly property int graphicRows: Studio.occupied ? Math.max(1, Graphics.trackCount, (Graphics.designing.track ?? 0) + 1) : 0
    readonly property int tracksTop: rulerHeight + graphicRows * graphicHeight
    readonly property var trackList: Studio.tracks
    readonly property var cues: Studio.markerDetails
    readonly property int videoCount: trackList.filter(t => !t.audio).length
    readonly property int soundCount: trackList.length - videoCount
    readonly property bool pictureSolo: trackList.some(t => !t.audio && t.solo)
    readonly property bool soundSolo: trackList.some(t => t.audio && t.solo)
    // Hidden, muted and soloed-out tracks recede, in the header and on the lane.
    function plays(track) {
        return !track.muted && (track.solo || !(track.audio ? soundSolo : pictureSolo));
    }
    readonly property real unit: Math.max(.0001, (lanes.width - 2 * inset) * zoom / Math.max(1, Studio.extent))
    readonly property real scroll: lanes.contentX
    // Some scene graph backends draw Shapes outside a clipped Flickable. Cull icons at the
    // viewport as well, including the offscreen headers created by large track stacks.
    function inViewport(y, height) {
        return y + height > lanes.contentY + rulerHeight && y < lanes.contentY + lanes.height;
    }
    readonly property real viewWidth: lanes.width
    readonly property var plane: lanes.contentItem
    // Tracks fill the panel until someone stretches one. Stretched heights are kept as "V0", "A1".
    readonly property var stretched: shell.prefs.trackHeights
    readonly property bool anyStretched: Object.keys(stretched).length > 0
    readonly property int trackHeight: Math.max(42, Math.floor((lanes.height - tracksTop - 10) / Math.max(1, videoCount * 1.28
                                                                                                            + soundCount)))
    readonly property int pictureHeight: Math.round(trackHeight * 1.28)
    readonly property int lowest: 30
    readonly property int highest: 480
    readonly property int roomy: Math.max(170, Math.min(highest, Math.round((lanes.height - tracksTop) * .72)))
    readonly property var rows: {
        const places = {};
        let y = tracksTop;
        const add = (sound, lane) => {
            places[rowName(sound, lane)] = { top: y, height: rowHeight(sound, lane) };
            y += rowHeight(sound, lane);
        };
        for (let lane = videoCount - 1; lane >= 0; --lane)
            add(false, lane);
        for (let lane = 0; lane < soundCount; ++lane)
            add(true, lane);
        places.end = y;
        return places;
    }
    readonly property real playX: inset + Studio.player.position * unit
    readonly property bool tight: width < 720
    readonly property bool veryTight: width < 650
    readonly property bool compactBar: width < 1140
    readonly property bool small: width < 1000
    property string newTrack: ""
    function addTrack(audio) {
        if (Studio.readOnly || Studio.busy) return;
        if ((audio ? soundCount : videoCount) >= (audio ? Studio.soundTracks : Studio.pictureTracks))
            return shell.tell("Track limit reached. Reuse an empty track.");
        newTrack = rowName(audio, audio ? soundCount : videoCount);
        Studio.addTrack(audio);
    }
    function revealNewTrack() {
        const row = rows[newTrack];
        newTrack = "";
        if (!row) return;
        const bottom = row.top + row.height + 6;
        if (row.top < lanes.contentY + rulerHeight)
            lanes.contentY = Math.max(0, row.top - rulerHeight);
        else if (bottom > lanes.contentY + lanes.height)
            lanes.contentY = Math.min(lanes.contentHeight - lanes.height, bottom - lanes.height);
    }
    function editHint(action, detail) {
        if (Studio.readOnly)
            return action + " is unavailable in this read-only project.";
        if (!Studio.occupied)
            return "Add a clip to use " + action + ".";
        if (Studio.videoLocked || Studio.audioLocked)
            return "Unlock the clip’s tracks to use " + action + ".";
        if (!Studio.canTrim)
            return "Select a clip to use " + action + ".";
        return detail;
    }
    function rowName(sound, lane) {
        return (sound ? "A" : "V") + lane;
    }
    function rowHeight(sound, lane) {
        return stretched[rowName(sound, lane)] || (sound ? trackHeight : pictureHeight);
    }
    function heightFor(sound, lane) {
        return rowHeight(sound, lane) - 5;
    }
    // A lane past the last one is where a dragged clip makes a new track.
    function yFor(sound, lane) {
        const row = rows[rowName(sound, lane)];
        if (row)
            return row.top;
        return sound ? rows.end + (lane - soundCount) * trackHeight : tracksTop - (lane - videoCount + 1) * pictureHeight;
    }
    function setTrackHeight(sound, lane, height) {
        const next = Object.assign({}, stretched);
        next[rowName(sound, lane)] = Math.max(lowest, Math.min(highest, Math.round(height)));
        shell.prefs.trackHeights = next;
    }
    function toggleTrack(sound, lane) {
        if (rowHeight(sound, lane) < roomy)
            return setTrackHeight(sound, lane, roomy);
        const next = Object.assign({}, stretched);
        delete next[rowName(sound, lane)];
        shell.prefs.trackHeights = next;
    }
    function stretchTracks(factor) {
        const next = {};
        for (const track of trackList)
            next[rowName(track.audio, track.lane)] = Math.max(lowest, Math.min(highest, Math.round(rowHeight(track.audio, track.lane) * factor)));
        shell.prefs.trackHeights = next;
    }
    function resetTracks() {
        shell.prefs.trackHeights = {};
        lanes.contentY = 0;
    }
    // Stretch the track at a height in the timeline, and keep the same spot under the pointer.
    function stretchAt(y, factor) {
        const track = trackList.find(t => {
            const row = rows[rowName(t.audio, t.lane)];
            return y >= row.top && y < row.top + row.height;
        });
        if (!track)
            return;
        const top = yFor(track.audio, track.lane), old = rowHeight(track.audio, track.lane);
        setTrackHeight(track.audio, track.lane, old * factor);
        const grown = (y - top) * (rowHeight(track.audio, track.lane) / old - 1);
        lanes.contentY = Math.max(0, Math.min(lanes.contentHeight - lanes.height, lanes.contentY + grown));
    }
    function rebuild(force = false) {
        if (!dragId && lanes.width > inset * 2 && Studio.extent > 0) {
            const from = Math.max(0, Math.floor((scroll - inset) / unit));
            const to = Math.min(Studio.extent, Math.ceil((scroll + lanes.width) / unit));
            const margin = Math.ceil(lanes.width / unit);
            const needed = force || loadedFrom < 0 || from < loadedFrom || to > loadedTo || loadedTo - loadedFrom > margin * 4 || (
                      overview && to - from > margin * 1.5);
            if (needed) {
                loadedFrom = Math.max(0, from - margin);
                loadedTo = Math.min(Studio.extent, to + margin);
                tiles = Studio.visibleParts(loadedFrom, loadedTo);
            }
        } else if (!Studio.extent) {
            loadedFrom = -1;
            loadedTo = -1;
            tiles = [];
        }
        ruler.requestPaint();
    }
    function fit() {
        zoom = 1;
        lanes.contentX = 0;
        lanes.contentY = 0;
        rebuild();
    }
    function zoomTo(level) {
        const anchor = Math.max(10, Math.min(lanes.width - 10, playX - scroll));
        zoom = Math.max(1, Math.min(maxZoom, level));
        lanes.contentX = Math.max(0, Math.min(lanes.contentWidth - lanes.width, playX - anchor));
        rebuild();
    }
    function showOptions(target, x, y, gap = -1) {
        gapFrame = gap;
        // Keep the pointer clear of submenu rows when the menu has to open above a clip.
        options.popup(target, x + 7, y);
    }
    // Clicking the timeline takes the keyboard back from any field.
    function takeKeys() {
        lanes.forceActiveFocus(Qt.MouseFocusReason);
    }
    function frameAt(x) {
        return Math.max(0, Math.round((x - inset) / unit));
    }
    function laneAt(sound, y) {
        const most = sound ? Math.min(soundCount, Studio.soundTracks - 1) : Math.min(videoCount, Studio.pictureTracks - 1);
        const past = sound ? y >= rows.end : y < tracksTop;
        const row = past ? most : trackList.filter(t => t.audio === sound).map(t => t.lane)
                                  .find(lane => y >= yFor(sound, lane) && y < yFor(sound, lane) + rowHeight(sound, lane)) ?? 0;
        return Math.max(0, Math.min(most, row));
    }
    function graphicY(track) {
        return rulerHeight + (graphicRows - 1 - track) * graphicHeight;
    }
    // Above the top track is a new one.
    function graphicTrackAt(y) {
        const row = graphicRows - 1 - Math.floor((y - rulerHeight) / graphicHeight);
        return Math.max(0, Math.min(Graphics.mostTracks - 1, Graphics.trackCount, row));
    }
    // Where a graphic goes when it, or one of its edges, is dragged by some frames.
    function graphicMove(item, side, by, y, modifiers) {
        const reach = snapping && !(modifiers & Qt.ShiftModifier) ? Math.floor(7 / unit) : 0;
        const near = frame => Graphics.snap(frame, reach, item.id);
        const size = item.end - item.start;
        let start = item.start, end = item.end;
        if (side < 0) {
            start = Math.max(0, Math.min(end - 1, near(start + by)));
            magnet = start === item.start + by ? -1 : start;
        } else if (side > 0) {
            end = Math.max(start + 1, Math.min(Studio.duration, near(end + by)));
            magnet = end === item.end + by ? -1 : end;
        } else {
            const raw = Math.max(0, Math.min(Studio.duration - size, item.start + by));
            const first = near(raw), last = near(raw + size);
            start = first !== raw ? first : last - size;
            start = Math.max(0, Math.min(Studio.duration - size, start));
            magnet = start === raw ? -1 : first !== raw ? start : start + size;
            end = start + size;
        }
        return { start: start, end: end, track: side ? item.track : graphicTrackAt(y) };
    }
    function dragNote() {
        if (extendFrames > 0)
            return "+ " + Studio.seconds(extendFrames) + " s (" + extendFrames + " f)  ·  Release to extend";
        if (!dragPart)
            return "";
        const moved = (delta > 0 ? "+" : "") + delta + " frames";
        const suffix = independentEdge ? "  ·  " + (dragPart.audio ? "Audio only" : "Picture only") : "";
        if (edge === 0 && lane !== dragPart.lane)
            return moved + "  ·  " + (dragPart.audio ? "A" : "V") + (lane + 1) + suffix;
        return moved + (magnet >= 0 ? "  ·  Snapped" : "") + suffix;
    }
    function seek(x) {
        if (Studio.ready && !dragPart)
            Studio.player.seek(Math.round((x - inset) / unit));
    }
    function begin(part, side, x, modifiers = 0) {
        Studio.player.pause();
        pointer = x;
        edge = side;
        delta = 0;
        extendFrames = 0;
        independentEdge = (!linkedEdit || !!(modifiers & Qt.AltModifier)) && part.linked;
        base = Studio.revision;
        lane = part.lane;
        dragPart = part;
    }
    function updateDrag(x, modifiers, y = -1) {
        if (!dragPart)
            return;
        const part = dragPart;
        // Linked sound follows its picture unless editing independently for J/L cuts.
        if (edge === 0 && y >= 0 && !(part.audio && part.linked && !independentEdge))
            lane = laneAt(part.audio, y);
        const baseAt = part.at + (edge > 0 ? part.end - part.first : 0);
        const rawD = Math.round((x - pointer) / unit);
        if (edge > 0) {
            const maxD = part.maxFrames - part.end;
            if (rawD > maxD && (rawD - maxD) * unit >= 8) {
                delta = maxD;
                extendFrames = rawD - maxD;
                magnet = -1;
                return;
            }
        } else if (edge < 0) {
            const minD = -part.first;
            if (rawD < minD && (minD - rawD) * unit >= 8) {
                delta = minD;
                extendFrames = minD - rawD;
                magnet = -1;
                return;
            }
        }
        extendFrames = 0;
        const candidate = baseAt + rawD;
        const tolerance = snapping && !(modifiers & Qt.ShiftModifier) ? Math.floor(6 / unit) : 0;
        const next = Studio.snap(candidate, tolerance, dragId);
        let d = next - baseAt;
        if (edge === 0)
            d = Math.max(-part.at, d);
        else if (edge < 0)
            d = Math.min(part.end - part.first - 1, Math.max(-part.first, d));
        else
            d = Math.max(part.first + 1 - part.end, Math.min(part.maxFrames - part.end, d));
        magnet = (candidate !== next && baseAt + d === next) ? next : -1;
        if (delta !== d && !part.audio && edge !== 0)
            Studio.previewEdge((edge < 0 ? part.first : part.end - 1) + d);
        delta = d;
    }
    function clearDrag() {
        dragPart = null;
        edge = 0;
        delta = 0;
        extendFrames = 0;
        independentEdge = false;
        magnet = -1;
    }
    function cancelTrim() {
        let canceled = false;
        if (fadeDrag) {
            fadeDrag = null;
            canceled = true;
        }
        if (dissolveDrag) {
            dissolveDrag = null;
            canceled = true;
        }
        if (dragPart) {
            clearDrag();
            Studio.player.seek(Studio.player.position);
            canceled = true;
        }
        return canceled;
    }
    function commit() {
        if (!dragPart)
            return;
        if (!Studio.selectedIds.includes(dragId) || base !== Studio.revision) {
            cancelTrim();
            return;
        }
        if (extendFrames > 0) {
            const part = dragPart, ext = extendFrames, startEdge = edge < 0;
            const target = (part.linked && !independentEdge) ? 2 : (part.audio ? 1 : 0);
            clearDrag();
            timelineRoot.shell.dialogs.extendClip(part.id, target, startEdge, ext);
            return;
        }
        if (!delta && (edge || lane === dragPart.lane)) {
            cancelTrim();
            return;
        }
        const part = dragPart, d = delta, side = edge, target = lane, indep = independentEdge;
        const a = part.first + (side < 0 ? d : 0), b = part.end + (side > 0 ? d : 0);
        clearDrag();
        if (side === 0 && Studio.selectedCount > 1 && !indep) {
            if (d !== 0)
                Studio.nudgeSelected(d);
            return;
        }
        if (indep) {
            if (part.audio)
                Studio.setSoundRange(a, b, part.at + (side <= 0 ? d : 0), side === 0 ? target : -1);
            else
                Studio.setPictureRange(a, b, part.at + (side <= 0 ? d : 0), side === 0 ? target : part.lane);
        } else if (side === 0) {
            const data = Studio.selectedPart;
            Studio.dropClip(data.at + d, data.picture && !part.audio ? target : data.videoLane, part.audio && !part.linked ? target : data.audioLane, base);
        } else if (part.audio && part.linked) {
            Studio.setSoundRange(a, b, part.at + (side < 0 ? d : 0), -1);
        } else
            Studio.trimRange(a, b, ripple, base);
    }
    function beginFadeDrag(part, isIn, x, modifiers) {
        Studio.player.pause();
        Studio.selectClip(part.id);
        const both = part.linked && (timelineRoot.shell.linkFadeHandles || !!(modifiers & Qt.AltModifier));
        const len = Math.max(1, part.end - part.first);
        fadeDrag = {
            clipId: part.id,
            audio: part.audio,
            linked: part.linked,
            isIn: isIn,
            both: both,
            frames: isIn ? part.fadeIn : part.fadeOut,
            origIn: part.fadeIn,
            origOut: part.fadeOut,
            otherIn: part.otherFadeIn || 0,
            otherOut: part.otherFadeOut || 0,
            len: len,
            otherLen: part.otherFrames || len,
            clipX: inset + part.at * unit,
            clipW: Math.max(1, len * unit)
        };
        updateFadeDrag(x, modifiers);
    }
    function updateFadeDrag(x, modifiers) {
        if (!fadeDrag)
            return;
        const d = fadeDrag;
        const both = d.linked && (timelineRoot.shell.linkFadeHandles || !!(modifiers & Qt.AltModifier));
        const raw = d.isIn ? Math.round((x - d.clipX) / unit) : Math.round((d.clipX + d.clipW - x) / unit);
        let maxF = d.len - (d.isIn ? d.origOut : d.origIn);
        if (both)
            maxF = Math.min(maxF, d.otherLen - (d.isIn ? d.otherOut : d.otherIn));
        const frames = Math.max(0, Math.min(Math.max(0, maxF), raw));
        fadeDrag = Object.assign({}, d, { both: both, frames: frames });
    }
    function commitFadeDrag() {
        if (!fadeDrag)
            return;
        const d = fadeDrag;
        fadeDrag = null;
        const newIn = d.isIn ? d.frames : d.origIn;
        const newOut = d.isIn ? d.origOut : d.frames;
        if (d.both && d.linked) {
            const vIn = d.audio ? (d.isIn ? d.frames : d.otherIn) : newIn;
            const vOut = d.audio ? (d.isIn ? d.otherOut : d.frames) : newOut;
            const aIn = d.audio ? newIn : (d.isIn ? d.frames : d.otherIn);
            const aOut = d.audio ? newOut : (d.isIn ? d.otherOut : d.frames);
            const prevVIn = d.audio ? d.otherIn : d.origIn;
            const prevVOut = d.audio ? d.otherOut : d.origOut;
            const prevAIn = d.audio ? d.origIn : d.otherIn;
            const prevAOut = d.audio ? d.origOut : d.otherOut;
            if (vIn === prevVIn && vOut === prevVOut && aIn === prevAIn && aOut === prevAOut)
                return;
            Studio.selectClip(d.clipId);
            Studio.setLevels(vIn, vOut, aIn, aOut, Studio.selectedPart.gain ?? 1);
        } else if (newIn !== d.origIn || newOut !== d.origOut) {
            Studio.setClipFades(d.clipId, d.audio ? 1 : 0, newIn, newOut);
        }
    }
    function cancelFadeDrag() {
        fadeDrag = null;
    }
    function beginDissolveDrag(part, x) {
        Studio.player.pause();
        Studio.selectClip(part.id);
        const orig = part.audio ? (part.audioCrossfade || 0) : (part.dissolve || 0);
        dissolveDrag = {
            clipId: part.id,
            audio: part.audio,
            linked: part.linked,
            frames: orig,
            origFrames: orig,
            len: Math.max(1, part.end - part.first),
            clipX: inset + part.at * unit
        };
        updateDissolveDrag(x);
    }
    function updateDissolveDrag(x) {
        if (!dissolveDrag)
            return;
        const d = dissolveDrag;
        const raw = Math.round((x - d.clipX) / unit);
        const frames = Math.max(0, Math.min(d.len, raw));
        dissolveDrag = Object.assign({}, d, { frames: frames });
    }
    function commitDissolveDrag() {
        if (!dissolveDrag)
            return;
        const d = dissolveDrag;
        dissolveDrag = null;
        if (d.frames !== d.origFrames) {
            if (d.audio)
                Studio.setAudioCrossfade(d.clipId, d.frames);
            else
                Studio.setDissolveFor(d.clipId, d.frames, false);
        }
    }
    function cancelDissolveDrag() {
        dissolveDrag = null;
    }
    function transitionHitTest(spec, win, scenePos, globalPos) {
        if (!spec || timelineRoot.overview || !tiles.length)
            return null;
        const vp = win === timelineRoot.Window.window
                   ? lanes.mapFromItem(null, scenePos.x, scenePos.y)
                   : lanes.mapFromGlobal(globalPos);
        if (vp.x < 0 || vp.x > lanes.width || vp.y < rulerHeight || vp.y > lanes.height)
            return null;
        const pt = Qt.point(vp.x + lanes.contentX, vp.y + lanes.contentY);
        const wantVideo = spec.group !== "audio";
        const wantAudio = spec.group !== "video";
        const isCut = spec.kind.endsWith("dissolve") || spec.kind.endsWith("crossfade");
        for (const part of tiles) {
            if (part.audio && !wantAudio)
                continue;
            if (!part.audio && !wantVideo)
                continue;
            const cx = inset + part.at * unit;
            const cw = Math.max(1, (part.end - part.first) * unit);
            const cy = yFor(part.audio, part.lane);
            const ch = heightFor(part.audio, part.lane);
            if (pt.x < cx || pt.x > cx + cw || pt.y < cy || pt.y > cy + ch)
                continue;
            let hitPart = part;
            let zone = spec.kind.endsWith("-in") ? "start" : spec.kind.endsWith("-out") ? "end" : "both";
            if (isCut) {
                zone = "cut";
                const endFrame = part.at + (part.end - part.first);
                const prev = tiles.find(t => t.audio === part.audio && t.lane === part.lane &&
                                             t.at + (t.end - t.first) === part.at);
                const next = tiles.find(t => t.audio === part.audio && t.lane === part.lane &&
                                             t.at === endFrame);
                const distStart = Math.abs(pt.x - cx);
                const distEnd = Math.abs(cx + cw - pt.x);
                let prevPart = null;
                let nextPart = null;
                if (prev && next) {
                    if (distEnd <= distStart) {
                        prevPart = part;
                        nextPart = next;
                    } else {
                        prevPart = prev;
                        nextPart = part;
                    }
                } else if (next) {
                    prevPart = part;
                    nextPart = next;
                } else if (prev) {
                    prevPart = prev;
                    nextPart = part;
                } else {
                    return null;
                }
                return { id: nextPart.id, prevId: prevPart.id, audio: nextPart.audio, group: spec.group, zone: "cut" };
            }
            return { id: hitPart.id, prevId: "", audio: hitPart.audio, group: spec.group, zone: zone };
        }
        return null;
    }
    Component.onCompleted: rebuild()
    onUnitChanged: redraw.restart()
    Timer {
        id: redraw
        interval: 16
        onTriggered: timelineRoot.rebuild()
    }
    Connections {
        target: Studio
        function onTimelineChanged() {
            timelineRoot.clearDrag();
            timelineRoot.rebuild(true);
            if (!Studio.occupied)
                timelineRoot.fit();
            if (timelineRoot.newTrack)
                Qt.callLater(timelineRoot.revealNewTrack);
        }
    }
    Connections {
        target: timelineRoot.shell
        function onTransitionDragScenePosChanged() {
            if (!timelineRoot.shell.draggingTransition) {
                timelineRoot.dropHighlight = null;
                return;
            }
            timelineRoot.dropHighlight = timelineRoot.transitionHitTest(
                timelineRoot.shell.draggingTransition,
                timelineRoot.shell.transitionDragWindow,
                timelineRoot.shell.transitionDragScenePos,
                timelineRoot.shell.transitionDragGlobalPos);
        }
        function onDraggingTransitionChanged() {
            if (!timelineRoot.shell.draggingTransition)
                timelineRoot.dropHighlight = null;
        }
        function onTransitionDropRequested(spec, win, scenePos, globalPos) {
            const hit = timelineRoot.transitionHitTest(spec, win, scenePos, globalPos);
            timelineRoot.dropHighlight = null;
            if (hit)
                Studio.applyTransition(hit.id, spec.kind, hit.zone, spec.frames);
        }
    }
    Connections {
        target: Studio.player
        function onMoved() {
            if (!Studio.ready || timelineRoot.dragPart)
                return;
            if (timelineRoot.playX < lanes.contentX || timelineRoot.playX > lanes.contentX + lanes.width - 3)
                lanes.contentX = Math.max(0, Math.min(lanes.contentWidth - lanes.width, timelineRoot.playX - lanes.width * .18));
        }
    }

    component ZoomWheel: WheelHandler {
        onWheel: event => {
            if (!Studio.occupied || !event.angleDelta.y)
                return;
            timelineRoot.zoomTo(timelineRoot.zoom * (event.angleDelta.y > 0 ? 1.25 : 0.8));
            event.accepted = true;
        }
    }
    component StretchWheel: WheelHandler {
        acceptedModifiers: Qt.AltModifier
        onWheel: event => {
            // Option can turn a vertical wheel into a horizontal one.
            const turn = event.angleDelta.y || event.angleDelta.x;
            if (!turn)
                return;
            timelineRoot.stretchAt(timelineRoot.plane.mapFromItem(null, point.scenePosition).y, Math.pow(1.25, Math.max(-2, Math.min(2, turn / 120))));
            event.accepted = true;
        }
    }
    component TrackMenu: Menu {
        id: trackMenu
        title: "Track height"
        width: 270
        MenuItem { text: Theme.keys("Taller tracks   ⌥+"); onTriggered: timelineRoot.stretchTracks(1.35) }
        MenuItem { text: Theme.keys("Shorter tracks   ⌥−"); onTriggered: timelineRoot.stretchTracks(1 / 1.35) }
        MenuSeparator {}
        Instantiator {
            model: timelineRoot.trackList
            delegate: MenuItem {
                required property var modelData
                text: "Stretch " + modelData.name + (modelData.audio ? " for volume keyframes" : " for motion keyframes")
                checkable: true
                checked: timelineRoot.rowHeight(modelData.audio, modelData.lane) >= timelineRoot.roomy
                onTriggered: timelineRoot.toggleTrack(modelData.audio, modelData.lane)
            }
            onObjectAdded: (index, object) => trackMenu.insertItem(3 + index, object)
            onObjectRemoved: (index, object) => trackMenu.removeItem(object)
        }
        MenuItem {
            objectName: "resetTracks"
            text: Theme.keys("Fit tracks to the panel   ⌥0")
            enabled: timelineRoot.anyStretched
            onTriggered: timelineRoot.resetTracks()
        }
    }
    component ActionButton: Tool {
        small: true
        quiet: true
        iconSize: 17
        implicitHeight: timelineRoot.compactBar ? 26 : 30
    }
    component NamedAction: ActionButton {
        id: action
        required property string caption
        required property int priority
        text: tools.visibleLabels[priority] ? caption : ""
        readonly property real extra: Math.ceil(metrics.advanceWidth + iconSize + 6 + 2 * padding) - implicitHeight
        TextMetrics {
            id: metrics
            font: action.font
            text: action.caption
        }
    }
    RowLayout {
        id: tools
        // Reserve each control's minimum footprint before adding captions. Only
        // measure the unexpanded form, so a label cannot hide itself as it appears.
        readonly property var visibleLabels: {
            let room = width - 8;
            const costs = [];
            for (const item of children) {
                if (!item.visible) continue;
                room -= spacing + item.Layout.leftMargin + item.Layout.rightMargin;
                if (item instanceof NamedAction) {
                    room -= item.implicitHeight;
                    costs[item.priority] = item.extra;
                } else {
                    room -= item === zoomSlider ? zoomSlider.Layout.preferredWidth : Math.ceil(item.implicitWidth);
                }
            }
            const shown = [];
            for (let i = 0; i < costs.length; ++i) {
                if (costs[i] > 0 && room >= costs[i]) {
                    shown[i] = true;
                    room -= costs[i];
                }
            }
            return shown;
        }
        height: 44
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 12
        anchors.rightMargin: 8
        spacing: timelineRoot.compactBar ? 1 : 4
        LabelText {
            visible: timelineRoot.width > 1870
            text: Studio.selectedCount > 1 ? Studio.selectedCount + " selected" : timelineRoot.overview ? "Overview" : "Timeline"
            Hint { text: Theme.panelHints.timeline }
            font.pixelSize: 15
            font.weight: Font.DemiBold
            Layout.rightMargin: 8
        }
        ActionButton {
            objectName: "quickEditButton"
            primary: true
            text: timelineRoot.compactBar ? "AI cut" : "Quick Edit"
            glyph: timelineRoot.compactBar ? "" : "spark"
            accentTone: Theme.violet // The compact caption has no spark to say it is AI.
            hint: "Let Astra watch, hear and edit your film, or make a cut on this device."
            enabled: Studio.ready && !Studio.readOnly && !Studio.busy
            onClicked: timelineRoot.shell.dialogs.cutTools.openQuick()
        }
        ActionButton {
            objectName: "levelsButton"
            text: timelineRoot.width < 1650 ? "Fades" : "Fades & volume"
            hint: timelineRoot.editHint("Fades & volume", "Fade picture and audio independently and set clip volume.")
            enabled: Studio.canTrim && !Studio.busy
            onClicked: timelineRoot.shell.dialogs.cutTools.openLevels()
        }
        NamedAction {
            objectName: "transitionsToggle"
            priority: 8
            glyph: "dissolve"
            caption: "Transitions"
            active: timelineRoot.showTransitions
            hint: "Show or hide the drag-and-drop transitions and fades strip."
            enabled: Studio.ready
            onClicked: timelineRoot.showTransitions = !timelineRoot.showTransitions
        }
        NamedAction {
            objectName: "linkToggleButton"
            priority: 7
            visible: !timelineRoot.veryTight
            readonly property bool isLinked: !!Studio.selectedPart.picture && !!Studio.selectedPart.sound
            glyph: isLinked ? "unlink" : "link"
            caption: (isLinked ? "Unlink" : "Link")
            hint: isLinked ? "Detach audio from video for independent J and L cuts.  ⌘L" : "Link selected video and audio clips together.  ⌘L"
            enabled: Studio.canTrim && !Studio.busy && (isLinked || Studio.canLink)
            onClicked: Studio.linkSelected()
        }
        ActionButton {
            objectName: "linkedEditToggle"
            visible: timelineRoot.width >= 960
            glyph: timelineRoot.linkedEdit ? "link" : "unlink"
            active: timelineRoot.linkedEdit
            hint: timelineRoot.linkedEdit
                  ? "Linked edges on: trimming moves video and audio together (hold " + (Qt.platform.os === "osx" ? "Option" : "Alt") + " to trim just one)."
                  : "Independent J/L edge editing on: drag picture or audio edges separately."
            onClicked: timelineRoot.linkedEdit = !timelineRoot.linkedEdit
        }
        NamedAction {
            objectName: "extendClipButton"
            priority: 6
            visible: !timelineRoot.veryTight
            glyph: "extend"
            caption: "Extend"
            hint: timelineRoot.editHint("Extend footage", "Add extra video frames or ambient audio past a clip edge.")
            enabled: Studio.canTrim && !Studio.busy
            onClicked: timelineRoot.shell.dialogs.extendClip(Studio.selectedId, -1, false, 0)
        }
        NamedAction {
            objectName: "fixShotButton"
            priority: 5
            visible: !timelineRoot.veryTight
            glyph: "mend"
            caption: "Fix shot"
            hint: timelineRoot.editHint("Fix or change this shot", "Smooth out a glitch, or describe a change and let AI edit the shot.  P")
            enabled: Studio.canTrim && !!Studio.selectedPart.picture && !Studio.busy
            onClicked: timelineRoot.shell.dialogs.fixShot(Studio.selectedId)
        }
        ActionButton {
            objectName: "graphicsButton"
            visible: !timelineRoot.veryTight
            glyph: timelineRoot.compactBar ? "layers" : ""
            text: timelineRoot.compactBar ? "" : "Graphics"
            Accessible.name: "Graphics"
            hint: "Describe an animated graphic or choose a template. It sits on its own track above your clips."
            enabled: Studio.ready && !Studio.readOnly
            onClicked: timelineRoot.shell.go("Graphics")
        }
        NamedAction {
            objectName: "trimButton"
            priority: 0
            caption: "Trim"
            glyph: "trim"
            hint: timelineRoot.editHint("Trim", "Set the selected clip’s start and length.  T")
            enabled: Studio.canTrim && !Studio.busy
            onClicked: timelineRoot.shell.dialogs.trim()
        }
        NamedAction {
            objectName: "splitButton"
            priority: 1
            caption: "Split"
            glyph: "split"
            hint: timelineRoot.editHint("Split", Studio.canSplit ? "Split at the playhead.  S" : "Click inside the clip to split it.")
            enabled: Studio.canSplit && !Studio.busy
            onClicked: Studio.splitAt(Studio.player.position)
        }
        NamedAction {
            objectName: "bladeToggle"
            priority: 11
            visible: !timelineRoot.veryTight
            glyph: "blade"
            active: timelineRoot.shell.bladeMode
            caption: "Blade"
            enabled: Studio.ready && !Studio.readOnly && !Studio.busy
            hint: timelineRoot.shell.bladeMode
                  ? "Blade tool active — click any clip to cut. Press A or Esc for Select."
                  : "Blade tool: click any clip to cut at the cursor.  B"
            onClicked: timelineRoot.shell.bladeMode = !timelineRoot.shell.bladeMode
        }
        NamedAction {
            objectName: "openSoundEdges"
            priority: 9
            visible: !timelineRoot.veryTight
            glyph: "audio"
            caption: "Sound edges"
            hint: timelineRoot.editHint("Sound edges", Studio.selectedPart.sound ?
                                            "Start sound earlier or let it continue after the picture." : "Select a clip with sound to adjust its edges.")
            enabled: Studio.canTrim && !!Studio.selectedPart.sound
            onClicked: timelineRoot.shell.dialogs.soundEdges()
        }
        NamedAction {
            objectName: "editAssistant"
            priority: 2
            glyph: "spark"
            caption: "Ask"
            hint: "Ask Aureon: say what to change, then review every step.  ⌘J"
            enabled: Studio.ready && !Studio.busy && !Studio.readOnly
            onClicked: timelineRoot.shell.authoring.edit()
        }
        ActionButton {
            objectName: "addMarker"
            visible: !timelineRoot.tight
            glyph: "marker"
            hint: "Add or remove marker  M"
            active: Studio.hasMarker(Studio.player.position)
            enabled: Studio.ready && !Studio.readOnly
            onClicked: Studio.markAt(Studio.player.position)
        }
        NamedAction {
            objectName: "addKeyframeButton"
            priority: 10
            visible: !timelineRoot.veryTight
            glyph: "diamond"
            caption: "Keyframe"
            hint: timelineRoot.editHint("Add keyframe", "Insert a motion or audio volume keyframe at the playhead.")
            enabled: Studio.canTrim && !Studio.busy && !Studio.player.playing
            onClicked: {
                if (Studio.selectedPart.picture)
                    Studio.addMotionKeyAtPlayhead();
                if (Studio.selectedPart.sound)
                    Studio.addVolumeKeyAtPlayhead();
            }
        }
        ActionButton {
            glyph: "more"
            hint: "More timeline actions"
            onClicked: timelineRoot.showOptions(this, 0, height + 4)
        }
        Item {
            Layout.fillWidth: true
        }
        LabelText {
            visible: timelineRoot.width > 1740 && Studio.occupied
            text: Studio.seconds(Studio.duration) + " s  ·  " + Studio.duration + " frames"
            color: Theme.secondary
            font.pixelSize: 12
            Layout.rightMargin: 9
        }
        NamedAction {
            objectName: "rippleToggle"
            priority: 4
            caption: "Ripple"
            glyph: "trim"
            hint: timelineRoot.ripple ? "Ripple on: trimming and deleting shift later clips to close gaps.  R" : "Ripple off: trimming and deleting leave gaps in place.  R"
            active: timelineRoot.ripple
            onClicked: timelineRoot.shell.ripple = !timelineRoot.ripple
        }
        ActionButton {
            objectName: "snapToggle"
            glyph: "magnet"
            hint: timelineRoot.snapping ? "Snapping on. Hold Shift to bypass.  N" : "Turn snapping on  N"
            active: timelineRoot.snapping
            onClicked: timelineRoot.snapping = !timelineRoot.snapping
        }
        ActionButton {
            objectName: "zoomOut"
            visible: !timelineRoot.tight
            glyph: "minus"
            hint: "Zoom out  −"
            enabled: timelineRoot.zoom > 1
            onClicked: timelineRoot.zoomTo(timelineRoot.zoom / 1.7)
        }
        Slider {
            id: zoomSlider
            objectName: "timelineZoom"
            readonly property string hint: "Adjust the timeline scale. Zoom in for precise edits or out to see more footage."
            Accessible.description: hint
            Hint { text: zoomSlider.hint }
            visible: timelineRoot.width > 980
            enabled: Studio.ready
            from: 0
            to: Math.log2(timelineRoot.maxZoom)
            value: Math.log2(timelineRoot.zoom)
            Accessible.name: "Timeline zoom"
            Layout.preferredWidth: timelineRoot.small ? 68 : 98
            onMoved: timelineRoot.zoomTo(Math.pow(2, value))
            background: Rectangle {
                y: parent.height / 2 - 1
                height: 3
                radius: 2
                x: zoomSlider.leftPadding
                width: zoomSlider.availableWidth
                color: Theme.line
                Rectangle {
                    width: zoomSlider.visualPosition * parent.width
                    height: parent.height
                    radius: parent.radius
                    color: Theme.muted
                }
            }
            handle: Rectangle {
                width: 11
                height: 11
                radius: 6
                x: zoomSlider.leftPadding + zoomSlider.visualPosition * (zoomSlider.availableWidth - width)
                y: (parent.height - height) / 2
                color: zoomSlider.pressed || zoomSlider.visualFocus ? Theme.gold : Theme.text
                Rectangle {
                    visible: zoomSlider.visualFocus
                    anchors.fill: parent
                    anchors.margins: -3
                    radius: 9
                    color: "transparent"
                    border.color: Theme.focus
                }
            }
        }
        ActionButton {
            objectName: "zoomIn"
            visible: !timelineRoot.tight
            glyph: "plus"
            hint: "Zoom in  +"
            enabled: Studio.occupied && timelineRoot.zoom < timelineRoot.maxZoom
            onClicked: timelineRoot.zoomTo(timelineRoot.zoom * 1.7)
        }
        NamedAction {
            objectName: "fitButton"
            priority: 3
            visible: !timelineRoot.tight
            glyph: "fit"
            caption: "Fit"
            hint: "Zoom to fit  ⇧Z / ⌘0"
            onClicked: timelineRoot.fit()
        }
        ActionButton {
            id: heights
            objectName: "trackHeights"
            visible: timelineRoot.width > 1100
            glyph: "tall"
            hint: "Stretch tracks to see and move keyframes. You can also drag the bottom edge of a track, or hold " + (Qt.platform.os === "osx" ? "Option" : "Alt") + " and scroll over it."
            active: timelineRoot.anyStretched
            enabled: Studio.ready
            onClicked: heightMenu.popup(heights, 0, heights.height)
            TrackMenu { id: heightMenu }
        }
        PanelGrip {
            shell: timelineRoot.shell
            panelId: "timeline"
        }
        Tool {
            objectName: "close-timeline"
            visible: !timelineRoot.shell.floatingPanels.includes("timeline")
            small: true
            quiet: true
            implicitWidth: 24
            implicitHeight: 24
            iconSize: 13
            glyph: "close"
            hint: "Close Timeline"
            Accessible.name: "Close Timeline"
            onClicked: timelineRoot.shell.togglePanel("timeline")
        }
    }
    Menu {
        id: options
        objectName: "timelineMenu"
        width: 278
        margins: 8
        height: Math.min(implicitHeight, Math.max(200, (timelineRoot.Window.window?.height || 640) - 16))
        onAboutToShow: {
            Theme.openMenu = options;
            attachMenu.candidates = Studio.linkCandidates(Studio.selectedId);
        }
        onAboutToHide: if (Theme.openMenu === options)
        Theme.openMenu = null
        MenuItem {
            objectName: "closeGap"
            text: timelineRoot.gapFrame >= 0 ? "Close this gap" : "Close gap at playhead"
            Hint { text: "Closes the empty gap at the playhead (or where you right-clicked) by pulling later clips forward." }
            enabled: Studio.ready && !Studio.readOnly && !Studio.busy
            onTriggered: Studio.closeGap(timelineRoot.gapFrame >= 0 ? timelineRoot.gapFrame : Studio.player.position)
        }
        Menu {
            title: "Range"
            width: 240
            MenuItem { text: Theme.keys("Set range in   I"); onTriggered: timelineRoot.shell.dialogs.workbench.mark(true) }
            MenuItem { text: Theme.keys("Set range out   O"); onTriggered: timelineRoot.shell.dialogs.workbench.mark(false) }
            MenuItem { text: Theme.keys("Clear In and Out   ⌥X"); onTriggered: timelineRoot.shell.dialogs.workbench.clearMarks() }
            MenuSeparator {}
            MenuItem { text: "Fill range or generate…"; onTriggered: timelineRoot.shell.dialogs.workbench.show(3,"") }
        }
        MenuItem {
            visible: timelineRoot.veryTight
            height: visible ? implicitHeight : 0
            text: "Blade tool   B"
            checkable: true
            checked: timelineRoot.shell.bladeMode
            enabled: Studio.ready && !Studio.readOnly && !Studio.busy
            onTriggered: timelineRoot.shell.bladeMode = !timelineRoot.shell.bladeMode
        }
        Menu {
            title: "Precision and rhythm"
            width: 260
            MenuItem {
                text: Theme.keys("Slip, slide or roll…   ⇧T")
                enabled: Studio.canTrim
                onTriggered: timelineRoot.shell.dialogs.precision()
            }
            MenuItem {
                text: Theme.keys("Cut to the beat…   ⇧B")
                enabled: Studio.ready && !Studio.readOnly
                onTriggered: timelineRoot.shell.dialogs.rhythm()
            }
            MenuItem {
                text: Theme.keys("Markers and chapters…   ⌥⌘M")
                enabled: Studio.ready
                onTriggered: timelineRoot.shell.dialogs.editMarker()
            }
        }
        MenuItem { text: "Interview and angles…"; onTriggered: timelineRoot.shell.dialogs.workbench.show(2,"") }
        MenuItem { text: "Vertical copy and review…"; onTriggered: timelineRoot.shell.dialogs.workbench.show(5,"") }
        MenuItem {
            visible: timelineRoot.veryTight
            height: visible ? implicitHeight : 0
            text: "Graphics…"
            enabled: Studio.ready && !Studio.readOnly
            onTriggered: timelineRoot.shell.go("Graphics")
        }
        MenuItem {
            visible: timelineRoot.veryTight
            height: visible ? implicitHeight : 0
            text: "Fix or change this shot…   P"
            enabled: Studio.canTrim && !!Studio.selectedPart.picture && !Studio.busy
            onTriggered: timelineRoot.shell.dialogs.fixShot(Studio.selectedId)
        }
        MenuItem {
            visible: timelineRoot.veryTight
            height: visible ? implicitHeight : 0
            text: "Extend footage…"
            enabled: Studio.canTrim && !Studio.busy
            onTriggered: timelineRoot.shell.dialogs.extendClip(Studio.selectedId, -1, false, 0)
        }
        MenuItem {
            visible: timelineRoot.width < 960
            height: visible ? implicitHeight : 0
            text: timelineRoot.linkedEdit ? "Switch to independent J/L edges" : "Switch to linked edges"
            onTriggered: timelineRoot.linkedEdit = !timelineRoot.linkedEdit
        }
        TrackMenu {}
        MenuItem {
            text: timelineRoot.showTransitions ? "Hide transitions tray" : "Show transitions tray"
            enabled: Studio.ready
            onTriggered: timelineRoot.showTransitions = !timelineRoot.showTransitions
        }
        MenuItem {
            visible: timelineRoot.tight
            height: visible ? implicitHeight : 0
            text: "Toggle marker"
            enabled: Studio.ready && !Studio.readOnly
            onTriggered: Studio.markAt(Studio.player.position)
        }
        MenuItem {
            visible: timelineRoot.tight
            height: visible ? implicitHeight : 0
            text: "Zoom out"
            enabled: timelineRoot.zoom > 1
            onTriggered: timelineRoot.zoomTo(timelineRoot.zoom / 1.7)
        }
        MenuItem {
            visible: timelineRoot.tight
            height: visible ? implicitHeight : 0
            text: "Zoom in"
            enabled: Studio.occupied && timelineRoot.zoom < timelineRoot.maxZoom
            onTriggered: timelineRoot.zoomTo(timelineRoot.zoom * 1.7)
        }
        MenuItem {
            visible: timelineRoot.tight
            height: visible ? implicitHeight : 0
            text: "Zoom to fit"
            onTriggered: timelineRoot.fit()
        }
        MenuItem {
            objectName: "copyClip"
            text: Theme.keys("Copy   ⌘C")
            Hint { text: "Copy this clip with its color, titles and sound settings." }
            enabled: Studio.selected
            onTriggered: Studio.copySelected()
        }
        MenuItem {
            objectName: "pasteClip"
            text: Theme.keys("Paste at playhead   ⌘V")
            Hint { text: "Insert the copied clip at the playhead and move later clips to make room." }
            enabled: Studio.canPaste && !Studio.readOnly && !Studio.busy
            onTriggered: Studio.paste()
        }
        MenuItem {
            objectName: "duplicateClip"
            text: Theme.keys("Duplicate clip   ⌘D")
            Hint { text: "Place a copy right after this clip." }
            enabled: Studio.canTrim && !Studio.busy
            onTriggered: Studio.duplicateSelected()
        }
        Menu {
            title: "Match color"
            width: 252
            MenuItem {
                objectName: "pasteColor"
                text: Theme.keys("Use the copied clip’s color")
                Hint { text: "Give this clip the color settings of the clip you copied." }
                enabled: Studio.canPaste && Studio.canTrim && !!Studio.selectedPart.picture && !Studio.busy
                onTriggered: Studio.pasteGrade(false)
            }
            MenuItem {
                objectName: "pasteColorAll"
                text: Theme.keys("Use it on every clip")
                Hint { text: "Give every picture in this cut the color settings of the clip you copied." }
                enabled: Studio.canPaste && !Studio.readOnly && !Studio.busy
                onTriggered: Studio.pasteGrade(true)
            }
        }
        MenuSeparator {}
        MenuItem {
            objectName: "trimHead"
            text: Theme.keys("Trim start to playhead   Q")
            Hint { text: "Remove the part of this clip before the playhead." }
            enabled: Studio.canTrim && !Studio.busy
            onTriggered: Studio.trimToPlayhead(true, timelineRoot.ripple)
        }
        MenuItem {
            objectName: "trimTail"
            text: Theme.keys("Trim end to playhead   W")
            Hint { text: "Remove the part of this clip after the playhead." }
            enabled: Studio.canTrim && !Studio.busy
            onTriggered: Studio.trimToPlayhead(false, timelineRoot.ripple)
        }
        MenuItem {
            text: "Move to frame or lane…"
            Hint { text: "Set the exact start frame and destination track for the selected clip." }
            enabled: Studio.canTrim
            onTriggered: timelineRoot.shell.dialogs.moveClip()
        }
        MenuItem {
            visible: Studio.canTrim && !!Studio.selectedPart.picture && !!Studio.selectedPart.sound
            height: visible ? implicitHeight : 0
            text: Theme.keys("Unlink audio from video   ⌘L")
            Hint { text: "Detach the linked audio so you can move or trim it independently." }
            enabled: Studio.canTrim && !!Studio.selectedPart.picture && !!Studio.selectedPart.sound && !Studio.busy
            onTriggered: Studio.separateSound()
        }
        MenuItem {
            visible: Studio.canTrim && !(!!Studio.selectedPart.picture && !!Studio.selectedPart.sound)
            height: visible ? implicitHeight : 0
            text: Theme.keys("Link audio and video   ⌘L")
            Hint { text: "Attach this clip to the nearest matching video or audio clip." }
            enabled: Studio.canLink && !Studio.busy
            onTriggered: Studio.linkSelected()
        }
        Menu {
            id: attachMenu
            title: "Attach to…"
            width: 240
            property var candidates: []
            enabled: candidates.length > 0 && Studio.canTrim && !Studio.busy
                     && !(!!Studio.selectedPart.picture && !!Studio.selectedPart.sound)
            Instantiator {
                model: attachMenu.candidates
                delegate: MenuItem {
                    required property var modelData
                    text: modelData.title + "  (" + (modelData.audio ? "A" : "V") + (modelData.lane + 1) + ")"
                    onTriggered: Studio.linkClips(Studio.selectedId, modelData.id)
                }
                onObjectAdded: (index, object) => attachMenu.insertItem(index, object)
                onObjectRemoved: (index, object) => attachMenu.removeItem(object)
            }
        }
        MenuItem {
            objectName: "fixShotItem"
            text: "Fix or change this shot…   P"
            Hint { text: "Smooth out a glitch, or describe a change and let AI edit the shot." }
            enabled: Studio.canTrim && !!Studio.selectedPart.picture && !Studio.busy
            onTriggered: timelineRoot.shell.dialogs.fixShot(Studio.selectedId)
        }
        MenuItem {
            text: "Extend footage…"
            Hint { text: "Add extra video frames or ambient audio beyond the original edge." }
            enabled: Studio.canTrim && !Studio.busy
            onTriggered: timelineRoot.shell.dialogs.extendClip(Studio.selectedId, -1, false, 0)
        }
        Menu {
            title: "Fades and transitions"
            width: 240
            enabled: Studio.canTrim && !Studio.busy
            MenuItem { text: "A/V fade in (½ s)"; onTriggered: Studio.applyTransition(Studio.selectedId, "av-fade-in", "start", Math.round(Studio.fps * 0.5)) }
            MenuItem { text: "A/V fade out (½ s)"; onTriggered: Studio.applyTransition(Studio.selectedId, "av-fade-out", "end", Math.round(Studio.fps * 0.5)) }
            MenuItem { text: "A/V dissolve (½ s)"; onTriggered: Studio.applyTransition(Studio.selectedId, "av-dissolve", "cut", Math.round(Studio.fps * 0.5)) }
            MenuSeparator {}
            MenuItem { text: "Video fade in (½ s)"; onTriggered: Studio.applyTransition(Studio.selectedId, "video-fade-in", "start", Math.round(Studio.fps * 0.5)) }
            MenuItem { text: "Video fade out (½ s)"; onTriggered: Studio.applyTransition(Studio.selectedId, "video-fade-out", "end", Math.round(Studio.fps * 0.5)) }
            MenuItem { text: "Video dissolve (½ s)"; onTriggered: Studio.applyTransition(Studio.selectedId, "video-dissolve", "cut", Math.round(Studio.fps * 0.5)) }
            MenuSeparator {}
            MenuItem { text: "Audio fade in (½ s)"; onTriggered: Studio.applyTransition(Studio.selectedId, "audio-fade-in", "start", Math.round(Studio.fps * 0.5)) }
            MenuItem { text: "Audio fade out (½ s)"; onTriggered: Studio.applyTransition(Studio.selectedId, "audio-fade-out", "end", Math.round(Studio.fps * 0.5)) }
            MenuItem { text: "Audio crossfade (½ s)"; onTriggered: Studio.applyTransition(Studio.selectedId, "audio-crossfade", "cut", Math.round(Studio.fps * 0.5)) }
        }
        Menu {
            title: "Keyframes and audio"
            width: 240
            enabled: Studio.canTrim && !Studio.busy
            MenuItem {
                text: "Add audio volume keyframe"
                enabled: Studio.canTrim && !!Studio.selectedPart.sound && !Studio.busy
                onTriggered: Studio.addVolumeKeyAtPlayhead()
            }
            MenuItem {
                text: "Add video motion keyframe"
                enabled: Studio.canTrim && !!Studio.selectedPart.picture && !Studio.busy
                onTriggered: Studio.addMotionKeyAtPlayhead()
            }
            MenuSeparator {}
            MenuItem {
                text: "Level clip audio"
                Hint { text: "Normalize volume and add editable keyframes to balance soft drop-offs." }
                enabled: Studio.canTrim && !!Studio.selectedPart.sound && !Studio.busy
                onTriggered: Studio.levelClipAudio(Studio.selectedId)
            }
        }
        MenuItem {
            text: "Close gaps when trimming"
            Hint { text: "Shift later clips to follow the trimmed clip automatically." }
            checkable: true
            checked: timelineRoot.ripple
            onTriggered: timelineRoot.shell.ripple = !timelineRoot.ripple
        }
        MenuSeparator {}
        MenuItem {
            text: "Remove and close gap"
            Hint { text: "Delete the selected clip from this cut and move later clips earlier." }
            enabled: Studio.canTrim
            onTriggered: Studio.removeSelected(true)
        }
        MenuItem {
            text: "Remove and leave gap"
            Hint { text: "Delete this clip from the cut without moving later clips." }
            enabled: Studio.canTrim
            onTriggered: Studio.removeSelected(false)
        }
        MenuSeparator {}
        MenuItem {
            text: "Duplicate this cut…"
            Hint { text: "Create another editable sequence and preserve the current version." }
            enabled: !Studio.readOnly
            onTriggered: timelineRoot.shell.dialogs.duplicate()
        }
    }
    Rectangle {
        y: tools.height
        width: parent.width
        height: 1
        color: Theme.line
    }
    TransitionsTray {
        id: inlineTray
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: tools.bottom
        anchors.topMargin: 1
        visible: timelineRoot.showTransitions
        height: visible ? 66 : 0
        horizontal: true
        shell: timelineRoot.shell
        linkHandles: timelineRoot.shell.linkFadeHandles
        onLinkHandlesToggled: linked => timelineRoot.shell.linkFadeHandles = linked
    }
    Item {
        id: headers
        anchors.top: inlineTray.bottom
        anchors.bottom: parent.bottom
        width: timelineRoot.gutter
        clip: true
        StretchWheel {}
        Repeater {
            model: timelineRoot.trackList
            Item {
                id: label
                required property var modelData
                readonly property var row: modelData
                width: timelineRoot.gutter
                height: timelineRoot.heightFor(row.audio, row.lane)
                y: timelineRoot.yFor(row.audio, row.lane) - lanes.contentY
                // Stay in view while a tall track is scrolled.
                readonly property real shownTop: Math.max(0, timelineRoot.rulerHeight - y)
                readonly property real shownEnd: Math.min(height, headers.height - y)
                readonly property real available: shownEnd - shownTop
                readonly property int titleHeight: row.label && available >= 37 ? 13 : 0
                readonly property bool live: timelineRoot.plays(row)
                readonly property color ink: live ? Theme.trackInk(row.audio, row.color) : Theme.muted
                Rectangle {
                    width: parent.width
                    height: parent.height
                    opacity: label.live ? 1 : .45
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: Qt.tint(Theme.tools, Qt.alpha(label.ink, .12)) }
                        GradientStop { position: .6; color: Theme.soft }
                        GradientStop { position: 1; color: Theme.soft }
                    }
                }
                Rectangle {
                    width: 3
                    height: parent.height
                    color: label.ink
                    opacity: label.live ? 1 : .5
                }
                LabelText {
                    objectName: "trackLabel" + label.row.code
                    visible: label.titleHeight > 0
                    height: label.titleHeight
                    y: controls.y - height
                    x: timelineRoot.headerInset
                    width: parent.width - x - 6
                    font.pixelSize: 11
                    font.weight: Font.Medium
                    text: label.row.label || ""
                    color: label.live ? Theme.text : Theme.muted
                }
                Row {
                    id: controls
                    visible: label.available >= 19
                    x: timelineRoot.headerInset - (timelineRoot.small ? 6 : 10)
                    height: Math.max(18, Math.min(30, label.available - label.titleHeight - 4))
                    y: Math.round(label.shownTop + Math.max(0, label.available - height + label.titleHeight - 4) / 2)
                    spacing: 0
                    ActionButton {
                        objectName: "trackOptions" + label.row.code
                        height: controls.height
                        padding: 0
                        width: timelineRoot.small ? 27 : 36
                        font.weight: Font.DemiBold
                        font.pixelSize: 11
                        text: label.row.code
                        tint: label.ink
                        Accessible.name: label.row.name + " track settings"
                        hint: label.row.name + "  ·  Name, color, select, reorder or remove this track."
                        onClicked: timelineRoot.shell.dialogs.trackOptions(label.row)
                    }
                    ActionButton {
                        text: label.row.audio ? "M" : "V"
                        height: controls.height
                        hint: label.row.audio ? "Mute track" : "Toggle track visibility"
                        active: label.row.muted
                        enabled: !Studio.readOnly && Studio.occupied
                        onClicked: Studio.toggleTrack(label.row.audio, label.row.lane, "mute")
                    }
                    ActionButton {
                        text: "S"
                        height: controls.height
                        hint: "Solo this track"
                        active: label.row.solo
                        enabled: !Studio.readOnly && Studio.occupied
                        onClicked: Studio.toggleTrack(label.row.audio, label.row.lane, "solo")
                    }
                    ActionButton {
                        objectName: (label.row.audio ? "audioLock" : "videoLock") + (label.row.lane || "")
                        height: controls.height
                        glyph: active ? "locked" : "unlocked"
                        active: label.row.locked
                        iconSize: 15
                        hint: (active ? "Unlock " : "Lock ") + label.row.name
                        enabled: !Studio.readOnly && Studio.occupied
                        onClicked: Studio.toggleTrack(label.row.audio, label.row.lane, "lock")
                    }
                }
                MouseArea {
                    id: grip
                    objectName: "resize" + timelineRoot.rowName(label.row.audio, label.row.lane)
                    y: parent.height - 4
                    width: parent.width
                    height: 9
                    hoverEnabled: true
                    preventStealing: true
                    cursorShape: Qt.SizeVerCursor
                    Accessible.role: Accessible.Slider
                    Accessible.name: "Height of track " + label.row.name
                    property real origin: 0
                    property real pointer: 0
                    property int before: 0
                    property int pushed: 0
                    function stretch() {
                        const moved = pointer - origin + pushed;
                        if (!moved)
                            return;
                        timelineRoot.setTrackHeight(label.row.audio, label.row.lane, before + moved);
                        lanes.contentY = Math.max(lanes.contentY, Math.min(lanes.contentHeight - lanes.height, label.y + lanes.contentY + label.height + 14 - lanes.height));
                    }
                    onPressed: event => {
                        origin = pointer = mapToItem(headers, event.x, event.y).y;
                        before = timelineRoot.rowHeight(label.row.audio, label.row.lane);
                        pushed = 0;
                    }
                    onPositionChanged: event => {
                        if (!pressed)
                            return;
                        pointer = mapToItem(headers, event.x, event.y).y;
                        stretch();
                    }
                    // The timeline often ends at the edge of the screen. Holding there keeps stretching.
                    Timer {
                        interval: 16
                        repeat: true
                        running: grip.pressed && grip.pointer > Math.max(grip.origin + 4, headers.height - 8)
                        onTriggered: {
                            grip.pushed += 5;
                            grip.stretch();
                        }
                    }
                    onDoubleClicked: timelineRoot.toggleTrack(label.row.audio, label.row.lane)
                    Rectangle {
                        anchors.centerIn: parent
                        width: grip.containsMouse || grip.pressed ? parent.width : 26
                        height: 2
                        radius: 1
                        color: grip.containsMouse || grip.pressed ? Theme.gold : Theme.grip
                    }
                    Hint {
                        enabled: !grip.pressed
                        text: "Drag to stretch " + label.row.name + ". Double-click for a tall track, and again to go back."
                    }
                }
            }
        }
        Repeater {
            model: timelineRoot.graphicRows
            Item {
                id: graphicLabel
                required property int index
                y: timelineRoot.graphicY(index) - lanes.contentY
                height: timelineRoot.graphicHeight - 3
                width: timelineRoot.gutter - 1
                LabelText {
                    x: timelineRoot.headerInset
                    height: parent.height
                    text: "G" + (graphicLabel.index + 1)
                    color: Theme.violet
                    font.weight: Font.DemiBold
                    Hint { text: "Graphics track. It is see-through: only the graphics on it cover your clips." }
                }
                ActionButton {
                    objectName: "addGraphic"
                    visible: graphicLabel.index === 0 && graphicLabel.y >= timelineRoot.rulerHeight - 6
                    anchors.right: parent.right
                    anchors.rightMargin: timelineRoot.small ? 8 : 14
                    implicitHeight: parent.height
                    glyph: "plus"
                    text: "Add"
                    iconSize: 12
                    hint: "Describe a graphic or choose a template. It lands at the playhead."
                    enabled: Studio.ready && !Studio.readOnly
                    onClicked: {
                        Graphics.select("");
                        timelineRoot.shell.go("Graphics");
                    }
                }
            }
        }
        Rectangle {
            width: parent.width
            height: timelineRoot.rulerHeight
            color: Theme.tools
            Row {
                anchors.centerIn: parent
                spacing: 3
                Repeater {
                    model: [false, true]
                    Tool {
                        required property bool modelData
                        readonly property bool full: modelData ? timelineRoot.soundCount >= Studio.soundTracks
                                                               : timelineRoot.videoCount >= Studio.pictureTracks
                        objectName: modelData ? "addAudioTrack" : "addVideoTrack"
                        width: Math.floor((timelineRoot.gutter - 9) / 2)
                        height: 25
                        small: true
                        font.pixelSize: timelineRoot.gutter < 140 ? 11 : 12
                        font.weight: Font.DemiBold
                        iconSize: 14
                        text: modelData ? "Audio" : "Video"
                        glyph: "plus"
                        tint: Theme.trackInk(modelData, 0)
                        Accessible.name: modelData ? "Add audio track" : "Add video track"
                        hint: full ? "Track limit reached." : modelData ? "Add an empty audio track below the mix."
                                                                        : "Add an empty video track above the picture."
                        enabled: Studio.editing && !Studio.readOnly && !Studio.busy && !full
                        onClicked: timelineRoot.addTrack(modelData)
                    }
                }
            }
        }
        Rectangle {
            anchors.right: parent.right
            width: 1
            height: parent.height
            color: Theme.line
        }
    }
    Flickable {
        id: lanes
        objectName: "lanes"
        anchors.left: parent.left
        anchors.leftMargin: timelineRoot.gutter
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.top: inlineTray.bottom
        anchors.topMargin: 0
        anchors.bottom: parent.bottom
        clip: true
        contentWidth: Math.max(width, (width - 2 * timelineRoot.inset) * timelineRoot.zoom + 2 * timelineRoot.inset)
        contentHeight: Math.max(height, timelineRoot.rows.end + 9)
        boundsBehavior: Flickable.StopAtBounds
        interactive: !timelineRoot.dragPart
        onContentXChanged: {
            if (!redraw.running)
            redraw.start();
            ruler.requestPaint();
        }
        ScrollBar.horizontal: ScrollBar {
            policy: timelineRoot.zoom > 1 ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
        }
        ScrollBar.vertical: ScrollBar {}
        // One handler per key: a handler with both would wait for both to be held.
        ZoomWheel { acceptedModifiers: Qt.ControlModifier }
        ZoomWheel { acceptedModifiers: Qt.MetaModifier }
        StretchWheel {}
        PinchHandler {
            target: null
            property real startZoom: 1
            onActiveChanged: if (active) startZoom = timelineRoot.zoom
            onActiveScaleChanged: if (active && Studio.occupied) timelineRoot.zoomTo(startZoom * activeScale)
        }
        Repeater {
            model: timelineRoot.trackList
            Rectangle {
                required property var modelData
                width: lanes.contentWidth
                y: timelineRoot.yFor(modelData.audio, modelData.lane)
                height: timelineRoot.heightFor(modelData.audio, modelData.lane)
                color: Theme.surround
            }
        }
        MouseArea {
            objectName: "scrub"
            Hint { text: "Click or drag to move the playhead. Click an empty lane to clear the selection." }
            width: lanes.contentWidth
            height: lanes.contentHeight - 7
            preventStealing: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onPressed: event => {
                timelineRoot.takeKeys();
                if (event.button === Qt.RightButton)
                    return timelineRoot.showOptions(this, event.x, event.y, timelineRoot.frameAt(event.x));
                if (event.y > lanes.contentY + timelineRoot.rulerHeight)
                { Studio.select(false); Graphics.select(""); }
                timelineRoot.seek(event.x);
            }
            onPositionChanged: event => {
                if (pressedButtons & Qt.LeftButton)
                timelineRoot.seek(event.x);
            }
        }
        LabelText {
            x: 26
            y: timelineRoot.rulerHeight
            height: timelineRoot.pictureHeight
            visible: !Studio.occupied
            text: "Add a clip or drag one here"
            color: Theme.muted
        }
        CutOverview {
            id: overview
            objectName: "overview"
            z: 1
            visible: timelineRoot.overview
            x: lanes.contentX
            y: timelineRoot.tracksTop
            width: lanes.width
            height: lanes.contentHeight - y
            offset: timelineRoot.inset - x
            frameWidth: timelineRoot.unit
            parts: visible ? timelineRoot.tiles : []
            selectedClip: Studio.selectedId
            selectedClips: Studio.selectedIds
            highlight: Theme.gold
            rows: {
                if (!visible) return {};
                const result = {};
                for (const track of timelineRoot.trackList) {
                    const key = timelineRoot.rowName(track.audio, track.lane);
                    const ink = Theme.trackInk(track.audio, track.color);
                    const fill = Qt.tint(Theme.tools, Qt.alpha(ink, Theme.strongContrast ? .43 : .30));
                    result[key] = Object.assign({}, timelineRoot.rows[key], {fill: fill, edge: ink});
                }
                return result;
            }
            rowsTop: timelineRoot.tracksTop
            Accessible.role: Accessible.Graphic
            Accessible.name: "Timeline overview. Click a clip to select. Double-click to zoom in."
            Hint { text: overview.Accessible.name }
            MouseArea {
                anchors.fill: parent
                onPressed: event => {
                    timelineRoot.takeKeys();
                    const id = overview.clipAt(event.x, event.y);
                    if (id) {
                        if (event.modifiers & Qt.ControlModifier)
                            Studio.toggleClipSelection(id);
                        else if (event.modifiers & Qt.ShiftModifier)
                            Studio.selectRangeTo(id);
                        else
                            Studio.selectClip(id);
                    } else {
                        { Studio.select(false); Graphics.select(""); }
                    }
                    timelineRoot.seek(event.x + lanes.contentX);
                }
                onDoubleClicked: timelineRoot.zoomTo(Math.max(timelineRoot.zoom * 3, Studio.clipCount / 20))
            }
        }
        Repeater {
            model: timelineRoot.overview ? [] : timelineRoot.tiles
            ClipBar {
                timing: timelineRoot
            }
        }
        // One veil per silent track, so clips need no state of their own.
        Repeater {
            model: timelineRoot.trackList
            Rectangle {
                required property var modelData
                objectName: "veil" + modelData.code
                visible: !timelineRoot.plays(modelData)
                z: 3
                x: lanes.contentX
                y: timelineRoot.yFor(modelData.audio, modelData.lane)
                width: lanes.width
                height: timelineRoot.heightFor(modelData.audio, modelData.lane)
                color: Qt.alpha(Theme.surround, .6)
            }
        }
        Repeater {
            model: Film.clipWork
            ClipProgress {
                timing: timelineRoot
                z: 4
            }
        }
        GraphicTracks {
            timing: timelineRoot
            z: 2
        }
        Canvas {
            id: ruler
            objectName: "timelineRuler"
            Hint { text: "Click or drag along the ruler to preview a moment. Press M to add a marker." }
            z: 5
            x: lanes.contentX
            y: lanes.contentY
            width: lanes.width
            height: timelineRoot.rulerHeight
            readonly property real pixels: Studio.extent ? timelineRoot.unit * Studio.fps : (lanes.width - 28) / 10
            readonly property int fps: Math.max(1, Math.round(Studio.fps))
            readonly property real framePixels: pixels / fps
            readonly property var finish: [Theme.tools, Theme.line, Theme.grip, Theme.secondary, Theme.muted]
            onPixelsChanged: requestPaint()
            onFinishChanged: requestPaint()
            // The shortest round interval whose labels have room.
            function secondsPerLabel() {
                const steps = [1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 900, 1800, 3600, 7200, 14400, 43200, 86400];
                return steps.find(s => pixels * s >= 64) ?? steps[steps.length - 1];
            }
            // The fewest whole frames that divide a second evenly and are this wide. 0 when none are.
            function framesPerMark(room) {
                for (let n = 1; n < fps; ++n)
                    if (fps % n === 0 && n * framePixels >= room)
                        return n;
                return 0;
            }
            function clock(sec) {
                if (sec < 60)
                    return sec + "s";
                const two = n => String(n).padStart(2, "0");
                const hours = Math.floor(sec / 3600), minutes = Math.floor(sec / 60) % 60;
                return (hours ? hours + ":" + two(minutes) : minutes) + ":" + two(sec % 60);
            }
            onPaint: {
                const ctx = getContext("2d");
                ctx.fillStyle = Theme.tools;
                ctx.fillRect(0, 0, width, height);
                ctx.fillStyle = Theme.line;
                ctx.fillRect(0, height - 1, width, 1);
                if (pixels <= 0)
                    return;
                const face = "px " + (Qt.platform.os === "osx" ? "SF Pro Text, Helvetica Neue" : "sans-serif");
                const step = secondsPerLabel(), span = pixels * step;
                // Between labels: frames when a second is wide enough, otherwise even parts of the interval.
                const minor = step === 1 ? framesPerMark(framePixels >= 6 ? 6 : 12) : 0;
                const named = pixels >= 184 ? framesPerMark(46) : 0; // Room for four or more.
                const parts = minor ? fps / minor : ({ 1: 4, 2: 4, 15: 3, 30: 6, 60: 6, 120: 4 })[step] ?? 5;
                ctx.textBaseline = "middle";
                for (let i = Math.max(0, Math.floor((x - timelineRoot.inset) / span)); i * span < width + x; ++i) {
                    const from = timelineRoot.inset + i * span - x, at = Math.round(from);
                    ctx.fillStyle = Theme.grip;
                    ctx.fillRect(at, 5, 1, height - 6);
                    ctx.font = "11" + face;
                    ctx.fillStyle = Theme.secondary;
                    const label = clock(i * step);
                    // A label that would be cut off waits until it fits.
                    if (at + 5 + ctx.measureText(label).width <= width)
                        ctx.fillText(label, at + 5, 10);
                    ctx.font = "10" + face;
                    for (let j = 1; j < parts; ++j) {
                        const mark = Math.round(from + span * j / parts);
                        if (mark < -40 || mark > width)
                            continue;
                        const frame = j * minor, tall = named ? frame % named === 0 : j * 2 === parts;
                        ctx.fillStyle = Theme.grip;
                        ctx.fillRect(mark, tall ? 23 : 27, 1, height - 1 - (tall ? 23 : 27));
                        if (named && tall && mark + 4 + ctx.measureText(frame + "f").width <= width) {
                            ctx.fillStyle = Theme.muted;
                            ctx.fillText(frame + "f", mark + 4, 10);
                        }
                    }
                }
            }
            MouseArea {
                anchors.fill: parent
                preventStealing: true
                onPressed: event => {
                    timelineRoot.takeKeys();
                    timelineRoot.seek(event.x + lanes.contentX);
                }
                onPositionChanged: event => {
                    if (pressed)
                    timelineRoot.seek(event.x + lanes.contentX);
                }
            }
        }
        // Dense beat grids should cost no more display objects than the ruler has room for.
        Repeater {
            model: {
                const visibleMarks = [];
                const cues = timelineRoot.cues;
                let first = 0, end = cues.length;
                while (first < end) {
                    const mid = (first + end) >> 1;
                    if (timelineRoot.inset + cues[mid].frame * timelineRoot.unit < lanes.contentX)
                        first = mid + 1;
                    else
                        end = mid;
                }
                for (let i = first; i < cues.length; ++i) {
                    const cue = cues[i];
                    const x = timelineRoot.inset + cue.frame * timelineRoot.unit - lanes.contentX;
                    if (x > lanes.width) break;
                    const previous = visibleMarks[visibleMarks.length - 1];
                    if (!previous || (cue.frame - previous.frame) * timelineRoot.unit >= 10)
                        visibleMarks.push(cue);
                    else if (cue.name && !previous.name)
                        visibleMarks[visibleMarks.length - 1] = cue;
                }
                return visibleMarks.map((cue, index) => {
                    const next = visibleMarks[index + 1];
                    const space = next ? (next.frame - cue.frame) * timelineRoot.unit :
                            lanes.width + lanes.contentX - timelineRoot.inset - cue.frame * timelineRoot.unit;
                    // Captions never need more. An open end would change with every scrolled pixel.
                    return {cue: cue, space: Math.min(192, Math.floor(space))};
                });
            }
            Item {
                id: mark
                required property var modelData
                readonly property var cue: modelData.cue
                readonly property color tint: Theme.trackInk(true, cue.color)
                z: 6
                x: timelineRoot.inset + cue.frame * timelineRoot.unit - 5
                y: lanes.contentY + 18
                width: caption.visible ? caption.x + caption.width : 13
                height: 14
                // A flag planted on its exact frame. Diamonds are left to keyframes.
                Rectangle {
                    x: 5
                    width: 2
                    height: parent.height - 1
                    color: mark.tint
                }
                Rectangle {
                    visible: !caption.visible
                    x: 6
                    width: 7
                    height: 7
                    radius: 1
                    color: mark.tint
                }
                Rectangle {
                    id: caption
                    visible: !!mark.cue.name && mark.modelData.space >= 48
                    x: 6
                    height: parent.height - 2
                    width: Math.max(0, Math.min(180, words.implicitWidth + 12, mark.modelData.space - 10))
                    radius: 2
                    color: Qt.tint(Theme.tools, Qt.alpha(mark.tint, .24))
                    LabelText {
                        id: words
                        objectName: "cueLabel" + mark.cue.frame
                        anchors.fill: parent
                        anchors.leftMargin: 6
                        anchors.rightMargin: 5
                        font.pixelSize: 10
                        font.weight: Font.Medium
                        text: mark.cue.name
                        color: Theme.text
                    }
                }
                Hint { text: (mark.cue.name || "Marker") + " · " + mark.cue.time + "  ·  Right-click to edit" }
                TapHandler {
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onTapped: (event, button) => {
                        if (button === Qt.RightButton)
                            timelineRoot.shell.dialogs.editMarker(mark.cue.frame);
                        else
                            Studio.player.seek(Math.min(Studio.duration - 1, mark.cue.frame));
                    }
                }
            }
        }
        Rectangle {
            id: inOutBar
            readonly property var wb: timelineRoot.shell.dialogs.workbench
            visible: Studio.ready && wb.sequence === Studio.sequenceId && wb.markIn >= 0 && wb.markOut > wb.markIn
            z: 6
            x: timelineRoot.inset + wb.markIn * timelineRoot.unit
            y: lanes.contentY + timelineRoot.rulerHeight - 4
            width: Math.max(2, (wb.markOut - wb.markIn) * timelineRoot.unit)
            height: 4
            radius: 2
            color: Qt.alpha(Theme.gold, .72)
        }
        Item {
            objectName: "playhead"
            Hint { text: "The playhead is the frame currently shown in the viewer." }
            z: 7
            x: timelineRoot.playX - 1
            y: lanes.contentY + 21
            width: 2
            height: lanes.height - 27
            visible: Studio.ready && !timelineRoot.dragPart
            // Porcelain, so it never reads as part of a champagne selection. A dark edge keeps it
            // crisp over bright pictures.
            Rectangle {
                x: -1
                width: 4
                height: parent.height
                color: Qt.alpha(Theme.surround, .55)
            }
            Rectangle {
                width: 2
                height: parent.height
                color: Theme.text
            }
            Rectangle {
                x: -3
                y: 4
                width: 8
                height: 8
                rotation: 45
                color: Theme.text
            }
            Rectangle {
                x: -5
                y: -1
                width: 12
                height: 9
                radius: 2
                color: Theme.text
            }
        }
        Rectangle {
            visible: timelineRoot.magnet >= 0
            x: timelineRoot.inset + timelineRoot.magnet * timelineRoot.unit
            y: lanes.contentY
            z: 8
            width: 2
            height: lanes.height
            color: Theme.gold
        }
        Rectangle {
            visible: !!timelineRoot.dragPart
            z: 9
            x: Math.max(lanes.contentX + 2, Math.min(lanes.contentX + lanes.width - width, timelineRoot.pointer + timelineRoot.delta
                                                     * timelineRoot.unit - width * .5))
            width: deltaText.implicitWidth + 18
            height: 26
            y: lanes.contentY + 3
            radius: 5
            color: Theme.gold
            LabelText {
                id: deltaText
                anchors.centerIn: parent
                color: Theme.ink
                font.weight: Font.DemiBold
                text: timelineRoot.dragNote()
            }
        }
        Rectangle {
            visible: !!timelineRoot.fadeDrag || !!timelineRoot.dissolveDrag || !!timelineRoot.volumeDrag || !!timelineRoot.motionKeyDrag
            z: 10
            y: lanes.contentY + 4
            x: lanes.contentX + (lanes.width - width) * 0.5
            width: fadeBadgeText.implicitWidth + 20
            height: 24
            radius: 5
            color: "#e614161a"
            border.width: 1
            border.color: (timelineRoot.fadeDrag?.audio || timelineRoot.dissolveDrag?.audio || !!timelineRoot.volumeDrag) ? Theme.teal : Theme.gold
            LabelText {
                id: fadeBadgeText
                anchors.centerIn: parent
                font.family: Theme.mono
                font.pixelSize: 11
                color: (timelineRoot.fadeDrag?.audio || timelineRoot.dissolveDrag?.audio || !!timelineRoot.volumeDrag) ? Theme.teal : Theme.focus
                text: {
                    if (timelineRoot.volumeDrag) {
                        const v = timelineRoot.volumeDrag;
                        return (v.isKey ? "Volume key  ·  " + v.frame + "f  ·  " : "Audio level  ·  ")
                               + Theme.gainLabel(v.gain);
                    }
                    if (timelineRoot.motionKeyDrag) {
                        const m = timelineRoot.motionKeyDrag;
                        return "Motion key  ·  " + m.frame + "f";
                    }
                    if (timelineRoot.fadeDrag) {
                        const d = timelineRoot.fadeDrag;
                        const scope = d.both ? "A/V" : d.audio ? "Audio" : "Video";
                        return scope + (d.isIn ? " fade in  ·  " : " fade out  ·  ")
                               + (d.frames / Math.max(1, Studio.fps)).toFixed(2) + " s (" + d.frames + " f)";
                    }
                    if (timelineRoot.dissolveDrag) {
                        const d = timelineRoot.dissolveDrag;
                        return (d.audio ? "Audio crossfade  ·  " : "Dissolve  ·  ")
                               + (d.frames / Math.max(1, Studio.fps)).toFixed(2) + " s (" + d.frames + " f)";
                    }
                    return "";
                }
            }
        }
    }
    Rectangle {
        z: 115
        visible: !!timelineRoot.shell.draggingTransition && timelineRoot.shell.transitionDragWindow === timelineRoot.Window.window
                 && timelineRoot.Window.window !== timelineRoot.shell
        x: Math.max(8, Math.min(timelineRoot.width - width - 8,
                                timelineRoot.mapFromItem(null, timelineRoot.shell.transitionDragScenePos.x, timelineRoot.shell.transitionDragScenePos.y).x + 14))
        y: Math.max(8, Math.min(timelineRoot.height - height - 8,
                                timelineRoot.mapFromItem(null, timelineRoot.shell.transitionDragScenePos.x, timelineRoot.shell.transitionDragScenePos.y).y - 16))
        width: floatGhostLabel.implicitWidth + 24
        height: 30
        radius: 7
        color: "#e61d2129"
        border.width: 1.5
        border.color: timelineRoot.shell.draggingTransition?.group === "audio" ? Theme.teal : Theme.gold
        LabelText {
            id: floatGhostLabel
            anchors.centerIn: parent
            font.pixelSize: 12
            font.weight: Font.DemiBold
            text: timelineRoot.shell.draggingTransition ? timelineRoot.shell.draggingTransition.label + "  ·  " + timelineRoot.shell.draggingTransition.sub : ""
        }
    }
}
