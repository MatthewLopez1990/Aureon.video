pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// One voice for every line of the film.
Sheet {
    id: sheet
    required property var shell
    readonly property var film: Film.narration
    readonly property var kinds: [{ name: "Your narrator’s own voice", route: "fal.narrator" }]
        .concat(Film.readyVoices.map(v => ({ name: v.name + "  ·  " + v.about, route: "fal.voices", voice: v.name })))
        .concat([{ name: "This Mac  ·  free, to try it out", route: "local.voice" }])
    readonly property var kind: kinds[who.currentIndex] || kinds[0]
    readonly property bool own: kind.route === "fal.narrator"
    readonly property var voice: ({ route: kind.route, name: kind.voice || "", line: speaker })
    property var rows: []
    property int speaker: -1
    property var quote: ({})
    property bool loaded: false
    property bool asked: false
    readonly property int chosen: (quote.missing || 0) + (quote.ready || 0)
    title: "One narrator"
    function openNarrator() {
        Studio.player.pause();
        rows = [];
        quote = {};
        loaded = asked = false;
        open();
        listen();
    }
    function listen() {
        if (film.ready)
            return load();
        if (Studio.busy)
            return;
        if (asked) // It could not hear the film, and the reason is on screen.
            return close();
        asked = true;
        Film.readNarration();
    }
    function load() {
        if (loaded)
            return;
        loaded = true;
        speaker = film.speaker;
        const known = kinds.findIndex(k => k.route === film.route && (k.voice || "") === (film.name || ""));
        who.currentIndex = Math.max(0, known);
        rows = film.lines.map(line => Object.assign({ again: false }, line));
        refresh();
    }
    function change(index, key, value) {
        rows[index][key] = value;
        pricing.restart();
    }
    function refresh() {
        if (loaded)
            quote = Film.estimateNarration(rows, voice);
    }
    onVoiceChanged: refresh()
    Timer {
        id: pricing
        interval: 120
        onTriggered: sheet.refresh()
    }
    Connections {
        target: Studio
        enabled: sheet.visible && !sheet.loaded
        function onJobsChanged() { sheet.listen(); }
    }
    Connections {
        target: Film
        enabled: sheet.visible
        function onNarrationChanged() {
            if (sheet.film.ready)
                sheet.load();
            sheet.refresh();
        }
        function onConnectionsChanged() { sheet.refresh(); }
    }
    ColumnLayout {
        width: parent.width
        spacing: sheet.compactSheet ? 9 : 12
        SetupNote {
            text: "Have one voice say every line of your film. New lines keep their moments, and the wind, water and rooms around them stay."
        }
        RowLayout {
            visible: !sheet.loaded
            spacing: 12
            ActivityRing { tint: Theme.teal; implicitWidth: 24; implicitHeight: 24 }
            LabelText { text: "Listening for every line on this Mac…"; color: Theme.secondary }
        }
        SetupNote {
            objectName: "narratorSilent"
            visible: sheet.loaded && !sheet.rows.length
            text: "Nobody speaks in this cut. Add footage or a recording with a voice first."
        }
        RowLayout {
            visible: sheet.rows.length > 0
            spacing: 10
            LabelText { text: "Voice"; color: Theme.secondary }
            Choice {
                id: who
                objectName: "narratorVoice"
                Accessible.name: "Narrator’s voice"
                Layout.fillWidth: true
                textRole: "name"
                model: sheet.kinds
            }
        }
        SetupNote {
            objectName: "narratorDisclosure"
            visible: sheet.rows.length > 0
            font.pixelSize: 12
            text: sheet.own ? "Sends the text of each line and up to 15 seconds of this voice to fal, where Chatterbox HD reads them. If it is a real person, ask them first."
                  : sheet.kind.route === "fal.voices" ? "Sends only the text of each line to fal, where ElevenLabs reads them."
                                                      : "Read on this Mac. Nothing is sent and it costs nothing, but it sounds like a computer."
        }
        SetupNote {
            visible: sheet.rows.length > 0
            font.pixelSize: 12
            text: "Leave out lines where you see someone talking. A new reading does not follow their lips."
        }
        Repeater {
            model: sheet.rows.length
            Rectangle {
                id: line
                required property int index
                readonly property var info: sheet.rows[index]
                property bool wanted: info.wanted
                property bool again: false
                Layout.fillWidth: true
                implicitHeight: body.implicitHeight + 18
                radius: 8
                color: Theme.well
                border.color: Theme.line
                ColumnLayout {
                    id: body
                    x: 10
                    y: 9
                    width: parent.width - 20
                    spacing: 7
                    RowLayout {
                        spacing: 8
                        Tick {
                            objectName: "narratorLine-" + line.index
                            Layout.fillWidth: false
                            readonly property int second: Math.floor(Studio.seconds(line.info.first))
                            text: Math.floor(second / 60) + ":" + String(second % 60).padStart(2, "0")
                            Accessible.name: "Say line " + (line.index + 1) + " again"
                            checked: line.wanted
                            onToggled: {
                                line.wanted = checked;
                                sheet.change(line.index, "wanted", checked);
                            }
                        }
                        LabelText {
                            readonly property string pitch: line.info.height > 0 ? "Higher voice" : line.info.height < 0 ? "Deeper voice" : ""
                            text: line.info.note || (line.again ? "Will be read again" : line.info.take ? "New voice" : pitch)
                            color: line.info.note ? Theme.caution : line.info.take && !line.again ? Theme.teal : Theme.secondary
                            font.pixelSize: 12
                            Layout.fillWidth: true
                            Hint { text: parent.truncated ? parent.text : "" }
                        }
                        Tool {
                            objectName: "narratorSpeaker-" + line.index
                            visible: sheet.own
                            small: true
                            quiet: !active
                            active: sheet.speaker === line.index
                            text: active ? "Narrator" : "Use this voice"
                            hint: "Every line will be said in the voice of this one."
                            onClicked: sheet.speaker = line.index
                        }
                        Tool {
                            visible: !!line.info.take && line.wanted
                            small: true
                            quiet: true
                            active: line.again
                            glyph: "clockwise"
                            hint: "Record a different reading of this line."
                            Accessible.name: "Read line " + (line.index + 1) + " again"
                            onClicked: {
                                line.again = !line.again;
                                sheet.change(line.index, "again", line.again);
                            }
                        }
                        Tool {
                            small: true
                            glyph: "play"
                            tint: Theme.teal
                            hint: "Play this line in your film."
                            Accessible.name: "Play line " + (line.index + 1)
                            onClicked: Studio.player.playRange(line.info.first, line.info.end)
                        }
                    }
                    TextBox {
                        objectName: "narratorText-" + line.index
                        Layout.fillWidth: true
                        implicitHeight: Math.min(116, input.contentHeight + 24)
                        input.padding: 12
                        textSize: 13
                        opacity: line.wanted ? 1 : .45
                        readOnly: !line.wanted
                        name: "Line " + (line.index + 1)
                        Component.onCompleted: text = line.info.text
                        onTextChanged: if (text !== line.info.text) sheet.change(line.index, "text", text)
                    }
                }
            }
        }
    }
    sheetFooter: ColumnLayout {
        width: parent.width
        spacing: 8
        SetupNote {
            objectName: "narratorIssue"
            visible: !!sheet.quote.issue || sheet.film.underway > 0
            text: sheet.film.underway > 0 ? "Lines are being recorded. They go into the film when the last one is ready." : sheet.quote.issue || ""
            color: Theme.caution
        }
        RowLayout {
            spacing: 8
            Tool {
                objectName: "originalVoices"
                visible: !!sheet.film.narrated
                text: "Original voices"
                hint: "Bring back the voices your shots came with. The new readings are kept."
                enabled: !Studio.busy && !Studio.readOnly && !sheet.film.underway
                onClicked: {
                    sheet.close();
                    Film.originalVoices();
                }
            }
            Tool {
                objectName: "narratorLimit"
                visible: (sheet.quote.suggestedLimit || 0) > 0
                text: "Set $" + (sheet.quote.suggestedLimit || 0).toFixed(2) + " limit"
                hint: "Raise the project limit to cover these lines. This does not send anything."
                onClicked: Film.budget = sheet.quote.suggestedLimit
            }
            Tool {
                objectName: "narratorConnect"
                visible: (sheet.quote.issue || "").includes("Connect fal")
                text: "Connect fal…"
                onClicked: {
                    sheet.close();
                    sheet.shell.production.connectAccounts();
                }
            }
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "recordNarration"
                primary: true
                glyph: "audio"
                Layout.minimumWidth: 200
                readonly property string lines: (sheet.quote.missing || 0) === 1 ? "1 line" : (sheet.quote.missing || 0) + " lines"
                text: !sheet.chosen || sheet.quote.missing ? (sheet.kind.route === "local.voice" ? "Read " + lines : "Send & record " + lines + (sheet.quote.cost > 0 ? "  ·  " + sheet.quote.price : ""))
                                                           : "Put this voice in the film"
                enabled: sheet.chosen > 0 && !sheet.quote.issue && !sheet.film.underway && Studio.ready && !Studio.busy && !Studio.readOnly
                onClicked: {
                    const lines = sheet.rows, voice = sheet.voice;
                    sheet.close();
                    Film.recordNarration(lines, voice);
                }
            }
        }
    }
}
