pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtCore

ApplicationWindow {
    id: appWindow
    title: Studio.editing ? Studio.title + " — Aureon.video beta" : "Aureon.video beta"
    width: Math.max(minimumWidth, Math.min(1440, Screen.desktopAvailableWidth - 56))
    height: Math.max(minimumHeight, Math.min(900, Screen.desktopAvailableHeight - 70))
    minimumWidth: Math.max(780, Math.min(900, Screen.desktopAvailableWidth - 12))
    minimumHeight: Math.max(564, Math.min(610, Screen.desktopAvailableHeight - 36))
    visible: true
    color: Theme.surround
    topPadding: 0
    leftPadding: 0
    rightPadding: 0
    bottomPadding: 0
    palette.window: Theme.tools
    palette.windowText: Theme.text
    palette.base: Theme.raised
    palette.text: Theme.text
    palette.button: Theme.raised
    palette.buttonText: Theme.text
    palette.highlight: Theme.gold
    palette.highlightedText: Theme.ink
    palette.mid: Theme.line
    palette.light: Theme.hover
    palette.dark: Theme.surround
    palette.placeholderText: Theme.muted
    font.pixelSize: 13
    property bool macUnifiedTitlebar: false
    property real macTrafficLightWidth: 78
    readonly property real trafficLightInset: macUnifiedTitlebar && visibility !== Window.FullScreen ? macTrafficLightWidth : 0
    function toggleWindowZoom() {
        if (visibility === Window.FullScreen)
            return;
        if (visibility === Window.Maximized)
            showNormal();
        else
            showMaximized();
    }
    property alias production: production
    property alias authoring: authoring
    property string incomingRoom: ""
    property bool filmJourney: false
    // Choose one guide for this project without changing the saved editing preference.
    property bool editGuideSelected: true
    readonly property bool editGuideVisible: editGuideSelected && Studio.guideVisible && !tutorial.active
    function chooseEditGuide(restart = false) {
        tutorial.finish();
        filmJourney = false;
        editGuideSelected = true;
        if (restart)
            Studio.replayGuide();
        else if (!Studio.guideVisible)
            Studio.resumeGuide();
    }
    property string inspectorPage: "Clip"
    // Trimming, cutting and deleting close the space they leave when this is on.
    property bool ripple: true
    property bool bladeMode: false
    // Chosen transcript words take Delete and the arrow keys while the transcript has focus.
    property bool wordsChosen: false
    property string newShotText: ""
    property string nextRoom: ""
    function go(name) {
        nextRoom = "";
        if (name === room)
            return;
        if (desk && desk.storyDirty && !desk.saveStory()) {
            if (!Studio.error)
                nextRoom = name;
            return;
        }
        Studio.player.pause();
        toastTimer.stop();
        focusedViewer = false;
        room = name;
    }
    function finishRoomChange() {
        if (!Studio.busy && nextRoom && Studio.editing && !Studio.error)
            go(nextRoom);
    }
    property alias dialogs: dialogs
    property alias helpMenu: help
    property alias panels: panels
    property alias prefs: prefs
    property alias displays: displays
    property alias tutorial: tutorial
    property var releaseChecker: Updates
    readonly property bool appMenuReady: !dialogs.modalOpen && !production.opened && !authoring.opened
                                         && !(desk && desk.extraDialog) && !finder.visible && !tutorial.choosing
                                         && !updatesBox.visible && !Dictation.target && !Studio.busy
    function showTutorials() {
        Studio.player.pause();
        tutorial.choose();
    }
    function nativeAbout() {
        if (appMenuReady)
            dialogs.about();
    }
    function nativeConnections() {
        if (appMenuReady)
            production.connectAccounts();
    }
    function nativeUpdates() {
        if (!appMenuReady)
            return;
        updatesBox.open();
        releaseChecker.check();
    }
    Component.onCompleted: {
        const now = releaseChecker.currentVersion;
        if (prefs.openedVersion && prefs.openedVersion !== now)
            Qt.callLater(tell, "Aureon.video was updated to version " + now + ".");
        prefs.openedVersion = now;
        // Early builds left an empty room with no way back when a panel was closed. Show those once more.
        if (!prefs.panelTabs) {
            prefs.panelTabs = true;
            prefs.hiddenPanels = [];
        }
    }
    function restartToUpdate() {
        updatesBox.close();
        releaseChecker.restarting = true;
        appWindow.close();
        // Something still needs an answer. Quitting later installs the update without opening again.
        if (appWindow.visible)
            releaseChecker.restarting = false;
    }
    Binding {
        target: appWindow.releaseChecker
        property: "automatic"
        value: prefs.autoUpdate
    }
    Connections {
        target: appWindow.releaseChecker
        function onPrepared(version) {
            appWindow.tell("Version " + version + " is ready. It installs itself when you quit.");
        }
    }
    property var floatingPanels: []
    property string draggingPanel: ""
    property point dockPoint
    property bool linkFadeHandles: false
    property var draggingTransition: null
    property var transitionDragWindow: null
    property point transitionDragScenePos
    property point transitionDragGlobalPos
    signal transitionDropRequested(var spec, var win, point scenePos, point globalPos)
    function clearTransitionDrag() {
        draggingTransition = null;
        transitionDragWindow = null;
    }
    function finishTransitionDrag() {
        const spec = draggingTransition;
        const win = transitionDragWindow;
        const pt = transitionDragScenePos;
        const gpt = transitionDragGlobalPos;
        clearTransitionDrag();
        if (spec)
            transitionDropRequested(spec, win, pt, gpt);
    }
    property bool safeAreas: false
    property string room: "Edit"
    readonly property bool editRoom: room === "Edit"
    property Item panelFocus: null
    property string waitingPanel: ""
    // Title, owning room, minimum width and height, initial width and height.
    readonly property var panelSpecs: ({
        viewer: ["Viewer", "Edit", 480, 330, 980, 635],
        timeline: ["Timeline", "Edit", 700, 255, 1130, 410],
        bin: ["Project bin", "Edit", 258, 340, 320],
        inspector: ["Inspector", "Edit", 276],
        audio: ["Audio & keyframes", "Edit", 312, 360, 382, 690],
        color: ["Color Footage", "Edit", 304, 390, 400, 720],
        motion: ["Motion & keyframes", "Edit", 312, 360, 382, 690],
        words: ["Transcript", "Edit", 300, 380, 420, 640],
        scopes: ["Video scopes", "Edit", 280, 220, 480, 360],
        guide: ["Editing guide", "Edit", 750, 65, 935, 70],
        mixer: ["Mixer", "Sound", 322, 340, 438],
        sound: ["Add sound", "Sound", 305],
        cues: ["Sound takes", "Sound", 336],
        script: ["Story", "Story", 396, 390, 650],
        planner: ["Film plan", "Story", 340],
        assets: ["Assets", "Assets", 254, 320, 318],
        views: ["Reference views", "Assets", 660, 480, 900, 650],
        shots: ["Shot list", "Shots", 248, 350, 310],
        direction: ["Shot details", "Shots", 320, 360, 422],
        takes: ["Takes", "Shots", 382, 410, 530]
    })
    readonly property var pages: ({inspector: "Clip", audio: "Audio", color: "Color", motion: "Motion", words: "Words"})
    readonly property var roomPanels: ({Story: ["script","planner"], Assets: ["assets","views"],
                                       Shots: ["shots","direction","takes"], Sound: ["sound","cues"]})
    readonly property var windowPanelIds: {
        const ids = (roomPanels[room] || []).concat(["viewer", "timeline", "bin", "inspector", "audio",
                                                     "color", "motion", "words", "scopes", "mixer", "guide"]);
        return ids.concat(floatingPanels.filter(id => !!panelSpecs[id] && !ids.includes(id)));
    }
    function panelName(id) {
        return panelSpecs[id]?.[0] || "";
    }
    function isHidden(id) {
        return prefs.hiddenPanels.includes(id);
    }
    function hidePanel(id, hidden) {
        const remaining = prefs.hiddenPanels.filter(value => value !== id);
        prefs.hiddenPanels = hidden ? remaining.concat([id]) : remaining;
    }
    function isShown(id) {
        if (!desk)
            return false;
        if (id === "guide")
            return editGuideVisible && (floatingPanels.includes(id) || (editRoom && !focusedViewer));
        if (floatingPanels.includes(id))
            return true;
        if (id === "bin")
            return editRoom && desk.binShown;
        if (pages[id])
            return editRoom && desk.inspectorShown && inspectorPage === pages[id];
        if (id === "mixer" && editRoom)
            return desk.mixerShown;
        if (id === "scopes")
            return prefs.scopes && isShown("color");
        if (id === "timeline")
            return (editRoom || room === "Graphics" || room === "Sound") && !isHidden(id) && !focusedViewer;
        if (id === "viewer")
            return editRoom && (focusedViewer || !isHidden(id));
        return room === panelSpecs[id]?.[1] && !isHidden(id);
    }
    function floatPanel(id) {
        if (!Studio.editing || !panelSpecs[id] || floatingPanels.includes(id))
            return;
        focusedViewer = false;
        hidePanel(id, false);
        if (id === "guide")
            chooseEditGuide();
        if (desk)
            desk.beforeDetach(id);
        floatingPanels = floatingPanels.concat([id]);
        prefs.lastFloating = floatingPanels;
    }
    function returnPanel(id) {
        floatingPanels = floatingPanels.filter(value => value !== id);
        prefs.lastFloating = floatingPanels;
    }
    function dockPanel(id) {
        returnPanel(id);
        revealPanel(id);
    }
    function togglePanel(id) {
        if (!isShown(id))
            return revealPanel(id);
        const wasFloating = floatingPanels.includes(id);
        returnPanel(id);
        if (id === "mixer" && editRoom)
            prefs.showEditMixer = false;
        else if (id === "bin")
            desk.hideBin();
        else if (pages[id]) {
            if (!wasFloating || inspectorPage === pages[id])
                desk.hideInspector();
        } else if (id === "scopes")
            prefs.scopes = false;
        else if (id === "guide")
            Studio.skipGuide();
        else
            hidePanel(id, true);
    }
    function revealPanel(id) {
        if (!desk || !panelSpecs[id])
            return;
        focusedViewer = false;
        if (floatingPanels.includes(id)) {
            if (id === "guide")
                chooseEditGuide();
            showFloating(id);
            return;
        }
        if (id === "mixer" && editRoom) {
            if (width < 1040)
                desk.hideInspector();
            prefs.showEditMixer = true;
            return;
        }
        const target = id === "timeline" && (room === "Graphics" || room === "Sound") ? room : panelSpecs[id][1];
        if (room !== target) {
            waitingPanel = id;
            go(target);
            return;
        }
        hidePanel(id, false);
        if (id === "bin")
            desk.showBin();
        if (pages[id])
            openInspector(pages[id]);
        if (id === "scopes") {
            prefs.scopes = true;
            openInspector("Color");
        }
        if (id === "guide")
            chooseEditGuide();
    }
    signal showFloating(string id)
    onRoomChanged: {
        focusedViewer = false;
        bladeMode = false;
        if (waitingPanel && panelSpecs[waitingPanel]?.[1] === room) {
            const id = waitingPanel;
            waitingPanel = "";
            Qt.callLater(() => {
                if (panelSpecs[id]?.[1] === room)
                    revealPanel(id);
            });
        }
    }
    function bringBack() {
        const panels = floatingPanels.slice();
        floatingPanels = [];
        prefs.lastFloating = [];
        focusedViewer = false;
        if (panels.includes("bin"))
            prefs.showBin = true;
        if (panels.includes("scopes"))
            prefs.scopes = true;
        const page = panels.find(id => !!pages[id] || id === "scopes");
        if (page) {
            inspectorPage = pages[page] || "Color";
            prefs.showInspector = true;
        }
    }
    property var sessionLayouts: ({})
    function snapshot() {
        return {
            bin: prefs.showBin,
            inspector: prefs.showInspector,
            binWidth: prefs.binWidth,
            inspectorWidth: prefs.inspectorWidth,
            height: prefs.timelineHeight,
            sizes: Object.assign({}, prefs.panelSizes),
            binRight: prefs.binRight,
            inspectorLeft: prefs.inspectorLeft,
            sideBySide: prefs.sideBySide,
            swap: prefs.swapMain,
            tabbed: prefs.tabbed,
            preset: prefs.preset,
            floating: floatingPanels.slice(),
            hidden: prefs.hiddenPanels.slice(),
            scopes: prefs.scopes,
            editMixer: prefs.showEditMixer,
            inspectorPage: inspectorPage
        };
    }
    function setPreset(value, reset = false) {
        if (!reset && value !== prefs.preset) {
            sessionLayouts[prefs.preset] = snapshot();
            if (sessionLayouts[value]) {
                useLayout(sessionLayouts[value], true);
                return;
            }
        }
        bringBack();
        prefs.hiddenPanels = [];
        prefs.scopes = value === "Pro";
        prefs.showEditMixer = false;
        prefs.preset = value;
        prefs.showBin = true;
        prefs.showInspector = value !== "Guided";
        prefs.timelineHeight = 0;
        prefs.binRight = false;
        prefs.inspectorLeft = false;
        prefs.sideBySide = false;
        prefs.swapMain = false;
        prefs.tabbed = false;
        if (desk)
            desk.applyArrangement();
        inspectorPage = value === "Pro" ? "Color" : "Clip";
        if (value === "Guided")
            chooseEditGuide();
        else
            Studio.skipGuide();
    }
    function saveLayout() {
        prefs.custom = snapshot();
        tell("Layout saved on this device");
    }
    function loadLayout() {
        useLayout(prefs.custom, false);
    }
    function useLayout(c, currentSession) {
        if (!c.preset)
            return;
        prefs.preset = c.preset;
        prefs.showBin = c.bin;
        prefs.showInspector = c.inspector;
        prefs.binWidth = c.binWidth;
        prefs.inspectorWidth = c.inspectorWidth;
        prefs.timelineHeight = c.height;
        prefs.panelSizes = c.sizes || {};
        prefs.binRight = c.binRight;
        prefs.inspectorLeft = c.inspectorLeft;
        prefs.sideBySide = c.sideBySide;
        prefs.swapMain = c.swap;
        prefs.tabbed = c.tabbed;
        prefs.hiddenPanels = c.hidden || [];
        prefs.scopes = !!c.scopes;
        prefs.showEditMixer = !!c.editMixer;
        inspectorPage = c.inspectorPage || "Clip";
        floatingPanels = (c.floating || []).filter(id => currentSession || displays.matches(prefs.placements[id] || {}));
        prefs.lastFloating = floatingPanels;
        if (desk)
            desk.applyArrangement();
        if (prefs.preset === "Guided")
            chooseEditGuide();
        else
            Studio.skipGuide();
    }
    function finishDock() {
        const panel = draggingPanel;
        if (!panel)
            return;
        const dest = dropOverlay.target;
        draggingPanel = "";
        if (dest === "Window" || panel === "mixer" || panel === "scopes")
            return floatPanel(panel);
        dockPanel(panel);
        const pair = panel === "timeline" || panel === "viewer";
        if (pair) {
            prefs.sideBySide = dest === "Left" || dest === "Right";
            prefs.swapMain = (panel === "timeline") === (dest === "Left" || dest === "Top");
        } else {
            prefs.tabbed = dest === "Tab";
            if (panel === "bin")
                prefs.binRight = dest === "Right";
            if (panel === "inspector")
                prefs.inspectorLeft = dest === "Left";
            if (prefs.tabbed) {
                prefs.showBin = panel === "bin";
                prefs.showInspector = !prefs.showBin;
            }
        }
        if (desk)
            desk.applyArrangement();
    }
    DisplayLayout {
        id: displays
        objectName: "displays"
        onDisplayLost: {
            appWindow.bringBack();
            displays.revalidate(appWindow);
            appWindow.tell("Display disconnected. Panels are back in the main window.");
        }
        onDisplaysChanged: displays.revalidate(appWindow)
    }
    property bool focusedViewer: false
    readonly property bool compact: width <= 1280 || height <= 740
    readonly property var focusedControl: panelFocus || activeFocusItem
    onActiveChanged: if (active) panelFocus = null
    readonly property bool typing: focusedControl instanceof TextInput || focusedControl instanceof TextEdit
    readonly property bool roomKeys: Studio.editing && appMenuReady && !menuOpen
    readonly property bool menuOpen: help.opened || panels.opened || !!Theme.openMenu
    readonly property bool clearKeys: appMenuReady && !typing && !menuOpen
    readonly property bool editKeys: Studio.editing && clearKeys && (room === "Edit" || room === "Graphics" || room === "Sound")
    readonly property bool letterKeys: Studio.ready && editKeys && !(focusedControl instanceof ComboBox)
    // The editing keys act on the selected graphic instead of a clip.
    readonly property bool graphicChosen: !!Graphics.selectedId && !Studio.readOnly
    function nudge(frames) {
        const item = Graphics.items.find(g => g.id === Graphics.selectedId);
        if (item && graphicChosen)
            Graphics.place(item.id, item.start + frames, item.end + frames, item.track);
        else
            Studio.nudgeSelected(frames);
    }
    readonly property bool playKeys: Studio.ready && editKeys && !(focusedControl instanceof Slider) && !(
                                         focusedControl instanceof ComboBox)

    readonly property bool pressingButton: !!(focusedControl as AbstractButton)?.visualFocus
    readonly property Editor desk: Studio.editing ? content.item as Editor : null
    property string toastMessage: ""
    function tell(text) {
        toastMessage = text;
        appWindow.contentItem.Accessible.announce(text);
        toastTimer.restart();
    }
    function saveNow() {
        // In Story, Save means the words on the page. Everywhere else it keeps a recovery copy.
        if (desk && desk.storyDirty)
            desk.saveStory();
        else
            Studio.save();
    }
    function backToProjects() {
        nextRoom = "";
        if (desk && desk.storyDirty && !desk.saveStory()) {
            if (!Studio.error)
                closeSoon.start();
            return;
        }
        if (Studio.busy) {
            closeSoon.start();
            return;
        }
        focusedViewer = false;
        production.closeProject(false);
    }
    Timer {
        id: closeSoon
        interval: 90
        onTriggered: if (!Studio.error)
        appWindow.backToProjects()
    }
    function openInspector(page) {
        const id = Object.keys(pages).find(key => pages[key] === page);
        if (floatingPanels.includes(id)) {
            showFloating(id);
            return;
        }
        inspectorPage = page;
        focusedViewer = false;
        if (desk)
            desk.showInspector();
    }
    function findTool() {
        finder.open();
    }
    function showPanels(button) {
        panels.popup(button, button.width - panels.width, button.height + 6);
    }
    function revealBin() {
        focusedViewer = false;
        if (desk)
            desk.toggleBin();
    }
    function toggleInspector() {
        focusedViewer = false;
        if (desk)
            desk.toggleInspector();
    }
    function resetLayout() {
        delete sessionLayouts[prefs.preset];
        prefs.trackHeights = {};
        prefs.panelSizes = {};
        setPreset(prefs.preset, true);
        if (desk)
            desk.resetLayout();
    }
    Settings {
        id: prefs
        category: "workspace/v2"
        location: Studio.layoutFile
        property bool restore: false
        property bool confirmDelete: true
        property bool autoUpdate: true
        property string appearance: "Aureon"
        property bool strongContrast: false
        property bool stillInterface: false
        property bool showProjectPosters: true
        property string openedVersion: ""
        property var lastFloating: []
        property var placements: ({})
        property string preset: "Guided"
        property var custom: ({})
        property bool binRight: false
        property bool inspectorLeft: false
        property bool sideBySide: false
        property bool swapMain: false
        property bool tabbed: false
        property var hiddenPanels: []
        property bool panelTabs: false
        property bool scopes: false
        property bool showEditMixer: false
        property bool showBin: true
        property bool showInspector: false
        property real binWidth: 252
        property real inspectorWidth: 308
        property real timelineHeight: 0
        property var trackHeights: ({})
        property var panelSizes: ({})
    }
    onClosing: close => {
        if (desk && desk.storyDirty && !desk.saveStory()) {
            close.accepted = false;
            if (!Studio.error)
            appWindow.tell("Saving your story. Close again when the save finishes.");
            return;
        }
        if (Studio.exporting || Studio.busy) {
            close.accepted = false;
            tell("Wait for the current task or cancel it before closing.");
        } else if (!production.allowExit && (Film.working || Film.pendingRemote)) {
            close.accepted = false;
            production.closeProject(true);
        }
    }
    property bool wasEditing: false
    Connections {
        target: Studio
        function onNotice(text) {
            appWindow.tell(text);
        }
        function onErrorChanged() {
            if (Studio.error)
                appWindow.nextRoom = "";
        }
        function onJobsChanged() {
            if (!Studio.busy && appWindow.nextRoom)
                Qt.callLater(appWindow.finishRoomChange);
        }
        function onGuideChanged() {
            if (Studio.editing && !Studio.guideVisible && appWindow.floatingPanels.includes("guide"))
                appWindow.returnPanel("guide");
        }
        function onProjectCreated() {
            if (Film.setupNeeded)
                appWindow.production.connectAccounts(0, true);
        }
        function onChanged() {
            if (Studio.editing && !appWindow.wasEditing) {
                appWindow.room = appWindow.incomingRoom || (Studio.occupied || Studio.readOnly ? "Edit"
                                 : Film.shots.length ? "Shots" : Film.assets.length ? "Assets" : "Story");
                appWindow.filmJourney = appWindow.room !== "Edit";
                appWindow.editGuideSelected = !appWindow.filmJourney;
                appWindow.incomingRoom = "";
                if (prefs.restore)
                    appWindow.floatingPanels = (prefs.lastFloating || []).filter(value => displays.matches(prefs.placements[value]
                                                                                                           || {}));
            } else if (!Studio.editing) {
                appWindow.waitingPanel = "";
                appWindow.room = "Edit";
                appWindow.inspectorPage = "Clip";
                appWindow.floatingPanels = [];
                appWindow.sessionLayouts = ({});
                toastTimer.stop();
            }
            appWindow.wasEditing = Studio.editing;
            if (!Studio.editing) {
                appWindow.focusedViewer = false;
                appWindow.bladeMode = false;
            }
        }
    }

    Loader {
        id: content
        anchors.fill: parent
        focus: true
        sourceComponent: Studio.editing ? editor : projects
    }
    Component {
        id: projects
        Home {
            shell: appWindow
        }
    }
    Component {
        id: editor
        Editor {
            shell: appWindow
        }
    }

    Tutorial {
        id: tutorial
        anchors.fill: parent
        shell: appWindow
        z: 120
    }
    Sheet {
        id: updatesBox
        objectName: "updateDialog"
        title: "Software updates"
        Column {
            width: parent.width
            spacing: 14
            LabelText {
                text: "Installed version  ·  " + appWindow.releaseChecker.currentVersion
                color: Theme.secondary
            }
            LabelText {
                objectName: "updateMessage"
                width: parent.width
                wrapMode: Text.WordWrap
                color: appWindow.releaseChecker.available ? Theme.teal : Theme.text
                text: appWindow.releaseChecker.running ? "Checking for a new release…" : appWindow.releaseChecker.message
                Accessible.role: Accessible.AlertMessage
            }
            LabelText {
                width: parent.width
                wrapMode: Text.WordWrap
                color: Theme.secondary
                text: appWindow.releaseChecker.ready ? "Your projects stay as they are. The app opens again with the project you are in."
                                                     : "New versions are checked for Apple’s approval and this app’s signature, then install themselves when you quit."
            }
            Tick {
                objectName: "automaticUpdates"
                text: "Get new versions automatically"
                checked: prefs.autoUpdate
                onToggled: prefs.autoUpdate = checked
                Hint { text: "Look for a new version while you work and download it in the background. Nothing changes until you quit." }
            }
            Row {
                spacing: 10
                anchors.right: parent.right
                Tool {
                    objectName: "dismissUpdate"
                    text: "Done"
                    onClicked: updatesBox.close()
                }
                Tool {
                    objectName: "openRelease"
                    visible: !appWindow.releaseChecker.ready
                    text: appWindow.releaseChecker.available ? "Get " + appWindow.releaseChecker.latestVersion : "View releases"
                    hint: "Open the release page in your browser."
                    glyph: "pop"
                    enabled: !appWindow.releaseChecker.running
                    onClicked: appWindow.releaseChecker.openRelease()
                }
                Tool {
                    objectName: "restartToUpdate"
                    visible: appWindow.releaseChecker.ready
                    text: "Restart now"
                    hint: "Close Aureon.video, put version " + appWindow.releaseChecker.readyVersion + " in place and open it again."
                    primary: true
                    enabled: !Studio.busy && !Studio.exporting
                    onClicked: appWindow.restartToUpdate()
                }
            }
        }
    }
    ToolFinder {
        id: finder
        shell: appWindow
    }
    menuBar: MenuBar {
        visible: Qt.platform.os === "osx" && Qt.platform.pluginName === "cocoa"
        WindowMenu {
            objectName: "systemWindowMenu"
            shell: appWindow
            systemMenu: true
            enabled: Studio.editing
        }
        Menu {
            title: "Help"
            MenuItem {
                text: "Interactive tours…"
                Hint { text: "Learn editing or AI filmmaking by following highlighted controls." }
                enabled: appWindow.appMenuReady
                onTriggered: appWindow.showTutorials()
            }
            MenuItem {
                text: "Find a tool…"
                Hint { text: "Search for a control and open its panel." }
                enabled: appWindow.appMenuReady
                onTriggered: appWindow.findTool()
            }
            MenuItem {
                text: "Keyboard shortcuts"
                Hint { text: "See available playback and editing keys." }
                enabled: appWindow.appMenuReady
                onTriggered: dialogs.shortcuts()
            }
            MenuItem {
                text: "Appearance…"
                enabled: appWindow.appMenuReady
                onTriggered: dialogs.appearance()
            }
        }
    }
    WindowMenu {
        id: panels
        shell: appWindow
    }
    Menu {
        id: help
        title: "Help"
        MenuItem {
            objectName: "tourChoice"
            text: Theme.keys("Interactive tours…   ⇧⌘G")
            Hint { text: "Learn editing or AI filmmaking by following highlighted controls." }
            onTriggered: appWindow.showTutorials()
        }
        MenuItem {
            text: Theme.keys("Find a tool…   ⌘K")
            Hint { text: "Search for a command or open the panel that contains it." }
            onTriggered: finder.open()
        }
        width: 232
        MenuItem {
            objectName: "helpAppearance"
            text: "Appearance…"
            onTriggered: dialogs.appearance()
        }
        MenuItem {
            objectName: "replayChoice"
            text: Studio.editing ? "Replay editing guide" : "Try a sample"
            Hint { text: Studio.editing ? "Restart the short editing strip without changing your cut." : "Practice trimming an included clip." }
            enabled: !Studio.readOnly
            onTriggered: {
                if (Studio.editing) {
                    appWindow.focusedViewer = false;
                    appWindow.chooseEditGuide(true);
                    appWindow.go("Edit");
                } else {
                    tutorial.finish();
                    Studio.trySample();
                }
            }
        }
        MenuItem {
            objectName: "storageItem"
            text: "Preview storage"
            Hint { text: "See disk use and clear unused previews." }
            onTriggered: dialogs.storage()
        }
        MenuItem {
            text: Theme.keys("Connections   ⌘,")
            Hint { text: "Manage subscriptions, API keys and project spending." }
            onTriggered: production.connectAccounts()
        }
        MenuItem {
            text: "Generation history"
            Hint { text: "Check queued work, results and costs." }
            enabled: Studio.editing
            onTriggered: production.showJobs()
        }
        MenuItem {
            text: "Keyboard shortcuts"
            Hint { text: "See available playback and editing keys." }
            onTriggered: dialogs.shortcuts()
        }
        MenuItem {
            objectName: "checkForUpdates"
            text: appWindow.releaseChecker.ready ? "Restart to update to " + appWindow.releaseChecker.readyVersion + "…" : "Check for Updates…"
            Hint { text: "See the newest version. It downloads by itself and installs when you quit." }
            onTriggered: appWindow.nativeUpdates()
        }
        MenuItem {
            objectName: "aboutAureon"
            text: "About Aureon.video"
            Hint { text: "See the installed version and license information." }
            onTriggered: appWindow.nativeAbout()
        }
    }

    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+Shift+G"
        enabled: appWindow.clearKeys
        onActivated: appWindow.showTutorials()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+,"
        enabled: appWindow.clearKeys && Qt.platform.pluginName !== "cocoa"
        onActivated: appWindow.nativeConnections()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+K"
        enabled: appWindow.clearKeys
        onActivated: finder.open()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+J"
        enabled: appWindow.clearKeys && Studio.ready && !Studio.readOnly && !Studio.busy
        onActivated: authoring.edit()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: [StandardKey.New]
        enabled: !Studio.editing && appWindow.clearKeys
        onActivated: dialogs.newProject()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: [StandardKey.Open]
        enabled: !Studio.editing && appWindow.clearKeys
        onActivated: dialogs.openProject()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: [StandardKey.Save]
        enabled: appWindow.roomKeys && !Studio.readOnly
        onActivated: appWindow.saveNow()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: [StandardKey.Undo]
        enabled: appWindow.editKeys && Studio.canUndo
        onActivated: Studio.undo()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: [StandardKey.Redo]
        enabled: appWindow.editKeys && Studio.canRedo
        onActivated: Studio.redo()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+I"
        enabled: appWindow.clearKeys && !Studio.readOnly
        onActivated: dialogs.pick(false)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+E"
        enabled: appWindow.playKeys && !Studio.exporting
        onActivated: dialogs.exportDialog()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+Shift+W"
        enabled: appWindow.roomKeys
        onActivated: appWindow.backToProjects()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+/"
        enabled: appWindow.clearKeys
        onActivated: dialogs.shortcuts()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Space"
        enabled: Studio.ready && appWindow.editKeys && !(appWindow.focusedControl instanceof ComboBox) && !appWindow.pressingButton
        onActivated: Studio.player.toggle()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Right"
        enabled: appWindow.playKeys && !appWindow.wordsChosen
        onActivated: Studio.player.step(1)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Left"
        enabled: appWindow.playKeys && !appWindow.wordsChosen
        onActivated: Studio.player.step(-1)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Shift+Right"
        enabled: appWindow.playKeys && !appWindow.wordsChosen
        onActivated: Studio.player.step(Math.round(Studio.fps))
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Shift+Left"
        enabled: appWindow.playKeys && !appWindow.wordsChosen
        onActivated: Studio.player.step(-Math.round(Studio.fps))
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Home"
        enabled: appWindow.playKeys
        onActivated: Studio.player.seek(0)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "End"
        enabled: appWindow.playKeys
        onActivated: Studio.player.seek(Studio.duration - 1)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "T"
        enabled: appWindow.playKeys && Studio.canTrim
        onActivated: dialogs.trim()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "P"
        enabled: appWindow.playKeys && Studio.canTrim && !!Studio.selectedPart.picture && !Studio.busy
        onActivated: dialogs.fixShot(Studio.selectedId)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: ["S", "Ctrl+B"]
        enabled: appWindow.playKeys && (Studio.canSplit || appWindow.graphicChosen)
        onActivated: appWindow.graphicChosen ? Graphics.split(Graphics.selectedId, Studio.player.position)
                                             : Studio.splitAt(Studio.player.position)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: ["A", "V"]
        enabled: appWindow.letterKeys
        onActivated: if (appWindow.bladeMode) {
            appWindow.bladeMode = false;
            appWindow.tell("Select tool");
        }
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: ["B", "C"]
        enabled: appWindow.letterKeys && !Studio.readOnly
        onActivated: {
            appWindow.bladeMode = true;
            appWindow.tell("Blade tool — click a clip to cut");
        }
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "J"
        enabled: appWindow.letterKeys
        onActivated: Studio.player.shuttle(-1)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "K"
        enabled: appWindow.letterKeys
        onActivated: Studio.player.shuttle(0)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "L"
        enabled: appWindow.letterKeys
        onActivated: Studio.player.shuttle(1)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "M"
        enabled: appWindow.letterKeys && !Studio.readOnly
        onActivated: Studio.markAt(Studio.player.position)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Shift+T"
        enabled: appWindow.playKeys && Studio.canTrim
        onActivated: dialogs.precision()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Shift+B"
        enabled: appWindow.playKeys && Studio.ready && !Studio.readOnly
        onActivated: dialogs.rhythm()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+Alt+M"
        enabled: appWindow.playKeys && Studio.ready
        onActivated: dialogs.editMarker()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Shift+M"
        enabled: appWindow.letterKeys
        onActivated: Studio.seekMarker(1)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Alt+M"
        enabled: appWindow.letterKeys
        onActivated: Studio.seekMarker(-1)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "U"
        enabled: appWindow.letterKeys && Studio.hasAudio
        onActivated: Studio.player.muted = !Studio.player.muted
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "I"
        enabled: appWindow.letterKeys
        onActivated: dialogs.workbench.mark(true)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "O"
        enabled: appWindow.letterKeys
        onActivated: dialogs.workbench.mark(false)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Alt+X"
        enabled: appWindow.letterKeys
        onActivated: dialogs.workbench.clearMarks()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "N"
        enabled: appWindow.letterKeys
        onActivated: if (appWindow.desk) appWindow.desk.toggleSnap()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "R"
        enabled: appWindow.letterKeys
        onActivated: {
            appWindow.ripple = !appWindow.ripple;
            appWindow.tell(appWindow.ripple ? "Ripple edit on" : "Ripple edit off");
        }
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: ","
        enabled: appWindow.letterKeys && (Studio.canRemoveSelected || appWindow.graphicChosen)
        onActivated: appWindow.nudge(-1)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "."
        enabled: appWindow.letterKeys && (Studio.canRemoveSelected || appWindow.graphicChosen)
        onActivated: appWindow.nudge(1)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: ["Shift+,", "<"]
        enabled: appWindow.letterKeys && (Studio.canRemoveSelected || appWindow.graphicChosen)
        onActivated: appWindow.nudge(-10)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: ["Shift+.", ">"]
        enabled: appWindow.letterKeys && (Studio.canRemoveSelected || appWindow.graphicChosen)
        onActivated: appWindow.nudge(10)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Alt+Up"
        enabled: appWindow.editKeys && Studio.canRemoveSelected
        onActivated: Studio.moveSelectedTrack(1)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Alt+Down"
        enabled: appWindow.editKeys && Studio.canRemoveSelected
        onActivated: Studio.moveSelectedTrack(-1)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+T"
        enabled: appWindow.editKeys && Studio.canRemoveSelected
        onActivated: Studio.applyTransitionToSelected("av-dissolve", Math.round(Studio.fps * 0.5))
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+Shift+T"
        enabled: appWindow.editKeys && Studio.canRemoveSelected
        onActivated: Studio.applyTransitionToSelected("audio-crossfade", Math.round(Studio.fps * 0.5))
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "G"
        enabled: appWindow.letterKeys && Studio.selected
        onActivated: appWindow.openInspector("Audio")
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: ["=", "+", "Ctrl+=", "Ctrl++"]
        enabled: appWindow.letterKeys
        onActivated: if (appWindow.desk) appWindow.desk.zoomIn()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: ["-", "Ctrl+-"]
        enabled: appWindow.letterKeys
        onActivated: if (appWindow.desk) appWindow.desk.zoomOut()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: ["Alt+=", "Alt++"]
        enabled: appWindow.letterKeys
        onActivated: if (appWindow.desk) appWindow.desk.stretchTracks(1.35)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Alt+-"
        enabled: appWindow.letterKeys
        onActivated: if (appWindow.desk) appWindow.desk.stretchTracks(1 / 1.35)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Alt+0"
        enabled: appWindow.letterKeys
        onActivated: if (appWindow.desk) appWindow.desk.stretchTracks(0)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+1"
        enabled: appWindow.roomKeys && !appWindow.typing
        onActivated: appWindow.go("Story")
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+2"
        enabled: appWindow.roomKeys && !appWindow.typing
        onActivated: appWindow.go("Assets")
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+3"
        enabled: appWindow.roomKeys && !appWindow.typing
        onActivated: appWindow.go("Shots")
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+4"
        enabled: appWindow.roomKeys && !appWindow.typing
        onActivated: appWindow.go("Edit")
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+5"
        enabled: appWindow.roomKeys && !appWindow.typing
        onActivated: appWindow.go("Graphics")
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+6"
        enabled: appWindow.roomKeys && !appWindow.typing
        onActivated: appWindow.go("Sound")
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "F"
        enabled: appWindow.editKeys && !appWindow.floatingPanels.includes("viewer")
        onActivated: appWindow.focusedViewer = !appWindow.focusedViewer
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Escape"
        enabled: appWindow.editKeys
        onActivated: {
            if (tutorial.active)
                tutorial.finish();
            else if (appWindow.draggingTransition)
                appWindow.clearTransitionDrag();
            else if (appWindow.draggingPanel)
            appWindow.draggingPanel = "";
            else if (appWindow.focusedViewer)
            appWindow.focusedViewer = false;
            else if (appWindow.bladeMode)
            appWindow.bladeMode = false;
            else if (appWindow.desk)
            appWindow.desk.cancelCurrent();
        }
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: ["Ctrl+0", "Shift+Z", "\\"]
        enabled: appWindow.editKeys && !(appWindow.focusedControl instanceof ComboBox)
        onActivated: if (appWindow.desk) appWindow.desk.fit()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+Shift+M"
        enabled: appWindow.editKeys
        onActivated: appWindow.floatPanel("mixer")
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+Shift+0"
        enabled: appWindow.editKeys
        onActivated: appWindow.bringBack()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: ["Backspace", "Delete", "Ctrl+Backspace", "Ctrl+Delete"]
        enabled: Studio.ready && appWindow.editKeys && !appWindow.wordsChosen
        onActivated: appWindow.graphicChosen ? Graphics.remove(Graphics.selectedId) : dialogs.requestDelete(appWindow.ripple)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: ["Shift+Backspace", "Shift+Delete"]
        enabled: Studio.ready && appWindow.editKeys && !appWindow.wordsChosen
        onActivated: appWindow.graphicChosen ? Graphics.remove(Graphics.selectedId) : dialogs.requestDelete(true)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: [StandardKey.SelectAll]
        enabled: Studio.ready && appWindow.editKeys && !appWindow.wordsChosen
        onActivated: Studio.selectAllClips()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+Shift+A"
        enabled: Studio.ready && appWindow.editKeys && !appWindow.wordsChosen
        onActivated: Studio.select(false)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Q"
        enabled: appWindow.playKeys && Studio.canTrim
        onActivated: Studio.trimToPlayhead(true, appWindow.ripple)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "W"
        enabled: appWindow.playKeys && Studio.canTrim
        onActivated: Studio.trimToPlayhead(false, appWindow.ripple)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Up"
        enabled: appWindow.playKeys
        onActivated: Studio.seekCut(-1)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Down"
        enabled: appWindow.playKeys
        onActivated: Studio.seekCut(1)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: [StandardKey.Copy]
        enabled: appWindow.playKeys && Studio.selected
        onActivated: Studio.copySelected()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: [StandardKey.Cut]
        enabled: appWindow.playKeys && Studio.canTrim
        onActivated: Studio.cutSelected(appWindow.ripple)
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: [StandardKey.Paste]
        enabled: appWindow.editKeys && Studio.canPaste && !Studio.readOnly
        onActivated: Studio.paste()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequence: "Ctrl+D"
        enabled: appWindow.playKeys && (Studio.canTrim || appWindow.graphicChosen)
        onActivated: appWindow.graphicChosen ? Graphics.duplicate(Graphics.selectedId) : Studio.duplicateSelected()
    }
    Shortcut {
        context: Qt.ApplicationShortcut
        sequences: ["Ctrl+L", "Ctrl+Alt+L"]
        enabled: appWindow.editKeys && !Studio.busy && Studio.canRemoveSelected
        onActivated: Studio.linkSelected()
    }

    DropArea {
        id: drop
        anchors.fill: parent
        enabled: appWindow.clearKeys && !Studio.readOnly
        onEntered: drag => drag.accepted = drag.hasUrls && (drag.urls.length === 1 || Studio.editing)
        onDropped: event => {
            if (event.hasUrls && event.urls.length) {
                Studio.dropAll(event.urls);
                event.acceptProposedAction();
            }
        }
        Rectangle {
            visible: drop.containsDrag
            anchors.fill: parent
            anchors.margins: 12
            radius: 14
            color: Qt.alpha(Theme.tools, .88)
            border.width: 2
            border.color: Theme.gold
            LabelText {
                anchors.centerIn: parent
                font.pixelSize: 22
                text: Studio.occupied ? "Drop to add to the timeline" : "Drop to open"
            }
        }
    }
    Rectangle {
        id: dropOverlay
        anchors.fill: parent
        z: 110
        visible: !!appWindow.draggingPanel
        color: Qt.alpha(Theme.surround, .72)
        property string target: "Window"
        readonly property bool pair: ["viewer", "timeline"].includes(appWindow.draggingPanel)
        Column {
            anchors.centerIn: parent
            spacing: 20
            LabelText {
                text: "Move " + appWindow.draggingPanel
                font.pixelSize: 22
                anchors.horizontalCenter: parent.horizontalCenter
            }
            Row {
                spacing: 12
                Repeater {
                    model: dropOverlay.pair ? ["Left", "Top", "Bottom", "Right", "Window"] : ["Left", "Tab", "Right", "Window"]
                    Rectangle {
                        id: destination
                        required property string modelData
                        width: 129
                        height: 82
                        radius: 10
                        readonly property var point: mapFromItem(dropOverlay, appWindow.dockPoint.x, appWindow.dockPoint.y)
                        readonly property bool over: contains(point)
                        onOverChanged: if (over)
                        dropOverlay.target = modelData
                        color: dropOverlay.target === modelData ? Theme.selected : Theme.tools
                        border.color: dropOverlay.target === modelData ? Theme.gold : Theme.line
                        LabelText {
                            anchors.centerIn: parent
                            text: destination.modelData
                        }
                    }
                }
            }
            LabelText {
                text: "Drop on a destination. Press Esc to cancel."
                color: Theme.secondary
                anchors.horizontalCenter: parent.horizontalCenter
            }
        }
        onVisibleChanged: if (!visible)
        target = "Window"
    }
    Rectangle {
        id: transitionGhost
        z: 115
        visible: !!appWindow.draggingTransition && appWindow.transitionDragWindow === appWindow
        x: Math.max(8, Math.min(appWindow.width - width - 8, appWindow.transitionDragScenePos.x + 14))
        y: Math.max(8, Math.min(appWindow.height - height - 8, appWindow.transitionDragScenePos.y - 16))
        width: ghostLabel.implicitWidth + 24
        height: 30
        radius: 7
        color: Qt.alpha(Theme.raised, .94)
        border.width: 1.5
        border.color: appWindow.draggingTransition?.group === "audio" ? Theme.teal : Theme.gold
        LabelText {
            id: ghostLabel
            anchors.centerIn: parent
            font.pixelSize: 12
            font.weight: Font.DemiBold
            text: appWindow.draggingTransition ? appWindow.draggingTransition.label + "  ·  " + appWindow.draggingTransition.sub : ""
        }
    }
    AuthorDialogs {
        id: authoring
        shell: appWindow
    }
    ProductionDialogs {
        id: production
        shell: appWindow
    }
    Dialogs {
        id: dialogs
        shell: appWindow
    }
    Rectangle {
        id: toast
        objectName: "toast"
        z: 100
        visible: opacity > 0.01
        opacity: toastTimer.running ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.feedbackMs; easing.type: Easing.OutCubic } }
        anchors.horizontalCenter: parent.horizontalCenter
        // Under the top bar, away from the buttons at the bottom of every panel.
        anchors.top: parent.top
        anchors.topMargin: 58
        width: Math.min(parent.width - 40, toastLabel.implicitWidth + 38)
        height: 40
        color: Theme.raised
        border.color: Theme.selectedEdge
        border.width: 1
        radius: 10
        LabelText {
            id: toastLabel
            anchors.centerIn: parent
            width: Math.min(implicitWidth, parent.width - 38)
            text: appWindow.toastMessage
            Accessible.role: Accessible.AlertMessage
            Accessible.name: text
        }
        Timer {
            id: toastTimer
            interval: 2700
        }
    }
}
