pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

ColumnLayout {
    id: page
    property var service: null
    property bool showModels: false
    readonly property var names: service?.modelNames || []
    readonly property bool broker: !!service?.broker
    readonly property var saved: Film.accounts.filter(item => item.provider === service?.id)
    property bool compact: false
    property bool adding: false
    property string confirmed: ""
    readonly property bool editable: !Studio.busy && !Film.working
    signal resetScroll
    spacing: compact && broker ? 6 : 13
    function reset() {
        secret.clear();
        account.clear();
        host.clear();
        verified.checked = false;
        adding = false;
        confirmed = "";
        service = null;
        showModels = false;
        resetScroll();
    }
    function choose(provider) {
        service = provider;
        showModels = false;
        if (!saved.length)
            add();
        resetScroll();
    }
    function add() {
        secret.clear();
        host.clear();
        verified.checked = false;
        let candidate = "Personal";
        let n = 2;
        while (saved.some(row => row.name === candidate))
            candidate = "Account " + n++;
        account.text = candidate;
        adding = true;
        resetScroll();
    }
    function saveKey() {
        if (!save.enabled)
            return;
        Film.saveConnection(service.id, account.text, host.text, secret.text);
        secret.clear();
    }
    Connections {
        target: Film
        function onConnectionSaved(provider, name) {
            if (page.service?.id !== provider)
                return;
            page.adding = false;
            page.confirmed = "";
            page.resetScroll();
        }
        function onConnectionChecked(provider, name) {
            if (page.service?.id === provider)
                page.confirmed = name;
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: !page.service
        spacing: page.compact ? 8 : 13
        RoomHeader {
            title: "Choose a video service"
            caption: "An API key is a private code that lets Aureon request videos for you. Video sites often bill API use separately from a monthly plan."
        }
        GridLayout {
            columns: 2
            uniformCellWidths: true
            columnSpacing: 10
            rowSpacing: page.compact ? 6 : 9
            Layout.fillWidth: true
            Repeater {
                model: Film.videoProviders
                SetupOption {
                    id: entry
                    required property var modelData
                    readonly property int count: Film.accounts.filter(item => item.provider === modelData.id).length
                    objectName: "service-" + modelData.id
                    implicitHeight: page.compact ? 56 : 66
                    text: modelData.name
                    mark: modelData.id === "replicate" ? "Re" : modelData.name.slice(0, 1)
                    readonly property var models: modelData.modelNames || []
                    detail: models.length > 1 ? models.length + " models  ·  " + models[0] : models[0] || modelData.models
                    hint: modelData.name + (models.length ? "\n" + models.join("\n") : "  ·  " + modelData.models)
                    status: count ? count + " saved" : ""
                    onClicked: page.choose(modelData)
                }
            }
            SetupNote {
                Layout.leftMargin: 10
                Layout.preferredWidth: 1
                font.pixelSize: 12
                text: "No video account yet? Skip ahead to writing or import your own clips."
            }
        }
    }
    RowLayout {
        visible: !!page.service
        Layout.fillWidth: true
        spacing: 12
        Tool {
            objectName: "allServices"
            text: "All services"
            glyph: "back"
            quiet: true
            small: true
            onClicked: page.reset()
        }
        LabelText {
            text: page.service?.name || ""
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }
        Item { Layout.fillWidth: true }
        Tool {
            objectName: "showServiceModels"
            visible: page.names.length > 0
            small: true
            quiet: !page.showModels
            active: page.showModels
            glyph: page.showModels ? "up" : "down"
            text: page.names.length + (page.names.length === 1 ? " video model" : " video models")
            hint: page.showModels ? "Hide the model list." : "See all the video models available from this provider."
            onClicked: page.showModels = !page.showModels
        }
    }
    SetupNote {
        objectName: "serviceModels"
        visible: !!page.service && page.showModels
        text: page.names.join("  ·  ")
        font.pixelSize: 12
    }
    ColumnLayout {
        visible: !!page.service && !page.adding
        Layout.fillWidth: true
        spacing: 14
        Repeater {
            model: page.saved
            Rectangle {
                id: item
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: 64
                radius: 8
                color: Theme.raised
                border.color: Theme.line
                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 10
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        LabelText {
                            Layout.fillWidth: true
                            text: item.modelData.name
                            font.weight: Font.DemiBold
                            font.pixelSize: 15
                        }
                        LabelText {
                            Layout.fillWidth: true
                            text: page.confirmed === item.modelData.name ? "Connection verified" :
                                  page.broker ? item.modelData.server : "Saved on this device"
                            color: page.confirmed === item.modelData.name ? Theme.teal : Theme.secondary
                        }
                    }
                    Tool {
                        visible: !page.broker
                        objectName: "testKey-" + item.modelData.name
                        text: Film.online ? "Check key" : "Turn on & check"
                        enabled: page.editable
                        small: true
                        onClicked: {
                            page.confirmed = "";
                            Film.online = true;
                            Film.checkConnection(item.modelData.provider, item.modelData.name);
                        }
                    }
                    Tool {
                        active: item.modelData.active
                        text: active ? "Active" : "Use account"
                        glyph: active ? "check" : ""
                        small: true
                        enabled: page.editable
                        onClicked: Film.selectAccount(item.modelData.provider, item.modelData.name)
                    }
                    Tool {
                        objectName: "removeKey-" + item.modelData.name
                        hint: "Disconnect " + item.modelData.name
                        glyph: "trash"
                        quiet: true
                        small: true
                        enabled: page.editable
                        onClicked: {
                            removeBox.account = item.modelData;
                            removeBox.open();
                        }
                    }
                }
            }
        }
        SetupNote {
            visible: page.saved.length > 0
            text: page.broker ? "Check access and available credits with your server administrator." :
                  "Check key verifies your key with " + (page.service?.name || "") + " without sending project data or generating video. Check your account dashboard for credits and model access."
        }
        SetupNote {
            visible: page.saved.length > 0
            text: Film.online ? "In Shots, select a model and review the price before sending. Set a project limit in step 3." :
                               "Turn on online access above to use this service in Shots."
            color: Theme.gold
        }
        Tool {
            objectName: "addAccount"
            text: page.saved.length ? "Add another account" : "Add an account"
            glyph: "plus"
            enabled: page.editable
            onClicked: page.add()
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: !!page.service && page.adding
        spacing: page.compact && page.broker ? 6 : 11
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: guide.implicitHeight + (page.compact ? 20 : 26)
            color: Theme.raised
            radius: 9
            RowLayout {
                id: guide
                width: parent.width - 28
                anchors.centerIn: parent
                spacing: 16
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 5
                    LabelText {
                        text: page.broker ? "1    Get your private connection details" : "1    Get a key from " + (page.service?.name || "")
                        font.weight: Font.DemiBold
                        color: Theme.gold
                        font.pixelSize: 14
                    }
                    SetupNote {
                        text: page.service?.instructions || ""
                    }
                }
                Tool {
                    visible: !page.broker
                    objectName: "openProvider"
                    text: "Open " + (page.service?.name || "")
                    hint: page.service?.portal || ""
                    glyph: "pop"
                    onClicked: Qt.openUrlExternally(page.service.portal)
                }
            }
        }
        LabelText {
            Layout.topMargin: 3
            text: page.broker ? "2    Enter the server and token" : "2    Name the account and paste your key"
            font.weight: Font.DemiBold
            font.pixelSize: 14
        }
        Field {
            id: host
            objectName: "brokerHost"
            Layout.fillWidth: true
            visible: page.broker
            Accessible.name: "Private HTTPS server address"
            placeholderText: "https://your-broker.example"
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Field {
                id: account
                objectName: "accountLabel"
                Accessible.name: "Account label"
                maximumLength: 40
                placeholderText: "Account name"
                Layout.preferredWidth: 180
                onAccepted: secret.forceActiveFocus()
            }
            Field {
                id: secret
                objectName: "accountSecret"
                Layout.fillWidth: true
                echoMode: TextInput.Password
                inputMethodHints: Qt.ImhHiddenText | Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
                maximumLength: 2049
                placeholderText: page.broker ? "Private broker token" : "Paste your API key"
                Accessible.name: placeholderText
                onAccepted: page.saveKey()
            }
        }
        SetupNote {
            text: page.broker ? "Only your account label can appear in shared projects. Your token is stored securely in your system keychain." :
                  "Your API key is stored securely in your system keychain and never saved in project files. Only the account label can appear in shared projects. Never enter a password here."
        }
        Tick {
            id: verified
            objectName: "trustBroker"
            Hint { text: "Only connect to a server whose operator and billing you trust." }
            visible: page.broker
            text: "I trust this server and have checked model access, billing and retention."
        }
        RowLayout {
            Layout.fillWidth: true
            SetupNote {
                text: Film.working ? "Finish the active generation before changing accounts." :
                      "Saving won’t send a request or spend credits."
                font.pixelSize: 12
            }
            Tool {
                visible: page.saved.length > 0
                text: "Cancel"
                quiet: true
                onClicked: {
                    secret.clear();
                    page.adding = false;
                }
            }
            Tool {
                id: save
                objectName: "saveAccount"
                text: "Save account"
                glyph: "locked"
                primary: true
                enabled: page.editable && !!account.text.trim() && !!secret.text.trim()
                         && (!page.broker || (!!host.text.trim() && verified.checked))
                onClicked: page.saveKey()
            }
        }
    }
    Sheet {
        id: removeBox
        parent: Overlay.overlay
        property var account: ({})
        title: "Disconnect " + (removeBox.account.name || "account") + "?"
        ColumnLayout {
            width: parent.width
            spacing: 15
            SetupNote {
                text: "Removes this saved key from your Mac while keeping your projects and downloaded media. Finish any active jobs first so you don’t lose access to results you’ve already paid for."
            }
            RowLayout {
                Item { Layout.fillWidth: true }
                Tool {
                    text: "Cancel"
                    onClicked: removeBox.close()
                }
                Tool {
                    objectName: "confirmRemove"
                    text: "Disconnect"
                    onClicked: {
                        removeBox.close();
                        page.confirmed = "";
                        Film.removeConnection(removeBox.account.provider, removeBox.account.name);
                    }
                }
            }
        }
    }
}
