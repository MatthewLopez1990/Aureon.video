pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs as File
import QtQuick.Layouts

// Say what you want, or start from a finished template. Both land on the graphics track.
ColumnLayout {
    id: maker
    required property var shell
    readonly property bool working: !!Graphics.designing.phase
    readonly property bool writable: Studio.ready && !Studio.readOnly
    property string group: "All"
    property string look: "gold"
    readonly property var groups: ["All", "Titles", "Names", "Data", "Mood", "Favorites", "Recent"]
    readonly property bool slim: width < 440
    readonly property bool tight: height < 360
    // Favorites and recent ones change while the list is open.
    property int edition: 0
    readonly property var found: edition >= 0 ? Graphics.findTemplates(finder.text, group) : []
    Connections {
        target: Graphics
        function onLibraryChanged() { ++maker.edition; }
    }
    readonly property var colors: Graphics.palettes.find(p => p.id === look)?.colors ?? []
    readonly property bool begun: !!prompt.text || !!finder.text || working
    readonly property var ideas: [
        { name: "Main title", words: "Main title that reveals letter by letter" },
        { name: "Lower third", words: "Glass lower third with a name" },
        { name: "Neon sign", words: "Neon sign that flickers on" },
        { name: "Counter", words: "Big number that counts up" }
    ]
    spacing: tight ? 7 : 9

    function send() {
        const words = prompt.text.trim();
        if (!words || working || !writable)
            return;
        Graphics.design(words);
    }
    File.FileDialog {
        id: picture
        title: "Choose a logo or picture"
        nameFilters: ["Pictures (*.png *.jpg *.jpeg *.webp)"]
        onAccepted: Graphics.addPicture(selectedFile)
    }
    TextBox {
        id: prompt
        objectName: "graphicPrompt"
        name: "Describe a graphic"
        placeholder: "Describe the graphic: its words, look and movement…"
        submits: true
        textSize: 13
        Layout.fillWidth: true
        Layout.preferredHeight: maker.tight ? 44 : 74
        onSubmitted: maker.send()
    }
    Flow {
        visible: !maker.begun && maker.height > 420
        Layout.fillWidth: true
        spacing: 5
        Repeater {
            model: maker.ideas
            Tool {
                required property var modelData
                small: true
                implicitHeight: 26
                rounding: 13
                padding: 10
                text: modelData.name
                tint: hovered ? Theme.text : Theme.secondary
                font.pixelSize: 11
                hint: "Start with “" + modelData.words + "”."
                onClicked: {
                    prompt.text = modelData.words;
                    prompt.input.forceActiveFocus();
                }
            }
        }
    }
    RowLayout {
        visible: !maker.working
        Layout.fillWidth: true
        spacing: 7
        Tool {
            objectName: "designGraphic"
            Layout.fillWidth: true
            primary: enabled // It stands out once there is something to design.
            small: true
            glyph: "spark"
            text: "Design graphic"
            hint: "AI looks at your film, designs the graphic, checks its own work and places it at the playhead."
            enabled: maker.writable && !!prompt.text.trim()
            onClicked: maker.send()
        }
        Tool {
            objectName: "designFilm"
            small: true
            glyph: "film"
            text: "Whole film"
            hint: "AI watches the whole cut and places a matching set: titles, names, key facts and an ending."
            enabled: maker.writable && Graphics.canDesign
            onClicked: Graphics.designFilm(prompt.text)
        }
        Tool {
            objectName: "addPicture"
            small: true
            glyph: "image"
            hint: "Add a logo or picture as a graphic."
            enabled: maker.writable
            onClicked: picture.open()
        }
    }
    Rectangle {
        visible: maker.working
        objectName: "designProgress"
        Layout.fillWidth: true
        implicitHeight: 34
        radius: 7
        color: Qt.alpha(Theme.violet, .12)
        border.color: Qt.alpha(Theme.violet, .6)
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 11
            anchors.rightMargin: 4
            spacing: 9
            ActivityRing { implicitHeight: 15; tint: Theme.violet }
            LabelText {
                Layout.fillWidth: true
                text: (Graphics.designing.phase ?? "") + "…"
                font.weight: Font.DemiBold
                font.pixelSize: 12
            }
            Tool { small: true; quiet: true; text: "Stop"; hint: "Stop designing. Nothing is placed."; onClicked: Graphics.stopDesign() }
        }
    }
    SetupNote {
        visible: !!Graphics.note && !maker.working
        objectName: "designNote"
        text: Graphics.note
        font.pixelSize: 12
        maximumLineCount: 3
    }
    RowLayout {
        visible: !Graphics.canDesign && !Graphics.note
        SetupNote { text: "Custom designs need ChatGPT."; font.pixelSize: 12 }
        Tool { small: true; quiet: true; tint: Theme.violet; text: "Connect"; hint: "Connect ChatGPT for custom designs. Templates work without it."; onClicked: maker.shell.production.connectAccounts() }
    }
    RowLayout {
        visible: Graphics.clipTitles
        SetupNote { text: "This cut still has titles inside its clips."; font.pixelSize: 12 }
        Tool {
            objectName: "moveTitles"
            small: true
            text: "Move to track"
            hint: "Turn them into graphics on their own track. Undo brings them back."
            enabled: maker.writable && !Studio.busy
            onClicked: Graphics.moveTitles()
        }
    }
    Rectangle { visible: !maker.tight; Layout.fillWidth: true; implicitHeight: 1; color: Theme.line }
    component Palettes: Row {
        spacing: 1
        Repeater {
            model: Graphics.palettes
            PaletteDot {
                required property var modelData
                name: modelData.name
                colors: modelData.colors
                active: maker.look === modelData.id
                onClicked: maker.look = modelData.id
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        Field {
            id: finder
            objectName: "templateSearch"
            Layout.fillWidth: true
            Layout.minimumWidth: 90
            implicitHeight: 30
            padding: 7
            leftPadding: 27
            font.pixelSize: 12
            dictatable: false
            placeholderText: "Find a template"
            Accessible.name: "Find a template"
            onAccepted: if (maker.found.length && maker.writable)
                Graphics.add(maker.found[0], [], maker.look)
            Glyph { x: 8; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 13; ink: Theme.muted }
        }
        Tool {
            objectName: "clearSearch"
            visible: !!finder.text
            small: true
            quiet: true
            glyph: "close"
            iconSize: 11
            hint: "Show every template."
            onClicked: finder.text = ""
        }
        Choice {
            objectName: "templateGroup"
            visible: maker.slim
            Layout.preferredWidth: 104
            implicitHeight: 30
            font.pixelSize: 12
            Accessible.name: "Kind of template"
            model: maker.groups
            readonly property int picked: maker.groups.indexOf(maker.group)
            onPickedChanged: currentIndex = picked
            onActivated: maker.group = maker.groups[currentIndex]
        }
        Palettes { visible: !maker.slim }
    }
    Flow {
        visible: !maker.slim
        Layout.fillWidth: true
        spacing: 2
        Repeater {
            model: maker.groups
            Tool {
                required property string modelData
                objectName: "group-" + modelData.toLowerCase()
                small: true
                quiet: true
                padding: 7
                text: modelData
                hint: modelData === "All" ? "Show every template." : modelData === "Recent" ? "Templates you used last."
                      : modelData === "Favorites" ? "Templates you marked with a diamond." : "Show " + modelData.toLowerCase() + " templates."
                active: maker.group === modelData
                onClicked: maker.group = modelData
            }
        }
    }
    RowLayout {
        visible: maker.slim
        Layout.fillWidth: true
        spacing: 2
        LabelText { text: "Colors"; color: Theme.secondary; font.pixelSize: 12; Layout.fillWidth: true }
        Palettes {}
    }
    GridView {
        id: gallery
        objectName: "graphicTemplates"
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 90
        clip: true
        model: maker.found.map(id => Graphics.templates.find(t => t.id === id))
        readonly property int across: Math.max(2, Math.floor(width / 190)) // Wide enough to read the type in them.
        cellWidth: Math.floor(width / across)
        cellHeight: Math.round((cellWidth - 9) * 9 / 16) + 33
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
        ColumnLayout {
            objectName: "noTemplates"
            visible: !gallery.count
            width: gallery.width - 8
            y: 8
            spacing: 8
            LabelText {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: Theme.secondary
                font.pixelSize: 12
                text: finder.text ? "No template fits “" + finder.text + "”" + (maker.group === "All" ? "." : " in " + maker.group + ".")
                      : maker.group === "Favorites" ? "Point at a template and click its diamond to keep it here." : "Templates you use appear here."
            }
            Tool {
                objectName: "designSearch"
                visible: !!finder.text
                Layout.alignment: Qt.AlignHCenter
                small: true
                glyph: "spark"
                text: "Describe it instead"
                hint: "Put these words in the description above, for a custom design."
                onClicked: {
                    prompt.text = finder.text;
                    finder.text = "";
                    prompt.input.forceActiveFocus();
                }
            }
        }
        delegate: Item {
            id: card
            required property var modelData
            required property int index
            width: gallery.cellWidth
            height: gallery.cellHeight
            Button {
                id: face
                objectName: "template-" + card.modelData.id
                anchors.fill: parent
                anchors.rightMargin: 7
                anchors.bottomMargin: 7
                enabled: maker.writable
                opacity: enabled ? 1 : .5
                hoverEnabled: true
                focusPolicy: Qt.TabFocus
                Accessible.name: "Add " + card.modelData.name
                onClicked: Graphics.add(card.modelData.id, [], maker.look)
                padding: 0
                background: Rectangle {
                    radius: 7
                    color: face.hovered ? Theme.hover : Theme.raised
                    border.color: face.visualFocus ? Theme.focus : face.hovered ? Theme.gold : Theme.line
                }
                contentItem: Item {
                    Rectangle {
                        id: screen
                        x: 1
                        y: 1
                        width: parent.width - 2
                        height: parent.height - 25
                        radius: 6
                        gradient: Gradient {
                            GradientStop { position: 0; color: "#2A2E37" }
                            GradientStop { position: 1; color: "#0B0D11" }
                        }
                        SceneView {
                            id: show
                            anchors.fill: parent
                            scene: card.modelData.scene
                            palette: maker.colors
                            length: card.modelData.seconds
                            // It stands still where it can be read, and plays when you point at it.
                            readonly property real rested: Math.min(length * .45, 1.9)
                            seconds: rested
                            NumberAnimation {
                                target: show
                                property: "seconds"
                                running: !Theme.stillInterface && (face.hovered || face.visualFocus)
                                from: 0
                                to: show.length
                                duration: show.length * 1000
                                loops: Animation.Infinite
                                onRunningChanged: if (!running)
                                    show.seconds = show.rested
                            }
                        }
                    }
                    LabelText {
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 5
                        x: 9
                        width: parent.width - 20 - time.width
                        text: card.modelData.name
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }
                    LabelText {
                        id: time
                        anchors.right: parent.right
                        anchors.rightMargin: 7
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 5
                        readonly property bool offered: face.enabled && (face.hovered || face.visualFocus)
                        text: offered ? "Add" : card.modelData.seconds + " s"
                        color: offered ? Theme.gold : Theme.muted
                        font.pixelSize: 11
                        font.weight: offered ? Font.DemiBold : Font.Normal
                    }
                }
                Hint { text: "Add " + card.modelData.name + " at the playhead, then change its words." }
            }
            Tool {
                id: keep
                readonly property bool kept: Graphics.favorites.includes(card.modelData.id)
                objectName: "favorite-" + card.modelData.id
                visible: kept || face.hovered || face.visualFocus || hovered || visualFocus
                x: face.width - width - 3
                y: 3
                small: true
                implicitWidth: 24
                implicitHeight: 24
                iconSize: 12
                glyph: "diamond"
                active: kept
                hint: kept ? "Remove from favorites." : "Keep in favorites."
                onClicked: Graphics.favorite(card.modelData.id, !kept)
            }
        }
    }
}
