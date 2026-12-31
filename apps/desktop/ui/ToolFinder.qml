pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Sheet {
    id: finder
    required property var shell
    title: "Find a tool"
    width: Math.min(652, parent.width - 56)
    readonly property bool small: parent.height < 735
    // Each search result names the actual action and where it will appear. Search is local.
    readonly property var home: [
        ["sample", "Try a sample", "Practice shortening a ten-second video and save it.", "Edit", "learn first tutorial golden hour"],
        ["new", "New project", "Start with a story or skip straight to the editor.", "Projects", "create"],
        ["footage","Import footage","Start a project from a movie or sound file.","Projects","video audio local clip import"],
        ["idea", "Start with an idea", "Start a story outline and find visual references.", "Story", "write script AI"],
        ["open", "Open project", "Choose a saved .aureon folder.", "Projects", "load folder"],
        ["example", "Explore Before the Rain", "Open a finished film with shots, references and sound.", "Edit", "example demo ark"]
    ]
    readonly property var editing: [
        ["mixer", "Mixer", "Change the volume or balance of each sound track.", "Window", "volume audio pan music loud quiet mute solo levels"],
        ["Color", "Color Footage", "Grade a clip with basic and advanced controls.", "Window", "colour dark brightness brighten lighten exposure temperature contrast saturation white balance warmth midtones shadow shadows highlight highlights tint blacks whites grading"],
        ["monitor", "Review tools", "Hold a frame or check the crop with guides.", "Viewer", "mirror wipe compare frame hold zoom title safe aspect ratio thirds crop overlay timecode"],
        ["slip", "Slip a clip", "Change the source frames without moving the clip.", "Timeline", "precision trim slide slip"],
        ["slide", "Slide a clip", "Move the selected clip between neighbors, preserving duration.", "Timeline", "precision trim adjust edges"],
        ["roll", "Rolling edit", "Move a shared cut between clips.", "Timeline", "roll trim precision in out"],
        ["rhythm", "Cut to the beat", "Find hits, add markers or build a cutaway montage.", "Timeline", "rhythm music bpm tempo detect accents tap onsets"],
        ["markers", "Markers and chapters", "Name, find, move and color timeline cues.", "Timeline", "chapters search labels marker notes"],
        ["addVideoTrack", "Add video track", "Make room for another layer above the picture.", "Timeline", "plus insert empty overlay lane"],
        ["addAudioTrack", "Add audio track", "Make room for a new sound below the mix.", "Timeline", "plus insert empty music lane"],
        ["handoff", "Hand off this cut", "Export a timeline or a report for another editor.", "Export", "edl otio cmx3600 handoff clips media markers chapters csv review html"],
        ["motionStudio", "Motion Studio", "Render scenes from a direction, or send a frame to a new shot.", "Shots", "procedural video local animate codex claude recipe generative"],
        ["quickEdit", "Quick Edit", "Let Astra watch, hear and edit your film, or make a cut on this device.", "Timeline", "AI auto edit footage sequence ChatGPT codex astra"],
        ["polish", "Polish my cut", "Keep your shots. Overlap and level their sound, hide pops and match color.", "Timeline", "AI sweeten sweetener polish audio crossfade level color continuity j cut l cut consistent"],
        ["score", "Make a score", "Have one piece of music written for the whole cut, in place of what your shots came with.", "Sound", "music compose composer soundtrack song orchestra piano astra claude eleven underscore remove take out replace background"],
        ["narrator", "One narrator", "Have one voice say every line of the film.", "Sound", "voice voiceover narration speaker same consistent dub re-record elevenlabs chatterbox clone accent"],
        ["levels", "Clip fades", "Adjust picture fades, audio fades and clip volume.", "Timeline", "fade in out sound level gain mute clip volume"],
        ["transitions", "Transitions palette", "Drag and drop video, audio and A/V fades or dissolves onto the timeline.", "Timeline", "transition dissolve crossfade graphical drag drop"],
        ["link", "Link or unlink audio", "Detach audio from video for J and L cuts, or attach clips together.", "Timeline", "j cut l cut detach attach unlink sync"],
        ["extend", "Extend footage", "Generate extra video frames or ambient audio past a clip edge.", "Timeline", "gain footage ai lengthen continue frames audio"],
        ["fix", "Fix or change a shot", "Smooth out a glitch, or describe a change and let AI edit the selected shot.", "Timeline", "AI prompt repair glitch stutter jump step back freeze flicker flash remove object edit video regenerate smooth motion"],
        ["check", "Check film", "Find glitches, black gaps, slivers and sound problems before you export.", "Export", "quality control qc review errors warnings loudness lufs clipping flash freeze black gap problems"],
        ["thumbnail", "YouTube thumbnail", "Use a film frame or an image model, add a headline and publish.", "Export", "youtube publish upload cover poster picture ai image chatgpt headline"],
        ["title", "Title or logo", "Put a title, name or logo on the graphics track.", "Graphics", "lower third caption branding watermark text"],
        ["interview", "Synchronize interview", "Match cameras by waveform and switch angles.", "Timeline", "sync multicam audio recorder drift"],
        ["range", "Fill a range", "Insert a clip or generate a cutaway.", "Timeline", "gap video start frame"],
        ["reframe", "Vertical copy and review", "Check faces and title placement.", "Timeline", "phone crop portrait"],
        ["catalogue", "Organize media", "Set bins, find duplicates or reconnect originals.", "Bin", "tags relink card missing"],
        ["shape", "Shape a take", "Trim, retime, reframe and color a take before it goes to the edit.", "Shots", "speed zoom crop look grade volume cut in out before edit tweak shot"],
        ["variants", "Compare shot variants", "Duplicate a direction and review takes.", "Shots", "lock angle reference"],
        ["Graphics", "Graphics", "Describe an animated graphic, or start from a template. Everything sits on its own track.", "Graphics", "motion graphics animation layer overlay after effects keyframe particles neon"],
        ["Motion", "Motion and keyframes", "Move, resize or fade the picture over time.", "Inspector", "position opacity scale zoom animate transparency"],
        ["Words", "Transcript and captions", "Turn speech into text, cut by choosing words and show captions.", "Inspector", "transcribe speech subtitles srt vtt um filler silence pauses dialogue text based"],
        ["Clip", "Inspector", "Change speed, dissolve into a clip or see its source.", "Inspector", "properties details resolution length slow motion fast speed transition crossfade dissolve"],
        ["Audio", "Audio & keyframes", "Adjust clip volume, auto-level audio, edit keyframes and EQ in Edit.", "Inspector", "audio volume level rubber band keyframes eq gain pan lufs"],
        ["frame", "Frame shape", "Make a vertical, square or wide version of this cut.", "Viewer", "aspect ratio 9:16 vertical portrait square 16:9 tiktok reels shorts instagram youtube crop"],
        ["still", "Save a still picture", "Save the frame in the viewer as an image.", "Viewer", "screenshot freeze png thumbnail poster"],
        ["bin", "Project bin", "Find your clips, switch cuts or locate the exported file.", "Bin", "media footage versions drafts alternate movie folder"],
        ["trim", "Trim clip", "Set the start and duration of a selected clip.", "Timeline", "shorten cut length seconds"],
        ["fitDuration", "Fit duration", "Retime one clip to an exact number of seconds or frames.", "Inspector", "speed fit to fill retime stretch duration ripple"],
        ["edges", "Sound edges", "Start sound earlier or let it continue into the next shot.", "Timeline", "J cut L cut lead tail audio offset"],
        ["suggest", "Ask Aureon", "Say what to change in plain words and review every step.", "Timeline", "assistant AI suggest change try an edit command prompt"],
        ["Story", "Story", "Outline your film, revise the story or find references.", "Story", "idea write generate AI"],
        ["Assets", "Assets", "Organize characters, locations, props and visual styles.", "Assets", "picture still image reference import avatar profile"],
        ["Shots", "Shots", "Use Plan from Story for a section or write each shot yourself.", "Shots", "generate video create AI preview draft section passage plan from story"],
        ["Sound", "Sound", "Create a sound effect or add your own audio.", "Sound", "music wind footsteps voice equalizer eq volume automation keyframes"],
        ["import", "Import footage", "Choose a video or sound file from this device.", "Bin", "add original source"],
        ["export", "Export movie", "Save a playable MP4 or MOV file.", "Export", "share render video"],
        ["copy", "Make a portable copy", "Collect footage, takes and project history in one folder.", "Project", "transfer move computer archive"],
        ["scopes", "Video scopes", "See a luminance or RGB histogram.", "Window", "luma levels graph red green blue"],
        ["viewer", "Move viewer to a window", "Show the picture on a separate screen.", "Window", "detach display monitor"],
        ["timeline", "Move timeline to a window", "Keep editing on another display.", "Window", "detach screen monitor"],
        ["restore", "Bring all panels back", "Return to one screen and keep the current layout.", "Layout", "lost restore windows dock reattach"],
        ["beside", "Side by side", "Place the timeline beside the viewer in a wide window.", "Layout", "horizontal right"],
        ["above", "Timeline above viewer", "Move the timeline to the top of your workspace.", "Layout", "vertical swap"],
        ["below", "Timeline below viewer", "Return the timeline to the bottom of the workspace.", "Layout", "vertical"],
        ["Guided", "Guided workspace", "Focus on the next step with a short walkthrough.", "Layout", "beginner help tutorial"],
        ["Creator", "Creator workspace", "Add the Inspector to the editing surface.", "Layout", "preset"],
        ["Pro", "Pro workspace", "Work with color, motion and precise adjustments.", "Layout", "preset advanced"],
        ["save", "Save layout", "Keep your current panel arrangement on this device.", "Layout", "remember positions"],
        ["load", "Use my layout", "Return to the arrangement you saved.", "Layout", "custom load"],
        ["reset", "Reset layout", "Restore the original arrangement for this preset.", "Layout", "default clean start"],
        ["jobs", "Generation history", "Find completed takes and check pending requests.", "Project", "jobs queue provider status"]
    ]
    readonly property var sharedTools: [
        ["appearance", "Appearance", "Preview a palette, increase contrast or reduce motion.", "Settings", "interface colors colours theme dark aureon tide dusk graphite accessibility"],
        ["tutorials", "Interactive tours", "Follow the editing and AI controls step by step.", "Help", "how learn guided walkthrough tutorial beginner"],
        ["updates", "Check for updates", "Check GitHub for newer versions of Aureon.video.", "Help", "upgrade update release latest version"],
        ["storage","Preview storage","Set a disk limit or free up space.", "Settings","cache free previews clean space"],
        ["accounts", "Connections", "Choose optional services and review spending.", "Settings", "API key account subscription budget token fal higgsfield runway replicate grok luma wavespeed chatgpt claude gemini online offline"],
        ["keys", "Keyboard shortcuts", "See the keys for editing, playback and export.", "Help", "commands shortcuts"]
    ]
    readonly property var matches: {
        const words = search.text.trim().toLowerCase().split(/\s+/)
        const all = (Studio.editing ? editing : home).concat(sharedTools)
        if (!words[0]) return all
        const tokens = row => row.slice(1).join(" ").toLowerCase().split(/[^a-z0-9]+/)
        const phrase = words.join(" ")
        const score = row => {
            const name = row[1].toLowerCase()
            if (name === phrase) return 0
            if (name.includes(phrase)) return 1
            if (row[4].toLowerCase().includes(phrase)) return 2
            return 3
        }
        return all.filter(row => {
            const list = tokens(row)
            return words.every(w => list.some(t => t.startsWith(w)))
        }).sort((a,b) => score(a) - score(b) || all.indexOf(a) - all.indexOf(b))
    }
    readonly property var choice: matches[results.currentIndex] || null
    readonly property string sought: search.text.trim().toLowerCase()
    // Tools with a picture of their own. The rest wear the mark of the place they open in.
    readonly property var marks: ({
        sample: "play", new: "plus", footage: "import", open: "folder", example: "film", mixer: "volume", Color: "color", appearance: "color",
        slip: "fit", slide: "fit", roll: "split", rhythm: "audio", markers: "marker", addVideoTrack: "plus", addAudioTrack: "plus",
        levels: "fade", transitions: "dissolve", link: "link", extend: "extend", check: "check", thumbnail: "image",
        title: "text", interview: "audio", range: "extend", reframe: "tall", variants: "copy", Motion: "diamond", Words: "text",
        Audio: "audio", frame: "box", still: "image", trim: "trim", fitDuration: "clock", edges: "audio", Assets: "image",
        import: "import", copy: "copy", viewer: "pop", timeline: "pop", save: "save", reset: "undo", jobs: "clock",
        tutorials: "guide", updates: "clockwise", storage: "disk", accounts: "link", keys: "keyboard"
    })
    readonly property var places: ({
        Projects: "home", Story: "guide", Edit: "edit", Window: "pop", Viewer: "video", Timeline: "layers", Export: "export", Shots: "film",
        Graphics: "layers", Bin: "folder", Inspector: "settings", Assets: "image", Sound: "audio", Project: "folder", Layout: "layout", Help: "help", Settings: "settings"
    })
    readonly property var assisted: ["idea", "quickEdit", "polish", "score", "narrator", "extend", "fix", "suggest", "motionStudio"]
    function mark(row) {
        return assisted.includes(row[0]) ? "spark" : marks[row[0]] || places[row[3]] || "search"
    }
    // Light the start of each word that search matched. These are our own words, never a file or project name.
    function lit(phrase) {
        const safe = part => part.replace(/&/g, "&amp;").replace(/</g, "&lt;")
        if (!sought) return safe(phrase)
        const starts = sought.split(/\s+/).map(word => word.replace(/[^a-z0-9]/g, "\\$&")).join("|")
        return phrase.split(new RegExp("\\b(" + starts + ")", "i")).map((part, at) =>
            at % 2 ? "<font color='" + Theme.gold + "'>" + safe(part) + "</font>" : safe(part)).join("")
    }
    property string pending: ""
    onOpened: {
        search.text = ""
        results.currentIndex = 0
        results.positionViewAtBeginning()
        search.forceActiveFocus(Qt.TabFocusReason)
    }
    function launch(row) {
        if (!row) return
        const id = row[0]
        close()
        if (id === "tutorials") return shell.showTutorials()
        if (id === "updates") return shell.nativeUpdates()
        if (id === "storage") return shell.dialogs.storage()
        if (id === "appearance") return shell.dialogs.appearance()
        if (id === "accounts") return shell.production.connectAccounts()
        if (id === "keys") return shell.dialogs.shortcuts()
        if (id === "jobs") return shell.production.showJobs()
        if (!Studio.editing) {
            if (id === "sample") return Studio.trySample()
            if (id === "example") return Studio.example()
            if (id === "open") return shell.dialogs.openProject()
            if (id === "footage") return shell.dialogs.pick(false)
            return shell.dialogs.newProject()
        }
        const pages = ["catalogue","dip","interview","range","variants","reframe"]
        if (pages.includes(id)) return shell.dialogs.workbench.show(pages.indexOf(id),"")
        if (id === "title") return shell.go("Graphics")
        if (id === "motionStudio") {
            if (Studio.readOnly) return shell.tell("Reopen this project with editing access first.")
            shell.go("Shots")
            return Qt.callLater(() => shell.dialogs.openMotion())
        }
        if (id === "shape") return shell.revealPanel("takes")
        if (["Story","Assets","Shots","Graphics","Sound"].includes(id)) return shell.go(id)
        pending = id
        shell.go("Edit")
        Qt.callLater(runPending)
    }
    Connections {
        target: finder.shell
        function onRoomChanged() {
            if (finder.pending) Qt.callLater(finder.runPending)
        }
    }
    Connections {
        target: Studio
        function onErrorChanged() { if (Studio.error) finder.pending = "" }
    }
    function runPending() {
        if (!pending || !Studio.editing || !shell.editRoom || Studio.busy) return
        const id = pending
        pending = ""
        if (["Audio","Color","Motion","Clip","Words"].includes(id)) return shell.openInspector(id)
        if (["mixer","scopes","viewer","timeline"].includes(id)) return shell.floatPanel(id)
        if (["Guided","Creator","Pro"].includes(id)) return shell.setPreset(id)
        if (["beside","above","below"].includes(id)) {
            if (id === "beside" && shell.compact) return shell.tell("Widen the window to place panels side by side.")
            shell.bringBack()
            shell.prefs.sideBySide = id === "beside"
            shell.prefs.swapMain = id === "above"
            shell.desk.applyArrangement()
            return
        }
        if (id === "restore") return shell.bringBack()
        if (id === "reset") return shell.resetLayout()
        if (id === "save") return shell.saveLayout()
        if (id === "load") return shell.prefs.custom.preset ? shell.loadLayout() : shell.tell("Use Save layout to keep an arrangement first.")
        if (id === "bin") return shell.revealPanel("bin")
        if (id === "handoff") return shell.dialogs.handOff()
        if (id === "monitor") return Studio.ready ? shell.desk.review() : shell.tell("Add a clip to review first.")
        if (id === "markers") return shell.dialogs.editMarker()
        if (id === "still") return Studio.ready ? shell.dialogs.saveStill() : shell.tell("Add a playable clip first.")
        if (id === "copy") return shell.dialogs.collect()
        if (id === "export") return Studio.ready ? shell.dialogs.exportDialog() : shell.tell("Add a playable clip first.")
        if (Studio.readOnly) return shell.tell("Reopen this project with editing access first.")
        if (id === "rhythm") return shell.dialogs.rhythm()
        if (id === "addVideoTrack" || id === "addAudioTrack") return shell.desk.addTrack(id === "addAudioTrack")
        if (id === "import") return shell.dialogs.pick(false)
        if (id === "frame") return Studio.ready ? shell.dialogs.frameShape() : shell.tell("Add a playable clip first.")
        if (id === "quickEdit") return Studio.ready ? shell.dialogs.cutTools.openQuick() : shell.tell("Insert video on the timeline first.")
        if (id === "polish") return Studio.ready ? shell.dialogs.cutTools.openPolish() : shell.tell("Insert video on the timeline first.")
        if (id === "score") return Studio.ready ? shell.dialogs.cutTools.openScore() : shell.tell("Insert video on the timeline first.")
        if (id === "narrator") return !Film.narration.supported ? shell.tell("One narrator needs Aureon on a Mac.")
                                    : Studio.ready ? shell.dialogs.cutTools.openNarrator() : shell.tell("Insert video on the timeline first.")
        if (!Studio.canTrim) return shell.tell("Select an unlocked clip first.")
        if (["slip", "slide", "roll"].includes(id)) return shell.dialogs.precision(id === "roll" ? "in" : id)
        if (id === "levels") return shell.dialogs.cutTools.openLevels()
        if (id === "transitions") return shell.desk.showTransitions()
        if (id === "link") return Studio.linkSelected()
        if (id === "extend") return shell.dialogs.extendClip(Studio.selectedId, -1, false, 0)
        if (id === "fix") return shell.dialogs.fixShot(Studio.selectedId)
        if (id === "check") return shell.dialogs.checkFilm()
        if (id === "thumbnail") return Studio.lastExport.movie ? shell.dialogs.shareLast() : shell.tell("Export the movie first, then make its thumbnail.")
        if (id === "trim") return shell.dialogs.trim()
        if (id === "fitDuration") return shell.dialogs.fitDuration()
        if (id === "suggest") return Studio.ready ? shell.authoring.edit() : shell.tell("Add a clip to the timeline first.")
        if (id === "edges") return Studio.selectedPart.sound ? shell.dialogs.soundEdges() : shell.tell("Select a clip with sound first.")
    }
    component Key: Rectangle {
        property alias text: cap.text
        implicitWidth: Math.max(20, cap.implicitWidth + 10)
        implicitHeight: 18
        radius: 4
        color: Theme.raised
        border.color: Theme.line
        LabelText { id: cap; anchors.centerIn: parent; font.pixelSize: 11; color: Theme.secondary }
    }
    component Aid: LabelText { font.pixelSize: 11; color: Theme.muted; rightPadding: 8 }
    ColumnLayout {
        width: parent.width
        spacing: finder.small ? 8 : 10
        Field {
            id: search
            objectName: "findTool"
            Layout.fillWidth: true
            implicitHeight: finder.small ? 42 : 50
            leftPadding: 46
            font.pixelSize: finder.small ? 15 : 17
            placeholderText: Studio.editing ? "Try brightness, volume or one screen" : "Try sample, new project or import"
            Accessible.name: "Find a tool"
            onTextChanged: results.currentIndex = 0
            Keys.onDownPressed: results.incrementCurrentIndex()
            Keys.onUpPressed: results.decrementCurrentIndex()
            onAccepted: finder.launch(finder.choice)
            Glyph {
                x: 15
                anchors.verticalCenter: parent.verticalCenter
                name: "search"
                size: 19
                ink: search.activeFocus ? Theme.gold : Theme.muted
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 2
            spacing: 5
            LabelText {
                Layout.fillWidth: true
                font.pixelSize: 12
                color: Theme.secondary
                text: !results.count ? "" : !finder.sought ? "All tools" : results.count === 1 ? "1 match" : results.count + " matches"
            }
            Key { text: "↑" }
            Key { text: "↓" }
            Aid { text: "Choose" }
            Key { text: "return" }
            Aid { text: "Open" }
            Key { text: "esc" }
            Aid { text: "Close"; rightPadding: 0 }
        }
        Item {
            Layout.fillWidth: true
            implicitHeight: Math.min(365, Math.max(200, finder.parent.height - (finder.small ? 356 : 362)), Math.max(finder.matches.length ? 58 : 130, finder.matches.length*57))
            ListView {
                id: results
                anchors.fill: parent
                clip: true
                spacing: 3
                model: finder.matches
                highlightMoveDuration: 0
                keyNavigationWraps: true
                ScrollBar.vertical: ScrollBar {}
                delegate: Button {
                    id: hit
                    required property var modelData
                    required property int index
                    readonly property bool current: ListView.isCurrentItem
                    readonly property color tone: finder.assisted.includes(modelData[0]) ? Theme.violet : current ? Theme.gold : Theme.secondary
                    width: results.width - 9
                    height: 54
                    padding: 0
                    Accessible.name: modelData[1] + ". " + modelData[2]
                    Hint { text: hit.modelData[2] }
                    onClicked: finder.launch(modelData)
                    onActiveFocusChanged: if (activeFocus) results.currentIndex = index
                    background: Rectangle {
                        color: hit.current ? Theme.selected : hit.hovered ? Theme.raised : "transparent"
                        radius: 9
                        border.width: hit.visualFocus ? 2 : hit.current ? 1 : 0
                        border.color: hit.visualFocus ? Theme.focus : Theme.selectedEdge
                    }
                    contentItem: RowLayout {
                        spacing: 13
                        Rectangle {
                            Layout.leftMargin: 10
                            implicitWidth: 34
                            implicitHeight: 34
                            radius: 8
                            color: Qt.alpha(hit.tone, .1)
                            border.color: Qt.alpha(hit.tone, hit.current ? .4 : .16)
                            Glyph { anchors.centerIn: parent; name: finder.mark(hit.modelData); size: 17; ink: hit.tone }
                        }
                        ColumnLayout {
                            spacing: 2
                            LabelText { text: finder.lit(hit.modelData[1]); textFormat: Text.StyledText; font.pixelSize: 14; font.weight: Font.DemiBold; Layout.fillWidth: true }
                            LabelText { text: finder.lit(hit.modelData[2]); textFormat: Text.StyledText; font.pixelSize: 12; color: Theme.secondary; Layout.fillWidth: true }
                        }
                        LabelText { text: hit.modelData[3]; font.pixelSize: 12; color: hit.current ? Theme.gold : Theme.muted; rightPadding: 14 }
                    }
                }
            }
            ColumnLayout {
                visible: !results.count
                anchors.centerIn: parent
                spacing: 6
                Glyph { Layout.alignment: Qt.AlignHCenter; Layout.bottomMargin: 4; name: "search"; size: 24; ink: Theme.muted }
                LabelText { Layout.alignment: Qt.AlignHCenter; text: "No matching tools"; font.pixelSize: 15; font.weight: Font.DemiBold }
                LabelText { Layout.alignment: Qt.AlignHCenter; text: "Try another word for what you want to do."; color: Theme.secondary }
            }
        }
    }
    sheetFooter: RowLayout {
        width: parent.width
        spacing: 12
        // The workspace in miniature, lit where the chosen tool opens.
        Rectangle {
            id: map
            readonly property string area: finder.choice ? finder.choice[3] : ""
            component Pane: Rectangle {
                property bool lit: false
                radius: 2
                color: lit ? Theme.gold : Theme.hover
            }
            visible: !!finder.choice
            implicitWidth: 78
            implicitHeight: 50
            color: Theme.surround
            border.color: Theme.line
            radius: 6
            Row {
                x: 5; y: 5; spacing: 2
                Repeater {
                    model: ["Bin","Viewer","Inspector"]
                    Pane {
                        required property string modelData
                        width: modelData === "Viewer" ? 36 : 14
                        height: 24
                        lit: map.area === modelData
                    }
                }
            }
            Pane { x: 5; y: 31; width: 68; height: 14; lit: map.area === "Timeline" }
            Rectangle {
                anchors.centerIn: parent
                visible: !["Bin","Viewer","Inspector","Timeline"].includes(map.area)
                width: map.area === "Window" ? 37 : 53; height: 30; radius: 3
                color: Qt.tint(Theme.surround, Qt.alpha(Theme.gold, .3)); border.color: Theme.gold
            }
        }
        LabelText {
            Layout.fillWidth: true
            text: !finder.choice ? "" : map.area === "Window" ? "Opens a separate window" :
                  map.area === "Layout" ? "Changes your workspace only" : "Opens in " + map.area
            color: Theme.secondary
            wrapMode: Text.Wrap
        }
        Tool { text: "Close"; quiet: true; onClicked: finder.close() }
        Tool { text: "Show me"; primary: true; enabled: !!finder.choice; onClicked: finder.launch(finder.choice) }
    }
}
