pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: controls
    required property var studioPanel
    readonly property var beat: studioPanel.beat
    readonly property var scenes: ["ridge", "orbit", "ocean", "city", "aurora", "ribbon"]
    readonly property var sceneNames: ["Ridge", "Orbit", "Ocean", "City", "Aurora", "Ribbon"]
    readonly property var palettes: [
        ["Sunrise", "#ffae61", "#486eaa"], ["Deep space", "#ffb36b", "#2a3f8f"],
        ["Tidal", "#ff9253", "#2f6f8f"], ["Neon", "#ff3c90", "#3a2f9f"],
        ["Borealis", "#3dffa0", "#1d3a78"], ["Silk", "#f7b456", "#2a296b"]
    ]
    spacing: studioPanel.small ? 7 : 10
    Layout.fillWidth: true
    Layout.alignment: Qt.AlignTop
    component Tag: LabelText {
        color: Theme.secondary
        font.pixelSize: 12
        font.weight: Font.Medium
    }
    // Controls that change the same thing sit together on one plate.
    component Bay: Rectangle {
        default property alias contents: plate.data
        Layout.fillWidth: true
        implicitHeight: plate.implicitHeight + 2 * plate.y
        radius: 9
        color: Theme.well
        border.color: Theme.panelBorder
        ColumnLayout {
            id: plate
            x: 11
            y: controls.studioPanel.small ? 8 : 11
            width: parent.width - 22
            spacing: controls.studioPanel.small ? 6 : 9
        }
    }
    component Fader: Slider {
        id: fader
        padding: 0
        implicitHeight: 22
        background: Item {
            Rectangle {
                y: (parent.height - height) / 2
                width: parent.width
                height: 4
                radius: 2
                color: Theme.line
                Rectangle {
                    width: fader.handle.x + fader.handle.width / 2
                    height: parent.height
                    radius: 2
                    color: fader.enabled ? Theme.gold : Theme.muted
                }
            }
        }
        handle: Rectangle {
            x: fader.visualPosition * (fader.width - width)
            y: (fader.height - height) / 2
            width: 16
            height: 16
            radius: 8
            color: fader.pressed || fader.hovered ? "#ffffff" : Theme.text
            border.width: fader.visualFocus ? 3 : 2
            border.color: fader.visualFocus ? Theme.focus : Theme.surround
        }
    }
    component Option: Choice {
        required property string key
        required property var values
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: 32
        currentIndex: Math.max(0, values.indexOf(controls.beat[key]))
        onActivated: controls.studioPanel.patch(key, values[currentIndex])
    }
    component ColorField: Field {
        required property string key
        readonly property bool correct: /^#[A-Fa-f0-9]{6}$/.test(text)
        Layout.fillWidth: true
        Layout.preferredWidth: 80
        implicitHeight: 32
        dictatable: false
        maximumLength: 7
        font.family: Theme.mono
        font.pixelSize: 12
        text: controls.beat[key] || ""
        color: correct ? Theme.text : Theme.gold
        leftPadding: 30
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            x: 9
            width: 13
            height: 13
            radius: 4
            color: parent.correct ? parent.text : "transparent"
            border.color: "#50ffffff"
        }
        onEditingFinished: {
            if (correct) controls.studioPanel.patch(key, text);
            else text = Qt.binding(() => controls.beat[key] || "");
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 4
        LabelText {
            text: String(controls.studioPanel.beatIndex + 1).padStart(2, "0")
            color: Theme.gold
            font.family: Theme.mono
            font.pixelSize: 25
            Layout.rightMargin: 6
            Accessible.name: "Beat " + (controls.studioPanel.beatIndex + 1)
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0
            LabelText {
                text: controls.sceneNames[controls.scenes.indexOf(controls.beat.scene)] || "Beat"
                font.pixelSize: 15
                font.weight: Font.DemiBold
                Layout.fillWidth: true
            }
            Tag {
                text: controls.studioPanel.beatSeconds + " s"
                font.family: Theme.mono
                Layout.fillWidth: true
            }
        }
        Tool {
            glyph: "back"
            small: true
            quiet: true
            hint: "Move this beat earlier"
            enabled: controls.studioPanel.beatIndex > 0
            onClicked: controls.studioPanel.swapBeat(-1)
        }
        Tool {
            glyph: "forward"
            small: true
            quiet: true
            hint: "Move this beat later"
            enabled: controls.studioPanel.beatIndex < controls.studioPanel.beats.length - 1
            onClicked: controls.studioPanel.swapBeat(1)
        }
        Tool {
            objectName: "motionDuplicate"
            glyph: "copy"
            small: true
            quiet: true
            hint: "Duplicate this beat"
            enabled: controls.studioPanel.beats.length < 6
            onClicked: controls.studioPanel.addBeat(true)
        }
        Tool {
            objectName: "motionDelete"
            glyph: "trash"
            small: true
            quiet: true
            hint: "Remove this beat"
            enabled: controls.studioPanel.beats.length > 1
            onClicked: controls.studioPanel.removeBeat()
        }
    }
    GridLayout {
        columns: controls.studioPanel.small ? 6 : 3
        Layout.fillWidth: true
        rowSpacing: 5
        columnSpacing: 5
        Repeater {
            model: controls.scenes
            AbstractButton {
                id: sceneTile
                required property string modelData
                required property int index
                objectName: "motionScene-" + modelData
                checked: controls.beat.scene === modelData
                focusPolicy: Qt.StrongFocus
                hoverEnabled: true
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.preferredHeight: controls.studioPanel.small ? 48 : 67
                Accessible.role: Accessible.RadioButton
                Accessible.name: controls.sceneNames[index] + " scene"
                Accessible.checked: checked
                onClicked: controls.studioPanel.change({scene: modelData, accent: controls.palettes[index][1],
                                                      sky: controls.palettes[index][2]})
                background: Rectangle {
                    radius: 5
                    color: sceneTile.checked ? Theme.gold : sceneTile.hovered ? Theme.secondary : Theme.panelBorder
                    border.width: sceneTile.visualFocus ? 2 : 0
                    border.color: Theme.focus
                }
                contentItem: Item {
                    Image {
                        anchors.fill: parent
                        anchors.margins: 2
                        source: "qrc:/motion/" + sceneTile.modelData + ".webp"
                        fillMode: Image.PreserveAspectCrop
                        clip: true
                        sourceSize.width: 320 // The beat strip shares these pictures.
                        opacity: sceneTile.checked || sceneTile.hovered ? 1 : .72
                    }
                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: 2
                        gradient: Gradient {
                            GradientStop { position: 0.35; color: "#00070a10" }
                            GradientStop { position: 1; color: "#ec070a10" }
                        }
                    }
                    LabelText {
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 5
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: controls.studioPanel.small ? 5 : 8
                        anchors.rightMargin: 3
                        font.pixelSize: controls.studioPanel.small ? 10 : 12
                        font.weight: Font.DemiBold
                        color: sceneTile.checked ? Theme.gold : Theme.text
                        text: controls.sceneNames[sceneTile.index]
                    }
                }
            }
        }
    }
    Bay {
        RowLayout {
            Layout.fillWidth: true
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Tag { text: "Camera" }
                Option {
                    key: "curve"
                    Accessible.name: "Camera movement"
                    model: ["Linear", "Smooth", "Reverse", "Out & back", "Hold"]
                    values: ["linear", "smooth", "reverse", "return", "hold"]
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Tag { text: "Transition in" }
                Option {
                    key: "join"
                    enabled: controls.studioPanel.beatIndex > 0
                    Accessible.name: "Transition from previous beat"
                    model: ["Cut", "Dissolve", "Wipe", "Dip to black"]
                    values: ["cut", "dissolve", "wipe", "dip"]
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Tag { text: "Title position" }
                Option {
                    key: "layout"
                    Accessible.name: "Title position"
                    model: ["Center", "Left", "Lower third"]
                    values: ["center", "left", "lower"]
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            Repeater {
                model: [["weight", "Time share", 1, 8, 1], ["energy", "Motion", 0, 200, 5]]
                ColumnLayout {
                    id: setting
                    required property var modelData
                    readonly property string key: modelData[0]
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    spacing: 0
                    RowLayout {
                        Layout.fillWidth: true
                        Tag { text: setting.modelData[1]; Layout.fillWidth: true }
                        Tag {
                            color: Theme.text
                            font.family: Theme.mono
                            text: (controls.beat[setting.key] ?? 0) + (setting.key === "energy" ? "%" : "×")
                        }
                    }
                    Fader {
                        objectName: "motion-" + setting.key
                        Accessible.name: setting.modelData[1]
                        Layout.fillWidth: true
                        Layout.preferredHeight: 22
                        from: setting.modelData[2]
                        to: setting.modelData[3]
                        stepSize: setting.modelData[4]
                        snapMode: Slider.SnapAlways
                        value: controls.beat[setting.key] ?? 0
                        onMoved: controls.studioPanel.patch(setting.key, Math.round(value))
                    }
                }
            }
        }
    }
    Bay {
        RowLayout {
            Layout.fillWidth: true
            Tag { text: "Palette"; Layout.fillWidth: true }
            Repeater {
                model: controls.palettes
                PaletteDot {
                    required property var modelData
                    name: modelData[0]
                    colors: ["", "", modelData[1], modelData[2]]
                    active: controls.beat.accent === modelData[1] && controls.beat.sky === modelData[2]
                    implicitWidth: 27
                    onClicked: controls.studioPanel.change({accent: modelData[1], sky: modelData[2]})
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Tag { text: "Light" }
            ColorField { key: "accent"; Accessible.name: "Light color in hexadecimal" }
            Tag { text: "Sky" }
            ColorField { key: "sky"; Accessible.name: "Sky color in hexadecimal" }
        }
    }
    Bay {
        Field {
            id: headline
            objectName: "motionHeadline"
            Layout.fillWidth: true
            implicitHeight: 34
            maximumLength: 96
            placeholderText: "Headline (optional)"
            Accessible.name: "Beat headline"
            text: controls.beat.headline ?? ""
            onTextEdited: controls.studioPanel.patch("headline", text)
        }
        Field {
            objectName: "motionDetail"
            Layout.fillWidth: true
            implicitHeight: 34
            maximumLength: 96
            placeholderText: "Second line (optional)"
            Accessible.name: "Beat second line"
            text: controls.beat.detail ?? ""
            onTextEdited: controls.studioPanel.patch("detail", text)
        }
        Choice {
            visible: controls.studioPanel.pictures.length > 0
            Layout.fillWidth: true
            implicitHeight: 32
            Accessible.name: "Picture for this beat"
            model: ["Scene only"].concat(controls.studioPanel.pictures.map(ref => ref.name + " · " + ref.view + " v" + ref.version))
            currentIndex: controls.beat.picture ?? 0
            onActivated: controls.studioPanel.patch("picture", currentIndex)
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Tag { text: "Seed" }
        Field {
            id: seed
            objectName: "motionSeed"
            numeric: true
            Accessible.name: "Variation seed"
            validator: IntValidator { bottom: 0; top: 2147483647; locale: "C" }
            Layout.fillWidth: true
            implicitHeight: 32
            text: String(controls.studioPanel.seed)
            onEditingFinished: {
                if (acceptableInput) controls.studioPanel.seed = Number(text);
                text = Qt.binding(() => String(controls.studioPanel.seed));
            }
        }
        Tool {
            glyph: "clockwise"
            small: true
            text: "Vary"
            hint: "Try a different setting with the same design and timing."
            onClicked: controls.studioPanel.seed = (controls.studioPanel.seed + 1) % 2147483647
        }
    }
}
