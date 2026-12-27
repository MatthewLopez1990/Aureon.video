pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs as File
import QtQuick.Layouts

// What is said in the cut, as text. Removing words removes that moment from the film.
Item {
    id: panel
    required property var shell
    property bool styling: false
    property int first: -1
    property int last: -1
    readonly property int from: Math.min(first, last)
    readonly property int to: Math.max(first, last)
    readonly property bool chosen: first >= 0 && to < Dialogue.wordCount
    readonly property bool editable: Studio.ready && !Studio.readOnly && !Studio.busy
    readonly property int current: Dialogue.wordCount && visible ? Dialogue.wordAt(Studio.player.position) : -1
    readonly property var languages: [
        ["", "This Mac’s language"], ["en-US", "English (US)"], ["en-GB", "English (UK)"], ["es-ES", "Spanish (Spain)"],
        ["es-MX", "Spanish (Mexico)"], ["fr-FR", "French"], ["de-DE", "German"], ["it-IT", "Italian"],
        ["pt-BR", "Portuguese (Brazil)"], ["ja-JP", "Japanese"], ["ko-KR", "Korean"], ["zh-CN", "Chinese (Mandarin)"],
        ["yue-CN", "Chinese (Cantonese)"]
    ]
    // Every place the search was found, and the one on show.
    property var matches: []
    property int match: -1
    property bool replacing: false
    readonly property var marked: {
        const places = ({});
        matches.forEach((place, number) => {
            for (let i = place.first; i <= place.last; ++i)
                places[i] = number;
        });
        return places;
    }
    readonly property var review: Dialogue.review
    readonly property bool reviewing: review.items !== undefined
    // Where playing the chosen words ends.
    function clear() {
        first = last = -1;
        correction.visible = false;
    }
    function choose(index, extend) {
        correction.visible = false;
        last = index;
        if (!extend || first < 0)
            first = index;
    }
    function choosePhrase(place, look) {
        choose(place.first, false);
        choose(place.last, true);
        Studio.player.seek(Dialogue.frameOf(place.first));
        if (look)
            show(place.first);
    }
    function show(index) {
        reading.positionViewAtIndex(Dialogue.lines.findIndex(line => index <= line.words[line.words.length - 1].index),
                                    ListView.Contain);
    }
    function search() {
        matches = query.text.trim() ? Dialogue.find(query.text) : [];
        match = -1;
    }
    // Starts from the chosen word or the playhead, then goes around.
    function seekMatch(step) {
        const count = matches.length;
        if (!count)
            return;
        if (match < 0) {
            const here = chosen ? from : Studio.player.position;
            const place = chosen ? found => found.first : found => Dialogue.frameOf(found.first);
            const next = matches.findIndex(found => place(found) >= here);
            match = step > 0 ? (next < 0 ? 0 : next) : ((next < 0 ? count : next) - 1 + count) % count;
        } else
            match = (match + step + count) % count;
        choosePhrase(matches[match], true);
    }
    function findWords() {
        styling = false;
        query.forceActiveFocus(Qt.ShortcutFocusReason);
        query.selectAll();
    }
    function moveLine(step) {
        const lines = Dialogue.lines;
        const now = lines.findIndex(line => last <= line.words[line.words.length - 1].index);
        const next = lines[Math.max(0, Math.min(lines.length - 1, now + step))];
        if (next) {
            choose(next.words[0].index, false);
            Studio.player.seek(next.first);
            show(last);
        }
    }
    function playChosen() {
        Studio.player.playRange(Dialogue.frameOf(from), Dialogue.endOf(to));
    }
    function copyChosen() {
        clipboard.text = Dialogue.phrase(from, to);
        clipboard.selectAll();
        clipboard.copy();
        clipboard.clear();
        shell.tell("Copied " + (to - from + 1) + (from === to ? " word" : " words"));
    }
    TextEdit {
        id: clipboard
        visible: false
    }
    function remove() {
        if (!chosen || !editable)
            return;
        const a = from, b = to;
        clear();
        Dialogue.cut(a, b);
    }
    function safe(text) {
        return text.replace(/&/g, "&amp;").replace(/</g, "&lt;");
    }
    function style(change) {
        Studio.setCaptions(Object.assign({}, Studio.captions, change));
    }
    Binding {
        target: panel.shell
        property: "wordsChosen"
        value: panel.chosen && reading.activeFocus && panel.visible
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: ["Backspace", "Delete"]
        enabled: panel.shell.wordsChosen && panel.shell.clearKeys
        onActivated: panel.remove()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+Shift+F" // The bin beside it already answers to Find.
        enabled: panel.visible && Dialogue.wordCount > 0 && !panel.reviewing && panel.shell.clearKeys
        onActivated: panel.findWords()
    }
    Connections {
        target: Dialogue
        function onChanged() {
            panel.clear();
            panel.search();
        }
    }
    component Note: LabelText {
        color: Theme.secondary
        font.pixelSize: 12
        wrapMode: Text.WordWrap
        Layout.fillWidth: true
    }
    component Word: Rectangle {
        id: word
        required property var modelData
        readonly property int index: modelData.index
        readonly property bool picked: panel.chosen && index >= panel.from && index <= panel.to
        readonly property bool found: panel.marked[index] !== undefined
        objectName: "word" + index
        width: label.implicitWidth + 6
        height: 23
        radius: picked ? 0 : 4
        color: picked ? "#5C4B28" : panel.current === index ? "#24443f" : "transparent"
        border.width: found ? 1 : 0
        border.color: found && panel.marked[index] === panel.match ? Theme.gold : Theme.violet
        LabelText {
            id: label
            anchors.centerIn: parent
            text: word.modelData.text
            font.pixelSize: 14
            font.italic: word.modelData.filler
            color: word.modelData.filler ? Theme.gold : panel.current === word.index ? Theme.teal : Theme.text
        }
    }
    component Line: Item {
        id: line
        required property var modelData
        width: ListView.view ? ListView.view.width - 12 : 0
        height: Math.max(sentence.height, time.height) + 2
        function wordAt(point) {
            const inside = mapToItem(sentence, point.x, point.y);
            const word = sentence.childAt(inside.x, inside.y) as Word;
            return word ? word.index : -1;
        }
        LabelText {
            id: time
            width: 48
            text: Studio.seconds(line.modelData.first) + "s"
            font.family: Theme.mono
            font.pixelSize: 10
            color: Theme.muted
            y: 4
        }
        Flow {
            id: sentence
            x: 50
            width: parent.width - x
            Repeater {
                model: line.modelData.words
                Word {}
            }
        }
    }
    function wordUnder(x, y) {
        const row = reading.itemAt(x + reading.contentX, y + reading.contentY) as Line;
        return row ? row.wordAt(reading.mapToItem(row, x, y)) : -1;
    }
    onCurrentChanged: {
        if (current >= 0 && Studio.player.playing)
            reading.positionViewAtIndex(Dialogue.lines.findIndex(line => line.end > Studio.player.position), ListView.Contain);
    }
    component TextHistory: RowLayout {
        visible: (Dialogue.canUndoText || Dialogue.canRedoText) && !Studio.readOnly
        Layout.fillWidth: true
        spacing: 6
        Tool {
            objectName: "undoText"
            text: "Undo text"
            hint: "Restore the words before the last correction or import. The cut does not change."
            small: true
            quiet: true
            Layout.fillWidth: true
            enabled: panel.editable && Dialogue.canUndoText
            onClicked: Dialogue.undoText()
        }
        Tool {
            objectName: "redoText"
            text: "Redo text"
            hint: "Make the text change again."
            small: true
            quiet: true
            Layout.fillWidth: true
            enabled: panel.editable && Dialogue.canRedoText
            onClicked: Dialogue.redoText()
        }
    }
    component LanguageChoice: Choice {
        Layout.fillWidth: true
        Accessible.name: "Spoken language"
        model: panel.languages.map(row => row[1])
        currentIndex: Math.max(0, panel.languages.findIndex(row => row[0] === Dialogue.language))
        enabled: panel.editable
        onActivated: index => {
            Dialogue.language = panel.languages[index][0];
            currentIndex = Qt.binding(() => Math.max(0, panel.languages.findIndex(row => row[0] === Dialogue.language)));
        }
    }
    File.FileDialog {
        id: subtitlePicker
        title: "Choose a subtitle file"
        fileMode: File.FileDialog.OpenFile
        nameFilters: ["Subtitles (*.srt *.vtt)"]
        onAccepted: Dialogue.importCaptions(selectedFile)
    }
    File.FileDialog {
        id: subtitleTarget
        title: "Save subtitles"
        fileMode: File.FileDialog.SaveFile
        nameFilters: ["SubRip (*.srt)", "WebVTT (*.vtt)", "Plain text (*.txt)"]
        defaultSuffix: ["srt", "vtt", "txt"][Math.max(0, selectedNameFilter.index)]
        onAccepted: Dialogue.saveCaptions(selectedFile)
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 9
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Tool {
                objectName: "wordsView"
                text: "Transcript"
                hint: "Read, cut and correct what is said."
                small: true
                quiet: !active
                active: !panel.styling
                Layout.fillWidth: true
                onClicked: panel.styling = false
            }
            Tool {
                objectName: "captionsView"
                text: "Captions"
                hint: "Show the words on the picture, or save them as subtitles."
                small: true
                quiet: !active
                active: panel.styling
                Layout.fillWidth: true
                onClicked: panel.styling = true
            }
        }

        // Offer Apple's language download only when it is needed.
        Rectangle {
            visible: Dialogue.needsLanguage
            Layout.fillWidth: true
            implicitHeight: offer.implicitHeight + 22
            radius: 8
            color: "#31291d"
            ColumnLayout {
                id: offer
                anchors.centerIn: parent
                width: parent.width - 22
                spacing: 8
                Note {
                    color: Theme.gold
                    text: "This Mac needs Apple’s speech model for this language. It is a one-time download from Apple. Your footage stays here."
                }
                RowLayout {
                    Tool {
                        objectName: "downloadSpeech"
                        text: "Download and listen"
                        hint: "Get the speech model from Apple, then transcribe on this Mac."
                        small: true
                        primary: true
                        enabled: panel.editable
                        onClicked: Dialogue.transcribe(true)
                    }
                    Tool {
                        text: "Not now"
                        hint: "Continue without a transcript."
                        small: true
                        quiet: true
                        onClicked: Dialogue.dismissDownload()
                    }
                }
            }
        }

        ColumnLayout {
            visible: !panel.styling && !Dialogue.wordCount
            Layout.fillWidth: true
            spacing: 11
            LabelText {
                text: "Edit by reading"
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Note {
                text: !Dialogue.supported ? "Transcription needs macOS 26 or later. You can import an SRT or VTT subtitle file and edit with that."
                      : "Turn speech into text on this Mac. Then remove a sentence, a pause or every “um” by choosing the words. Nothing is uploaded."
            }
            LanguageChoice {
                visible: Dialogue.supported
            }
            Tool {
                objectName: "transcribe"
                visible: Dialogue.supported
                text: "Transcribe this cut"
                hint: "Listen to every clip with sound and write down the words. Runs on this Mac."
                glyph: "spark"
                primary: true
                Layout.fillWidth: true
                enabled: panel.editable && Studio.hasAudio
                onClicked: Dialogue.transcribe()
            }
            Note {
                visible: Studio.ready && !Studio.hasAudio
                text: "This cut has no sound to transcribe."
            }
            Tool {
                objectName: "importSubtitles"
                text: "Import subtitles…"
                hint: "Use the words and times in an SRT or VTT file."
                glyph: "import"
                Layout.fillWidth: true
                enabled: panel.editable
                onClicked: subtitlePicker.open()
            }
            TextHistory {}
            Item {
                Layout.fillHeight: true
            }
        }

        RowLayout {
            visible: !panel.styling && Dialogue.wordCount > 0 && Dialogue.unheard > 0 && Dialogue.supported
            Layout.fillWidth: true
            Note {
                text: Dialogue.unheard === 1 ? "1 source has not been heard yet." : Dialogue.unheard + " sources have not been heard yet."
            }
            Tool {
                objectName: "transcribeMore"
                text: "Transcribe"
                hint: "Listen to the new footage and add its words."
                small: true
                enabled: panel.editable
                onClicked: Dialogue.transcribe()
            }
        }
        RowLayout {
            visible: !panel.styling && !panel.reviewing && Dialogue.wordCount > 0
            Layout.fillWidth: true
            spacing: 4
            Field {
                id: query
                objectName: "findWords"
                Layout.fillWidth: true
                Layout.minimumWidth: 70
                implicitHeight: 32
                topPadding: 4
                bottomPadding: 4
                font.pixelSize: 13
                dictatable: false
                placeholderText: "Find words"
                Accessible.name: "Find words in the transcript"
                Hint { text: Theme.keys("Return goes to the next match.  ⇧⌘F") }
                onTextEdited: panel.search()
                Keys.onReturnPressed: event => panel.seekMatch(event.modifiers & Qt.ShiftModifier ? -1 : 1)
                Keys.onEnterPressed: event => panel.seekMatch(event.modifiers & Qt.ShiftModifier ? -1 : 1)
            }
            LabelText {
                objectName: "matchCount"
                visible: !!query.text.trim()
                text: !panel.matches.length ? "None" : (panel.match >= 0 ? panel.match + 1 + "/" : "") + panel.matches.length
                font.pixelSize: 12
                color: panel.matches.length ? Theme.secondary : Theme.gold
                Accessible.name: panel.matches.length + " found"
            }
            Tool {
                objectName: "previousMatch"
                visible: panel.matches.length > 0
                glyph: "previous"
                hint: "Previous match.  Shift+Return"
                small: true
                quiet: true
                onClicked: panel.seekMatch(-1)
            }
            Tool {
                objectName: "nextMatch"
                visible: panel.matches.length > 0
                glyph: "next"
                hint: "Next match.  Return"
                small: true
                quiet: true
                onClicked: panel.seekMatch(1)
            }
            Tool {
                objectName: "replaceWords"
                visible: !Studio.readOnly
                text: "Replace"
                hint: "Change these words everywhere in the transcript and captions. You review each place first."
                small: true
                quiet: !active
                active: panel.replacing
                onClicked: panel.replacing = !panel.replacing
            }
        }
        RowLayout {
            visible: panel.replacing && !panel.styling && !panel.reviewing && Dialogue.wordCount > 0 && !Studio.readOnly
            Layout.fillWidth: true
            spacing: 4
            Field {
                id: substitute
                objectName: "replaceWith"
                Layout.fillWidth: true
                Layout.minimumWidth: 70
                implicitHeight: 32
                topPadding: 4
                bottomPadding: 4
                font.pixelSize: 13
                dictatable: false
                placeholderText: "Replace whole words with"
                Accessible.name: "Replace whole words with"
                onAccepted: if (reviewChanges.enabled) reviewChanges.clicked()
            }
            Tool {
                id: reviewChanges
                objectName: "reviewReplace"
                text: "Review"
                hint: "See every change before it is made. The film keeps its length."
                small: true
                primary: true
                enabled: panel.editable && !!query.text.trim() && Dialogue.find(query.text, true).length > 0
                onClicked: {
                    Dialogue.reviewReplace(query.text, substitute.text);
                    if (!panel.reviewing)
                        panel.shell.tell("These words already say that.");
                }
            }
        }

        // Nothing changes until the chosen places are applied.
        ColumnLayout {
            id: decisions
            objectName: "wordReview"
            readonly property bool tidy: panel.review.kind === "tidy"
            readonly property var items: panel.review.items || []
            property var picks: []
            readonly property int count: picks.filter(on => on).length
            visible: !panel.styling && panel.reviewing && Dialogue.wordCount > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 7
            onItemsChanged: picks = items.map(item => item.suggested)
            function pick(index, on) {
                picks = picks.map((was, i) => index < 0 || i === index ? on : was);
            }
            Note {
                text: decisions.tidy ? "Choose what to cut from the film. Click the words to go there."
                                     : "Choose what to change. Only the text and captions change, not the film."
            }
            ListView {
                id: choices
                objectName: "reviewList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 60
                clip: true
                spacing: 4
                boundsBehavior: Flickable.StopAtBounds
                model: decisions.items
                ScrollBar.vertical: ScrollBar {}
                delegate: RowLayout {
                    id: change
                    required property var modelData
                    required property int index
                    width: ListView.view ? ListView.view.width - 12 : 0
                    spacing: 2
                    Tick {
                        objectName: "pick" + change.index
                        Layout.fillWidth: false
                        Layout.minimumWidth: implicitWidth
                        checked: !!decisions.picks[change.index]
                        Accessible.name: change.modelData.before
                        onToggled: {
                            decisions.pick(change.index, checked);
                            checked = Qt.binding(() => !!decisions.picks[change.index]);
                        }
                    }
                    LabelText {
                        objectName: "reviewText" + change.index
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        textFormat: Text.StyledText
                        font.pixelSize: 13
                        color: Theme.secondary
                        text: panel.safe(change.modelData.lead) + " <font color='" + Theme.gold + "'><s>" + panel.safe(change.modelData.before)
                              + "</s></font> " + (change.modelData.after ? "<font color='" + Theme.teal + "'>" + panel.safe(change.modelData.after)
                                                                           + "</font> " : "") + panel.safe(change.modelData.trail)
                        TapHandler {
                            onTapped: Studio.player.seek(Dialogue.frameOf(change.modelData.first))
                        }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                Tool {
                    objectName: "applyReview"
                    text: (decisions.tidy ? "Cut " : "Change ") + decisions.count
                    hint: decisions.tidy ? "Remove the chosen words with their picture and sound. One Undo restores them all."
                                         : "Change the chosen words. Undo text restores them all."
                    small: true
                    primary: true
                    Layout.fillWidth: true
                    enabled: panel.editable && decisions.count > 0
                    onClicked: Dialogue.applyReview(decisions.picks.map((on, i) => on ? i : -1).filter(i => i >= 0))
                }
                Tool {
                    objectName: "pickAll"
                    text: decisions.count === decisions.items.length ? "None" : "All"
                    hint: "Choose or skip every place."
                    small: true
                    onClicked: decisions.pick(-1, decisions.count !== decisions.items.length)
                }
                Tool {
                    objectName: "cancelReview"
                    text: "Cancel"
                    hint: "Leave the words as they are."
                    small: true
                    quiet: true
                    onClicked: Dialogue.discardReview()
                }
            }
        }
        Item {
            visible: !panel.styling && !panel.reviewing && Dialogue.wordCount > 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 60
            // Dragging chooses words, so the wheel and scroll bar move the text.
            ListView {
                id: reading
                objectName: "transcript"
                anchors.fill: parent
                clip: true
                spacing: 9
                model: Dialogue.lines
                interactive: false
                activeFocusOnTab: true
                Accessible.role: Accessible.List
                Accessible.name: "Transcript. Click a word to go there. Hold Shift and click to choose a phrase. Double-click to choose a sentence."
                ScrollBar.vertical: ScrollBar {
                    policy: reading.contentHeight > reading.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                }
                // With words chosen, these keys act on them instead of on the timeline.
                Keys.onShortcutOverride: event => event.accepted = panel.chosen && (event.matches(StandardKey.Copy)
                                                                                    || [Qt.Key_Up, Qt.Key_Down, Qt.Key_Escape].includes(event.key))
                Keys.onPressed: event => {
                    if (panel.chosen && event.matches(StandardKey.Copy)) {
                        panel.copyChosen();
                        event.accepted = true;
                        return;
                    }
                    const step = event.key === Qt.Key_Right ? 1 : event.key === Qt.Key_Left ? -1 : 0;
                    if (step && panel.first >= 0) {
                        const extend = event.modifiers & Qt.ShiftModifier;
                        panel.choose(Math.max(0, Math.min(Dialogue.wordCount - 1, panel.last + step)), extend);
                        if (!extend)
                            Studio.player.seek(Dialogue.frameOf(panel.last));
                        event.accepted = true;
                    } else if (event.key === Qt.Key_Escape && panel.chosen) {
                        panel.clear();
                        event.accepted = true;
                    } else if ((event.key === Qt.Key_Up || event.key === Qt.Key_Down) && panel.chosen) {
                        panel.moveLine(event.key === Qt.Key_Down ? 1 : -1);
                        event.accepted = true;
                    }
                }
                delegate: Line {}
            }
            WheelHandler {
                onWheel: event => {
                    const step = event.pixelDelta.y || event.angleDelta.y / 2;
                    const furthest = Math.max(0, reading.contentHeight - reading.height);
                    reading.contentY = reading.originY + Math.max(0, Math.min(furthest, reading.contentY - reading.originY - step));
                }
            }
            MouseArea {
                anchors.fill: parent
                anchors.rightMargin: 12
                cursorShape: Qt.IBeamCursor
                preventStealing: true
                onPressed: event => {
                    reading.forceActiveFocus(Qt.MouseFocusReason);
                    const index = panel.wordUnder(event.x, event.y);
                    if (index < 0)
                        return panel.clear();
                    panel.choose(index, event.modifiers & Qt.ShiftModifier);
                    if (!(event.modifiers & Qt.ShiftModifier))
                        Studio.player.seek(Dialogue.frameOf(index));
                }
                onDoubleClicked: event => {
                    const index = panel.wordUnder(event.x, event.y);
                    if (index >= 0)
                        panel.choosePhrase(Dialogue.sentence(index), false);
                }
                onPositionChanged: event => {
                    const index = pressed ? panel.wordUnder(event.x, event.y) : -1;
                    if (index >= 0 && index !== panel.last && panel.first >= 0)
                        panel.choose(index, true);
                }
            }
        }
        RowLayout {
            id: correction
            visible: false
            Layout.fillWidth: true
            function apply() {
                const a = panel.from, b = panel.to;
                if (panel.chosen && a === b)
                    Dialogue.correct(a, replacement.text);
                else if (panel.chosen)
                    Dialogue.rewrite(a, b, replacement.text);
                visible = false;
            }
            Field {
                id: replacement
                objectName: "correctedWord"
                Layout.fillWidth: true
                implicitHeight: 32
                topPadding: 4
                bottomPadding: 4
                Accessible.name: "Corrected words"
                onAccepted: correction.apply()
            }
            Tool {
                objectName: "saveWords"
                text: "Save"
                hint: "Fix the text. The cut does not change, and other words keep their time."
                small: true
                primary: true
                onClicked: correction.apply()
            }
        }
        ColumnLayout {
            visible: !panel.styling && !panel.reviewing && Dialogue.wordCount > 0
            Layout.fillWidth: true
            spacing: 7
            Note {
                visible: panel.chosen
                text: panel.from === panel.to ? "“" + Dialogue.phrase(panel.from, panel.to) + "”" : (panel.to - panel.from + 1) + " words chosen"
                maximumLineCount: 1
            }
            RowLayout {
                visible: panel.chosen
                Layout.fillWidth: true
                spacing: 6
                Tool {
                    objectName: "cutWords"
                    text: "Cut from film"
                    hint: "Remove these words with their picture and sound. Later clips move earlier. Undo restores them.  Delete"
                    small: true
                    primary: true
                    Layout.fillWidth: true
                    enabled: panel.editable
                    onClicked: panel.remove()
                }
                Tool {
                    objectName: "fixWord"
                    text: "Fix text"
                    hint: "Correct these words in the transcript and captions. The film does not change."
                    small: true
                    enabled: panel.editable
                    onClicked: {
                        replacement.text = Dialogue.phrase(panel.from, panel.to);
                        correction.visible = true;
                        replacement.forceActiveFocus();
                        replacement.selectAll();
                    }
                }
            }
            RowLayout {
                visible: panel.chosen
                Layout.fillWidth: true
                spacing: 6
                Tool {
                    objectName: "playWords"
                    text: "Play"
                    hint: "Hear only these words before you decide."
                    small: true
                    Layout.fillWidth: true
                    enabled: Studio.ready
                    onClicked: panel.playChosen()
                }
                Tool {
                    objectName: "keepWords"
                    visible: !Studio.readOnly
                    text: "Keep only"
                    hint: "Remove everything before and after these words. Undo restores it."
                    small: true
                    Layout.fillWidth: true
                    enabled: panel.editable
                    onClicked: Dialogue.keepOnly(panel.from, panel.to)
                }
                Tool {
                    objectName: "copyWords"
                    text: "Copy"
                    hint: "Copy these words to use in another app."
                    small: true
                    Layout.fillWidth: true
                    onClicked: panel.copyChosen()
                }
            }
            TextHistory {}
            Note {
                visible: !panel.chosen
                text: "Click a word to go there. Drag or Shift-click to choose a phrase, or double-click for a sentence."
            }
            RowLayout {
                visible: !panel.chosen && !Studio.readOnly && Dialogue.pauses.count === undefined
                Layout.fillWidth: true
                spacing: 6
                Tool {
                    objectName: "findPauses"
                    text: "Find pauses"
                    hint: "Look for silent stretches longer than the length you choose."
                    small: true
                    Layout.fillWidth: true
                    enabled: panel.editable
                    onClicked: Dialogue.findPauses(length.lengths[length.currentIndex])
                }
                Choice {
                    id: length
                    readonly property var lengths: [.4, .7, 1, 2]
                    objectName: "pauseLength"
                    Accessible.name: "Shortest pause to remove"
                    implicitHeight: 30
                    font.pixelSize: 12
                    Layout.preferredWidth: 122
                    model: lengths.map(value => "Over " + value + " s")
                    currentIndex: 1
                }
            }
            ColumnLayout {
                visible: Dialogue.pauses.count !== undefined
                Layout.fillWidth: true
                Note {
                    objectName: "pauseSummary"
                    color: Theme.gold
                    text: Dialogue.pauses.count ? "Found " + Dialogue.pauses.count + (Dialogue.pauses.count === 1 ? " pause" : " pauses") + ". Removing "
                                                  + (Dialogue.pauses.count === 1 ? "it" : "them") + " saves " + Number(Dialogue.pauses.seconds).toFixed(1) + " s."
                                                : "No pauses that long."
                }
                RowLayout {
                    Tool {
                        objectName: "removePauses"
                        visible: !!Dialogue.pauses.count
                        text: "Remove pauses"
                        hint: "Close every pause found. One Undo restores them all."
                        small: true
                        primary: true
                        enabled: panel.editable
                        onClicked: Dialogue.removePauses()
                    }
                    Tool {
                        text: Dialogue.pauses.count ? "Keep them" : "OK"
                        hint: "Leave the cut as it is."
                        small: true
                        quiet: true
                        onClicked: Dialogue.discardPauses()
                    }
                }
            }
            RowLayout {
                visible: !panel.chosen && (Dialogue.fillers > 0 || Dialogue.repeats > 0) && !Studio.readOnly
                Layout.fillWidth: true
                spacing: 6
                Tool {
                    objectName: "removeFillers"
                    visible: Dialogue.fillers > 0
                    text: Dialogue.fillers === 1 ? "Remove 1 filler word" : "Remove " + Dialogue.fillers + " filler words"
                    hint: "Cut every “um” and “uh” shown in gold. One Undo restores them all."
                    small: true
                    Layout.fillWidth: true
                    enabled: panel.editable
                    onClicked: Dialogue.removeFillers()
                }
                Tool {
                    objectName: "reviewTidy"
                    text: Dialogue.fillers ? "Review" : Dialogue.repeats === 1 ? "Review 1 repeat" : "Review " + Dialogue.repeats + " repeats"
                    hint: "Look at each filler, false start and doubled word, then cut only the ones you choose."
                    small: true
                    Layout.fillWidth: !Dialogue.fillers
                    enabled: panel.editable
                    onClicked: Dialogue.reviewTidy()
                }
            }
        }

        ScrollView {
            id: styleScroll
            visible: panel.styling
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            ColumnLayout {
                width: styleScroll.availableWidth - 6
                spacing: 11
                Tick {
                    objectName: "showCaptions"
                    text: "Show captions on the picture"
                    palette.windowText: Theme.text
                    checked: Studio.captions.on
                    enabled: panel.editable && (Dialogue.wordCount > 0 || checked)
                    Hint { text: "Captions appear in the viewer and become part of exported movies." }
                    onToggled: {
                        panel.style({on: checked});
                        checked = Qt.binding(() => Studio.captions.on);
                    }
                }
                Note {
                    visible: !Dialogue.wordCount
                    text: "Transcribe this cut or import subtitles first."
                }
                Note {
                    text: "Position"
                }
                Choice {
                    objectName: "captionPlace"
                    Accessible.name: "Caption position"
                    Layout.fillWidth: true
                    model: ["Bottom", "Center", "Top"]
                    currentIndex: Studio.captions.place
                    enabled: panel.editable
                    onActivated: index => {
                        panel.style({place: index});
                        currentIndex = Qt.binding(() => Studio.captions.place);
                    }
                }
                Adjust {
                    controlName: "captionSize"
                    label: "Caption size"
                    from: 50
                    to: 200
                    step: 5
                    unit: "%"
                    compact: true
                    value: Studio.captions.size
                    enabled: panel.editable
                    onReleased: position => {
                        panel.style({size: Math.round(position)});
                        value = Qt.binding(() => Studio.captions.size);
                    }
                }
                Tick {
                    text: "Dark box behind the words"
                    palette.windowText: Theme.text
                    checked: Studio.captions.boxed
                    enabled: panel.editable
                    Hint { text: "Keep captions readable over bright pictures." }
                    onToggled: {
                        panel.style({boxed: checked});
                        checked = Qt.binding(() => Studio.captions.boxed);
                    }
                }
                Tick {
                    objectName: "highlightWords"
                    text: "Color each word as it is said"
                    palette.windowText: Theme.text
                    checked: Studio.captions.highlight
                    enabled: panel.editable
                    Hint { text: "Follow the voice word by word, as in short social videos." }
                    onToggled: {
                        panel.style({highlight: checked});
                        checked = Qt.binding(() => Studio.captions.highlight);
                    }
                }
                ColumnLayout {
                    id: checks
                    readonly property var issues: Dialogue.captionIssues
                    property int shown: 0
                    readonly property var issue: issues[Math.min(shown, issues.length - 1)] || ({})
                    visible: issues.length > 0
                    Layout.fillWidth: true
                    spacing: 5
                    onIssuesChanged: shown = Math.max(0, Math.min(shown, issues.length - 1))
                    function go(step) {
                        shown = (shown + step + issues.length) % issues.length;
                        Studio.player.seek(Dialogue.frameOf(issue.first));
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Note {
                            objectName: "captionIssue"
                            color: Theme.gold
                            text: (checks.issues.length > 1 ? Math.min(checks.shown, checks.issues.length - 1) + 1 + " of " + checks.issues.length + ". " : "")
                                  + (checks.issue.problem || "")
                        }
                        Tool {
                            visible: checks.issues.length > 1
                            glyph: "previous"
                            hint: "Previous caption to check."
                            small: true
                            quiet: true
                            onClicked: checks.go(-1)
                        }
                        Tool {
                            objectName: "nextIssue"
                            visible: checks.issues.length > 1
                            glyph: "next"
                            hint: "Next caption to check."
                            small: true
                            quiet: true
                            onClicked: checks.go(1)
                        }
                    }
                    Tool {
                        objectName: "showIssue"
                        text: "Show in transcript"
                        hint: "Choose this caption’s words, ready to shorten."
                        small: true
                        Layout.fillWidth: true
                        onClicked: {
                            const place = checks.issue;
                            Dialogue.discardReview();
                            panel.styling = false;
                            panel.choosePhrase(place, true);
                        }
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: Theme.line
                }
                Tick {
                    objectName: "breakLines"
                    text: "Save long captions on two lines"
                    palette.windowText: Theme.text
                    checked: Dialogue.breakLines
                    Hint { text: "Divide long captions evenly in the SRT or VTT file." }
                    onToggled: {
                        Dialogue.breakLines = checked;
                        checked = Qt.binding(() => Dialogue.breakLines);
                    }
                }
                Tool {
                    objectName: "saveSubtitles"
                    text: "Save subtitles or text…"
                    hint: "Write an SRT or VTT file that matches this cut, or a plain text transcript."
                    glyph: "export"
                    Layout.fillWidth: true
                    enabled: Dialogue.wordCount > 0
                    onClicked: {
                        subtitleTarget.selectedFile = Dialogue.suggestedCaptions("srt");
                        subtitleTarget.open();
                    }
                }
                Tool {
                    text: "Import subtitles…"
                    hint: "Replace the transcript with the words and times in an SRT or VTT file."
                    glyph: "import"
                    quiet: true
                    Layout.fillWidth: true
                    enabled: panel.editable
                    onClicked: subtitlePicker.open()
                }
                Note {
                    visible: Dialogue.supported && Dialogue.wordCount > 0
                    text: "Wrong language, or want a fresh start?"
                }
                LanguageChoice {
                    visible: Dialogue.supported && Dialogue.wordCount > 0
                }
                Tool {
                    visible: Dialogue.supported && Dialogue.wordCount > 0
                    text: "Transcribe again"
                    hint: "Listen to this cut again. New words replace your corrections and imported subtitles."
                    quiet: true
                    Layout.fillWidth: true
                    enabled: panel.editable
                    onClicked: Dialogue.listenAgain()
                }
            }
        }
    }
}
