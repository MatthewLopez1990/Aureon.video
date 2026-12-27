pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Make the picture people see before they press play: from a frame of the film, or drawn by an
// image model that starts from it. The file is saved beside the movie.
Sheet {
    id: sheet
    objectName: "thumbnailSheet"
    property url movie
    property var frames: []
    property bool reading: false
    property string readIssue: ""
    property string picked: ""
    property url shown
    property bool guided: true
    property bool onRight: false
    property int count: 2
    property var known: []
    readonly property bool making: Film.coverJobs > 0
    readonly property bool narrow: width < 700
    readonly property var models: visible && Film.accounts ? Film.coverModels(guided) : []
    readonly property var looks: [
        ["Natural", ""],
        ["Cinematic", "Cinematic light, rich contrast and shallow focus."],
        ["Bold and bright", "Bright, saturated colors, a crisp edge light and a simple background."],
        ["Dark and dramatic", "Low key light, deep shadows and one strong accent color."],
        ["Illustrated", "A polished digital illustration with clean shapes."]
    ]
    signal chosen(url file)
    signal connectRequested()
    title: "YouTube thumbnail"
    width: Math.min(900, parent.width - 36)

    function openFor(location) {
        movie = location;
        frames = [];
        picked = "";
        shown = "";
        readIssue = "";
        known = Film.covers.map(cover => cover.id);
        reading = true;
        open();
        if (known.length)
            pick(Film.covers[0].image);
        Film.prepareStills(movie);
    }
    function pick(image) {
        picked = image.toString();
        redraw.restart();
    }
    function draw() {
        shown = picked ? Film.previewCover(picked, headline.text, onRight ? "right" : "left") : "";
    }
    Timer {
        id: redraw
        interval: 160
        onTriggered: sheet.draw()
    }
    Connections {
        target: Film
        enabled: sheet.visible
        function onStillsReady(movie, list, issue) {
            if (movie.toString() !== sheet.movie.toString())
                return;
            sheet.reading = false;
            sheet.frames = list;
            sheet.readIssue = issue;
            if (!sheet.picked && list.length)
                sheet.pick(list[Math.min(1, list.length - 1)].image);
        }
        function onUpdated() {
            // Show a new picture as soon as it arrives.
            const covers = Film.covers;
            if (covers.length && !sheet.known.includes(covers[0].id))
                sheet.pick(covers[0].image);
            sheet.known = covers.map(cover => cover.id);
        }
    }
    GenerationQuote {
        id: price
        modelId: modelChoice.currentRow?.id || ""
        count: sheet.count
    }

    component Pair: Tool {
        small: true
        quiet: !active
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Accessible.checkable: true
        Accessible.checked: active
    }
    component Heading: LabelText {
        font.pixelSize: 12
        font.weight: Font.DemiBold
        color: Theme.secondary
    }
    component Picture: Rectangle {
        id: tile
        required property string image
        property string badge: ""
        readonly property bool ready: art.status === Image.Ready
        width: 116
        height: 66
        radius: 6
        color: Theme.surround
        border.width: sheet.picked === image ? 2 : 1
        border.color: sheet.picked === image ? Theme.gold : activeFocus ? Theme.text : Theme.line
        activeFocusOnTab: true
        Accessible.role: Accessible.RadioButton
        Accessible.name: (badge || "Film frame") + (sheet.picked === image ? ", selected" : "")
        Accessible.onPressAction: sheet.pick(image)
        Keys.onSpacePressed: sheet.pick(image)
        Keys.onReturnPressed: sheet.pick(image)
        Image {
            id: art
            anchors.fill: parent
            anchors.margins: 3
            source: tile.image
            sourceSize.width: 232
            asynchronous: true
            fillMode: Image.PreserveAspectCrop
        }
        Rectangle {
            visible: !!tile.badge
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            anchors.margins: 5
            radius: 4
            color: "#d0090b10"
            width: mark.implicitWidth + 10
            height: mark.implicitHeight + 4
            LabelText {
                id: mark
                anchors.centerIn: parent
                text: tile.badge
                font.pixelSize: 10
            }
        }
        TapHandler { onTapped: sheet.pick(tile.image) }
    }

    GridLayout {
        width: parent.width
        columns: sheet.narrow ? 1 : 2
        columnSpacing: 20
        rowSpacing: 14
        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1.35
            Layout.alignment: Qt.AlignTop
            spacing: 10
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: width * 9 / 16
                radius: 8
                color: Theme.surround
                border.color: Theme.line
                Image {
                    objectName: "thumbnailPreview"
                    anchors.fill: parent
                    anchors.margins: 1
                    source: sheet.shown
                    cache: false
                    fillMode: Image.PreserveAspectFit
                    Accessible.role: Accessible.Graphic
                    Accessible.name: "Thumbnail preview"
                }
                LabelText {
                    anchors.centerIn: parent
                    width: parent.width - 40
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    visible: !sheet.shown.toString()
                    color: Theme.secondary
                    text: sheet.reading ? "Finding good frames in your movie…" : sheet.readIssue || "Choose a frame or make a picture."
                }
            }
            ListView {
                objectName: "thumbnailPictures"
                Layout.fillWidth: true
                Layout.preferredHeight: 68
                orientation: ListView.Horizontal
                spacing: 7
                clip: true
                model: Film.covers.map(cover => ({ image: cover.image.toString(), badge: "AI" }))
                       .concat(sheet.frames.map(frame => ({ image: frame.image.toString(), badge: frame.name })))
                delegate: Picture {
                    required property var modelData
                    required property int index
                    objectName: "thumbnailPicture" + index
                    image: modelData.image
                    badge: modelData.badge
                }
                ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Heading { text: "Headline" }
                Field {
                    id: headline
                    objectName: "thumbnailHeadline"
                    Layout.fillWidth: true
                    placeholderText: "Optional, a few words"
                    Accessible.name: "Headline on the thumbnail"
                    maximumLength: 60
                    onTextChanged: redraw.restart()
                }
                Tool {
                    objectName: "headlineSide"
                    small: true
                    enabled: !!headline.text.trim()
                    text: sheet.onRight ? "On the right" : "On the left"
                    hint: "Put the headline on the other side."
                    onClicked: {
                        sheet.onRight = !sheet.onRight;
                        redraw.restart();
                    }
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            spacing: 9
            Heading { text: "Make a picture with AI" }
            TextBox {
                id: direction
                objectName: "thumbnailPrompt"
                Layout.fillWidth: true
                Layout.preferredHeight: 92
                name: "What the thumbnail should show"
                placeholder: "Describe the thumbnail, like “the fox looks straight at us as snow falls”"
            }
            Choice {
                id: look
                objectName: "thumbnailLook"
                Layout.fillWidth: true
                Accessible.name: "Look of the thumbnail"
                model: sheet.looks.map(item => item[0])
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Pair {
                    objectName: "thumbnailGuided"
                    active: sheet.guided
                    text: "From this picture"
                    hint: "Send the selected picture so the thumbnail keeps your characters, place and look."
                    onClicked: sheet.guided = true
                }
                Pair {
                    objectName: "thumbnailFree"
                    active: !sheet.guided
                    text: "Words only"
                    hint: "Draw a new picture from your description. No frame is sent."
                    onClicked: sheet.guided = false
                }
            }
            ModelChoice {
                id: modelChoice
                objectName: "thumbnailModel"
                visible: sheet.models.length > 0
                Layout.fillWidth: true
                Accessible.name: "Image model"
                model: sheet.models
            }
            RowLayout {
                visible: sheet.models.length > 0
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: 3
                    Pair {
                        required property int index
                        objectName: "thumbnailCount" + (index + 1)
                        active: sheet.count === index + 1
                        text: index + 1
                        hint: index ? "Make " + (index + 1) + " different versions to choose from." : "Make one picture."
                        Accessible.name: text + (index ? " versions" : " version")
                        onClicked: sheet.count = index + 1
                    }
                }
            }
            SetupNote {
                objectName: "thumbnailQuote"
                visible: sheet.models.length > 0
                text: price.label + (price.issue && price.info.budgetBlocked ? "\n" + price.issue : "")
                color: price.issue ? Theme.caution : Theme.teal
                font.pixelSize: 12
            }
            Tool {
                visible: !!price.info.budgetBlocked && price.info.suggestedLimit > 0
                small: true
                text: "Set $" + Number(price.info.suggestedLimit || 0).toFixed(2) + " limit"
                hint: "Raise the project limit to cover this estimate. This does not request media."
                onClicked: Film.budget = price.info.suggestedLimit
            }
            SetupNote {
                visible: !sheet.models.length
                font.pixelSize: 12
                text: "Connect ChatGPT or an image service to draw one. A frame with a headline is free and needs no account."
            }
            Tool {
                visible: !sheet.models.length
                small: true
                text: "Open Connections"
                onClicked: sheet.connectRequested()
            }
            Tool {
                objectName: "makeThumbnails"
                visible: sheet.models.length > 0
                Layout.fillWidth: true
                glyph: "spark"
                text: sheet.making ? "Making " + Film.coverJobs + "…" : sheet.count > 1 ? "Make " + sheet.count + " versions" : "Make a picture"
                enabled: price.ready && !sheet.making && (sheet.guided ? !!sheet.picked : !!direction.text.trim())
                onClicked: Film.makeCovers(direction.text, sheet.looks[look.currentIndex][1],
                                           headline.text.trim() ? (sheet.onRight ? "right" : "left") : "",
                                           modelChoice.currentRow.id, sheet.count, sheet.guided ? sheet.picked : "")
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
        Tool {
            readonly property var cover: Film.covers.find(item => item.image.toString() === sheet.picked)
            objectName: "removeThumbnail"
            visible: !!cover
            quiet: true
            small: true
            text: "Remove picture"
            enabled: !Studio.busy && !Studio.readOnly
            onClicked: {
                const id = cover.id;
                sheet.picked = "";
                sheet.shown = "";
                Film.removeCover(id);
            }
        }
        Item { Layout.fillWidth: true }
        Tool {
            objectName: "useThumbnail"
            primary: true
            text: "Use this thumbnail"
            hint: "Save a 1280 × 720 picture beside the movie. Nothing is uploaded yet."
            enabled: !!sheet.shown.toString()
            onClicked: {
                const file = Film.saveCover(sheet.movie, sheet.picked, headline.text, sheet.onRight ? "right" : "left");
                if (file.toString()) {
                    sheet.close();
                    sheet.chosen(file);
                }
            }
        }
    }
}
