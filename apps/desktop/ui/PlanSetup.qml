pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

ColumnLayout {
    id: page
    property string selected: ""
    readonly property var plan: Film.subscriptions.find(row => row.id === selected) || ({})
    readonly property bool chat: selected === "chatgpt"
    readonly property bool canLink: !Film.working && !Studio.busy
    readonly property string writerId: plan.connected && Film.online ? plan.id : plan.manual ? "web." + plan.id : ""
    function writes(id) {
        return Film.defaults.writer === id || Film.defaults.writer === "web." + id;
    }
    signal resetScroll
    spacing: 14
    function reset() {
        selected = "";
        resetScroll();
    }
    ColumnLayout {
        visible: page.selected === ""
        Layout.fillWidth: true
        spacing: 12
        RoomHeader {
            title: "Choose a writing assistant"
            caption: "Turn a sentence into scenes, shot descriptions and reference images. You decide what to keep and when to send a prompt to a video service."
        }
        Repeater {
            model: Film.subscriptions
            SetupOption {
                required property var modelData
                objectName: "plan-" + modelData.id
                Layout.fillWidth: true
                text: modelData.name
                mark: modelData.id === "chatgpt" ? "GPT" : modelData.name.slice(0, 1)
                detail: modelData.id === "chatgpt" ? "Write with Codex and create images where available" :
                        modelData.id === "claude" ? "Write and plan shots with Claude Code" : "Bring suggestions and images back from the Gemini app"
                status: page.writes(modelData.id) ? "In use" : modelData.connected ? "Linked" : modelData.manual ? "Copy & paste" : ""
                onClicked: {
                    page.selected = modelData.id;
                    page.resetScroll();
                }
            }
        }
        SetupNote {
            text: "Prefer to stay offline? Quick plan works without an account. More local writing options are available in Story."
        }
    }
    RowLayout {
        visible: !!page.selected
        Layout.fillWidth: true
        Tool {
            objectName: "allPlans"
            text: "All assistants"
            glyph: "back"
            small: true
            quiet: true
            onClicked: page.reset()
        }
        LabelText {
            text: page.plan.name || ""
            font.pixelSize: 20
            font.weight: Font.DemiBold
            Layout.fillWidth: true
        }
        LabelText {
            visible: !!page.plan.connected
            color: Theme.teal
            text: page.plan.label || ""
        }
    }
    Tool {
        objectName: "usePlan"
        visible: !!page.writerId && !page.writes(page.selected)
        text: "Use in Story"
        hint: "Make this the writing assistant for Story. Your text is sent only when you ask, after you review it."
        primary: true
        small: true
        enabled: page.canLink
        onClicked: Film.prefer("writer", page.writerId)
    }
    Rectangle {
        visible: !!page.plan.client
        Layout.fillWidth: true
        implicitHeight: nativeContent.implicitHeight + 28
        color: Theme.raised
        border.color: Theme.line
        radius: 10
        ColumnLayout {
            id: nativeContent
            width: parent.width - 32
            anchors.centerIn: parent
            spacing: 9
            LabelText {
                text: page.plan.connected ? "Linked through " + page.plan.client :
                      "Use your subscription through " + (page.plan.client || "")
                font.weight: Font.DemiBold
                font.pixelSize: 15
                color: page.plan.connected ? Theme.teal : Theme.caution
            }
            SetupNote {
                text: page.plan.connected ? (page.chat && page.plan.images ?
                    "Use this writer in Story or choose Images via Codex in Assets. Codex selects the image model." :
                    "Select this writer in Story to draft scenes, shots and references.") :
                    page.plan.installed ? "Sign in with your account in the browser. Return here after signing in. No API key or password goes into Aureon." :
                    page.chat && Qt.platform.os === "osx" ? "Install the ChatGPT Mac app with Codex or the Codex CLI. Then choose Check again." :
                    "Install the official " + (page.plan.client || "") + " command-line app using the guide, then choose Check again."
            }
            SetupNote {
                text: "Uses your plan’s limits and any extra usage you enable there. Your project’s API spending limit applies separately."
                font.pixelSize: 12
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Tool {
                    visible: !page.plan.installed
                    text: "Installation guide"
                    glyph: "pop"
                    onClicked: Qt.openUrlExternally(page.plan.install)
                }
                Tool {
                    visible: !page.plan.installed
                    text: "Check again"
                    enabled: page.canLink
                    onClicked: Film.refreshClients()
                }
                Tool {
                    objectName: "linkPlan"
                    hint: "Use the installed provider client to sign in or check the linked plan."
                    visible: !!page.plan.installed
                    primary: !page.plan.connected
                    text: !Film.online ? "Allow online access & " + (page.plan.connected ? "check" : "sign in") :
                          page.plan.connected ? "Check sign-in" : "Sign in with " + (page.plan.name || "")
                    enabled: page.canLink
                    glyph: page.plan.connected ? "link" : "pop"
                    onClicked: {
                        Film.online = true;
                        Film.connectPlan(page.selected);
                    }
                }
                Item { Layout.fillWidth: true }
                Tool {
                    visible: !!page.plan.connected
                    text: "Disconnect"
                    objectName: "disconnectPlan"
                    quiet: true
                    enabled: page.canLink
                    onClicked: removePlan.open()
                }
            }
        }
    }
    ColumnLayout {
        visible: !!page.selected
        Layout.fillWidth: true
        spacing: 9
        LabelText {
            text: page.plan.client ? "Or use the " + page.plan.name + " app" : "Use Gemini with copy and paste"
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }
        SetupNote {
            text: page.selected === "gemini" ?
                  "Add Gemini as a copy-and-paste option in Story and Assets. Open Gemini with a prepared prompt, then paste the reply or import the saved picture. Your Google sign-in stays in Gemini." :
                  "Use a prepared prompt in your browser and paste the reply back into Story. No installation needed." +
                  (page.chat ? " In Assets, choose a model available in ChatGPT, save the picture and import it." : "")
        }
        Tool {
            id: manual
            objectName: "useBrowser"
            hint: "Offer manual copy and paste with this app. Aureon cannot submit requests for you in that mode."
            text: page.plan.manual ? "Remove copy & paste" : "Add copy & paste"
            active: !!page.plan.manual
            glyph: page.plan.manual ? "check" : "plus"
            enabled: page.canLink
            onClicked: Film.setHandoff(page.selected, !page.plan.manual)
        }
        SetupNote {
            visible: !!page.plan.manual
            text: "Added to the writer menu. You choose when to open the app and paste."
            color: Theme.teal
        }
    }
    Sheet {
        id: removePlan
        parent: Overlay.overlay
        title: "Disconnect " + (page.plan.name || "assistant") + "?"
        ColumnLayout {
            width: parent.width
            spacing: 15
            SetupNote {
                text: Film.online ? "This signs out the profile used by Aureon. Your subscription and the work in your projects stay intact." :
                      "You’re offline. This removes the option from Aureon. Your provider session may remain signed in."
            }
            RowLayout {
                Item { Layout.fillWidth: true }
                Tool {
                    text: "Cancel"
                    onClicked: removePlan.close()
                }
                Tool {
                    text: "Disconnect"
                    objectName: "confirmUnlink"
                    onClicked: {
                        removePlan.close();
                        Film.disconnectPlan(page.selected);
                    }
                }
            }
        }
    }
}
