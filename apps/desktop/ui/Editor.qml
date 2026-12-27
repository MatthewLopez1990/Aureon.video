pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: editor
    required property var shell
    readonly property var prefs: editor.shell.prefs
    readonly property bool compact: editor.shell.compact
    // Reserve the real sizes first. A running job, the Mac traffic lights and
    // Cancel + progress can all change the space left without a window resize.
    readonly property real headerBudget: barActions.width - (jobButton.visible ? jobButton.implicitWidth + 4 : 0)
    readonly property bool narrowBar: headerBudget < 1040
    readonly property bool roomIcons: headerBudget >= 1140
    readonly property bool focusMode: editor.shell.focusedViewer
    readonly property bool storyDirty: !!(storyLoader.item as StoryRoom)?.dirty
    readonly property bool extraDialog: projectMenu.opened || !!((storyLoader.item as StoryRoom)?.modalOpen ||
         (assetLoader.item as AssetsRoom)?.modalOpen || (shotsLoader.item as ShotsRoom)?.modalOpen)
    // Undo and Redo change the cut, so they work only where the cut is on screen.
    readonly property bool graphics: shell.room === "Graphics"
    readonly property bool cutting: shell.editRoom || graphics || shell.room === "Sound"
    readonly property bool viewerOut: shell.floatingPanels.includes("viewer")
    readonly property bool timelineOut: shell.floatingPanels.includes("timeline")
    readonly property bool binOut: shell.floatingPanels.includes("bin")
    readonly property bool drawers: compact || prefs.sideBySide
    readonly property bool binShown: bin.visible || binDrawer.visible
    readonly property bool inspectorShown: details.visible || inspectorRail.visible
    readonly property bool rail: drawers && shell.editRoom && !focusMode && prefs.showInspector
    readonly property bool mixerShown: mixerDock.visible
    readonly property bool binWanted: !focusMode && !drawers && !binOut && prefs.showBin
    readonly property bool inspectorWanted: !focusMode && !drawers && prefs.showInspector
    readonly property bool mixerWanted: !focusMode && prefs.showEditMixer && !shell.floatingPanels.includes("mixer") && (!rail || width >= 1040)
    readonly property bool viewing: !viewerOut && (!shell.isHidden("viewer") || focusMode)
    function roomInUse(name) {
        return shell.room === name || shell.roomPanels[name].some(id => shell.floatingPanels.includes(id));
    }
    function applyArrangement() {
        const mainIndex = vertical.itemAt(0) === timeline ? 0 : 1;
        if (mainIndex !== (prefs.swapMain ? 0 : 1))
            vertical.moveItem(mainIndex, 1 - mainIndex);
        const list = prefs.binRight ? [center, bin, details] : [bin, center, details];
        if (prefs.inspectorLeft) {
            list.pop();
            list.unshift(details);
        }
        for (let i = 0; i < list.length; ++i) {
            for (let k = i; k < list.length; ++k)
                if (horizontal.itemAt(k) === list[i] && k !== i)
                    horizontal.moveItem(k, i);
        }
    }
    Component.onCompleted: Qt.callLater(applyArrangement)
    function saveStory() {
        const story = storyLoader.item as StoryRoom;
        return !story || story.saveBeforeLeaving();
    }
    function showBin() {
        if (prefs.tabbed)
            prefs.showInspector = false;
        prefs.showBin = true;
        if (drawers)
            binDrawer.open();
    }
    function hideBin() {
        binDrawer.close();
        prefs.showBin = false;
    }
    function showInspector() {
        if (prefs.tabbed)
            prefs.showBin = false;
        prefs.showInspector = true;
    }
    function hideInspector() {
        prefs.showInspector = false;
    }
    function beforeDetach(id) {
        if (id === "bin")
            binDrawer.close();
        if (shell.pages[id] === shell.inspectorPage)
            hideInspector();
    }
    function toggleBin() {
        if (binOut)
            return shell.dockPanel("bin");
        binShown ? hideBin() : showBin();
    }
    function toggleInspector() {
        inspectorShown ? hideInspector() : showInspector();
    }
    function fit() {
        timelineView.fit();
    }
    function zoomIn() {
        timelineView.zoomTo(timelineView.zoom * 1.7);
    }
    function stretchTracks(factor) {
        if (factor)
            timelineView.stretchTracks(factor);
        else
            timelineView.resetTracks();
    }
    function zoomOut() {
        timelineView.zoomTo(timelineView.zoom / 1.7);
    }
    function toggleSnap() {
        timelineView.snapping = !timelineView.snapping;
        shell.tell(timelineView.snapping ? "Snapping on" : "Snapping off");
    }
    function review() {
        shell.revealPanel("viewer");
        Qt.callLater(monitor.openReview);
    }
    function addTrack(audio) {
        shell.revealPanel("timeline");
        timelineView.addTrack(audio);
    }
    function showTransitions() {
        shell.revealPanel("timeline");
        timelineView.showTransitions = true;
    }
    function cancelCurrent() {
        if (binDrawer.opened)
            binDrawer.close();
        else if (inspectorRail.visible)
            editor.hideInspector();
        else if (Graphics.selectedId)
            Graphics.part ? Graphics.part = "" : Graphics.select("");
        else if (!timelineView.cancelTrim())
            Studio.select(false);
    }
    function resetLayout() {
        bin.SplitView.preferredWidth = 252;
        details.SplitView.preferredWidth = 308;
        mixerDock.SplitView.preferredWidth = 330;
        timeline.SplitView.preferredHeight = defaultTimelineHeight();
        editor.prefs.binWidth = 252;
        editor.prefs.inspectorWidth = 308;
        editor.prefs.timelineHeight = 0;
        fit();
    }
    // A split view keeps the mouse to itself, so count two quick presses with no drag between them.
    property var lastPress: ({ at: 0, size: 0 })
    function pressed(stacked, size) {
        const now = Date.now();
        if (now - lastPress.at < Application.styleHints.mouseDoubleClickInterval && Math.abs(size - lastPress.size) < 1)
            Qt.callLater(usualSizes, stacked);
        lastPress = { at: now, size: size };
    }
    // Double-clicking a divider gives the panels beside it their usual size.
    function usualSizes(stacked) {
        if (stacked) {
            timeline.SplitView.preferredHeight = defaultTimelineHeight();
            editor.prefs.timelineHeight = 0;
            return;
        }
        bin.SplitView.preferredWidth = editor.prefs.binWidth = 252;
        details.SplitView.preferredWidth = editor.prefs.inspectorWidth = 308;
        mixerDock.SplitView.preferredWidth = 330;
        const sizes = Object.assign({}, editor.prefs.panelSizes);
        delete sizes["edit.mixer"];
        editor.prefs.panelSizes = sizes;
    }
    function defaultTimelineHeight() {
        return Math.round((height - topBar.height) * .32);
    }
    onCompactChanged: binDrawer.close()

    component Grip: Rectangle {
        required property bool vertical
        Hint { text: "Drag this divider to resize the adjacent panels. Double-click for the usual size." }
        implicitWidth: 6
        implicitHeight: 6
        color: Theme.surround
        Rectangle {
            anchors.centerIn: parent
            readonly property int length: parent.SplitHandle.hovered || parent.SplitHandle.pressed ? 64 : 34
            width: parent.vertical ? length : 3
            height: parent.vertical ? 3 : length
            radius: 2
            color: parent.SplitHandle.pressed ? Theme.gold : parent.SplitHandle.hovered ? Theme.goldHover : Theme.grip
        }
    }
    component HeaderTool: Tool {
        Layout.preferredWidth: iconOnly && editor.headerBudget < 710 ? 24 : implicitWidth
    }
    component Line: Rectangle {
        implicitHeight: 22
        implicitWidth: 1
        color: Theme.line
        Layout.leftMargin: 6
        Layout.rightMargin: 6
    }
    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            id: topBar
            Layout.fillWidth: true
            implicitHeight: editor.height >= 750 ? 56 : 52
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.tint(Theme.tools, "#06ffffff") }
                GradientStop { position: 1; color: Theme.surround }
            }
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
                onPressed: editor.shell.startSystemMove()
                onDoubleClicked: editor.shell.toggleWindowZoom()
            }
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Theme.panelBorder
            }
            Tool {
                id: exportAction
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.rightMargin: small ? 10 : 14
                small: topBar.width - editor.shell.trafficLightInset < 1060
                width: Math.max(implicitWidth, small ? 72 : 108)
                objectName: "exportButton"
                // While the film guide offers the next step, that step carries the solid color.
                primary: Studio.exporting || !guideBar.visible || editor.shell.room === "Sound"
                active: !primary
                text: Studio.exporting ? "Cancel  " + Studio.renderProgress + "%" : "Export"
                glyph: Studio.exporting ? "close" : small ? "" : "export"
                hint: Studio.exporting ? "Cancel export of revision " + Studio.renderRevision
                      : Studio.busy ? "Export is available when the current edit finishes."
                      : Studio.unavailable ? "Locate missing media before exporting."
                      : !Studio.ready ? "Add a clip to the timeline to enable Export."
                      : "Choose a format and location for your movie.  ⌘E"
                enabled: Studio.exporting || (Studio.ready && !Studio.busy)
                onClicked: Studio.exporting ? Studio.cancelExport() : editor.shell.dialogs.exportDialog()
            }
            RowLayout {
                id: barActions
                anchors.left: parent.left
                anchors.right: exportAction.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.leftMargin: editor.shell.trafficLightInset + 4
                anchors.rightMargin: exportAction.small ? 4 : 10
                spacing: editor.headerBudget < 670 ? 1 : editor.narrowBar ? 2 : 4
                Rectangle {
                    visible: editor.shell.trafficLightInset > 0 && !editor.narrowBar
                    implicitWidth: 1
                    implicitHeight: 16
                    color: Theme.line
                    Layout.rightMargin: 4
                }
                HeaderTool {
                    small: editor.narrowBar
                    objectName: "projectsButton"
                    glyph: "back"
                    quiet: true
                    hint: "Back to projects  ⇧⌘W"
                    enabled: !Studio.busy
                    onClicked: editor.shell.backToProjects()
                }
                Image {
                    visible: editor.headerBudget >= 972
                    Layout.preferredHeight: 27
                    Layout.preferredWidth: 30
                    source: "qrc:/brand/logo.png"
                    sourceClipRect: Qt.rect(53, 144, 494, 420)
                    fillMode: Image.PreserveAspectFit
                    mipmap: true
                }
                Line {
                    visible: !editor.narrowBar
                }
                ColumnLayout {
                    visible: editor.headerBudget >= 748
                    Layout.minimumWidth: 0
                    Layout.preferredWidth: Math.max(85, Math.min(editor.narrowBar ? 110 : 192, projectTitle.implicitWidth + 2))
                    spacing: 3
                    LabelText {
                        id: projectTitle
                        text: Studio.title
                        font.weight: Font.DemiBold
                        font.pixelSize: 15
                        font.letterSpacing: -.25
                        Layout.fillWidth: true
                        Hint { text: projectTitle.truncated ? Studio.title : "" }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 5
                        Rectangle {
                            Layout.preferredWidth: 6
                            Layout.preferredHeight: 6
                            radius: 3
                            color: Studio.readOnly ? Theme.muted : Studio.busy || editor.storyDirty ? Theme.gold : Theme.teal
                            Accessible.ignored: true
                        }
                        LabelText {
                            Layout.fillWidth: true
                            text: Studio.readOnly ? "Read-only" : Studio.busy ? "Working…" : editor.storyDirty ? "Unsaved text" : "Saved locally"
                            color: Theme.muted
                            font.pixelSize: 11
                        }
                    }
                }
                HeaderTool {
                    id: projectOptions
                    objectName: "projectOptions"
                    small: true
                    quiet: true
                    glyph: "down"
                    hint: "Project options and portable copy"
                    enabled: !Studio.busy
                    onClicked: projectMenu.popup(projectOptions, 0, height + 4)
                    Menu {
                        id: projectMenu
                        title: "Project"
                        width: 225
                        MenuItem {
                            text: "Show project folder"
                            Hint { text: "Reveal the project and its media in the file manager." }
                            onTriggered: Qt.openUrlExternally(Studio.folder)
                        }
                        MenuItem {
                            text: "Save recovery copy"
                            Hint { text: "Create a backup snapshot inside the project." }
                            enabled: !Studio.readOnly
                            onTriggered: Studio.save()
                        }
                        MenuItem {
                            objectName: "collectProject"
                            text: "Make a portable copy…"
                            Hint { text: "Collect media and project history in a new folder for another device." }
                            onTriggered: editor.shell.dialogs.collect()
                        }
                        MenuSeparator {}
                        MenuItem {
                            text: "Media, interview & delivery…"
                            onTriggered: editor.shell.dialogs.workbench.show(0,"")
                        }
                        MenuSeparator {}
                        MenuItem {
                            text: "Back to projects"
                            Hint { text: "Close this project and return to the project picker." }
                            onTriggered: editor.shell.backToProjects()
                        }
                    }
                }
                Item {
                    Layout.fillWidth: true
                }
                Item {
                    implicitHeight: topBar.height
                    implicitWidth: roomTabs.implicitWidth
                    Layout.minimumWidth: implicitWidth
                    RowLayout {
                        id: roomTabs
                        anchors.centerIn: parent
                        spacing: editor.narrowBar ? 0 : 2
                        Repeater {
                            model: ["Story", "Assets", "Shots", "Edit", "Graphics", "Sound"]
                            HeaderTool {
                                id: roomTab
                                required property string modelData
                                required property int index
                                objectName: "room" + modelData
                                small: editor.narrowBar
                                padding: editor.headerBudget < 530 ? 2 : editor.headerBudget < 750 ? 4 :
                                         small ? 8 : editor.headerBudget < 1270 ? 10 : 13
                                text: modelData
                                glyph: editor.roomIcons ? ["pencil", "image", "film", "split", "layers", "audio"][index] : ""
                                iconSize: 16
                                hint: Theme.roomHint(modelData)
                                quiet: true
                                active: editor.shell.room === modelData
                                Accessible.checkable: true
                                Accessible.checked: active
                                implicitHeight: topBar.height - 2
                                font.weight: Font.DemiBold
                                font.pixelSize: editor.narrowBar ? 12 : 13
                                background: Rectangle {
                                    id: tabLight
                                    readonly property color wash: roomTab.active ? Theme.gold : Theme.text
                                    gradient: Gradient {
                                        GradientStop { position: 0; color: Qt.alpha(tabLight.wash, 0) }
                                        GradientStop { position: 1; color: Qt.alpha(tabLight.wash, roomTab.down ? .20 : roomTab.active ? .13 : roomTab.hovered ? .08 : 0) }
                                    }
                                    border.color: roomTab.visualFocus ? Theme.focus : "transparent"
                                    border.width: roomTab.visualFocus ? 2 : 0
                                    Rectangle {
                                        anchors.bottom: parent.bottom
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        height: 2
                                        width: roomTab.active ? parent.width - 8 : 0
                                        radius: 1
                                        color: Theme.gold
                                        Behavior on width { NumberAnimation { duration: Theme.feedbackMs; easing.type: Easing.OutCubic } }
                                    }
                                }
                                onClicked: editor.shell.go(modelData)
                            }
                        }
                    }
                }
                Item {
                    Layout.fillWidth: true
                    Layout.maximumWidth: Math.max(0, (editor.width - 1060) / 2)
                }
                HeaderTool {
                    objectName: "commandSearch"
                    visible: editor.headerBudget >= 990
                    small: true
                    quiet: !text
                    text: editor.headerBudget >= 1290 ? Theme.keys("⌘K") : ""
                    glyph: "search"
                    iconSize: 16
                    hint: "Find a tool  ⌘K"
                    Accessible.name: "Find a tool"
                    onClicked: editor.shell.findTool()
                }
                HeaderTool {
                    objectName: "connectionsButton"
                    visible: !editor.shell.editRoom || editor.width >= 1320
                    glyph: "settings"
                    text: editor.headerBudget >= 1420 ? "Connections" : ""
                    quiet: true
                    small: true
                    active: Film.online
                    accentTone: Theme.teal
                    hint: "Connections and spending"
                    onClicked: editor.shell.production.connectAccounts()
                }
                HeaderTool {
                    visible: Film.working || (Film.jobs.length > 0 && editor.width > 1110)
                    id: jobButton
                    objectName: "openJobs"
                    glyph: "clock"
                    small: true
                    quiet: true
                    text: Film.working && Film.progress > 0 && !Film.batch.running ? Film.progress + "%" : ""
                    hint: "Generation history"
                    active: Film.working
                    onClicked: editor.shell.production.showJobs()
                }
                HeaderTool {
                    small: editor.narrowBar
                    objectName: "binButton"
                    visible: editor.compact && editor.shell.editRoom
                    glyph: "folder"
                    hint: "Show project bin"
                    quiet: true
                    onClicked: editor.toggleBin()
                }
                HeaderTool {
                    small: editor.narrowBar
                    objectName: "undoButton"
                    glyph: "undo"
                    hint: !editor.cutting ? "Open Edit, Graphics or Sound to undo changes to the cut." : !Studio.canUndo && !Studio.readOnly ? "Make an edit to enable Undo.  ⌘Z" : "Undo the last change.  ⌘Z"
                    quiet: true
                    enabled: editor.cutting && Studio.canUndo && !Studio.busy
                    onClicked: Studio.undo()
                }
                HeaderTool {
                    small: editor.narrowBar
                    objectName: "redoButton"
                    glyph: "redo"
                    hint: !editor.cutting ? "Open Edit, Graphics or Sound to restore changes to the cut." : !Studio.canRedo && !Studio.readOnly ? "Undo an edit to enable Redo.  ⇧⌘Z" : "Restore the last change you undid.  ⇧⌘Z"
                    quiet: true
                    enabled: editor.cutting && Studio.canRedo && !Studio.busy
                    onClicked: Studio.redo()
                }
                HeaderTool {
                    small: editor.narrowBar
                    objectName: "saveButton"
                    visible: editor.headerBudget >= 530
                    glyph: "save"
                    hint: Studio.readOnly ? "Save is unavailable in this read-only project." : "Save a recovery copy.  ⌘S"
                    quiet: true
                    enabled: !Studio.readOnly && !Studio.busy
                    onClicked: editor.shell.saveNow()
                }
                Line {
                    visible: !editor.narrowBar
                }
                HeaderTool {
                    objectName: "colorButton"
                    visible: editor.shell.editRoom && editor.headerBudget >= 530
                    small: true
                    text: editor.headerBudget >= 1250 || (editor.headerBudget >= 840 && !editor.roomIcons) ? "Color" : ""
                    glyph: "color"
                    hint: "Adjust a clip’s brightness and color, or open advanced controls and scopes."
                    active: editor.shell.isShown("color")
                    quiet: true
                    onClicked: editor.shell.openInspector("Color")
                }
                HeaderTool {
                    text: editor.headerBudget < 608 ? "" : "Window"
                    small: editor.narrowBar
                    objectName: "panelsButton"
                    glyph: !text || editor.headerBudget >= 810 ? "layout" : ""
                    quiet: true
                    hint: "Show, hide or detach panels"
                    onClicked: editor.shell.showPanels(this)
                }
                HeaderTool {
                    small: editor.narrowBar
                    objectName: "guideButton"
                    visible: editor.shell.editRoom && editor.headerBudget >= 530
                    glyph: "guide"
                    quiet: true
                    active: editor.shell.isShown("guide")
                    hint: active ? "Hide the editing guide." : "Switch to the short editing guide."
                    enabled: !Studio.readOnly && !Studio.unavailable
                    onClicked: editor.shell.togglePanel("guide")
                }
                HeaderTool {
                    small: editor.narrowBar
                    objectName: "helpButton"
                    glyph: "help"
                    quiet: true
                    hint: "Open interactive tours, editing help, settings and shortcuts."
                    onClicked: editor.shell.helpMenu.popup(this, width - 210, height + 4)
                    Rectangle {
                        objectName: "updateDot"
                        visible: editor.shell.releaseChecker.ready
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 4
                        width: 8
                        height: 8
                        radius: 4
                        color: Theme.teal
                    }
                }
            }
        }
        CreationGuide {
            id: guideBar
            Layout.fillWidth: true
            shell: editor.shell
            story: storyLoader.item as StoryRoom
        }
        // Retain a visited room for this project. Its detached panels can stay
        // open while the user works in another room, including a dirty script.
        component Room: Loader {
            required property string name
            readonly property bool requested: editor.roomInUse(name)
            Layout.fillWidth: true
            Layout.fillHeight: true
            active: false
            visible: editor.shell.room === name
            onRequestedChanged: if (requested) active = true
            Component.onCompleted: if (requested) active = true
        }
        Room {
            id: storyLoader
            name: "Story"
            sourceComponent: StoryRoom { shell: editor.shell }
        }
        Room {
            id: assetLoader
            name: "Assets"
            sourceComponent: AssetsRoom { shell: editor.shell }
        }
        Room {
            id: shotsLoader
            name: "Shots"
            sourceComponent: ShotsRoom { shell: editor.shell }
        }
        SplitView {
            id: vertical
            visible: editor.cutting
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10 + (editor.rail ? inspectorRail.width + 6 : 0)
            Layout.bottomMargin: 9
            orientation: editor.prefs.sideBySide && editor.shell.editRoom && !editor.compact &&
                         width >= (editor.mixerWanted ? 1350 : 1045) ? Qt.Horizontal : Qt.Vertical
            handle: Grip {
                vertical: true
            }
            onResizingChanged: {
                if (resizing)
                    editor.pressed(true, timeline.height);
                else if (timeline.visible)
                    editor.prefs.timelineHeight = timeline.height;
            }
            ColumnLayout {
                visible: editor.graphics || editor.shell.room === "Sound" || editor.viewing || editor.binWanted || editor.inspectorWanted || editor.mixerWanted || !timeline.visible || editor.shell.editGuideVisible
                SplitView.fillHeight: editor.graphics || editor.viewing || !timeline.visible || editor.shell.room === "Sound"
                SplitView.fillWidth: true
                SplitView.minimumWidth: 380
                SplitView.preferredHeight: !editor.viewing && editor.shell.editRoom ? 230 : 430
                SplitView.minimumHeight: !editor.viewing && editor.shell.editRoom ? 58 : 200
                spacing: 6
                GraphicsRoom {
                    shell: editor.shell
                    visible: editor.graphics
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }
                SoundRoom {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    visible: editor.shell.room === "Sound"
                    editMixerDock: mixerDock
                    shell: editor.shell
                }
                SplitView {
                    id: horizontal
                    visible: editor.shell.editRoom && (editor.viewing || editor.binWanted || editor.inspectorWanted || editor.mixerWanted)
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    handle: Grip {
                        vertical: false
                    }
                    onResizingChanged: {
                        if (resizing)
                            return editor.pressed(false, center.width);
                        if (bin.visible)
                            editor.prefs.binWidth = bin.width;
                        if (details.visible)
                            editor.prefs.inspectorWidth = details.width;
                        if (mixerDock.visible)
                            editor.prefs.panelSizes = Object.assign({}, editor.prefs.panelSizes, { "edit.mixer": mixerDock.width });
                    }
                    LivePanel {
                        id: bin
                        shell: editor.shell
                        panelId: "bin"
                        ownHeader: true
                        dockTarget: editor.drawers ? binDrawer.contentItem : bin
                        visible: editor.binWanted
                        SplitView.preferredWidth: editor.prefs.binWidth
                        SplitView.minimumWidth: 220
                        SplitView.maximumWidth: 560
                        Bin { anchors.fill: parent; shell: editor.shell }
                    }
                    LivePanel {
                        id: center
                        panelId: "viewer"
                        shell: editor.shell
                        visible: editor.viewing
                        SplitView.fillWidth: true
                        SplitView.minimumWidth: 340
                        Viewer { id: monitor; anchors.fill: parent; shell: editor.shell }
                    }
                    Item {
                        id: details
                        visible: editor.inspectorWanted
                        SplitView.preferredWidth: editor.prefs.inspectorWidth
                        SplitView.minimumWidth: 275
                        SplitView.maximumWidth: 640
                        Inspector {
                            parent: editor.drawers ? inspectorRail : details
                            anchors.fill: parent
                            shell: editor.shell
                        }
                    }
                    Item {
                        id: mixerDock
                        visible: editor.mixerWanted
                        SplitView.minimumWidth: 288
                        SplitView.preferredWidth: editor.prefs.panelSizes["edit.mixer"] || 330
                        SplitView.maximumWidth: 640
                    }
                }
                LivePanel {
                    shell: editor.shell
                    panelId: "guide"
                    ownHeader: true
                    windowEnabled: editor.shell.editGuideVisible
                    Layout.fillWidth: true
                    Layout.preferredHeight: 46
                    visible: !detached && editor.shell.editGuideVisible && !editor.focusMode && editor.shell.editRoom
                    Guide { anchors.fill: parent; shell: editor.shell }
                }
            }
            LivePanel {
                id: timeline
                panelId: "timeline"
                ownHeader: true
                shell: editor.shell
                visible: !editor.focusMode && !detached && !editor.shell.isHidden("timeline")
                Timeline {
                    id: timelineView
                    anchors.fill: parent
                    shell: editor.shell
                }
                SplitView.preferredWidth: editor.width * .55
                SplitView.minimumWidth: vertical.orientation === Qt.Horizontal ? 665 : 430
                SplitView.fillHeight: !editor.viewing && editor.shell.editRoom
                SplitView.preferredHeight: editor.prefs.timelineHeight || editor.defaultTimelineHeight()
                SplitView.minimumHeight: 150
                SplitView.maximumHeight: !editor.viewing || vertical.orientation === Qt.Horizontal ? vertical.height
                                                                                                   : Math.max(150, vertical.height - 206)
            }
        }
    }
    ColumnLayout {
        id: recovery
        readonly property var pieces: editor.shell.roomPanels[editor.shell.room] || []
        readonly property bool emptyRoom: pieces.length > 0 &&
            pieces.every(id => editor.shell.isHidden(id) || editor.shell.floatingPanels.includes(id)) &&
            (editor.shell.room !== "Sound" || editor.shell.isHidden("mixer") || editor.shell.floatingPanels.includes("mixer"))
        readonly property bool emptyEdit: editor.shell.editRoom && !editor.viewing &&
            !timeline.visible && !editor.binShown && !editor.inspectorShown && !mixerDock.visible
        anchors.horizontalCenter: parent.horizontalCenter
        y: editor.shell.room === "Sound" ? 80 : Math.max(58, (parent.height - height) / 2)
        visible: emptyRoom || emptyEdit
        spacing: 12
        LabelText {
            Layout.alignment: Qt.AlignHCenter
            text: "Choose panels from Window or restore this room."
            color: Theme.secondary
        }
        Tool {
            objectName: "showRoomPanels"
            hint: "Show hidden panels in this room again."
            Layout.alignment: Qt.AlignHCenter
            text: "Show " + editor.shell.room + " panels"
            glyph: "layout"
            onClicked: {
                const targets = recovery.emptyEdit ? ["viewer", "timeline"] : recovery.pieces.slice();
                if (editor.shell.room === "Sound")
                    targets.push("mixer");
                for (const id of targets) {
                    editor.shell.returnPanel(id);
                    editor.shell.hidePanel(id, false);
                }
            }
        }
    }
    Drawer {
        id: binDrawer
        width: binBar.size
        height: parent.height
        edge: Qt.LeftEdge
        interactive: opened && !binBar.held
        ResizeBar {
            id: binBar
            shell: editor.shell
            key: "edit.binDrawer"
            what: "the project bin"
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            standard: 290
            least: 220
            most: editor.width * .6
        }
    }
    Item {
        id: inspectorRail
        visible: editor.rail
        anchors.top: parent.top
        anchors.topMargin: topBar.height
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 9
        anchors.right: parent.right
        anchors.rightMargin: 10
        width: railBar.size
        ResizeBar {
            id: railBar
            shell: editor.shell
            key: "edit.rail"
            what: "the viewer and the Inspector"
            after: true
            x: -5
            height: parent.height
            standard: Math.max(275, Math.min(330, Math.round(editor.width * .34)))
            least: 275
            most: Math.min(640, editor.width - 480)
        }
    }
}
