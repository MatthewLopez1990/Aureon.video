pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: page
    readonly property bool ready: !Studio.editing || noLimit.checked || (limit.acceptableInput && Number(limit.text) <= 100000)
    readonly property bool changed: Studio.editing && (noLimit.checked ? Film.budget >= 0 : Number(limit.text) !== Film.budget)
    spacing: 12
    function reset() {
        limit.text = String(Math.max(0, Film.budget));
        noLimit.checked = Film.budget < 0;
    }
    function apply() {
        if (!ready)
            return false;
        if (changed)
            Film.budget = noLimit.checked ? -1 : Number(limit.text);
        return !Studio.error;
    }
    RoomHeader {
        title: "Your starting choices"
        caption: Film.online ? "Remembered on this device. Change a model in the editor or return here anytime." :
                              "Online access is off. Turn it on above to see your linked services. Local editing is always available."
    }
    GridLayout {
        Layout.fillWidth: true
        columns: 3
        columnSpacing: 12
        Repeater {
            model: [{key: "motion", title: "Video"}, {key: "writer", title: "Writing"}, {key: "image", title: "Images"}]
            ColumnLayout {
                id: option
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: 7
                LabelText {
                    text: option.modelData.title
                    font.weight: Font.DemiBold
                }
                ModelChoice {
                    id: choice
                    objectName: "default-" + option.modelData.key
                    Layout.fillWidth: true
                    Accessible.name: "Default for " + option.modelData.title
                    function refresh() {
                        const key = option.modelData.key;
                        model = key === "writer" ? Film.writers : Film.choices(key);
                        currentIndex = Math.max(0, model.findIndex(row => row.id === Film.defaults[key]));
                    }
                    Component.onCompleted: refresh()
                    onActivated: Film.prefer(option.modelData.key, currentValue)
                    Connections {
                        target: Film
                        function onConnectionsChanged() { choice.refresh(); }
                    }
                }
            }
        }
    }
    Rectangle {
        Layout.topMargin: 5
        Layout.fillWidth: true
        color: Theme.line
        implicitHeight: 1
    }
    RowLayout {
        Layout.fillWidth: true
        LabelText {
            Layout.fillWidth: true
            text: Studio.editing ? "API spending for this project" : "Projects start in free-only mode"
            font.pixelSize: 17
            font.weight: Font.DemiBold
        }
        LabelText {
            text: Studio.editing ? "Current limit   " + Film.spending.limit : ""
            color: Theme.gold
            font.weight: Font.DemiBold
        }
    }
    SetupNote {
        text: Studio.editing ? "Use $0 for free previews or set a project limit, starting with $0.25. Check the estimated price before clicking Generate." :
              "Open a project and choose Connections → Defaults & limits to allow paid generation. Your subscriptions have their own usage limits."
    }
    RowLayout {
        visible: Studio.editing
        Layout.fillWidth: true
        spacing: 10
        LabelText { text: "USD" }
        Field {
            id: limit
            objectName: "projectLimit"
            numeric: true
            Accessible.name: "Project spending limit in US dollars"
            enabled: !noLimit.checked
            Layout.preferredWidth: 120
            validator: RegularExpressionValidator { regularExpression: /[0-9]{1,6}(\.[0-9]{0,2})?/ }
            onAccepted: page.apply()
        }
        Tick {
            id: noLimit
            Layout.fillWidth: false
            text: "No app limit"
            Hint { text: "Allow requests with unknown prices. Your provider may charge more than expected." }
        }
        Item { Layout.fillWidth: true }
        Tool {
            objectName: "applyLimit"
            text: "Apply limit"
            hint: "Save this API spending limit for this project. No media is requested."
            enabled: page.ready && page.changed
            onClicked: page.apply()
        }
    }
    SetupNote {
        visible: Studio.editing
        color: noLimit.checked || !page.ready ? Theme.caution : Theme.secondary
        text: !page.ready ? "Enter a number from 0 to 100,000 with up to two decimal places." :
              noLimit.checked ? "Allowing unpriced requests can charge your account without an estimate—check your provider’s billing controls first." :
              "A spending limit blocks models without known pricing. Estimates can differ from your final bill, and writing or ChatGPT image plans use separate subscription limits."
    }
    SetupNote {
        visible: Studio.editing
        text: "Reserved estimates   " + Film.spending.reserved + "     ·     Confirmed   " + Film.spending.settled +
              (Film.spending.unknown ? "     ·     " + Film.spending.unknown + " unpriced" : "")
        font.pixelSize: 12
    }
}
