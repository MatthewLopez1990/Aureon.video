pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// One piece of original music for the whole cut, in place of whatever its shots came with.
Sheet {
    id: sheet
    required property var shell
    readonly property var current: Film.score
    readonly property var film: Film.scoring
    readonly property var composer: Film.composers[who.currentIndex] ?? { id: "local", name: "" }
    readonly property var performer: Film.performers[player.currentIndex] ?? { id: "", name: "" }
    readonly property bool paid: performer.id !== ""
    readonly property bool revising: !!current.title && revise.checked
    readonly property bool valid: direction.text.length <= 1000
    property var quote: ({})
    property var prices: []
    title: current.title ? "Your score" : "Make a score"
    function openScore() {
        Studio.player.pause();
        direction.text = "";
        revise.checked = true;
        clear.checked = true;
        who.currentIndex = 0;
        refresh();
        // The best players come first, once there is an account to pay them with.
        player.currentIndex = prices[0] && prices[0].account ? 0 : Film.performers.length - 1;
        refresh();
        open();
    }
    function refresh() {
        prices = Film.performers.map(p => Film.estimateScore(p.id));
        quote = prices[Math.max(0, player.currentIndex)] || {};
    }
    onPerformerChanged: refresh()
    Connections {
        target: Film
        enabled: sheet.visible
        function onConnectionsChanged() { sheet.refresh(); }
        function onJobsChanged() { sheet.refresh(); }
    }
    ColumnLayout {
        width: parent.width
        spacing: sheet.compactSheet ? 9 : 12
        SetupNote {
            text: "One piece of original music for the whole cut, written to your story. It gets its own track, turns where your film turns and makes room for voices."
        }
        Rectangle {
            visible: !!sheet.current.title
            Layout.fillWidth: true
            implicitHeight: about.implicitHeight + 22
            radius: 8
            color: Theme.well
            border.color: Theme.line
            ColumnLayout {
                id: about
                x: 12
                y: 11
                width: parent.width - 24
                spacing: 4
                LabelText {
                    objectName: "scoreTitle"
                    text: sheet.current.title || ""
                    font.weight: Font.DemiBold
                    Layout.fillWidth: true
                }
                SetupNote {
                    visible: !!sheet.current.about
                    text: sheet.current.about || ""
                }
                Tick {
                    id: revise
                    objectName: "reviseScore"
                    Layout.topMargin: 4
                    text: "Change this score instead of starting over"
                    checked: true
                }
            }
        }
        GridLayout {
            columns: 2
            columnSpacing: 10
            rowSpacing: 8
            LabelText { text: "Played by"; color: Theme.secondary }
            Choice {
                id: player
                objectName: "scorePerformer"
                Accessible.name: "Played by"
                Layout.fillWidth: true
                model: Film.performers.map((p, i) => p.name + "  ·  " + (p.id ? (sheet.prices[i] || {}).price || "" : "free"))
            }
            LabelText { text: "Composer"; color: Theme.secondary }
            Choice {
                id: who
                objectName: "scoreComposer"
                Accessible.name: "Composer"
                Layout.fillWidth: true
                textRole: "name"
                model: Film.composers
            }
        }
        TextBox {
            id: direction
            objectName: "scoreDirection"
            Layout.fillWidth: true
            Layout.preferredHeight: sheet.compactSheet ? 78 : 96
            name: "Direction for the music"
            placeholder: sheet.revising ? "What should change? Try “Slower and softer until the strike, then silence.”"
                                        : "How should it feel? Try “Calm and curious. Unsettling before the strike. End on one quiet piano note.”"
        }
        SetupNote {
            visible: !sheet.valid
            text: "Shorten the direction to 1,000 characters."
            color: Theme.caution
        }
        Tick {
            id: clear
            objectName: "clearShots"
            visible: !!sheet.film.canClear && (!!sheet.film.shots || !!sheet.film.cleared)
            text: "Take out the music my shots came with"
            checked: true
        }
        SetupNote {
            visible: clear.visible
            Layout.leftMargin: 26
            Layout.topMargin: -6
            font.pixelSize: 12
            text: clear.checked ? "Voices, water, wind and rooms stay. This happens on your Mac and can take a few minutes the first time. Your recordings do not change."
                                : "The new score plays on top of the music in your shots."
        }
        SetupNote {
            objectName: "scoreDisclosure"
            readonly property string described: sheet.composer.id === "local" ? "Written on this device from your shots, cuts and what is said."
                : "One request to " + (sheet.composer.id === "chatgpt" ? "ChatGPT" : "Claude") + " sends your direction, the saved story, what each shot shows, when it starts and what is said"
                  + (sheet.composer.id === "chatgpt" ? ", with one small frame from every shot" : "")
                  + (sheet.revising ? sheet.composer.id === "chatgpt" ? ", the current score and the sound of your film" : ", and the current score" : "")
                  + ". It counts toward your plan’s limits."
            text: described + (sheet.paid ? " Then a description of the music for each part goes to fal, where " + sheet.performer.name + " plays it. Your pictures and sound do not go there."
                                          : sheet.composer.id === "local" ? " Nothing is sent." : " It usually takes two to three minutes.")
        }
        SetupNote {
            visible: Film.composers.length < 2
            font.pixelSize: 12
            text: "For music composed to your picture, turn on online access and connect ChatGPT or Claude in Connections."
        }
    }
    sheetFooter: ColumnLayout {
        width: parent.width
        spacing: 8
        SetupNote {
            objectName: "scoreIssue"
            visible: !!text
            text: sheet.film.underway > 0 ? "Your score is being played. It goes into the film when it is ready."
                  : sheet.film.waiting ? "A score you ordered is ready for its cut." : sheet.quote.issue || ""
            color: sheet.film.waiting ? Theme.teal : Theme.caution
        }
        RowLayout {
            spacing: 8
            Tool {
                objectName: "placeScore"
                visible: !!sheet.film.waiting
                text: "Put it in the film"
                glyph: "audio"
                enabled: Studio.ready && !Studio.busy && !Studio.readOnly
                onClicked: {
                    sheet.close();
                    Film.placeScore();
                }
            }
            Tool {
                objectName: "ownMusic"
                visible: !!sheet.film.cleared
                text: "Shots’ own music"
                hint: "Bring back the music your shots came with. Your score stays."
                enabled: Studio.ready && !Studio.busy && !Studio.readOnly
                onClicked: {
                    sheet.close();
                    Film.ownMusic();
                }
            }
            Tool {
                objectName: "takeMusicOut"
                visible: !!sheet.film.canClear && !!sheet.film.shots && !sheet.film.cleared && !sheet.film.waiting
                text: "Only take music out"
                hint: "Take out the music your shots came with, without making a new score. Voices, water, wind and rooms stay."
                enabled: Studio.ready && !Studio.busy && !Studio.readOnly
                onClicked: {
                    sheet.close();
                    Film.takeMusicOut();
                }
            }
            Tool {
                objectName: "scoreLimit"
                visible: (sheet.quote.suggestedLimit || 0) > 0
                text: "Set $" + (sheet.quote.suggestedLimit || 0).toFixed(2) + " limit"
                hint: "Raise the project limit to cover this score. This does not send anything."
                onClicked: Film.budget = sheet.quote.suggestedLimit
            }
            Tool {
                objectName: "scoreConnect"
                visible: (sheet.quote.issue || "").includes("Connect fal")
                text: "Connect fal…"
                onClicked: {
                    sheet.close();
                    sheet.shell.production.connectAccounts();
                }
            }
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "makeScore"
                primary: true
                glyph: "audio"
                readonly property var words: sheet.revising ? ["Change score", "Send & change score"]
                                             : sheet.current.title ? ["Replace score", "Send & replace score"] : ["Make score", "Send & make score"]
                text: words[sheet.composer.id === "local" && !sheet.paid ? 0 : 1] + (sheet.paid && sheet.quote.cost > 0 ? "  ·  " + sheet.quote.price : "")
                Layout.minimumWidth: 190
                enabled: sheet.valid && !sheet.quote.issue && !sheet.film.underway && Studio.ready && !Studio.busy && !Studio.readOnly
                onClicked: {
                    sheet.close();
                    Film.makeScore(direction.text, sheet.composer.id, sheet.revising, sheet.performer.id, clear.checked);
                }
            }
        }
    }
}
