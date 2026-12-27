pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ModelChoice {
    id: picker
    required property string task
    property string shot: ""
    property bool onboarded: false
    readonly property string routeId: currentValue || ""
    readonly property bool local: routeId.startsWith("local.")
    readonly property string issue: model && currentIndex >= 0 ? model[currentIndex]?.issue || "" : ""
    readonly property bool manual: routeId.startsWith("web.")
    readonly property var selected: model && currentIndex >= 0 ? model[currentIndex] || ({}) : ({})
    // What this choice is for. A saved shot fills these in; an unsaved one can pass its own.
    property int seconds: 0
    property string direction: ""
    readonly property var card: shot ? Film.shots.find(s => s.id === shot) || null : null
    readonly property string words: direction || card?.prompt || ""
    readonly property int length: seconds || card?.seconds || 5
    readonly property bool video: task === "motion"
    property string previous: "" // The model before the last change made here.
    trailingSpace: 24 + (browse.visible ? browse.width + 2 : 0) + (fit.visible ? fit.width + 2 : 0)
    Tool {
        id: fit
        objectName: "fit-" + picker.objectName
        anchors.right: browse.left
        anchors.rightMargin: 2
        anchors.verticalCenter: parent.verticalCenter
        visible: picker.video && picker.width >= 290
        glyph: "fit"
        small: true
        quiet: true
        hint: "Find and compare connected models that fit this shot’s length, pictures and budget."
        tint: Theme.gold
        onClicked: picker.openDesk()
    }
    Component {
        id: fitRow
        Rectangle {
            width: ListView.view?.width || 0
            height: 38
            z: 3
            color: Theme.tools
            Tool {
                objectName: "fitList-" + picker.objectName
                anchors.fill: parent
                anchors.margins: 3
                small: true
                glyph: "fit"
                focusPolicy: Qt.NoFocus
                text: "Compare & fit…"
                hint: "Find models that fit the length, pictures and budget of this shot."
                onClicked: picker.openDesk()
            }
        }
    }
    signal fitRequested()
    function openDesk() {
        popup.close();
        desk.active = true;
        fitRequested();
    }
    function use(id) {
        const old = routeId;
        Film.prefer(task, id);
        if (old !== routeId)
            previous = old;
    }
    Tool {
        id: browse
        objectName: "browse-" + picker.objectName
        anchors.right: parent.right
        anchors.rightMargin: 27
        anchors.verticalCenter: parent.verticalCenter
        visible: picker.task === "motion" || picker.task === "image"
        glyph: "search"
        text: picker.width >= 395 ? "Browse all" : ""
        small: true
        quiet: true
        hint: "Compare models, Elo and estimated rates or browse the public fal catalog."
        tint: Theme.gold
        onClicked: {
            picker.popup.close();
            Film.browseModels(picker.task);
        }
    }
    onActivated: {
        const old = Film.defaults[task] || "";
        Film.prefer(task, routeId);
        if (old !== routeId)
            previous = old;
    }
    function updateList() {
        const old = Film.defaults[task] || currentValue;
        model = Film.choices(task, shot);
        const index = model.findIndex(value => value.id === old);
        currentIndex = index < 0 ? 0 : index;
    }
    function resetIfReady() {
        if (onboarded)
            updateList();
    }
    Component.onCompleted: {
        onboarded = true;
        updateList();
        if (video) {
            popup.contentItem.footerPositioning = ListView.OverlayFooter;
            popup.contentItem.footer = fitRow;
        }
    }
    onShotChanged: resetIfReady()
    Connections {
        target: Film
        function onConnectionsChanged() {
            picker.updateList();
        }
        function onUpdated() {
            picker.updateList();
        }
        function onJobsChanged() {
            if (!Film.working)
                picker.updateList();
        }
    }
    Loader {
        id: desk
        active: false
        sourceComponent: Sheet {
            id: sheet
            parent: Overlay.overlay
            title: comparing ? "Compare video models" : "Fit a video model"
            width: Math.min(720, parent ? parent.width - 36 : 720)
            property int length: 5
            property int takes: 1
            property bool sound: false
            property bool fitsOnly: true
            property bool affordable: false
            property bool usesPictures: false
            property bool byElo: false
            property bool comparing: false
            property var pins: [] // Up to three shortlisted models, in the order they were chosen.
            property int revision: 0 // Prices, limits and pictures are read again after every change.
            readonly property int pictures: {
                revision;
                return picker.words.includes("@") ? (Film.resolve(picker.words).refs || []).length : 0;
            }
            readonly property real left: {
                revision;
                return quote.remaining();
            }
            readonly property var rows: visible ? weigh() : []
            readonly property int fitting: rows.filter(r => !r.problem).length
            readonly property var matches: {
                const query = search.text.trim().toLowerCase();
                return rows.filter(r => (!fitsOnly || !!query || !r.problem) && (!affordable || !r.blocked)
                                   && (!usesPictures || r.limit > 0) && (r.name + " " + r.format).toLowerCase().includes(query)).sort(order);
            }
            readonly property string cheapest: rows.filter(r => suits(r) && r.cost >= 0).sort((a, b) => a.cost - b.cost)[0]?.id || ""
            readonly property string strongest: {
                const rated = rows.filter(r => suits(r) && r.elo);
                // Scores from different benchmarks can’t be ranked together.
                return new Set(rated.map(board)).size === 1 ? rated.sort((a, b) => b.elo - a.elo)[0].id : "";
            }
            readonly property var compared: pins.map(id => rows.find(r => r.id === id)).filter(r => !!r)
            function suits(row) {
                return row.online && !row.problem && !row.blocked;
            }
            function board(row) {
                return row.referenceMode === "none" ? 0 : row.referenceMode === "start" ? 1 : 2;
            }
            function order(a, b) {
                const known = Number(b.cost >= 0) - Number(a.cost >= 0);
                return byElo ? board(a) - board(b) || (b.elo || 0) - (a.elo || 0) || a.name.localeCompare(b.name)
                             : known || a.cost - b.cost || (b.elo || 0) - (a.elo || 0) || a.name.localeCompare(b.name);
            }
            function nearest(row) {
                const step = row.durationStep || 1, first = row.minimum || 1, last = row.maximum || length;
                const steps = Math.max(0, Math.ceil((Math.min(length, last) - first) / step - 0.5));
                return first + step * Math.min(steps, Math.floor((last - first) / step));
            }
            // The limits a model publishes, then everything Aureon checks before it sends a request.
            function problem(row, made, blocked) {
                const found = [];
                if (pictures < row.minRefs && (!!picker.words || !usesPictures))
                    found.push("Needs a picture");
                if (row.limit > 0 && pictures > row.limit)
                    found.push("Takes " + row.limit + (row.limit === 1 ? " picture" : " pictures") + ", this shot has " + pictures);
                if (made !== length)
                    found.push("Makes " + picker.lengths(row) + ", closest is " + made + " s");
                if (!(row.aspectRatios || []).includes(Film.aspectRatio))
                    found.push("Doesn’t make " + Film.aspectRatio + " video");
                if (sound && !picker.makesSound(row))
                    found.push("No sound option");
                if (!found.length && picker.words && !blocked)
                    return Film.shotIssueFor(row.id, picker.words, length);
                return found.join("  ·  ");
            }
            function weigh() {
                revision;
                return (picker.model || []).map(row => {
                    const made = nearest(row);
                    const price = quote.itemize(row.id, takes, made, sound && row.audioToggle);
                    return Object.assign({}, row, price, {made: made, problem: problem(row, made, price.blocked)});
                });
            }
            function takesLeft(row) {
                if (left < 0)
                    return "No limit";
                return row.cost < 0 ? "Unknown" : !row.cost ? "Any number" : String(Math.floor(left * takes / row.cost));
            }
            readonly property var facts: [
                ["Estimate", r => r.price], ["Worked out", r => r.math || "—"],
                ["With sound", r => r.audioToggle ? quote.itemize(r.id, takes, r.made, true).price : picker.makesSound(r) ? "Always included" : "No sound"],
                ["Takes in limit", r => takesLeft(r)], ["Length", r => picker.lengths(r)], ["Pictures", r => picker.pictures(r)],
                ["Direction", r => "Up to " + Number(r.promptLimit).toLocaleString(Qt.locale(), "f", 0) + " characters"],
                ["Shapes", r => (r.aspectRatios || []).join(", ")], ["Output", r => r.format],
                ["Elo", r => r.elo ? r.elo + (board(r) === 1 ? " · image to video" : " · text to video") : "Unrated"],
                ["This shot", r => r.problem || (r.blocked ? "Over the project limit" : "Fits")]
            ]
            function pin(id) {
                pins = pins.includes(id) ? pins.filter(p => p !== id) : pins.concat(id).slice(0, 3);
                if (pins.length < 2)
                    comparing = false;
            }
            function choose(id) {
                const at = list.contentY;
                picker.use(id);
                list.contentY = at;
            }
            Connections {
                target: picker
                function onFitRequested() {
                    sheet.length = picker.length;
                    sheet.comparing = false;
                    search.text = "";
                    sheet.open();
                }
            }
            Connections {
                target: Film
                function onPlanningChanged() { ++sheet.revision; }
            }
            GenerationQuote {
                id: quote
                modelId: ""
                count: 0
            }
            component Steps: RowLayout {
                id: steps
                required property string label
                required property string less
                required property string more
                required property int value
                required property int most
                property string unit: ""
                property string shows: ""
                signal moved(int to)
                spacing: 2
                Tool {
                    objectName: steps.less
                    glyph: "minus"
                    small: true
                    quiet: true
                    enabled: steps.value > 1
                    hint: "Less: " + steps.label.toLowerCase()
                    onClicked: steps.moved(steps.value - 1)
                }
                LabelText {
                    objectName: steps.shows
                    Layout.minimumWidth: 30
                    horizontalAlignment: Text.AlignHCenter
                    text: steps.value + steps.unit
                    font.weight: Font.DemiBold
                    Accessible.name: steps.label + " " + text
                }
                Tool {
                    objectName: steps.more
                    glyph: "plus"
                    small: true
                    quiet: true
                    enabled: steps.value < steps.most
                    hint: "More: " + steps.label.toLowerCase()
                    onClicked: steps.moved(steps.value + 1)
                }
            }
            ColumnLayout {
                width: parent.width
                spacing: 8
                Flow {
                    Layout.fillWidth: true
                    spacing: 6
                    Steps {
                        label: "Length"
                        less: "deskShorter"
                        more: "deskLonger"
                        shows: "deskLength"
                        unit: " s"
                        value: sheet.length
                        most: 30
                        onMoved: to => sheet.length = to
                    }
                    Steps {
                        label: "Takes"
                        less: "deskFewerTakes"
                        more: "deskMoreTakes"
                        unit: value === 1 ? " take" : " takes"
                        value: sheet.takes
                        most: 12
                        onMoved: to => sheet.takes = to
                    }
                    Tool {
                        objectName: "deskSound"
                        small: true
                        glyph: "volume"
                        iconSize: 14
                        text: "Sound"
                        active: sheet.sound
                        hint: "Compare models that make sound with the picture, at their sound rate."
                        onClicked: sheet.sound = !sheet.sound
                    }
                    LabelText {
                        objectName: "deskLengthNote"
                        visible: sheet.length !== picker.length
                        height: 30
                        text: "Trying a length. The shot stays " + picker.length + " s."
                        color: Theme.gold
                        font.pixelSize: 12
                    }
                }
                Flow {
                    visible: !sheet.comparing
                    Layout.fillWidth: true
                    spacing: 6
                    Field {
                        id: search
                        objectName: "deskSearch"
                        width: 168
                        height: 30
                        topPadding: 0
                        bottomPadding: 0
                        placeholderText: "Find a model"
                        Accessible.name: "Find a connected model"
                    }
                    Tool {
                        objectName: "deskFits"
                        small: true
                        text: "Fits"
                        active: sheet.fitsOnly
                        hint: "Show only models that can make this length, shape and set of pictures."
                        onClicked: sheet.fitsOnly = !sheet.fitsOnly
                    }
                    Tool {
                        objectName: "deskAffordable"
                        small: true
                        text: "Within limit"
                        active: sheet.affordable
                        hint: "Hide estimates that go over what is left in the project limit."
                        onClicked: sheet.affordable = !sheet.affordable
                    }
                    Tool {
                        objectName: "deskPictures"
                        small: true
                        text: "Takes pictures"
                        active: sheet.usesPictures
                        hint: "Show only models that can start from or refer to your pictures."
                        onClicked: sheet.usesPictures = !sheet.usesPictures
                    }
                    Tool {
                        objectName: "deskByCost"
                        small: true
                        quiet: true
                        text: "Lowest cost"
                        active: !sheet.byElo
                        hint: "Sort by estimate. Unpriced models come last."
                        onClicked: sheet.byElo = false
                    }
                    Tool {
                        objectName: "deskByElo"
                        small: true
                        quiet: true
                        text: "Highest Elo"
                        active: sheet.byElo
                        hint: "Sort by Elo within each benchmark: words, opening picture, then references."
                        onClicked: sheet.byElo = true
                    }
                }
                ListView {
                    id: list
                    objectName: "deskModels"
                    visible: !sheet.comparing
                    Layout.fillWidth: true
                    implicitHeight: Math.max(150, Math.min(400, (sheet.parent?.height || 700) - 320))
                    clip: true
                    spacing: 4
                    model: sheet.matches
                    ScrollBar.vertical: ScrollBar {}
                    delegate: Rectangle {
                        id: row
                        required property var modelData
                        readonly property bool current: picker.routeId === modelData.id
                        readonly property bool pinned: sheet.pins.includes(modelData.id)
                        readonly property string tag: modelData.id === sheet.cheapest ? "Lowest cost"
                            : modelData.id === sheet.strongest ? "Top Elo" : ""
                        width: list.width - 12
                        height: 50
                        radius: 8
                        color: current ? Theme.selected : Theme.raised
                        border.color: current ? Theme.gold : Theme.line
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 6
                            anchors.rightMargin: 8
                            spacing: 8
                            Tool {
                                objectName: "deskPin-" + row.modelData.id
                                small: true
                                quiet: true
                                glyph: row.pinned ? "check" : "plus"
                                active: row.pinned
                                enabled: row.pinned || sheet.pins.length < 3
                                hint: row.pinned ? "Take this model off the shortlist." : "Shortlist this model to compare it. Up to three."
                                onClicked: sheet.pin(row.modelData.id)
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                RowLayout {
                                    spacing: 8
                                    LabelText {
                                        Layout.maximumWidth: list.width * 0.4
                                        text: row.modelData.name
                                        font.weight: Font.DemiBold
                                    }
                                    LabelText {
                                        visible: !!picker.rating(row.modelData)
                                        text: picker.rating(row.modelData)
                                        color: row.modelData.elo ? Theme.teal : Theme.muted
                                        font.pixelSize: 11
                                    }
                                    LabelText {
                                        objectName: "deskTag-" + row.modelData.id
                                        visible: !!row.tag
                                        text: row.tag
                                        color: Theme.gold
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                    }
                                }
                                LabelText {
                                    objectName: "deskFact-" + row.modelData.id
                                    Layout.fillWidth: true
                                    text: row.modelData.problem || picker.facts(row.modelData) + "  ·  " + row.modelData.format
                                    color: row.modelData.problem ? Theme.caution : Theme.secondary
                                    font.pixelSize: 11
                                }
                            }
                            ColumnLayout {
                                spacing: 2
                                LabelText {
                                    objectName: "deskPrice-" + row.modelData.id
                                    Layout.alignment: Qt.AlignRight
                                    text: row.modelData.price
                                    color: row.modelData.blocked ? Theme.caution : Theme.text
                                    font.family: Theme.mono
                                    font.pixelSize: 12
                                    Hint { text: "Estimate in US dollars. The provider sets the final charge." }
                                }
                                LabelText {
                                    objectName: "deskMath-" + row.modelData.id
                                    Layout.alignment: Qt.AlignRight
                                    visible: !!text
                                    text: row.modelData.math
                                    color: Theme.muted
                                    font.pixelSize: 11
                                }
                            }
                            Tool {
                                objectName: "deskUse-" + row.modelData.id
                                Layout.preferredWidth: 74
                                small: true
                                text: row.current ? "In use" : "Use"
                                active: row.current
                                enabled: !Studio.readOnly
                                hint: "Use " + row.modelData.name + " from now on. Nothing is sent."
                                onClicked: sheet.choose(row.modelData.id)
                            }
                        }
                    }
                    SetupNote {
                        anchors.centerIn: parent
                        width: parent.width - 60
                        horizontalAlignment: Text.AlignHCenter
                        visible: list.count === 0
                        text: "No connected model matches. Change the length or turn off a filter."
                    }
                }
                RowLayout {
                    visible: sheet.comparing
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: sheet.comparing ? sheet.compared : []
                        Rectangle {
                            id: column
                            required property var modelData
                            readonly property bool current: picker.routeId === modelData.id
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            implicitHeight: sheetFacts.implicitHeight + 20
                            radius: 8
                            color: Theme.raised
                            border.color: current ? Theme.gold : Theme.line
                            ColumnLayout {
                                id: sheetFacts
                                x: 10
                                y: 10
                                width: parent.width - 20
                                spacing: 5
                                LabelText {
                                    Layout.fillWidth: true
                                    text: column.modelData.name
                                    font.weight: Font.DemiBold
                                    Hint { text: column.modelData.name }
                                }
                                Repeater {
                                    model: sheet.facts
                                    ColumnLayout {
                                        id: fact
                                        required property var modelData
                                        spacing: 0
                                        LabelText {
                                            text: fact.modelData[0]
                                            color: Theme.muted
                                            font.pixelSize: 10
                                        }
                                        LabelText {
                                            objectName: "compare-" + column.modelData.id + "-" + fact.modelData[0]
                                            Layout.fillWidth: true
                                            text: fact.modelData[1](column.modelData)
                                            color: fact.modelData[0] === "Estimate" && column.modelData.id === sheet.cheapest ? Theme.teal
                                                 : fact.modelData[0] === "This shot" && text !== "Fits" ? Theme.gold : Theme.text
                                            font.pixelSize: 12
                                            Hint { text: fact.modelData[0] + ": " + fact.modelData[1](column.modelData) }
                                        }
                                    }
                                }
                                Tool {
                                    objectName: "compareUse-" + column.modelData.id
                                    Layout.fillWidth: true
                                    small: true
                                    text: column.current ? "In use" : "Use this model"
                                    active: column.current
                                    enabled: !Studio.readOnly
                                    hint: "Use " + column.modelData.name + " from now on. Nothing is sent."
                                    onClicked: sheet.choose(column.modelData.id)
                                }
                            }
                        }
                    }
                }
            }
            sheetFooter: RowLayout {
                width: parent.width
                spacing: 6
                LabelText {
                    objectName: "deskSummary"
                    Layout.fillWidth: true
                    color: Theme.secondary
                    font.pixelSize: 12
                    text: sheet.fitting + " of " + sheet.rows.length + " fit " + sheet.length + " s  ·  "
                          + (Film.budget < 0 ? "No project limit" : Film.budget === 0 ? "Free only" : quote.money(sheet.left) + " left in the limit")
                }
                Tool {
                    objectName: "deskBack"
                    readonly property var old: (picker.model || []).find(r => r.id === picker.previous)
                    visible: !!old && picker.previous !== picker.routeId
                    small: true
                    quiet: true
                    glyph: "undo"
                    iconSize: 14
                    text: "Back to " + (old?.name || "").split(" · ").pop()
                    hint: "Return to the model you used before."
                    onClicked: sheet.choose(picker.previous)
                }
                Tool {
                    objectName: "deskCompare"
                    small: true
                    enabled: sheet.compared.length > 1
                    text: sheet.comparing ? "Show list" : "Compare" + (sheet.compared.length ? " " + sheet.compared.length : "")
                    hint: "See your shortlisted models side by side."
                    onClicked: sheet.comparing = !sheet.comparing
                }
                Tool {
                    objectName: "deskDone"
                    small: true
                    primary: true
                    text: "Done"
                    hint: "Close without sending anything."
                    onClicked: sheet.close()
                }
            }
        }
    }
}
