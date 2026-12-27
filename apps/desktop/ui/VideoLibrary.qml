pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Sheet {
    id: library
    property string task: "motion"
    readonly property bool images: task === "image"
    title: configuring ? "Set up fal model" : images ? "Image models" : "Video models"
    width: Math.min(802, parent.width - 42)
    readonly property bool compact: parent.height < 680
    readonly property var supported: !visible ? [] : images ? Film.imageCatalog : Film.videoCatalog
    property string configuring: ""
    property string setupError: ""
    property string fieldList: ""
    property string requiredList: ""
    property bool live: false
    property bool rankByElo: false
    property var endpoints: []
    property string cursor: ""
    property bool loaded: false
    readonly property var options: {
        if (!live)
            return supported;
        const rows = [];
        for (const item of endpoints) {
            const routes = supported.filter(r => r.service === "fal" && r.endpoint === item.endpoint);
            if (routes.length)
                rows.push(...routes);
            else
                rows.push({name: item.name, endpoint: item.endpoint, provider: "fal", format: item.endpoint, elo: item.elo,
                    referenceMode: category.currentText === "image-to-video" ? "start" : "none",
                    inputs: category.currentText, duration: "Custom inputs", ready: false, linked: false, rate: ""});
        }
        return rows;
    }
    function loadCategory() {
        cursor = "";
        endpoints = [];
        loaded = false;
        Film.fetchFalPage(category.currentText, "");
    }
    Connections {
        target: Film
        function onFalPrepared(endpoint, input, fields, required) {
            if (!library.live || !library.visible)
                return;
            library.configuring = endpoint;
            library.setupError = "";
            library.fieldList = fields.join(", ");
            library.requiredList = required.join(", ");
            inputs.text = input;
        }
        function onFalPage(name, models, nextCursor) {
            if (!library.live || category.currentText !== name)
                return;
            const rows = library.endpoints.slice();
            const seen = new Set(rows.map(r => r.endpoint));
            for (const item of models) {
                if (!seen.has(item.endpoint)) {
                    rows.push(item);
                    seen.add(item.endpoint);
                }
            }
            library.cursor = nextCursor;
            library.endpoints = rows;
            library.loaded = true;
        }
    }
    function boardOrder(row) {
        return row.referenceMode === "none" ? 0 : row.referenceMode === "start" ? 1 : 2;
    }
    readonly property var matches: {
        if (!visible)
            return [];
        const query = search.text.toLowerCase().trim();
        const filter = live || images ? 0 : modes.currentIndex;
        const provider = live ? 0 : vendors.currentIndex;
        return options.filter(row => {
            if (provider > 0 && row.service !== Film.videoProviders[provider - 1]?.id)
                return false;
            if (filter === 1 && !row.ready)
                return false;
            if (filter === 2 && row.referenceMode !== "references")
                return false;
            if (filter === 3 && row.referenceMode !== "start")
                return false;
            if (filter === 4 && row.referenceMode !== "none")
                return false;
            if (filter === 5 && !row.audio)
                return false;
            return (row.name + " " + row.provider + " " + row.format + " " + row.endpoint).toLowerCase().includes(query);
        }).sort((a, b) => {
            if (rankByElo) {
                const order = boardOrder(a) - boardOrder(b) || (b.elo || 0) - (a.elo || 0);
                if (order)
                    return order;
            }
            return Number(!!b.id) - Number(!!a.id) || Number(b.ready) - Number(a.ready)
                || Number(b.linked) - Number(a.linked) || a.provider.localeCompare(b.provider)
                || a.name.localeCompare(b.name);
        });
    }
    signal connectModel(string provider, string modelId)
    function browse(modelTask, initialFilter) {
        configuring = "";
        rankByElo = false;
        task = modelTask;
        live = false;
        category.currentIndex = 0;
        search.clear();
        modes.currentIndex = initialFilter || 0;
        vendors.currentIndex = 0;
        list.positionViewAtBeginning();
        open();
    }
    onOpened: search.forceActiveFocus()
    function use(row) {
        if (!row.id)
            return;
        library.close();
        if (!row.linked) {
            library.connectModel(row.service, row.id);
            return;
        }
        if (!row.ready)
            Film.online = true;
        Film.prefer(task, row.id);
    }
    ColumnLayout {
        width: parent.width
        visible: !!library.configuring
        height: visible ? implicitHeight : 0
        spacing: 9
        LabelText {
            text: library.configuring
            font.weight: Font.DemiBold
            color: Theme.gold
            Layout.fillWidth: true
        }
        SetupNote {
            text: "Edit the model’s input JSON below if needed. Placeholders fill in automatically: $prompt (your direction), " +
                (library.images ? "$image (this asset’s approved image)" :
                 "$image (first shot reference), $seconds (clip length)") +
                ", and $images (all attached images). Replace a placeholder with a public URL for custom media."
        }
        SetupNote {
            text: library.fieldList ? "Required fields  ·  " + (library.requiredList || "None") :
                "fal didn’t return an input schema. Check the model API and supply its fields manually."
            color: Theme.gold
        }
        TextBox {
            id: inputs
            objectName: "falInputJson"
            name: "fal model inputs"
            Layout.fillWidth: true
            Layout.preferredHeight: library.compact ? 118 : 172
        }
        SetupNote {
            text: "Available fields  ·  " + library.fieldList
            visible: !!library.fieldList
            wrapMode: Text.WrapAnywhere
            font.pixelSize: 12
        }
        SetupNote {
            text: "Applies while this project is open (generated jobs keep a copy of these fields—never paste API keys or private links). " +
                "Pricing varies and active spending limits block unpriced models. Selecting a model does not start a generation."
        }
        SetupNote {
            text: library.setupError
            visible: !!library.setupError
            color: Theme.gold
        }
    }
    ColumnLayout {
        width: parent.width
        visible: !library.configuring
        height: visible ? implicitHeight : 0
        spacing: library.compact ? 8 : 13
        SetupNote {
            text: library.live ? "Live fal catalog · Pick a built-in model or configure any public fal model below."
                : "Quality scores from Artificial Analysis (Dec 21, 2026). Higher Elo means stronger results " + (library.images ? "for text-to-image." : "within the same mode (text vs. start image).") + " Unrated models aren’t on the leaderboard yet."
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Field {
                id: search
                objectName: "modelSearch"
                Accessible.name: "Find models"
                placeholderText: "Search by name, provider or format"
                Layout.fillWidth: true
                Hint { text: library.live ? "Search loaded model names and IDs." : "Search supported models across all providers." }
            }
            Choice {
                id: vendors
                visible: !library.live
                objectName: "modelVendor"
                model: ["All providers"].concat(Film.videoProviders.map(p => p.name))
                Accessible.name: "Filter by provider"
                Layout.preferredWidth: 153
            }
            Choice {
                id: modes
                visible: !library.live && !library.images
                objectName: "modelMode"
                model: ["All inputs", "Connected", "References (new scene)", "Start frame (animates still)", "Text only", "Audio option"]
                Layout.preferredWidth: 215
                Accessible.name: "Filter by model capability"
            }
            Choice {
                id: category
                visible: library.live
                enabled: !Studio.busy && Film.online
                model: library.images ? ["text-to-image", "image-to-image"] : ["text-to-video", "image-to-video"]
                Accessible.name: "fal catalog category"
                Layout.preferredWidth: 185
                onActivated: library.loadCategory()
            }
            Tool {
                objectName: "falCatalog"
                text: library.live ? "Aureon models" : "fal catalog"
                hint: library.live ? "Return to supported models." : Film.online
                    ? "Read the public fal catalog. No key or project data is sent."
                    : "Enable online access to read the fal catalog."
                enabled: !Studio.busy && (library.live || Film.online)
                onClicked: {
                    search.clear();
                    library.live = !library.live;
                    if (library.live)
                        library.loadCategory();
                }
            }
        }
        ListView {
            id: list
            objectName: "modelResults"
            implicitHeight: Math.max(150, Math.min(432, library.parent.height - 313))
            Layout.fillWidth: true
            clip: true
            spacing: 6
            model: library.matches
            ScrollBar.vertical: ScrollBar {}
            onCountChanged: positionViewAtBeginning()
            delegate: Rectangle {
                id: row
                required property var modelData
                readonly property bool selected: !!modelData.id && Film.defaults[library.task] === modelData.id
                width: list.width - 12
                height: library.compact ? 75 : 83
                radius: 9
                color: selected ? Theme.selected : Theme.raised
                border.color: selected ? Theme.gold : Theme.line
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 11
                    spacing: 12
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        LabelText {
                            Layout.fillWidth: true
                            font.weight: Font.DemiBold
                            font.pixelSize: 14
                            text: row.modelData.name
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            LabelText {
                                text: row.modelData.provider + "   ·   "
                                color: Theme.secondary
                                font.pixelSize: 12
                            }
                            LabelText {
                                text: row.modelData.inputs
                                color: row.modelData.referenceMode === "references" ? Theme.teal
                                       : row.modelData.referenceMode === "start" ? Theme.gold
                                       : Theme.secondary
                                font.pixelSize: 12
                                font.weight: Font.Medium
                            }
                            LabelText {
                                Layout.fillWidth: true
                                text: "   ·   " + row.modelData.duration
                                color: Theme.secondary
                                font.pixelSize: 12
                            }
                        }
                        LabelText {
                            Layout.fillWidth: true
                            text: {
                                const parts = [row.modelData.format];
                                const ratios = (row.modelData.aspectRatios || []).join(" · ");
                                if (ratios)
                                    parts.push(ratios);
                                if (row.modelData.audio)
                                    parts.push("Audio option");
                                return parts.join("   ·   ");
                            }
                            color: Theme.muted
                            font.pixelSize: 11
                        }
                    }
                    LabelText {
                        objectName: "score-" + row.modelData.endpoint
                        text: row.modelData.elo ? "Elo " + row.modelData.elo : "Unrated"
                        color: row.modelData.elo ? Theme.teal : Theme.muted
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        Hint { text: row.modelData.elo ? "Artificial Analysis · Dec 21, 2026 · " +
                            (library.images ? "Text to image" : row.modelData.referenceMode === "start" ? "Image to video" : "Text to video") : "No matching benchmark" }
                    }
                    LabelText {
                        Layout.preferredWidth: row.modelData.id ? 112 : 0
                        horizontalAlignment: Text.AlignRight
                        text: row.modelData.rate
                        color: row.modelData.known ? Theme.teal : Theme.secondary
                        font.family: Theme.mono
                        font.pixelSize: 12
                        Hint { text: "Estimated base price in US dollars. Options such as audio may cost more." }
                    }
                    Tool {
                        visible: !row.modelData.id
                        objectName: "configure-" + row.modelData.endpoint
                        small: true
                        Layout.preferredWidth: 116
                        enabled: Film.online && !Studio.busy
                        text: "Set up"
                        hint: "Read the input fields for this model from fal."
                        onClicked: Film.prepareFalModel(row.modelData.endpoint, category.currentText)
                    }
                    Tool {
                        visible: !!row.modelData.id
                        objectName: (row.modelData.ready ? "choose-" : "connect-") + row.modelData.id
                        small: true
                        Layout.preferredWidth: 116
                        text: row.selected ? "Selected" : row.modelData.ready ? "Select" : row.modelData.linked ? "Enable & select" : "Connect"
                        glyph: row.selected ? "check" : ""
                        active: row.selected
                        hint: row.modelData.ready ? "Choose " + row.modelData.name + " for generation."
                            : row.modelData.linked ? "Enable online access and select this model. No request will be sent."
                            : "Set up a " + row.modelData.provider + " API account to use this model."
                        onClicked: library.use(row.modelData)
                    }
                }
            }
            SetupNote {
                anchors.centerIn: parent
                horizontalAlignment: Text.AlignHCenter
                width: parent.width - 44
                visible: list.count === 0
                text: library.live && !library.loaded ? (Studio.busy ? "Reading fal models…" : "Couldn’t load this page.") : "No matching models. Clear your search or change the filters."
            }
        }
    }
    sheetFooter: RowLayout {
        width: parent.width
        Tool {
            visible: !!library.configuring
            text: "Back"
            onClicked: library.configuring = ""
        }
        Tool {
            visible: !!library.configuring
            text: "Model API"
            hint: "Open the fal input documentation in your browser."
            onClicked: Qt.openUrlExternally("https://fal.ai/models/" + library.configuring + "/api")
        }
        Item { visible: !!library.configuring; Layout.fillWidth: true }
        Tool {
            visible: !!library.configuring
            objectName: "useFalModel"
            text: "Use model"
            primary: true
            enabled: Film.online && !Studio.busy
            onClicked: {
                const result = Film.configureFalModel(library.configuring, inputs.text);
                if (result.error) {
                    library.setupError = result.error;
                    return;
                }
                library.use({id: result.id, service: "fal", linked: result.linked, ready: true});
            }
        }
        LabelText {
            color: Theme.secondary
            visible: !library.configuring
            text: list.count + " of " + library.options.length + (library.live ? " loaded options" : library.images ? " options   ·   Estimated cost per image" : " options   ·   Estimates exclude optional audio.")
            Layout.fillWidth: true
        }
        Tool {
            objectName: "sortElo"
            visible: !library.configuring
            active: library.rankByElo
            text: "Highest Elo"
            glyph: active ? "check" : ""
            hint: "Sort by Elo within each task. Click again to restore provider order."
            onClicked: {
                library.rankByElo = !library.rankByElo;
                list.positionViewAtBeginning();
            }
        }
        Tool {
            objectName: "moreFalModels"
            visible: !library.configuring && library.live && (!library.loaded || !!library.cursor)
            enabled: !Studio.busy && Film.online
            text: library.loaded ? "Load more" : "Retry"
            onClicked: Film.fetchFalPage(category.currentText, library.cursor)
        }
        Tool {
            objectName: "closeModelLibrary"
            visible: !library.configuring
            text: "Done"
            hint: "Return to the editor without starting a generation."
            onClicked: library.close()
        }
    }
}
