pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as File

Rectangle {
    id: assets
    required property var shell
    property string activeId: ""
    readonly property var assetList: Film.assets
    readonly property var jobList: Film.jobs
    readonly property var selected: assetList.find(a => a.id === activeId) || assetList[0] || null
    readonly property var entries: selected ? Film.views(selected.id) : []
    property string viewName: ""
    readonly property bool narrow: width < 1150
    readonly property bool modalOpen: createBox.visible || upload.visible || history.visible || handoff.visible || angleEditor.visible
    readonly property var live: Film.imageJobs
    readonly property var pending: live.filter(job => job.asset === selected?.id)
    readonly property var idleViews: entries.filter(item => !pending.some(job => job.view === item.name))
    readonly property int todo: idleViews.filter(item => !item.number && !item.omitted).length
    readonly property int missingTotal: Film.forecast.images || 0
    // Directions someone wrote are set in a book face, as they are in Story.
    readonly property string bookFace: Theme.readingFace
    color: Theme.surround
    property string editId: ""
    // Places the prints on the sheet. Every print keeps the shape of its picture, so none needs bars.
    // Three wide pictures make one large print with two beside it. Anything else runs in a row.
    function arrange(count, shape, width, height, caption) {
        const gap = 12, least = 172;
        const place = (x, y, wide) => ({ x, y, width: wide, height: wide / shape + caption });
        const lead = Math.min((2 * (width - gap) + (caption + gap) * shape) / 3, (height - caption) * shape);
        const side = (lead - (caption + gap) * shape) / 2;
        if (count === 3 && shape > 1.25 && side >= least)
            return [place(0, 0, lead), place(lead + gap, 0, side), place(lead + gap, side / shape + caption + gap, side)];
        const share = Math.floor((width - gap * (count - 1)) / Math.max(1, count));
        const wide = Math.max(least, Math.min(share, (height - caption) * shape));
        return Array.from({ length: count }, (_, index) => Object.assign(place(index * (wide + gap), 0, wide), {
            height: Math.min(height, wide / shape + caption)
        }));
    }
    function frameShape(kind) {
        const sides = Film.aspectRatio.split(":").map(Number);
        return ["Set", "Style"].includes(kind) && sides[0] > 0 && sides[1] > 0 ? sides[0] / sides[1] : 1;
    }
    function changeDetails() {
        editId = selected.id;
        nameField.text = selected.name;
        notes.text = selected.notes;
        createBox.open();
    }
    function newAsset() {
        editId = "";
        nameField.clear();
        notes.text = "";
        assetType.currentIndex = 0;
        createBox.open();
    }
    function selectView(name) {
        viewName = name;
        upload.open();
    }
    GenerationQuote {
        id: singlePrice
        modelId: assets.modelId()
        count: 1
    }
    GenerationQuote {
        id: setPrice
        modelId: assets.modelId()
        count: assets.todo || assets.idleViews.filter(item => item.number > 0).length
    }
    GenerationQuote {
        id: libraryPrice
        modelId: assets.modelId()
        count: assets.missingTotal
    }
    function modelId() {
        return models.currentValue || "local.study";
    }
    Connections {
        target: Film
        function onFocusAsset(id) {
            assets.activeId = id;
            strip.contentX = 0;
            if (createBox.visible)
                createBox.close();
            if (angleEditor.visible && angleEditor.subjectId === id)
                angleEditor.close();
        }
    }
    Sheet {
        id: handoff
        width: Math.min(parent.width - 58, 552)
        readonly property string service: models.selected.provider || ""
        title: "Create an image in " + service
        ColumnLayout {
            width: parent.width
            spacing: 14
            SetupNote {
                text: "Copy this prompt and paste it into " + handoff.service + ". Choose an image model available to your account, then save the picture to your device."
            }
            TextBox {
                id: picturePrompt
                name: "Image prompt to copy"
                objectName: "imagePrompt"
                text: handoff.visible && assets.selected ? Film.imagePrompt(assets.selected.id, assets.viewName) : ""
                readOnly: true
                Layout.fillWidth: true
            }
            Tool {
                text: "Copy prompt & open " + handoff.service
                hint: "Copy this view’s direction to the clipboard and open the image app. Paste it there, then import the saved image here."
                glyph: "pop"
                onClicked: {
                    picturePrompt.input.selectAll();
                    picturePrompt.input.copy();
                    picturePrompt.input.deselect();
                    Qt.openUrlExternally(models.selected.app);
                }
            }
            SetupNote {
                text: "Return here to import a PNG, JPEG or WebP. Review it before approving this view."
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            spacing: 8
            Item { Layout.fillWidth: true }
            Tool {
                text: "Cancel"
                objectName: "cancelHandoff"
                quiet: true
                onClicked: handoff.close()
            }
            Tool {
                text: "Import saved image"
                glyph: "import"
                primary: true
                onClicked: {
                    handoff.close();
                    assets.selectView(assets.viewName);
                }
            }
        }
    }
    File.FileDialog {
        id: upload
        title: "Choose a reference image"
        nameFilters: ["Reference images (*.png *.jpg *.jpeg *.webp)"]
        onAccepted: Film.importView(assets.selected.id, assets.viewName, selectedFile)
    }
    Sheet {
        id: angleEditor
        property string slotName: ""
        property string subjectId: ""
        property string subjectName: ""
        readonly property bool canGuide: singleModel.routeId === "chatgpt.image" && slotName !== "Front"
                                          && !!assets.entries.find(v => v.name === "Front" && v.approved)
        title: "Edit " + (slotName === "Closeup" ? "close-up" : slotName.toLowerCase()) + " view"
        width: Math.min(560, parent.width - 38)
        onOpened: angleNotes.input.forceActiveFocus()
        function edit(item) {
            subjectId = assets.selected.id;
            subjectName = assets.selected.name;
            slotName = item.name;
            angleNotes.text = item.direction || "";
            anchorFront.checked = canGuide && !!assets.entries.find(v => v.name === "Front" && v.origin === "Images via Codex");
            open();
        }
        GenerationQuote {
            id: anglePrice
            modelId: singleModel.routeId
            count: 1
        }
        ColumnLayout {
            width: parent.width
            spacing: 10
            SetupNote {
                text: "Only this view of " + angleEditor.subjectName + " changes. Keep the shared description and add details for this angle."
            }
            TextBox {
                id: angleNotes
                objectName: "viewDirection"
                name: "Direction for the " + angleEditor.slotName.toLowerCase() + " view"
                placeholder: "For example, face right and keep the silver earring visible."
                Layout.fillWidth: true
            }
            LabelText {
                text: angleNotes.text.length + " / 1,000"
                color: angleNotes.text.length <= 1000 ? Theme.muted : Theme.caution
                font.pixelSize: 11
                Layout.alignment: Qt.AlignRight
            }
            RowLayout {
                Layout.fillWidth: true
                ModelPicker {
                    id: singleModel
                    task: "image"
                    Accessible.name: "Image model for this angle"
                    Layout.preferredWidth: 197
                }
                SetupNote { text: anglePrice.label; font.pixelSize: 12 }
            }
            Tick {
                id: anchorFront
                objectName: "guideWithFront"
                visible: angleEditor.canGuide
                text: "Send the approved front picture to Codex for consistency"
                Hint { text: "Use this character’s approved front picture as the visual guide for this angle only." }
            }
            SetupNote {
                visible: singleModel.routeId === "local.study"
                text: "Sample art uses included pictures. Choose a connected image model for custom results."
                font.pixelSize: 12
            }
            BudgetControl {
                task: "image"
                modelId: singleModel.routeId
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            spacing: 8
            Tool {
                objectName: "cancelDirection"
                text: "Cancel"
                quiet: true
                hint: "Close without changing this view."
                onClicked: angleEditor.close()
            }
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "saveDirection"
                text: "Save only"
                hint: "Keep these notes for the next request without generating an image."
                enabled: !Studio.busy && !Studio.readOnly && angleNotes.text.length <= 1000
                onClicked: Film.directView(angleEditor.subjectId, angleEditor.slotName, angleNotes.text)
            }
            Tool {
                objectName: "generateDirection"
                visible: !singleModel.manual
                text: singleModel.routeId === "local.study" ? "Make sample" : "Generate view"
                hint: "Save these angle notes and request one picture. Other views can keep generating."
                enabled: anglePrice.ready && angleNotes.text.length <= 1000
                primary: true
                glyph: "spark"
                onClicked: Film.directView(angleEditor.subjectId, angleEditor.slotName, angleNotes.text, singleModel.routeId,
                                           angleEditor.canGuide && anchorFront.checked)
            }
        }
    }
    Sheet {
        id: createBox
        width: Math.min(560, parent.width - 48)
        title: assets.editId ? "Edit reference" : "Describe your reference"
        onOpened: nameField.forceActiveFocus()
        readonly property string kind: assets.editId ? assets.selected?.type || "" : assetType.currentText
        readonly property var angles: Film.viewNames(kind, notes.text, assets.editId)
        readonly property bool samples: newModel.routeId === "local.study"
        GenerationQuote {
            id: creation
            modelId: newModel.routeId
            count: createBox.angles.length
        }
        function save(generate = false) {
            if (!nameField.text.trim())
                return;
            if (generate)
                Film.createReference(kind, nameField.text, notes.text, newModel.routeId, assets.editId);
            else if (assets.editId)
                Film.editAsset(assets.editId, nameField.text, notes.text);
            else
                Film.addAsset(kind, nameField.text, notes.text);
        }
        ColumnLayout {
            width: parent.width
            spacing: 11
            LabelText {
                text: assets.editId ? "Your existing @" + (assets.selected?.alias || "") + " mentions will keep working." :
                                      "What are you adding?"

                Layout.fillWidth: true
                wrapMode: Text.Wrap
            }
            Choice {
                id: assetType
                visible: !assets.editId
                objectName: "assetType"
                Layout.fillWidth: true
                model: ["Character", "Set", "Prop", "Style"]
                Accessible.name: "Reference type"
            }
            Field {
                id: nameField
                objectName: "assetName"
                Layout.fillWidth: true
                maximumLength: 80
                placeholderText: ["Character name", "Location name", "Prop name", "Style name"][assetType.currentIndex] || "Name"
                Accessible.name: "Reference name"
                onAccepted: notes.input.forceActiveFocus()
            }
            TextBox {
                id: notes
                objectName: "assetNotes"
                Layout.preferredHeight: assets.height < 610 ? 85 : 118
                Layout.fillWidth: true
                placeholder: "Describe the important details to keep consistent (optional)."
                name: "Reference notes"
            }
            RowLayout {
                Layout.fillWidth: true
                ModelPicker {
                    id: newModel
                    objectName: "newAssetModel"
                    task: "image"
                    Accessible.name: "Image model for this asset"
                    Layout.preferredWidth: 176
                }
                SetupNote {
                    text: creation.label
                    color: creation.issue && !creation.manual ? Theme.caution : Theme.secondary
                    font.pixelSize: 12
                }
            }
            SetupNote {
                text: createBox.angles.map(a => a === "Closeup" ? "Close-up" : a).join("  ·  ") + "\n"
                      + (newModel.manual ? "Save the reference and open each prompt in your app."
                         : createBox.samples ? "Local sample art demonstrates the views. Connect an image model for custom pictures."
                         : newModel.routeId === "chatgpt.image" && createBox.kind === "Character"
                         ? "Codex uses the new front image to match this character in the other views."
                         : newModel.routeId === "local.playground" ? "Choose a result in Apple’s image window for each view."
                         : "One image per view. Each result is ready to use or remove.")
                font.pixelSize: 12
            }
            BudgetControl {
                task: "image"
                modelId: newModel.routeId
                count: creation.count
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            spacing: 6
            PromptHelper {
                kind: "imagePrompt"
                objectName: "polishImage"
                field: notes
                small: true
            }
            Item { Layout.fillWidth: true }
            Tool {
                objectName: "cancelAsset"
                small: true
                text: "Cancel"
                quiet: true
                onClicked: createBox.close()
            }
            Tool {
                visible: !assets.editId && !creation.manual
                objectName: "assetOnly"
                text: "Save only"
                hint: "Save these directions without requesting any images."
                small: true
                quiet: true
                enabled: !!nameField.text.trim() && !Studio.busy
                onClicked: createBox.save(false)
            }
            Tool {
                objectName: "createAsset"
                hint: assets.editId || creation.manual ? "Save the shared details for this reference." : "Start every listed view together. The full price is estimated above."
                text: assets.editId ? "Save changes" : creation.manual ? "Add reference"
                      : (createBox.samples ? "Make " : "Generate ") + creation.count
                        + (createBox.samples ? (creation.count === 1 ? " sample" : " samples") : (creation.count === 1 ? " image" : " images"))
                small: true
                primary: !assets.editId || !remake.enabled
                enabled: !!nameField.text.trim() && !Studio.busy && (!!assets.editId || creation.manual || creation.ready)
                onClicked: createBox.save(!assets.editId && !creation.manual)
            }
            Tool {
                id: remake
                objectName: "remakeEditedAsset"
                hint: "Save shared changes and request each active view once."
                visible: !!assets.editId && !creation.manual && creation.count > 0
                small: true
                text: "Save & remake " + creation.count + (creation.count === 1 ? " view" : " views")
                enabled: visible && !!nameField.text.trim() && creation.ready
                primary: true
                onClicked: createBox.save(true)
            }
        }
    }
    Sheet {
        id: history
        property var versions: []
        title: "View history"
        width: Math.min(720, parent.width - 46)
        ColumnLayout {
            width: parent.width
            spacing: 12
            LabelText {
                text: "Existing shots keep the exact image version they used."
                color: Theme.secondary
            }
            ListView {
                Layout.fillWidth: true
                implicitHeight: 253
                orientation: ListView.Horizontal
                spacing: 10
                clip: true
                model: history.versions
                ScrollBar.horizontal: ScrollBar {}
                delegate: Column {
                    id: prior
                    required property var modelData
                    width: 175
                    spacing: 7
                    Image {
                        width: 175
                        height: 175
                        source: prior.modelData.image
                        sourceSize.width: 350
                        sourceSize.height: 350
                        asynchronous: true
                        fillMode: Image.PreserveAspectFit
                    }
                    LabelText {
                        text: "Version " + prior.modelData.number + (prior.modelData.approved ? "  ·  Approved" : "  ·  Draft")
                    }
                    Tool {
                        text: "Delete image"
                        glyph: "trash"
                        small: true
                        enabled: !Studio.readOnly && !Studio.busy
                        onClicked: {
                            Film.removeView(prior.modelData.id);
                            history.close();
                        }
                    }
                }
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Item { Layout.fillWidth: true }
            Tool {
                text: "Done"
                onClicked: history.close()
            }
        }
    }

    // One print on the contact sheet reports the shape of its picture and the space its caption needs.
    component Print: Rectangle {
        property real shape: 0
        property real captionHeight: 0
    }
    RowLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 5
        PanelTab { shell: assets.shell; panelId: "assets" }
        LivePanel {
            id: referenceList
            shell: assets.shell
            panelId: "assets"
            Layout.fillWidth: !viewsPanel.visible
            Layout.preferredWidth: listBar.size
            Layout.fillHeight: true
            Item {
                anchors.fill: parent
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: assets.narrow ? 12 : 16
                    spacing: 12
                    RowLayout {
                        Layout.fillWidth: true
                        Tool {
                            objectName: "newAsset"
                            Layout.fillWidth: true
                            text: "Add reference"
                            glyph: "plus"
                            small: true
                            enabled: !Studio.readOnly
                            hint: "Describe another subject. Other images keep generating."
                            onClicked: assets.newAsset()
                        }
                    }
                    Tool {
                        objectName: "generateAllImages"
                        visible: !models.manual && assets.missingTotal > 0
                        text: (assets.narrow ? "Make all " : "Generate all ") + assets.missingTotal
                        glyph: "spark"
                        small: true
                        Layout.fillWidth: true
                        enabled: libraryPrice.ready
                        hint: "Make all missing images for every reference with " + (models.currentText || "the selected model") + ". Existing and removed views stay unchanged."
                        onClicked: Film.generateAllImages(models.routeId)
                    }
                    SetupNote {
                        visible: !models.manual && assets.missingTotal > 0
                        font.pixelSize: 11
                        text: "Missing views  ·  " + (libraryPrice.info.price || "") + (libraryPrice.issue ? "\n" + libraryPrice.issue : "")
                        color: libraryPrice.issue ? Theme.caution : Theme.secondary
                    }
                    LabelText {
                        visible: Film.assets.length === 0
                        text: "Keep people, places and props here to reuse across shots."
                        wrapMode: Text.Wrap
                        color: Theme.secondary
                        Layout.fillWidth: true
                    }
                    ListView {
                        id: library
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 8
                        clip: true
                        model: Film.assets
                        ScrollBar.vertical: ScrollBar {}
                        delegate: Button {
                            id: tile
                            required property var modelData
                            readonly property bool chosen: assets.selected?.id === modelData.id
                            readonly property bool ready: modelData.approved >= modelData.needed
                            objectName: "asset-" + modelData.alias
                            width: library.width
                            height: 76
                            padding: 0
                            horizontalPadding: 0
                            Accessible.name: modelData.type + " " + modelData.name
                            Hint { text: "Open the " + tile.modelData.name + " reference and inspect or remake its views." }
                            onClicked: {
                                assets.activeId = tile.modelData.id;
                                strip.contentX = 0;
                            }
                            background: Rectangle {
                                color: tile.chosen ? Theme.selected : tile.hovered ? Theme.hover : Theme.raised
                                radius: 3
                            }
                            contentItem: Item {
                                Rectangle {
                                    id: thumb
                                    width: 76
                                    height: 76
                                    color: Theme.surround
                                    Glyph {
                                        name: "layers"
                                        anchors.centerIn: parent
                                        visible: poster.status !== Image.Ready
                                    }
                                    Image {
                                        id: poster
                                        anchors.fill: parent
                                        source: tile.modelData.image
                                        sourceSize.height: 152
                                        fillMode: Image.PreserveAspectCrop
                                        clip: true
                                        asynchronous: true
                                    }
                                }
                                Column {
                                    anchors.left: thumb.right
                                    anchors.leftMargin: 12
                                    anchors.right: parent.right
                                    anchors.rightMargin: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 4
                                    LabelText {
                                        width: parent.width
                                        text: tile.modelData.name
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                    }
                                    LabelText {
                                        width: parent.width
                                        text: tile.modelData.type
                                        color: Theme.secondary
                                        font.pixelSize: 12
                                    }
                                    Row {
                                        spacing: 5
                                        Glyph {
                                            visible: tile.ready
                                            anchors.verticalCenter: parent.verticalCenter
                                            name: "check"
                                            ink: Theme.teal
                                            size: 12
                                        }
                                        LabelText {
                                            text: tile.ready ? "Ready" : tile.modelData.approved + " of " + tile.modelData.needed + " ready"
                                            color: tile.ready ? Theme.teal : Theme.muted
                                            font.pixelSize: 11
                                        }
                                    }
                                }
                                // Drawn over the picture, so the chosen row reads as one framed print.
                                Rectangle {
                                    anchors.fill: parent
                                    visible: tile.chosen || tile.visualFocus
                                    color: "transparent"
                                    radius: 3
                                    border.width: tile.visualFocus ? 3 : 2
                                    border.color: tile.visualFocus ? Theme.focus : Theme.gold
                                }
                            }
                        }
                    }
                    Tool {
                        visible: Film.script.length > 0
                        text: "Back to story"
                        glyph: "back"
                        Layout.fillWidth: true
                        small: true
                        quiet: true
                        onClicked: assets.shell.go("Story")
                    }
                }
            }
        }
        ResizeBar {
            id: listBar
            shell: assets.shell
            key: "assets.list"
            what: "References and Views"
            visible: referenceList.visible && viewsPanel.visible
            standard: assets.narrow ? 210 : 258
            most: assets.width - 460
        }
        PanelTab { shell: assets.shell; panelId: "views" }
        LivePanel {
            id: viewsPanel
            shell: assets.shell
            panelId: "views"
            Layout.fillHeight: true
            Layout.fillWidth: true
            Item {
                id: sheet
                // The panel's own size, because it can be a small window beside a large room.
                readonly property bool narrow: width < 760
                readonly property bool low: height < 470
                anchors.fill: parent
                ColumnLayout {
                    anchors.centerIn: parent
                    visible: !assets.selected
                    spacing: 18
                    width: Math.min(490, parent.width - 50)
                    Glyph {
                        name: "layers"
                        size: 38
                        ink: Theme.gold
                        Layout.alignment: Qt.AlignHCenter
                    }
                    LabelText {
                        text: "Who or what is in your film?"
                        font.pixelSize: 23
                        font.weight: Font.DemiBold
                        Layout.alignment: Qt.AlignHCenter
                    }
                    LabelText {
                        text: "Add a character, set, prop or style. Your model can make a separate image for each angle in one step."
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignHCenter
                        Layout.fillWidth: true
                        color: Theme.secondary
                        font.pixelSize: 15
                    }
                    Tool {
                        objectName: "firstAsset"
                        text: "Add a reference"
                        glyph: "plus"
                        primary: true
                        Layout.alignment: Qt.AlignHCenter
                        enabled: !Studio.readOnly
                        onClicked: assets.newAsset()
                    }
                }
                ColumnLayout {
                    visible: !!assets.selected
                    anchors.fill: parent
                    anchors.margins: sheet.narrow ? 12 : 22
                    spacing: sheet.narrow ? 8 : 12
                    RowLayout {
                        Layout.fillWidth: true
                        RoomHeader {
                            title: assets.selected?.name || ""
                            caption: assets.selected ? assets.selected.type + "  ·  @" + assets.selected.alias : ""
                        }
                        Tool {
                            objectName: "editAsset"
                            text: "Edit"
                            small: true
                            enabled: !Studio.readOnly && !assets.pending.length && !Studio.busy
                            hint: "Edit shared details for the entire reference. Use a picture’s pencil to change just that angle."
                            onClicked: assets.changeDetails()
                        }
                        Tool {
                            text: "Use in a shot"
                            glyph: "arrow"
                            enabled: !!assets.selected && assets.selected.approved > 0 && !Studio.readOnly
                            hint: "Open a new shot with a compatible picture or text description. No video is ordered."
                            primary: true
                            onClicked: {
                                assets.shell.newShotText = Film.referenceForShot(assets.selected.id, "") + " ";
                                assets.shell.go("Shots");
                            }
                        }
                    }
                    LabelText {
                        text: assets.selected?.notes || ""
                        visible: !!text
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        color: Theme.text
                        font.family: assets.bookFace
                        font.pixelSize: 15
                        maximumLineCount: 2
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 1
                        color: Theme.line
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        ModelPicker {
                            id: models
                            task: "image"
                            Accessible.name: "Image model"
                            objectName: "imageModel"
                            Layout.preferredWidth: sheet.narrow ? 171 : 222
                        }
                        Tool {
                            glyph: "link"
                            hint: "Connect image services"
                            small: true
                            onClicked: assets.shell.production.connectAccounts(1)
                        }
                        LabelText {
                            objectName: "viewCost"
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: sheet.narrow ? 11 : 12
                            color: singlePrice.issue && !models.manual ? Theme.caution : Theme.secondary
                            text: models.manual ? "Copy a prompt and import your result." : singlePrice.label
                                  + (assets.selected?.type === "Character" && models.routeId === "chatgpt.image" ? " · Sets reuse the new front" : "")
                                  + (singlePrice.info.cost > 0 ? " per image" : "")
                        }
                        Tool {
                            objectName: "generateViews"
                            visible: !models.manual && setPrice.count > 0
                            small: true
                            primary: !!assets.todo
                            hint: "Request only the remaining views of this subject. Other jobs continue."
                            enabled: setPrice.ready
                            glyph: "spark"
                            text: (assets.todo ? "Make " : "Remake ") + setPrice.count
                                  + (setPrice.count === 1 ? " view" : " views")
                                  + (setPrice.info.cost > 0 ? " · " + setPrice.info.price : "")
                            onClicked: Film.generateViews(assets.selected.id, models.routeId, assets.todo ? "" : "*")
                        }
                    }
                    BudgetControl {
                        task: "image"
                        modelId: models.routeId
                        count: Math.max(1, assets.missingTotal, setPrice.count)
                    }
                    Flickable {
                        id: strip
                        readonly property bool overflows: contentWidth > width + 1
                        // The pictures decide the shape once one has loaded. Until then the kind does.
                        readonly property real shape: {
                            for (let index = 0; index < prints.count; ++index) {
                                const found = (prints.itemAt(index) as Print)?.shape || 0;
                                if (found > 0)
                                    return Math.max(.5, Math.min(2.4, found));
                            }
                            return assets.frameShape(assets.selected?.type || "");
                        }
                        readonly property real caption: {
                            let tallest = 0;
                            for (let index = 0; index < prints.count; ++index)
                                tallest = Math.max(tallest, (prints.itemAt(index) as Print)?.captionHeight || 0);
                            return tallest;
                        }
                        // Leaves room for the scroll bar before the row is known to need one.
                        readonly property real room: height - (assets.entries.length * 184 > width ? 16 : 0)
                        readonly property var frames: assets.arrange(assets.entries.length, shape, width, room, caption)
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.minimumHeight: 184
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        contentWidth: Math.max(width, ...frames.map(frame => frame.x + frame.width))
                        contentHeight: height
                        flickableDirection: Flickable.HorizontalFlick
                        ScrollBar.horizontal: ScrollBar { policy: strip.overflows ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
                        Repeater {
                            id: prints
                            model: assets.entries
                            // The picture runs to the edges and its caption sits underneath.
                            Print {
                                id: card
                                required property var modelData
                                required property int index
                                readonly property var item: modelData
                                readonly property var pending: assets.pending.find(j => j.view === item.name)
                                readonly property var job: pending || assets.jobList.find(j => j.asset === assets.selected?.id && j.view === item.name) || ({})
                                readonly property bool waiting: !!job.waiting
                                readonly property bool generating: !!job.active
                                readonly property bool review: !!item.number && !item.approved && !pending
                                readonly property bool unavailable: !!item.number && !pending && (art.status === Image.Error || art.status === Image.Null)
                                readonly property color mood: generating || waiting || review || unavailable ? Theme.caution : item.approved ? Theme.teal : Theme.grip
                                readonly property var frame: strip.frames[index] || ({ x: 0, y: 0, width: 172, height: 184 })
                                shape: art.status === Image.Ready && art.implicitHeight > 0 ? art.implicitWidth / art.implicitHeight : 0
                                captionHeight: details.implicitHeight + 16
                                x: frame.x
                                y: frame.y
                                width: frame.width
                                height: frame.height
                                color: Theme.raised
                                Rectangle {
                                    id: photo
                                    width: parent.width
                                    height: parent.height - strip.caption
                                    color: Theme.surround
                                    Image {
                                        id: art
                                        objectName: "art-" + card.item.name
                                        anchors.fill: parent
                                        source: card.item.image
                                        opacity: card.generating || card.waiting ? .25 : 1
                                        fillMode: Image.PreserveAspectFit
                                        sourceSize.width: 850
                                        asynchronous: true
                                    }
                                    Column {
                                        readonly property bool loading: art.status === Image.Loading && !card.pending
                                        id: progress
                                        visible: card.generating || card.waiting || !card.item.number || loading || card.unavailable
                                        anchors.centerIn: parent
                                        spacing: 5
                                        ActivityRing {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            visible: card.generating || progress.loading
                                            Accessible.name: progress.loading ? "Loading reference" : "Generating"
                                            implicitWidth: 30
                                            implicitHeight: 30
                                        }
                                        Glyph {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            visible: !card.generating && !progress.loading
                                            name: card.waiting ? "clock" : card.job.failed || card.unavailable ? "alert" : "layers"
                                            ink: card.waiting || card.unavailable ? Theme.caution : Theme.secondary
                                            size: 23
                                        }
                                        LabelText {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            font.pixelSize: 12
                                            text: card.generating ? "Generating…" : progress.loading ? "Loading…" : card.waiting ? "Queued" :
                                                  card.pending ? "Check Jobs" : card.unavailable ? "Image unavailable" :
                                                  card.job.failed ? "Failed · retry" : "No image"
                                            color: card.generating || card.waiting || card.unavailable ? Theme.caution : Theme.muted
                                        }
                                    }
                                }
                                Rectangle {
                                    anchors.top: photo.bottom
                                    width: parent.width
                                    height: 2
                                    color: card.mood
                                }
                                ColumnLayout {
                                    id: details
                                    anchors.top: photo.bottom
                                    anchors.topMargin: 8
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.leftMargin: sheet.narrow ? 8 : 11
                                    anchors.rightMargin: anchors.leftMargin
                                    spacing: 6
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 2
                                        LabelText {
                                            text: card.item.name === "Closeup" ? "Close-up" : card.item.name
                                            Layout.fillWidth: true
                                            font.pixelSize: 14
                                            font.weight: Font.DemiBold
                                        }
                                        Tool {
                                            visible: card.item.number > 0
                                            text: "v" + card.item.number
                                            hint: "See earlier versions"
                                            small: true
                                            quiet: true
                                            onClicked: {
                                                history.versions = card.item.history;
                                                history.open();
                                            }
                                        }
                                        Tool {
                                            objectName: "edit" + card.item.name
                                            glyph: "pencil"
                                            hint: "Edit the direction for the " + card.item.name.toLowerCase() + " view only."
                                            small: true
                                            quiet: true
                                            enabled: !Studio.readOnly && !card.pending
                                            onClicked: angleEditor.edit(card.item)
                                        }
                                        Tool {
                                            objectName: "delete" + card.item.name
                                            visible: card.item.number > 0
                                            glyph: "trash"
                                            hint: "Delete " + card.item.name.toLowerCase() + " image from this asset"
                                            small: true
                                            quiet: true
                                            enabled: !Studio.readOnly && !Studio.busy && !card.pending
                                            onClicked: Film.removeView(card.item.id)
                                        }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 5
                                        Glyph {
                                            visible: !!card.item.approved && !card.pending && !card.unavailable
                                            name: "check"
                                            ink: Theme.teal
                                            size: 12
                                        }
                                        LabelText {
                                            Layout.fillWidth: true
                                            font.pixelSize: 11
                                            color: card.mood === Theme.grip ? Theme.muted : card.mood
                                            text: card.pending ? card.job.status || "Check Jobs"
                                                  : card.unavailable ? "Import the image again"
                                                  : card.item.approved ? "Ready · " + card.item.origin
                                                  : card.review ? (card.item.inUse ? "Not approved · v" + card.item.inUse + " in use" : "Waiting for your approval")
                                                  : card.job.failed ? "See Jobs for details" : "Optional"
                                        }
                                    }
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 4
                                        visible: !card.pending
                                        Tool {
                                            text: "Import"
                                            hint: "Use a picture saved on this computer for this angle."
                                            Layout.fillWidth: true
                                            small: true
                                            enabled: !Studio.readOnly && !Studio.busy && !card.pending
                                            onClicked: assets.selectView(card.item.name)
                                        }
                                        Tool {
                                            objectName: "study" + card.item.name
                                            Layout.fillWidth: true
                                            small: true
                                            text: models.manual ? "Open" : card.job.failed ? "Retry" : card.item.number ? "Remake" : "Make"
                                            hint: models.manual ? "Open the app with a prompt" : "Create one " + card.item.name.toLowerCase() + " view · " + singlePrice.label
                                            enabled: models.manual ? !Studio.readOnly : singlePrice.ready
                                            onClicked: {
                                                if (models.manual) {
                                                    assets.viewName = card.item.name;
                                                    handoff.open();
                                                } else
                                                    Film.generateViews(assets.selected.id, assets.modelId(), card.item.name);
                                            }
                                        }
                                    }
                                    Tool {
                                        objectName: "cancel" + card.item.name
                                        visible: !!card.pending
                                        small: true
                                        glyph: card.job.canCancel ? "close" : "clock"
                                        text: card.job.canCancel ? "Stop this view" : "Check Jobs"
                                        hint: card.job.canCancel ? "Stop only this view. A submitted request may still be billed."
                                                                  : "Check the provider status or reconcile this request."
                                        Layout.fillWidth: true
                                        onClicked: card.job.canCancel ? Film.cancelJob(card.job.id) : assets.shell.production.showJobs()
                                    }
                                    Tool {
                                        visible: !!card.item.number && !card.item.approved && !card.pending
                                        objectName: "approve" + card.item.name
                                        Layout.fillWidth: true
                                        text: "Use this image"
                                        hint: "Approve this imported picture for new shots."
                                        small: true
                                        primary: true
                                        enabled: !Studio.readOnly && !Studio.busy
                                        onClicked: Film.approveView(card.item.id)
                                    }
                                }
                            }
                        }
                    }
                    SetupNote {
                        visible: !sheet.low // A low window gives this line to the pictures.
                        font.pixelSize: 12
                        color: Theme.muted
                        text: (assets.selected ? "Type @" + assets.selected.alias + " in a shot. Earlier takes keep their original references. " : "")
                              + "Characters and props are generated on clean backdrops; locations match your " + Film.aspectRatio + " frame."
                    }
                }
            }
        }
    }
}
