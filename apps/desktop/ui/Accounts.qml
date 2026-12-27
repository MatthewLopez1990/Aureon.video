pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls

Sheet {
    id: box
    width: Math.min(parent.width - 42, 742)
    topPadding: 12
    bottomPadding: 18
    title: "Connections"
    property bool guided: false
    property int step: 0
    readonly property bool compact: parent.height < 675
    function show(page = 0, first = false) {
        guided = first;
        select(page);
        limits.reset();
        open();
    }
    function showService(id) {
        show(0, false);
        const service = Film.videoProviders.find(provider => provider.id === id);
        if (service)
            video.choose(service);
    }
    function select(page) {
        video.reset();
        writing.reset();
        step = page;
        scrollTop();
    }
    function scrollTop() {
        contents.contentItem.contentY = 0;
    }
    function finish() {
        Film.finishSetup();
        close();
    }
    onClosed: {
        video.reset();
        writing.reset();
        if (guided)
            Film.finishSetup();
        guided = false;
    }
    header: Item {
        implicitHeight: box.compact ? 59 : 68
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 24
            anchors.rightMargin: 18
            spacing: 10
            Glyph {
                name: "link"
                ink: Theme.gold
                size: 21
            }
            LabelText {
                Layout.fillWidth: true
                text: box.guided ? "Set up your connections" : box.title
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
            LabelText {
                text: Film.online ? "Online access on" : "Allow online access"
                color: Film.online ? Theme.teal : Theme.secondary
            }
            Switch {
                id: onlineControl
                objectName: "enableOnline"
                Hint { text: "Turn online services on or off on this Mac. Connecting an account never generates media on its own." }
                indicator: Rectangle {
                    implicitWidth: 42
                    implicitHeight: 24
                    x: onlineControl.leftPadding
                    y: (onlineControl.height - height) / 2
                    radius: height / 2
                    color: onlineControl.checked ? Theme.teal : Theme.hover
                    border.color: onlineControl.visualFocus ? Theme.focus : onlineControl.checked ? Theme.teal : "#555B64"
                    Rectangle {
                        width: 18
                        height: 18
                        radius: 9
                        x: onlineControl.checked ? 21 : 3
                        y: 3
                        color: onlineControl.checked ? Theme.surround : Theme.text
                    }
                }
                Accessible.name: "Allow online connections on this device"
                checked: Film.online
                onClicked: Film.online = checked
            }
            Tool {
                objectName: "closeAccounts"
                glyph: "close"
                quiet: true
                hint: "Close connections"
                onClicked: box.close()
            }
        }
    }
    ColumnLayout {
        width: parent.width
        spacing: box.compact ? 8 : 16
        RowLayout {
            Layout.fillWidth: true
            spacing: 7
            Repeater {
                model: ["Video", "Writing & images", "Defaults & limits"]
                Tool {
                    required property string modelData
                    required property int index
                    objectName: "step" + index
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    active: box.step === index
                    text: (index + 1) + "    " + modelData
                    Accessible.name: "Step " + (index + 1) + " of 3, " + modelData
                    Accessible.checked: active
                    hint: ["Connect a video provider with an API key.", "Choose a writer or image service.", "Choose models and set your spending controls."][index]
                    onClicked: box.select(index)
                }
            }
        }
        ScrollView {
            id: contents
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(412, box.parent.height - (box.compact ? 222 : 250))
            contentWidth: availableWidth
            contentHeight: pages.implicitHeight
            clip: true
            ColumnLayout {
                id: pages
                width: contents.availableWidth - 9
                VideoSetup {
                    id: video
                    compact: box.compact
                    Layout.fillWidth: true
                    visible: box.step === 0
                    onResetScroll: box.scrollTop()
                }
                PlanSetup {
                    id: writing
                    Layout.fillWidth: true
                    visible: box.step === 1
                    onResetScroll: box.scrollTop()
                }
                SetupDefaults {
                    id: limits
                    Layout.fillWidth: true
                    visible: box.step === 2
                }
            }
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.line
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Tool {
                objectName: "skipSetup"
                visible: box.guided
                quiet: true
                text: "Skip setup"
                onClicked: box.finish()
            }
            SetupNote {
                text: box.guided ? "Return anytime in Connections." :
                      box.step === 2 ? "Always check the estimated cost first—clicking Generate starts immediately." : "Every step is optional. You can edit offline."
                font.pixelSize: 12
            }
            Tool {
                visible: box.step > 0
                text: "Back"
                onClicked: box.select(box.step - 1)
            }
            Tool {
                objectName: "nextSetup"
                hint: box.step === 0 ? "Choose a writer or an image service." : "Review your preferred models and spending settings."
                visible: box.step < 2
                primary: true
                text: box.step === 0 ? "Writing & images  →" : "Defaults & limits  →"
                onClicked: box.select(box.step + 1)
            }
            Tool {
                objectName: "finishSetup"
                hint: "Save these preferences on this device. No media will be generated."
                visible: box.step === 2
                text: box.guided ? "Start editing" : "Done"
                primary: true
                enabled: limits.ready
                onClicked: {
                    if (limits.apply())
                        box.finish();
                }
            }
        }
    }
}
