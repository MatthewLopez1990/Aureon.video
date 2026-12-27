pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Sheet {
    id: desk
    required property var preferences
    title: "Appearance"
    width: Math.min(526, parent.width - 32)
    property string choice: "Aureon"
    // A live preview belongs to this sheet. Escape, closing the sheet and closing the
    // project all leave the user's saved preferences alone.
    Binding { target: Theme; property: "appearance"; value: desk.visible ? desk.choice : desk.preferences.appearance }
    Binding { target: Theme; property: "strongContrast"; value: desk.visible ? contrast.checked : desk.preferences.strongContrast }
    Binding { target: Theme; property: "stillInterface"; value: desk.visible ? still.checked : desk.preferences.stillInterface }
    function load(name, high, reduced) {
        choice = Theme.finishes.some(f => f.name === name) ? name : Theme.finishes[0].name;
        contrast.checked = high;
        still.checked = reduced;
    }
    onAboutToShow: load(preferences.appearance, preferences.strongContrast, preferences.stillInterface)
    onAccepted: {
        preferences.appearance = choice;
        preferences.strongContrast = contrast.checked;
        preferences.stillInterface = still.checked;
    }
    Overlay.modal: Rectangle { color: "#4a06080c" }
    ColumnLayout {
        width: parent.width
        spacing: desk.compactSheet ? 10 : 16
        SetupNote { text: "Preview a palette across all windows. Your footage and exports keep their original colors." }
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            rowSpacing: 10
            columnSpacing: 10
            Repeater {
                model: Theme.finishes
                Button {
                    id: swatch
                    required property var modelData
                    readonly property bool picked: modelData.name === desk.choice
                    objectName: "look-" + modelData.name
                    Accessible.name: modelData.name
                    Accessible.role: Accessible.RadioButton
                    Accessible.checked: picked
                    focusPolicy: Qt.StrongFocus
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.preferredHeight: desk.compactSheet ? 62 : 78
                    hoverEnabled: true
                    padding: 12
                    onClicked: desk.choice = modelData.name
                    background: Rectangle {
                        color: swatch.modelData.base
                        radius: 10
                        border.width: swatch.picked || swatch.visualFocus ? 2 : 1
                        border.color: swatch.visualFocus ? Theme.text : swatch.picked ? swatch.modelData.accent
                                    : swatch.hovered ? Theme.muted : Theme.line
                    }
                    contentItem: ColumnLayout {
                        spacing: 7
                        RowLayout {
                            spacing: 6
                            LabelText {
                                text: swatch.modelData.name
                                color: swatch.picked ? swatch.modelData.accent : Theme.text
                                font.weight: Font.DemiBold
                                font.pixelSize: 14
                                Layout.fillWidth: true
                            }
                            Glyph { visible: swatch.picked; name: "check"; ink: swatch.modelData.accent; size: 16 }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 3
                            Repeater {
                                model: [swatch.modelData.panel, swatch.modelData.lift, swatch.modelData.edge, swatch.modelData.accent]
                                Rectangle {
                                    required property color modelData
                                    Layout.fillWidth: true
                                    implicitHeight: desk.compactSheet ? 10 : 16
                                    radius: 3
                                    color: modelData
                                }
                            }
                        }
                    }
                }
            }
        }
        Tick {
            id: contrast
            objectName: "interfaceContrast"
            text: "Increase text and border contrast"
        }
        Tick {
            id: still
            objectName: "interfaceStill"
            text: "Reduce interface motion"
        }
    }
    sheetFooter: RowLayout {
        width: parent.width
        spacing: 8
        Tool {
            objectName: "resetAppearance"
            glyph: "clockwise"
            text: "Defaults"
            quiet: true
            onClicked: desk.load(Theme.finishes[0].name, false, false)
        }
        Item { Layout.fillWidth: true }
        Tool { objectName: "cancelAppearance"; text: "Cancel"; quiet: true; onClicked: desk.reject() }
        Tool { objectName: "applyAppearance"; text: "Apply"; primary: true; onClicked: desk.accept() }
    }
}
