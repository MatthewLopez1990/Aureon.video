pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: story
    required property var shell
    readonly property bool modalOpen: history.visible || review.visible
    readonly property bool hasText: !!page.text.trim()
    readonly property bool small: width < 1100 || height < 690
    readonly property bool dirty: page.text !== Film.script
    readonly property bool reviewing: !!Film.writingReview.kind || !!Film.suggestion.kind
    readonly property bool canAsk: hasText && writer.compatible && !reviewing && !Studio.busy && !Studio.readOnly
    // Shots plans from these same passages, so the map and the shot planner always agree.
    readonly property var sections: Film.script ? Film.storySections() : []
    readonly property var beats: locate(sections, page.text)
    readonly property int beatWords: beats.reduce((sum, beat) => sum + beat.words, 0)
    readonly property int current: Math.max(0, beats.filter(beat => beat.block <= page.input.cursorPosition).length - 1)
    readonly property int pickedWords: countWords(page.text.slice(page.input.selectionStart, page.input.selectionEnd))
    readonly property int spareCharacters: 30000 - page.text.length // The longest story a project keeps.
    readonly property var guide: planGuide(Film.forecast, Film.suggestCounts(Film.script), Film.targetSeconds)
    readonly property var findings: review.visible ? findNotes(beats, page.text, Film.assets) : []
    property var submittedText
    // The writer's own words are set in a book face. Everything the app says stays in the interface face.
    readonly property string bookFace: Theme.readingFace
    color: Theme.surround
    function save() {
        if (dirty && !Studio.busy && !Studio.readOnly)
            Film.storeScript(page.text);
    }
    function countWords(text) {
        return (text.match(/\S+/g) || []).length;
    }
    // Finds each saved passage in the text on screen. Typing that is not saved yet can hide a passage
    // for a moment. It then keeps its place as an empty beat until the next save.
    function locate(sections, text) {
        let from = 0;
        return (sections.length > 1 ? sections.slice(1) : sections).map((section, index, all) => {
            const lines = section.text.split("\n");
            const found = text.indexOf(lines[0], from);
            const start = found < 0 ? from : found;
            let end = found < 0 ? from : found + lines[0].length;
            for (const line of lines.slice(1)) {
                const at = text.indexOf(line, end);
                if (at >= 0)
                    end = at + line.length;
            }
            const above = text.slice(from, start);
            const block = from + above.search(/\S|$/);
            const heading = above.trim().split("\n").pop().replace(/^#+\s*/, "").replace(/:$/, "");
            from = end;
            return {
                start, end, block,
                text: section.text,
                words: countWords(section.text),
                headed: !!heading || /^(INT\.|EXT\.|INT\/EXT\.|I\/E\.)\s/i.test(section.text),
                name: heading || (index === 0 ? "Opening" : index === all.length - 1 ? "Ending" : "Middle")
            };
        });
    }
    function planGuide(forecast, counts, target) {
        const clip = forecast.count ? forecast.seconds / forecast.count : 5;
        const wanted = Math.min(1800, Math.max(5, Math.ceil(counts.shots * clip / 5) * 5));
        const fit = target < wanted * .75 ? "tight" : target > wanted * 2 ? "roomy" : "fits";
        const plan = counts.shots + (counts.shots === 1 ? " shot" : " shots");
        return {
            fit, wanted,
            shots: counts.shots,
            scenes: counts.scenes,
            affordable: !forecast.issue,
            note: fit === "tight" ? "Tight for this story. Its action suggests " + plan + ", or about " + duration(wanted) + "."
                  : fit === "roomy" ? "Roomy for this story. Its action suggests " + plan + ", or about " + duration(wanted) + "."
                  : "This length suits the action in your story, about " + plan + ".",
            estimate: forecast.issue || (!forecast.count ? "" : forecast.count + (forecast.count === 1 ? " clip, " : " clips, ") + forecast.seconds + " s  ·  " + forecast.price
                      + (forecast.images > 0 ? " with " + forecast.images + " reference images" : "")
                      + (forecast.seconds < target ? ". This model and budget cover " + forecast.seconds + " of " + target + " s." : ""))
        };
    }
    function duration(seconds) {
        return seconds < 90 ? seconds + " s" : Math.floor(seconds / 60) + " min" + (seconds % 60 ? " " + seconds % 60 + " s" : "");
    }
    function beatSeconds(beat) {
        return Math.max(1, Math.round(Film.targetSeconds * beat.words / Math.max(1, beatWords)));
    }
    // Names in the middle of a sentence. A capital that only ever starts a sentence may be any word.
    function namesIn(text) {
        const ordinary = /^(I|I'.*|Monday|Tuesday|Wednesday|Thursday|Friday|Saturday|Sunday|January|February|March|April|May|June|July|August|September|October|November|December)$/;
        // Letter ranges, because this engine has no Unicode classes in patterns.
        const name = /[^\s.!?…:"“”][ \t]+([A-ZÀ-ÖØ-Þ][A-Za-zÀ-ÖØ-öø-ÿ\-]*(?:[ \t]+[A-ZÀ-ÖØ-Þ][A-Za-zÀ-ÖØ-öø-ÿ\-]*)*)/g;
        const found = [];
        for (let match = name.exec(text); match; match = name.exec(text)) {
            if (!ordinary.test(match[1]) && !found.some(entry => entry.name === match[1]))
                found.push({ name: match[1], start: match.index + match[0].length - match[1].length });
        }
        return found;
    }
    // Local, English-language advice. Every note points at the words it is about.
    function findNotes(beats, text, assets) {
        const notes = [];
        const add = (kind, title, detail, start, end) => {
            if (notes.filter(note => note.kind === kind).length < 3)
                notes.push({ kind, title, detail, start, end });
        };
        if (!beats.length)
            return notes;
        const last = beats[beats.length - 1];
        const usual = beatWords / beats.length;
        if (beats.length < 3)
            add("structure", "Room for more story", "Only " + beats.length + (beats.length === 1 ? " beat" : " beats") + " so far. Say what changes in the middle and how the ending looks.", last.start, last.end);
        const question = /^[^"“\n]+\?[ \t]*$/gm;
        for (let match = question.exec(text); match; match = question.exec(text))
            add("question", "Unanswered question", match[0].trim(), match.index, match.index + match[0].replace(/\s+$/, "").length);
        beats.forEach((beat, index) => {
            const actions = beat.text.split(/[.!?…]+(?:\s|$)/).filter(part => part.trim()).length;
            if (actions > 5)
                add("dense", "Crowded beat", "Beat " + (index + 1) + " holds about " + actions + " actions. A blank line between moments gives each its own scene.", beat.start, beat.end);
            const inner = /\b(thinks?|feels?|reali[sz]es?|remembers?|wonders?|believes?|knows?|hopes?|regrets?)\b/i.exec(text.slice(beat.start, beat.end));
            if (inner)
                add("inner", "Hard to film", "“" + inner[0] + "” happens inside a character. Describe what the camera sees instead.", beat.start + inner.index, beat.start + inner.index + inner[0].length);
            const word = beat.text.split(/\s+/)[0];
            if (index > 1 && [1, 2].every(back => beats[index - back].text.split(/\s+/)[0] === word)
                    && (index < 3 || beats[index - 3].text.split(/\s+/)[0] !== word))
                add("repeat", "Beats that open alike", "Three beats in a row start with “" + word + "”. Vary who or what leads.", beats[index - 2].start, beat.end);
        });
        if (beats.length > 2 && last.words * 3 < usual)
            add("ending", "Quick ending", "The last beat is short beside the others. Show the final image and how it settles.", last.start, last.end);
        const known = assets.map(asset => (asset.name + " " + asset.alias).toLowerCase());
        const fresh = namesIn(text).filter(entry => !known.some(name => name.includes(entry.name.toLowerCase())));
        if (fresh.length)
            add("names", "Names without a reference", fresh.slice(0, 4).map(entry => entry.name).join(", ") + (fresh.length > 4 ? " and " + (fresh.length - 4) + " more" : "") + ". A picture in Assets helps each look the same in every shot.", fresh[0].start, fresh[0].start + fresh[0].name.length);
        return notes;
    }
    // A closing sheet hands the keyboard back, which would clear a selection made before then.
    function show(start, end) {
        if (review.visible) {
            review.passage = [start, end];
            review.close();
            return;
        }
        page.input.forceActiveFocus();
        page.input.select(start, end);
    }
    function openBeat(index) {
        const beat = beats[index];
        if (beat)
            show(beat.start, beat.end);
    }
    function canMove(delta) {
        const beat = beats[current], other = beats[current + delta];
        // A loose passage placed under a heading would become part of that heading.
        return !!beat && !!other && beat.headed === other.headed && !dirty && !reviewing && !Studio.busy && !Studio.readOnly;
    }
    function moveBeat(delta) {
        if (!canMove(delta))
            return;
        const target = current + delta;
        const first = beats[Math.min(current, target)], second = beats[Math.max(current, target)];
        const text = page.text;
        page.input.remove(first.block, second.end);
        page.input.insert(first.block, text.slice(second.block, second.end) + text.slice(first.end, second.block) + text.slice(first.block, first.end));
        const moved = delta > 0 ? first : second;
        const start = delta > 0 ? second.end - (first.end - first.start) : first.block + second.start - second.block;
        show(start, start + moved.end - moved.start);
        // A new revision, so the earlier order stays in History.
        Film.restoreScript(page.text);
    }
    function bringForward() {
        if (!shell.active) {
            shell.raise();
            shell.requestActivate();
        }
    }
    function request(action) {
        if (reviewing || Studio.busy || Studio.readOnly)
            return;
        bringForward();
        if (["assets", "outline", "scene", "shorten"].includes(action)) {
            submittedText = page.text;
            Film.assist(action, page.text, writer.service, writer.modelName);
        }
    }
    function saveBeforeLeaving() {
        autosave.stop();
        if (Studio.readOnly)
            return true;
        if (Studio.busy || Studio.error)
            return false;
        if (!dirty)
            return true;
        save();
        return false;
    }
    Timer {
        id: autosave
        interval: 1050
        onTriggered: {
            if (Studio.error || !story.dirty)
                return;
            if (Studio.busy || Film.writingReview.kind || Film.suggestion.kind)
                restart();
            else
                story.save();
        }
    }
    Connections {
        target: Film
        function onScriptAccepted(text) {
            // A detached text editor can receive more typing while the main window
            // displays a suggestion. Keep both versions instead of erasing that work.
            if (story.submittedText === undefined || page.text === story.submittedText || page.text === text)
                page.text = text;
            else {
                autosave.restart();
                Qt.callLater(() => story.shell.tell("Kept your newer text. The accepted version is in History."));
            }
            story.submittedText = undefined;
        }
    }
    Component.onCompleted: page.text = Film.script
    RowLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 5
        PanelTab { shell: story.shell; panelId: "script" }
        LivePanel {
            id: writing
            shell: story.shell
            panelId: "script"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Item {
                id: desk
                readonly property bool tight: width < 620
                readonly property bool slim: width < 440 // Close to the smallest detached window.
                anchors.fill: parent
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: desk.tight ? 14 : 22
                    spacing: 14
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 5
                            LabelText {
                                text: "Story outline"
                                font.pixelSize: desk.tight ? 20 : 25
                                font.family: Theme.titleFace
                                Layout.fillWidth: true
                            }
                            LabelText {
                                objectName: "storyCount"
                                readonly property int words: story.countWords(page.text)
                                text: !story.hasText ? "Write, paste or dictate your idea"
                                      : story.spareCharacters < 0 ? "Shorten by " + (-story.spareCharacters).toLocaleString(Qt.locale("en_US"), "f", 0) + " characters to save"
                                      : story.pickedWords ? story.pickedWords + " of " + words + " words selected"
                                      : words + (words === 1 ? " word" : " words") + "  ·  " + (story.spareCharacters < 3000 ? story.spareCharacters.toLocaleString(Qt.locale("en_US"), "f", 0) + " characters left"
                                                                   : story.dirty ? "Unsaved changes" : "Saved locally")
                                color: story.spareCharacters < 3000 ? Theme.caution : Theme.secondary
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                Layout.fillWidth: true
                            }
                        }
                        Tool {
                            objectName: "draftOutline"
                            hint: "Develop the beginning, turning point and ending. This edits your story only."
                            text: desk.slim ? "Draft" : desk.tight ? "Draft outline" : "Draft story outline"
                            glyph: "spark"
                            small: true
                            enabled: story.canAsk
                            onClicked: story.request("outline")
                        }
                        Tool {
                            objectName: "storyHistory"
                            text: desk.tight ? "" : "History"
                            Accessible.name: "History"
                            hint: "Read or restore a saved version of this story."
                            glyph: "clock"
                            small: true
                            enabled: Film.scripts.length > 0
                            onClicked: {
                                story.bringForward();
                                history.open();
                            }
                        }
                        Tool {
                            small: true
                            objectName: "saveStory"
                            text: desk.tight ? "Save" : "Save story"
                            hint: "Save the current draft locally without generating pictures or shots."
                            enabled: !Studio.readOnly && !Studio.busy && story.dirty
                            onClicked: story.save()
                        }
                    }
                    TextBox {
                        id: page
                        // The margin holds beat numbers, as a script holds scene numbers.
                        readonly property int margin: desk.tight ? 46 : 112
                        objectName: "storyText"
                        name: "Story text"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        textSize: desk.tight ? 17 : 20
                        input.font.family: story.bookFace
                        input.topPadding: desk.tight ? 18 : 30
                        input.bottomPadding: desk.tight ? 18 : 30
                        input.leftPadding: margin
                        // A line longer than this is tiring to read back.
                        input.rightPadding: Math.max(48, width - margin - 690)
                        readOnly: Studio.readOnly
                        placeholder:
                        "Who is your story about? What changes, and how does it end?\n\nFor example, a lighthouse keeper spots a tiny boat on the horizon as the fog rolls in."
                        onTextChanged: {
                            if (!Studio.readOnly)
                                autosave.restart();
                        }
                        Item {
                            id: gutter
                            // Inside the text, so the numbers scroll with the words they count.
                            parent: page.input
                            width: page.margin
                            height: parent.height
                            Accessible.ignored: true
                            // Asks again whenever the lines may have moved.
                            function lineAt(position) {
                                return page.input.width && page.input.contentHeight && page.text
                                        ? page.input.positionToRectangle(Math.min(position, page.input.length)) : Qt.rect(0, 0, 0, 0);
                            }
                            function topOf(index) {
                                return index >= 0 && index < story.beats.length ? lineAt(story.beats[index].start).y : -1;
                            }
                            readonly property real currentTop: topOf(story.current)
                            Rectangle {
                                x: parent.width - (desk.tight ? 12 : 20)
                                width: 1
                                height: parent.height
                                color: Theme.line
                            }
                            Repeater {
                                model: Math.min(story.beats.length, 60)
                                Item {
                                    id: note
                                    required property int index
                                    readonly property var beat: story.beats[index] || ({ start: 0, end: 0, name: "" })
                                    readonly property bool here: index === story.current
                                    readonly property rect first: gutter.lineAt(beat.start)
                                    readonly property rect last: gutter.lineAt(beat.end)
                                    // Short beats can share a line, which has room for one number. The current beat keeps it.
                                    readonly property bool numbered: here || (first.y !== gutter.topOf(index - 1) && first.y !== gutter.currentTop)
                                    readonly property real below: gutter.topOf(index + 1)
                                    objectName: "beatMark-" + index
                                    visible: beat.end > beat.start
                                    y: first.y
                                    width: gutter.width - (desk.tight ? 12 : 20) + 1
                                    height: last.y + last.height - first.y
                                    Rectangle {
                                        visible: note.here
                                        anchors.right: parent.right
                                        width: 3
                                        height: parent.height
                                        color: Theme.gold
                                    }
                                    Column {
                                        visible: note.numbered
                                        anchors.right: parent.right
                                        anchors.rightMargin: desk.tight ? 9 : 14
                                        width: parent.width - anchors.rightMargin - 6
                                        LabelText {
                                            objectName: "beatNumber-" + note.index
                                            width: parent.width
                                            height: note.first.height
                                            horizontalAlignment: Text.AlignRight
                                            text: String(note.index + 1).padStart(2, "0")
                                            font.family: Theme.mono
                                            font.pixelSize: desk.tight ? 11 : 13
                                            color: note.here ? Theme.gold : Theme.muted
                                        }
                                        LabelText {
                                            objectName: "beatName-" + note.index
                                            visible: !desk.tight && note.beat.name !== "Middle" && (note.below < 0 || note.below >= note.first.y + note.first.height * 1.8)
                                            width: parent.width
                                            horizontalAlignment: Text.AlignRight
                                            text: note.beat.name
                                            font.pixelSize: 11
                                            color: note.here ? Theme.text : Theme.muted
                                        }
                                    }
                                }
                            }
                        }
                    }
                    RowLayout {
                        visible: !story.hasText
                        Layout.fillWidth: true
                        spacing: 12
                        Tool {
                            small: true
                            primary: true
                            objectName: "useStoryExample"
                            text: "Use an example"
                            hint: "Place a short fox story here. You can edit it before going further."
                            enabled: !story.hasText && !Studio.readOnly
                            onClicked: page.text
                                       = "A fox steps out into the first snow. Wind shakes flakes from the pines. A trail of paw prints disappears into the trees."
                        }
                        SetupNote {
                            font.pixelSize: 12
                            text: "Write a rough outline here. Choose the video model, scenes, shot count and clip lengths in Shots."
                        }
                    }
                    ColumnLayout {
                        visible: story.hasText && story.beats.length > 0
                        Layout.fillWidth: true
                        spacing: 8
                        // One key for each beat, as wide as its share of the words.
                        Row {
                            id: map
                            readonly property int count: story.beats.length > 1 && story.beats.length <= 60 ? story.beats.length : 0
                            visible: count > 0
                            Layout.fillWidth: true
                            spacing: 2
                            Repeater {
                                model: map.count
                                AbstractButton {
                                    id: mark
                                    required property int index
                                    readonly property var beat: story.beats[index] || ({ words: 0, name: "" })
                                    readonly property bool here: index === story.current
                                    objectName: "storyBeat-" + index
                                    width: (map.width - (map.count - 1) * map.spacing) * (beat.words || 0) / Math.max(1, story.beatWords)
                                    height: desk.tight ? 28 : 38
                                    hoverEnabled: true
                                    focusPolicy: Qt.NoFocus
                                    Accessible.name: "Beat " + (index + 1) + ", " + beat.name + ", " + beat.words + " words"
                                    Hint { text: mark.Accessible.name + ". Open this passage." }
                                    onClicked: story.openBeat(index)
                                    contentItem: Item {
                                        LabelText {
                                            visible: mark.width >= 24
                                            anchors.fill: parent
                                            anchors.leftMargin: mark.width < 40 ? 0 : 10
                                            anchors.rightMargin: mark.width < 40 ? 0 : 6
                                            anchors.topMargin: 2
                                            horizontalAlignment: mark.width < 40 ? Text.AlignHCenter : Text.AlignLeft
                                            text: mark.index + 1 + (mark.width > 88 ? "   " + mark.beat.name : "")
                                            font.pixelSize: 12
                                            font.weight: mark.here ? Font.DemiBold : Font.Normal
                                            color: mark.here ? Theme.text : Theme.secondary
                                        }
                                    }
                                    background: Rectangle {
                                        radius: 3
                                        color: mark.down ? Theme.line : mark.here ? Theme.selected : mark.hovered ? Theme.hover : Theme.raised
                                        Rectangle {
                                            width: parent.width
                                            height: mark.here ? 3 : 2
                                            color: mark.here ? Theme.gold : Theme.grip
                                        }
                                    }
                                }
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Tool {
                                objectName: "previousBeat"
                                visible: story.beats.length > 1
                                glyph: "back"
                                iconSize: 15
                                small: true
                                quiet: true
                                hint: "Go to the previous beat."
                                enabled: story.current > 0
                                onClicked: story.openBeat(story.current - 1)
                            }
                            Tool {
                                objectName: "nextBeat"
                                visible: story.beats.length > 1
                                glyph: "forward"
                                iconSize: 15
                                small: true
                                quiet: true
                                hint: "Go to the next beat."
                                enabled: story.current < story.beats.length - 1
                                onClicked: story.openBeat(story.current + 1)
                            }
                            LabelText {
                                objectName: "storyBeatLabel"
                                readonly property var beat: story.beats[story.current] || ({ words: 0, name: "" })
                                Layout.fillWidth: true
                                Layout.leftMargin: story.beats.length > 1 ? 4 : 0
                                color: Theme.secondary
                                text: story.beats.length < 2 ? "One beat so far"
                                      : "Beat " + (story.current + 1) + " of " + story.beats.length + "  ·  " + beat.name
                                        + (desk.tight ? "" : "  ·  about " + story.duration(story.beatSeconds(beat)) + " of " + story.duration(Film.targetSeconds))
                            }
                            Tool {
                                objectName: "beatEarlier"
                                visible: story.beats.length > 1
                                glyph: "up"
                                iconSize: 15
                                small: true
                                quiet: true
                                hint: "Move this beat earlier. The current order stays in History."
                                enabled: story.canMove(-1)
                                onClicked: story.moveBeat(-1)
                            }
                            Tool {
                                objectName: "beatLater"
                                visible: story.beats.length > 1
                                glyph: "down"
                                iconSize: 15
                                small: true
                                quiet: true
                                hint: "Move this beat later. The current order stays in History."
                                enabled: story.canMove(1)
                                onClicked: story.moveBeat(1)
                            }
                            Tool {
                                objectName: "reviewStory"
                                text: desk.slim ? "Review" : "Review story"
                                hint: "Check pacing, structure and readiness on this device. Nothing is sent or changed."
                                small: true
                                onClicked: {
                                    story.bringForward();
                                    review.open();
                                }
                            }
                        }
                    }
                }
            }
        }
        ResizeBar {
            id: planBar
            shell: story.shell
            key: "story.plan"
            what: "Story and Film plan"
            after: true
            visible: writing.visible && planning.visible
            standard: Math.min(412, story.width * .385)
            least: 280
            most: story.width - 420
        }
        PanelTab { shell: story.shell; panelId: "planner" }
        LivePanel {
            id: planning
            shell: story.shell
            panelId: "planner"
            Layout.fillWidth: !writing.visible
            Layout.preferredWidth: planBar.size
            Layout.fillHeight: true
            Item {
                anchors.fill: parent
                ScrollView {
                    id: side
                    anchors.fill: parent
                    anchors.margins: story.small ? 14 : 22
                    contentWidth: availableWidth
                    clip: true
                    ColumnLayout {
                        width: side.availableWidth
                        spacing: story.small ? 10 : 14
                        FilmTarget {
                            shell: story.shell
                        }
                        // Everything that can rewrite the story sits on one card, apart from the plan.
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: help.implicitHeight + 26
                            radius: 8
                            color: Theme.raised
                            border.color: Theme.line
                            ColumnLayout {
                                id: help
                                anchors.fill: parent
                                anchors.margins: 13
                                spacing: 10
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Glyph { name: "spark"; ink: Theme.violet; size: 17 }
                                    LabelText { text: "Writing assistant"; Layout.fillWidth: true; font.weight: Font.DemiBold }
                                    Tool {
                                        objectName: "storyConnections"
                                        hint: "Connect a writing assistant or change the one you use for this story."
                                        text: Film.setupNeeded ? "Connect" : "Manage"
                                        glyph: "link"
                                        quiet: true
                                        small: true
                                        onClicked: story.shell.production.connectAccounts(1)
                                    }
                                }
                                WriterPicker { id: writer }
                                RowLayout {
                                    Layout.fillWidth: true
                                    Tool {
                                        text: writer.service === "quick" ? "Develop scene" : "Expand scene"
                                        hint: writer.service === "quick" ? "Add questions to help you develop the scene on your own." : "Suggest more detailed story prose while keeping your characters and plot."
                                        small: true
                                        Layout.fillWidth: true
                                        enabled: story.canAsk
                                        onClicked: story.request("scene")
                                    }
                                    Tool {
                                        text: "Shorten"
                                        hint: "Review a shorter version before changing the story."
                                        small: true
                                        Layout.fillWidth: true
                                        enabled: story.canAsk
                                        onClicked: story.request("shorten")
                                    }
                                }
                                Tool {
                                    visible: Film.assets.length > 0
                                    text: "Find more references"
                                    hint: "Look for new characters, sets or props in the current story."
                                    glyph: "layers"
                                    small: true
                                    Layout.fillWidth: true
                                    enabled: story.canAsk
                                    onClicked: story.request("assets")
                                }
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            LabelText { text: "Planning length"; Layout.fillWidth: true; font.weight: Font.DemiBold }
                            Field {
                                objectName: "guideSeconds"
                                numeric: true
                                Layout.preferredWidth: 78
                                horizontalAlignment: TextInput.AlignHCenter
                                implicitHeight: 32
                                padding: 5
                                Accessible.name: "Planning length in seconds"
                                text: String(Film.targetSeconds)
                                enabled: !Studio.readOnly && !story.reviewing
                                validator: IntValidator { bottom: 1; top: 1800 }
                                onEditingFinished: {
                                    if (acceptableInput)
                                        Film.targetSeconds = Number(text);
                                    text = Qt.binding(() => String(Film.targetSeconds));
                                }
                            }
                            LabelText { text: "s"; color: Theme.secondary }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 4
                            Repeater {
                                model: [15, 30, 60, 120]
                                Tool {
                                    required property int modelData
                                    objectName: "guideLength-" + modelData
                                    small: true
                                    Layout.fillWidth: true
                                    text: modelData < 60 ? modelData + " s" : modelData / 60 + " min"
                                    hint: "Estimate a film of " + story.duration(modelData) + ". You still choose shots and clip lengths in Shots."
                                    active: Film.targetSeconds === modelData
                                    enabled: !Studio.readOnly && !story.reviewing
                                    onClicked: Film.targetSeconds = modelData
                                }
                            }
                        }
                        SetupNote {
                            objectName: "guideEstimate"
                            font.pixelSize: 12
                            text: story.guide.estimate
                            color: story.guide.affordable ? Theme.secondary : Theme.caution
                        }
                        SetupNote {
                            objectName: "guideFit"
                            visible: !!Film.script.trim()
                            font.pixelSize: 12
                            text: story.guide.note
                        }
                        Tool {
                            objectName: "matchLength"
                            visible: !!Film.script.trim() && story.guide.fit !== "fits"
                            text: "Use " + story.duration(story.guide.wanted)
                            hint: "Set the planning length to match the action in your story."
                            small: true
                            enabled: !Studio.readOnly && !story.reviewing
                            onClicked: Film.targetSeconds = story.guide.wanted
                        }
                    }
                }
            }
        }
    }
    Sheet {
        id: history
        title: "Story history"
        width: Math.min(680, parent.width - 64)
        ColumnLayout {
            width: parent.width
            spacing: 12
            LabelText {
                text: "Restoring a version keeps the newer text in History."
                color: Theme.secondary
            }
            ListView {
                id: versions
                Layout.fillWidth: true
                implicitHeight: Math.min(410, story.height * .56)
                model: Film.scripts.slice().reverse()
                spacing: 8
                clip: true
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    id: revision
                    required property string modelData
                    required property int index
                    color: Theme.raised
                    radius: 8
                    width: versions.width - 4
                    height: content.implicitHeight + 24
                    ColumnLayout {
                        id: content
                        width: parent.width - 24
                        anchors.centerIn: parent
                        RowLayout {
                            Layout.fillWidth: true
                            LabelText {
                                text: "Revision " + (Film.scripts.length - revision.index)
                                font.weight: Font.DemiBold
                            }
                            LabelText {
                                objectName: "revisionSize-" + revision.index
                                readonly property int words: story.countWords(revision.modelData)
                                readonly property int change: words - story.countWords(Film.script)
                                text: words + (words === 1 ? " word" : " words") + "  ·  " + (revision.modelData === Film.script ? "Current"
                                      : change ? Math.abs(change) + (change > 0 ? " more" : " fewer") + " than now" : "Same length as now")
                                color: Theme.muted
                                Layout.fillWidth: true
                            }
                            Tool {
                                text: "Restore"
                                hint: "Make this text the current story, keeping newer revisions in History."
                                small: true
                                enabled: !Studio.readOnly
                                onClicked: {
                                    page.text = revision.modelData;
                                    Film.restoreScript(page.text);
                                    history.close();
                                }
                            }
                        }
                        LabelText {
                            text: revision.modelData
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            maximumLineCount: 5
                            font.family: story.bookFace
                            font.pixelSize: 15
                            color: Theme.secondary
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
                hint: "Close History and return to your draft."
                onClicked: history.close()
            }
        }
    }
    Sheet {
        id: review
        title: "Story review"
        property var passage: null
        onClosed: {
            const words = passage;
            passage = null;
            if (words)
                story.show(words[0], words[1]);
        }
        width: Math.min(680, parent.width - 36)
        ColumnLayout {
            width: parent.width
            spacing: 14
            Repeater {
                id: checks
                readonly property var rows: [
                    { ok: !story.dirty, text: story.dirty ? "Your latest typing is not saved yet" : "Story saved" },
                    { ok: story.beats.length > 2, text: story.beats.length + (story.beats.length === 1 ? " beat" : " beats") + ", which Shots can plan as " + story.guide.scenes + (story.guide.scenes === 1 ? " scene and " : " scenes and ") + story.guide.shots + " shots" },
                    { ok: story.guide.fit === "fits", text: "Planning length " + story.duration(Film.targetSeconds) + ". " + story.guide.note },
                    { ok: story.guide.affordable, text: "Estimate: " + story.guide.estimate },
                    { ok: Film.canPlanShots, text: Film.canPlanShots ? "Ready to plan shots" : "This video model works best with a picture in Assets. You can also skip pictures in Shots" }
                ]
                model: rows.length
                RowLayout {
                    id: checkRow
                    required property int index
                    readonly property var entry: checks.rows[index]
                    Layout.fillWidth: true
                    spacing: 9
                    Glyph {
                        name: checkRow.entry.ok ? "check" : "info"
                        ink: checkRow.entry.ok ? Theme.teal : Theme.caution
                        size: 16
                        Layout.alignment: Qt.AlignTop
                    }
                    SetupNote { text: checkRow.entry.text }
                }
            }
            LabelText {
                objectName: "reviewReady"
                text: "Pacing"
                font.weight: Font.DemiBold
            }
            SetupNote {
                font.pixelSize: 12
                text: "Each beat’s share of " + story.duration(Film.targetSeconds) + ", by length. Read aloud, the story takes about " + story.duration(Math.max(1, Math.round(story.beatWords / 2.5))) + "."
            }
            Repeater {
                model: Math.min(story.beats.length, 24)
                AbstractButton {
                    id: pace
                    required property int index
                    readonly property var beat: story.beats[index] || ({ words: 0, name: "", text: "" })
                    readonly property real share: beat.words / Math.max(1, story.beatWords)
                    objectName: "reviewBeat-" + index
                    Layout.fillWidth: true
                    implicitHeight: 30
                    hoverEnabled: true
                    focusPolicy: Qt.TabFocus
                    Accessible.name: "Beat " + (index + 1) + ", " + beat.name + ", " + beat.words + " words"
                    onClicked: story.openBeat(index)
                    background: Rectangle {
                        radius: 6
                        color: pace.hovered ? Theme.hover : "transparent"
                        border.width: pace.visualFocus ? 2 : 0
                        border.color: Theme.focus
                    }
                    contentItem: RowLayout {
                        spacing: 9
                        LabelText { text: pace.index + 1; color: Theme.muted; font.family: Theme.mono; font.pixelSize: 12; Layout.preferredWidth: 22; horizontalAlignment: Text.AlignRight }
                        LabelText { text: pace.beat.text.replace(/\s+/g, " "); font.family: story.bookFace; font.pixelSize: 14; Layout.fillWidth: true }
                        Item {
                            Layout.preferredWidth: 130
                            implicitHeight: 8
                            Rectangle { width: Math.max(3, parent.width * pace.share); height: 8; radius: 2; color: pace.hovered || pace.visualFocus ? Theme.gold : Theme.muted }
                        }
                        LabelText { text: "~" + story.duration(story.beatSeconds(pace.beat)); color: Theme.secondary; Layout.preferredWidth: 62; horizontalAlignment: Text.AlignRight }
                    }
                }
            }
            LabelText {
                visible: story.beats.length > 24
                color: Theme.muted
                text: "And " + (story.beats.length - 24) + " more beats"
            }
            LabelText {
                text: "Suggestions"
                font.weight: Font.DemiBold
            }
            SetupNote {
                objectName: "reviewClear"
                visible: !story.findings.length
                text: "No notes. The beats are balanced and easy to picture."
            }
            Repeater {
                model: story.findings
                RowLayout {
                    id: finding
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 9
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        LabelText { text: finding.modelData.title; color: Theme.caution }
                        SetupNote { objectName: "finding-" + finding.modelData.kind; text: finding.modelData.detail }
                    }
                    Tool {
                        objectName: "open-" + finding.modelData.kind
                        text: "Show"
                        hint: "Select these words in your story."
                        small: true
                        onClicked: story.show(finding.modelData.start, finding.modelData.end)
                    }
                }
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Tool {
                objectName: "reviewDraft"
                text: "Draft outline"
                glyph: "spark"
                hint: "Ask your writing assistant for a beginning, turning point and ending. You approve the text first."
                enabled: story.canAsk
                onClicked: {
                    review.close();
                    story.request("outline");
                }
            }
            Item { Layout.fillWidth: true }
            Tool {
                text: "Keep writing"
                hint: "Close this review and return to your story."
                onClicked: review.close()
            }
            Tool {
                objectName: "reviewShots"
                text: "Go to Shots"
                hint: "Save the story and choose passages to turn into shots."
                primary: true
                onClicked: {
                    review.close();
                    story.shell.go("Shots");
                }
            }
        }
    }
}
