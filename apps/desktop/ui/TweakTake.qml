pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// Say what should be different in a finished take. The result is another take of the same shot.
Item {
    id: host
    required property var shell
    anchors.fill: parent
    readonly property bool opened: sheet.visible

    property var take: ({})
    property string way: "edit" // edit, look or fresh
    property bool picked: false // The filmmaker chose a way, so typing no longer changes it.
    property var advice: ({})
    property string advisedFor: ""
    readonly property string takeId: take.id || ""
    readonly property bool canAsk: Film.online && !!Film.subscriptions.find(plan => plan.id === "chatgpt" && plan.connected)
    readonly property var models: sheet.visible && takeId ? Film.tweakModels(takeId, way) : []
    readonly property string modelId: modelChoice.currentRow?.id || ""
    readonly property var quote: sheet.visible && modelId && Film.spending ? Film.estimateTweak(takeId, way, modelId) : ({})
    readonly property bool ready: !!words.text.trim() && !!modelId && !!quote.seconds && !quote.issue
                                  && !Studio.busy && !Studio.readOnly
    readonly property var ideas: [
        ["Fix something odd", "Fix the "],
        ["Another action", "Instead, "],
        ["Another opening", "Start with "],
        ["Camera", "Move the camera "],
        ["Light", "Change the light to "]
    ]

    function openFor(row, wish = "") {
        take = row;
        words.text = wish;
        picked = false;
        way = Film.tweakModels(takeId, "edit").length ? "edit" : Film.tweakModels(takeId, "look").length ? "look" : "fresh";
        forgetAdvice();
        wordsEdited();
        sheet.open();
        words.input.forceActiveFocus();
    }
    function forgetAdvice() {
        advice = ({});
        advisedFor = "";
        detail.text = way === "edit" ? "" : Film.takeStory(takeId);
    }
    function wordsEdited() {
        if (advice.method && words.text !== advisedFor)
            forgetAdvice();
        // An edit keeps the timing of a take, so another opening needs another take.
        if (!picked && Film.tweakModels(takeId, "look").length)
            way = Film.changesOpening(words.text) ? "look" : Film.tweakModels(takeId, "edit").length ? "edit" : "look";
    }
    function choose(next) {
        picked = true;
        way = next;
    }
    function send() {
        if (!ready)
            return;
        const id = takeId, how = way, text = words.text, more = detail.text, model = modelId;
        sheet.close();
        Film.tweakTake(id, how, text, more, model);
    }
    onWayChanged: if (!advice.method) forgetAdvice()
    onModelsChanged: {
        const wanted = takeId ? Film.preferredTweak(takeId, way) : "";
        modelChoice.currentIndex = Math.max(0, models.findIndex(row => row.id === wanted));
    }
    Connections {
        target: Film
        function onTakeAdvised(result) {
            if (result.takeId !== host.takeId || !sheet.visible)
                return;
            host.advice = result;
            host.advisedFor = words.text;
            host.picked = true;
            if (result.method === "edit" || result.method === "look") {
                host.way = result.method;
                detail.text = result.prompt;
            }
        }
    }
    component Note: LabelText {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.secondary
        font.pixelSize: 12
        lineHeight: 1.18
    }
    component Segment: Tool {
        small: true
        quiet: true
        implicitHeight: 32
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Accessible.checkable: true
        Accessible.checked: active
    }
    component Caption: LabelText {
        Layout.fillWidth: true
        font.pixelSize: 12
        font.weight: Font.DemiBold
        color: Theme.secondary
    }
    Sheet {
        id: sheet
        objectName: "tweakSheet"
        title: "Tweak this take"
        width: Math.min(600, host.width - 36)
        ColumnLayout {
            width: parent.width
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Rectangle {
                    Layout.preferredWidth: 176
                    Layout.preferredHeight: 99
                    radius: 8
                    color: Theme.surround
                    border.color: Theme.line
                    Image {
                        anchors.fill: parent
                        anchors.margins: 4
                        source: host.take.image || ""
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true
                    }
                }
                TextBox {
                    id: words
                    objectName: "tweakWords"
                    Layout.fillWidth: true
                    Layout.preferredHeight: 99
                    name: "What should be different"
                    placeholder: "What should be different? Like “the fox has one tail, not two” or “show the empty den first”"
                    submits: true
                    onEdited: host.wordsEdited()
                    onSubmitted: host.send()
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: host.ideas
                    Tool {
                        required property var modelData
                        required property int index
                        objectName: "tweakIdea" + index
                        small: true
                        quiet: true
                        text: modelData[0]
                        hint: "Begin with “" + modelData[1].trim() + "”."
                        onClicked: {
                            words.text = modelData[1];
                            host.picked = false;
                            host.wordsEdited();
                            words.input.forceActiveFocus();
                            words.input.cursorPosition = words.text.length;
                        }
                    }
                }
            }
            Tool {
                objectName: "askAboutTake"
                visible: host.canAsk
                Layout.fillWidth: true
                glyph: "spark"
                tint: Theme.violet
                text: "Let ChatGPT watch the take and write the instructions"
                hint: "Send numbered frames of this take and your words to ChatGPT. It picks the way that can show what you asked for and writes exact instructions for the video model. Uses your plan. Nothing is ordered."
                enabled: !Studio.busy && !!words.text.trim()
                onClicked: Film.askAboutTake(host.takeId, words.text)
            }
            Rectangle {
                visible: !!host.advice.note
                Layout.fillWidth: true
                implicitHeight: advised.implicitHeight + 22
                radius: 8
                color: Qt.alpha(Theme.violet, .08)
                border.color: Qt.alpha(Theme.violet, .28)
                RowLayout {
                    id: advised
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.margins: 13
                    spacing: 11
                    Glyph { Layout.alignment: Qt.AlignTop; name: "spark"; ink: Theme.violet; size: 16 }
                    Note {
                        objectName: "tweakAdvice"
                        text: "ChatGPT: " + (host.advice.note || "") + (host.advice.method === "smooth" ? " Put this take in your cut and use Fix shot to smooth it for free." : "")
                        color: Theme.text
                        font.pixelSize: 13
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 40
                radius: 10
                color: Theme.surround
                border.color: Theme.line
                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 4
                    spacing: 4
                    Segment {
                        objectName: "tweakEdit"
                        active: host.way === "edit"
                        glyph: "spark"
                        text: "Change this take"
                        hint: "Keep the action and camera. Change what you say. Best for wrong details, things to remove, light and background."
                        onClicked: host.choose("edit")
                    }
                    Segment {
                        objectName: "tweakLook"
                        active: host.way === "look"
                        glyph: "film"
                        text: "New take, same look"
                        hint: "Make another take with this place, light and characters. Best for another action, timing or opening."
                        onClicked: host.choose("look")
                    }
                    Segment {
                        objectName: "tweakFresh"
                        active: host.way === "fresh"
                        glyph: "text"
                        text: "New take"
                        hint: "Make another take from your words and the references of this shot. This take is not used."
                        onClicked: host.choose("fresh")
                    }
                }
            }
            Caption {
                visible: detail.visible
                text: host.advice.method ? "Instructions ChatGPT wrote for the model" : "What the take shows now"
                color: host.advice.method ? Theme.violet : Theme.secondary
            }
            TextBox {
                id: detail
                objectName: "tweakDetail"
                visible: host.way !== "edit" || !!host.advice.method
                Layout.fillWidth: true
                Layout.preferredHeight: 104
                name: "Description for the model"
                placeholder: "Describe the shot from start to end."
            }
            Note {
                text: "Your words are sent first and lead. " + (host.way === "edit" ? "The model is told to keep everything else the same."
                                                                                    : "Where the description differs, the model is told to follow you.")
            }
            Rectangle {
                visible: host.models.length > 0
                Layout.fillWidth: true
                implicitHeight: 1
                color: Theme.line
            }
            ModelChoice {
                id: modelChoice
                objectName: "tweakModel"
                visible: host.models.length > 0
                Layout.fillWidth: true
                model: host.models
                Accessible.name: "Video model for this tweak"
            }
            RowLayout {
                visible: host.models.length > 0
                Layout.fillWidth: true
                spacing: 14
                Note { Layout.alignment: Qt.AlignVCenter; text: modelChoice.currentRow?.format || "" }
                LabelText {
                    objectName: "tweakQuote"
                    text: host.quote.price ? host.quote.price + " for " + host.quote.seconds + " s" : ""
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                }
            }
            Note {
                visible: host.models.length > 0 && !!host.quote.issue
                text: host.quote.issue || ""
                color: Theme.caution
            }
            Tool {
                objectName: "tweakLimit"
                visible: !!host.quote.budgetBlocked && host.quote.suggestedLimit > 0
                small: true
                text: "Set $" + Number(host.quote.suggestedLimit || 0).toFixed(2) + " limit"
                hint: "Raise the project limit to cover this estimate. This does not request media."
                onClicked: Film.budget = host.quote.suggestedLimit
            }
            RowLayout {
                visible: !host.models.length
                Layout.fillWidth: true
                spacing: 8
                Note { text: "No connected video account can do this for a take of this length. Try another way, or connect fal to use Kling." ; color: Theme.caution }
                Tool {
                    small: true
                    text: "Open Connections"
                    onClicked: {
                        sheet.close();
                        host.shell.production.connectAccounts();
                    }
                }
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Tool {
                text: "Cancel"
                quiet: true
                onClicked: sheet.close()
            }
            LabelText {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                wrapMode: Text.Wrap
                font.pixelSize: 12
                color: Theme.secondary
                text: !words.text.trim() ? "Say what should be different." : Film.videoWorking ? "Starts when the current clip is done." : ""
            }
            Tool {
                objectName: "sendTweak"
                primary: true
                glyph: "spark"
                text: host.quote.price ? "Make it  ·  " + host.quote.price : "Make it"
                hint: "Order this now. The result arrives as a new take of this shot and the current take stays."
                enabled: host.ready
                onClicked: host.send()
            }
        }
    }
}
