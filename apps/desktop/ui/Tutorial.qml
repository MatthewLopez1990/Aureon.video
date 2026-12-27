pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// Nothing in the walkthrough dispatches generation, purchases or edits. The
// highlight leaves the actual control live. Next only navigates the lesson.
Item {
    id: tour
    required property var shell
    property string course: ""
    property int step: 0
    property Item control: null
    property rect frame: Qt.rect(0, 0, 0, 0)
    property int lastCount: 0
    property int startingDuration: 0
    readonly property bool active: !!course
    readonly property bool choosing: chooser.visible
    readonly property bool showing: active && shell.appMenuReady && !shell.helpMenu.opened
                                    && !shell.panels.opened && !Studio.exporting && !Studio.error
    readonly property bool planning: course === "ai"
    readonly property var lessons: planning ? (Film.textPlan ? aiSteps.filter(s => s.room !== "Assets") : aiSteps) : editSteps
    readonly property var lesson: lessons[step] || ({})
    readonly property bool needRoom: !!lesson.room && lesson.room !== shell.room
    readonly property bool atStart: step === 0 && !Studio.editing
    readonly property bool atEnd: step === lessons.length - 1
    readonly property string goal: needRoom ? "room" + lesson.room : lesson.target || ""
    readonly property bool missing: !!control && control.objectName !== goal
    readonly property var editSteps: [
        { target: "trySample", title: "Start with a short clip", body: "Click Try a sample to open a ten-second balloon flight. Your own footage stays untouched." },
        { room: "Edit", target: Studio.ready ? "playButton" : "addClip", title: Studio.ready ? "Play your film" : "Bring in footage",
          body: Studio.ready ? "Click Play or press Space. Use the same control to pause on an interesting moment." :
                               "Choose Add a clip and pick a movie. Keep a copy in the project so it travels with your edit." },
        { room: "Edit", target: "lanes", title: "Move through time", body: "Click the time ruler to move the playhead. Drag across it to preview the cut. The arrow keys move one frame at a time." },
        { room: "Edit", target: "trimButton", title: "Keep the best part", body: "Select a clip, then click Trim. Set a start and a duration and apply the trim. Your source file stays intact." },
        { room: "Edit", target: "undoButton", title: "Try a change safely", body: Theme.keys("Undo brings back your last edit. Use Redo beside it to restore the change. You can also press ⌘Z.") },
        { room: "Edit", target: "panelsButton", title: "Find advanced tools", body: "Open Window to show Color Footage, motion controls or the mixer. Detach a panel to move it to another display." },
        { room: "Edit", target: "roomGraphics", to: "Graphics", title: "Add motion graphics", body: "Open Graphics. Titles, names and effects sit on their own track above your clips, so you can move them anywhere." },
        { room: "Graphics", target: "graphicPrompt", title: "Describe a graphic", body: "Say what you want and AI designs it over your film. Or click a template below, then change its words, colors and movement." },
        { room: "Graphics", target: "roomSound", to: "Sound", title: "Work on audio", body: "Click Sound and select a clip with audio. In Mixer, set volume keys at different playhead positions and shape the tone with EQ." },
        { room: "Sound", target: "exportButton", title: "Save a playable movie", body: "Export makes a separate movie. Choose MP4 for easy sharing or MOV for uncompressed sound. Your editable project stays saved." }
    ]
    readonly property var aiSteps: [
        { target: "newProject", title: "Create a project", body: "Click New project and give your film a name. You can skip the account setup and practice with free local tools." },
        { room: "Story", target: "storyText", title: "Describe the story", body: "Write who you follow, what they want and what changes. Use the microphone to dictate on a supported Mac. Plan individual shots later in Shots." },
        { room: "Story", target: "projectAspectRatio", title: "Choose your aspect ratio", body: "Most movies use Widescreen (16:9). Character references stay appearance guides and won’t override your movie’s framing." },
        { room: "Story", target: "planBudget", title: "Set a spending limit", body: "Free only keeps paid APIs off. Try the $0.25 preset or enter a limit. The app tracks estimates. Providers set the actual charges and subscription limits." },
        { room: "Story", target: "connectionsButton", title: "Know what you will spend", body: "Connections separates writing plans from paid video APIs. An API key lets a service bill your account. Start with a local preview while you learn." },
        { room: "Story", target: Film.textPlan ? "roomShots" : "roomAssets", to: Film.textPlan ? "Shots" : "Assets",
          title: Film.textPlan ? "Plan without images" : "Prepare visual references",
          body: Film.textPlan ? "Open Shots to plan from your words. You can attach a picture to an individual shot later." :
                                "Click Assets to collect people, places and props. A reference is a picture you can reuse to help keep later shots consistent." },
        { room: "Assets", target: "newAsset", title: "Keep angles separate", body: "Click Add reference. Describe one subject and check the view count and model. A generation button starts real work. Choose sample artwork to practice." },
        { room: "Assets", target: "goToShots", to: "Shots", title: "Move to the shot board", body: "Keep the pictures you need. Open Shots to plan individual clips. Skip references if your film only needs written directions." },
        { room: "Shots", target: Film.script.trim() ? "planFromStory" : "roomStory", title: "Choose a story passage",
          body: Film.script.trim() ? "Use Plan from Story to choose a section, how many scenes and shots to plan, and your clip length. Planning part of the story keeps the full outline intact." :
                                     "Return to Story to write an outline. Once it’s saved, Shots can plan scenes and shots from it. Choose Next to write a shot without a story." },
        { room: "Shots", target: Film.shots.length ? "videoModel" : "planVideoModel", title: "Pick a video model", body: "The best-rated model you have connected is chosen for you. Click the magnifying glass to compare models, prices and clip lengths. Your choice stays until you change it. Storyboard makes a free local preview." },
        { room: "Shots", target: "addShot", title: "Write a shot yourself", body: "New shot starts one clip. Name a subject, give it one clear action, then describe the camera and light. Check the model and estimate before generating." },
        { room: "Shots", target: Film.shots.length ? "assemble" : "roomEdit", to: "Edit", title: "Build an editable cut",
          body: Film.shots.length ? "A take is a version of a shot. Choose the takes you want, then build a new cut. You can keep editing and replace a take later." :
                                    "Edit is where clips become a movie. You can open it directly to import footage, or return to Shots first to generate takes." },
        { room: "Edit", target: "exportButton", title: "Finish your film", body: "Trim and color the cut. Animate titles in Graphics and adjust the mix in Sound. Export makes a playable copy once your timeline has footage." }
    ]

    function choose() {
        finish();
        chooser.open();
    }
    function begin(name) {
        chooser.close();
        course = name;
        move(Studio.editing ? 1 : 0);
    }
    function finish() {
        course = "";
        control = null;
        frame = Qt.rect(0, 0, 0, 0);
        step = 0;
    }
    function move(index) {
        if (index < (Studio.editing ? 1 : 0)) {
            choose();
            return;
        }
        if (index >= lessons.length) {
            finish();
            return;
        }
        step = index;
        startingDuration = Studio.duration;
        lastCount = goal === "newAsset" ? Film.assets.length : Film.shots.length;
        if (lesson.room && shell.room !== lesson.room)
            shell.go(lesson.room);
        control = null;
        Qt.callLater(track);
        shell.contentItem.Accessible.announce(lesson.title + ". " + lesson.body);
    }
    function next() {
        if (atStart) {
            if (planning)
                shell.dialogs.newProject();
            else
                Studio.trySample();
        } else
            move(step + 1);
    }
    function find(item, name) {
        if (!item || item === tour || !item.visible)
            return null;
        if (item.objectName === name)
            return item;
        const children = item.children;
        for (let i = 0; i < children.length; ++i) {
            const found = find(children[i], name);
            if (found)
                return found;
        }
        return null;
    }
    // Reveal a new target once, without pulling a user back while they scroll.
    function reveal(item) {
        for (let pane = item?.parent; pane; pane = pane.parent) {
            if (!(pane instanceof Flickable) || pane.contentHeight <= pane.height)
                continue;
            const top = item.mapToItem(pane, 0, 0).y;
            const bottom = top + item.height;
            if (top >= 20 && bottom <= pane.height)
                continue;
            // Slider labels sit immediately above their controls.
            const offset = top < 20 ? top - 40 : bottom - pane.height + 12;
            pane.cancelFlick();
            pane.contentY = Math.max(pane.originY, Math.min(pane.originY + pane.contentHeight - pane.height, pane.contentY + offset));
        }
    }
    function track() {
        if (!showing)
            return;
        if (!control || !control.visible || control.objectName !== goal || control.Window.window !== shell) {
            control = find(shell.contentItem, goal) || find(shell.contentItem, "panelsButton");
            reveal(control);
        }
        if (!control)
            return;
        const rect = control.mapToItem(tour, Qt.rect(0, 0, control.width, control.height));
        const left = Math.max(4, rect.x - 5);
        const top = Math.max(4, rect.y - 5);
        const right = Math.min(width - 4, rect.x + rect.width + 5);
        const bottom = Math.min(height - 4, rect.y + rect.height + 5);
        frame = Qt.rect(left, top, Math.max(0, right - left), Math.max(0, bottom - top));
    }
    onWidthChanged: if (showing) Qt.callLater(track)
    onHeightChanged: if (showing) Qt.callLater(track)
    onGoalChanged: if (active) Qt.callLater(track)
    onShowingChanged: if (showing) Qt.callLater(track)
    Timer {
        running: tour.showing
        repeat: true
        interval: 125
        onTriggered: tour.track()
    }
    Connections {
        target: Studio
        function onChanged() {
            if (!tour.active)
                return;
            if (!Studio.editing && tour.step > 0)
                tour.finish();
            else if (Studio.editing && !tour.step)
                tour.move(1);
            else if (tour.goal === "trimButton" && Studio.duration !== tour.startingDuration)
                tour.next();
        }
        function onExportReady() {
            if (tour.active && tour.atEnd)
                tour.finish();
        }
    }
    Connections {
        target: Studio.player
        function onStateChanged() {
            if (tour.active && tour.goal === "playButton" && Studio.player.playing)
                tour.next();
        }
    }
    Connections {
        target: Film
        function onUpdated() {
            if (!tour.active)
                return;
            if (tour.goal === "newAsset" && Film.assets.length > tour.lastCount)
                tour.next();
            else if ((tour.goal === "addShot" || tour.goal === "planFromStory") && Film.shots.length > tour.lastCount)
                tour.next();
        }
    }
    Connections {
        target: tour.shell
        function onRoomChanged() {
            if (tour.active && tour.lesson.to === tour.shell.room)
                tour.next();
            else if (tour.active && tour.lesson.target === "roomStory" && tour.shell.room === "Story")
                tour.move(1);
        }
    }
    Shortcut {
        sequence: "Escape"
        enabled: tour.showing && !tour.shell.editKeys && tour.shell.clearKeys
        onActivated: tour.finish()
    }

    Sheet {
        id: chooser
        title: "Choose a walkthrough"
        width: Math.min(508, parent.width - 40)
        ColumnLayout {
            width: parent.width
            spacing: 15
            SetupNote {
                text: "Follow the highlighted controls, or use Next to look around. The tour never generates or purchases media for you."
            }
            Tool {
                objectName: "tourEdit"
                text: "Learn the editing basics"
                hint: "Practice playback, trimming and export with real editor controls."
                glyph: "film"
                primary: true
                implicitHeight: 44
                Layout.fillWidth: true
                onClicked: tour.begin("edit")
            }
            Tool {
                objectName: "tourAI"
                text: "Make a film with AI"
                hint: "Learn about budgets, visual references, shot planning and video generation."
                glyph: "spark"
                implicitHeight: 44
                Layout.fillWidth: true
                onClicked: tour.begin("ai")
            }
            Tool {
                objectName: "closeTours"
                text: "Skip for now"
                hint: "Close the tutorials. You can reopen them from Help."
                quiet: true
                Layout.alignment: Qt.AlignRight
                onClicked: chooser.close()
            }
        }
    }

    Item {
        id: overlay
        anchors.fill: parent
        visible: tour.showing && !!tour.control && tour.frame.width > 0 && tour.frame.height > 0

        // No input handlers on the shade. Controls keep their original hit areas.
        component Shade: Rectangle { color: "#82040709" }
        Shade { width: parent.width; height: tour.frame.y }
        Shade { width: parent.width; y: tour.frame.bottom; height: parent.height - y }
        Shade { width: tour.frame.x; y: tour.frame.y; height: tour.frame.height }
        Shade { x: tour.frame.right; width: parent.width - x; y: tour.frame.y; height: tour.frame.height }
        Rectangle {
            id: ring
            objectName: "tourFocus"
            readonly property string targetName: tour.control?.objectName || ""
            x: tour.frame.x
            y: tour.frame.y
            width: tour.frame.width
            height: tour.frame.height
            color: "transparent"
            radius: 10
            border.width: 2
            border.color: Theme.gold
        }
        Rectangle {
            id: card
            objectName: "tourCard"
            readonly property real margin: 14
            readonly property real gap: 14
            readonly property real roomRight: overlay.width - tour.frame.right - margin - gap
            readonly property real roomLeft: tour.frame.x - margin - gap
            readonly property real widestSide: Math.max(roomLeft, roomRight)
            readonly property bool onRight: roomRight >= width
            readonly property bool onLeft: roomLeft >= width
            readonly property bool below: tour.frame.bottom + gap + height < overlay.height - margin
            width: Math.min(344, widestSide >= 256 ? widestSide : overlay.width - margin * 2)
            height: details.implicitHeight + 32
            x: onRight ? tour.frame.right + gap : onLeft ? tour.frame.x - gap - width
               : Math.max(margin, Math.min(overlay.width - margin - width, tour.frame.x + (tour.frame.width - width) / 2))
            y: onRight || onLeft ? Math.max(margin, Math.min(overlay.height - margin - height, tour.frame.y + (tour.frame.height - height) / 2))
               : below ? tour.frame.bottom + gap : Math.max(margin, tour.frame.y - height - gap)
            radius: 12
            color: Theme.tools
            border.width: 1
            border.color: "#5f5137"
            // The explanation is opaque and never forwards clicks to controls behind it.
            MouseArea { anchors.fill: parent }
            ColumnLayout {
                id: details
                anchors.centerIn: parent
                width: parent.width - 34
                spacing: 10
                RowLayout {
                    Layout.fillWidth: true
                    LabelText {
                        color: Theme.gold
                        font.weight: Font.DemiBold
                        text: (tour.planning ? "AI filmmaking" : "Editing basics") + "   ·   " + (tour.step + 1) + " / " + tour.lessons.length
                        Layout.fillWidth: true
                    }
                    Tool {
                        objectName: "tourSkip"
                        hint: "End this walkthrough. Your work stays as it is."
                        text: "Skip"
                        quiet: true
                        small: true
                        onClicked: tour.finish()
                    }
                }
                LabelText {
                    objectName: "tourTitle"
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                    text: tour.missing ? "Show the panel" : tour.needRoom ? "Return to " + tour.lesson.room : tour.lesson.title || ""
                }
                SetupNote {
                    objectName: "tourDescription"
                    text: tour.missing ? "Use Window to bring hidden or detached panels back, or choose Next to continue."
                          : tour.needRoom ? "Click the highlighted tab to resume this lesson." : tour.lesson.body || ""
                }
                RowLayout {
                    Layout.fillWidth: true
                    Tool {
                        objectName: "tourBack"
                        text: "Back"
                        glyph: "back"
                        small: true
                        quiet: true
                        hint: "Review the previous step without undoing an edit."
                        onClicked: tour.move(tour.step - 1)
                    }
                    Item { Layout.fillWidth: true }
                    Tool {
                        objectName: "tourNext"
                        small: true
                        primary: true
                        text: tour.atStart ? "Begin" : tour.atEnd ? "Finish" : "Next"
                        glyph: tour.atEnd ? "check" : "forward"
                        hint: tour.atStart ? "Start this guided project." : tour.atEnd ?
                            "End the walkthrough and keep working." : "Show the next control without activating it."
                        onClicked: tour.next()
                    }
                }
            }
        }
    }
}
