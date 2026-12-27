pragma Singleton
import QtQuick
import QtQuick.Controls
import QtQuick.Templates as T

QtObject {
    // The dropdown or menu that owns the keyboard right now, if any.
    property QtObject openMenu: null
    readonly property int tipDelay: 650
    readonly property int tipDuration: 7500
    readonly property int tipMaxWidth: 264
    // Only the interface follows these settings. Media, track labels, meters and scopes
    // keep their meaning as the user changes the light around the picture.
    readonly property var finishes: [
        {name: "Aureon",  accent: "#F4C574", base: "#0B0D11", panel: "#15181E", lift: "#22262E", edge: "#353B46"},
        {name: "Tide",    accent: "#72DFD0", base: "#081115", panel: "#111F25", lift: "#1D3038", edge: "#334B55"},
        {name: "Dusk",    accent: "#C6B0FF", base: "#100F18", panel: "#1C1B2B", lift: "#2A293F", edge: "#43405A"},
        {name: "Graphite",accent: "#E3E3E3", base: "#0C0C0C", panel: "#191919", lift: "#272727", edge: "#3E3E3E"}
    ]
    property string appearance: "Aureon"
    property bool strongContrast: false
    property bool stillInterface: false
    readonly property var finish: finishes.find(f => f.name === appearance) || finishes[0]
    readonly property color surround: finish.base
    readonly property color tools: finish.panel
    readonly property color raised: finish.lift
    readonly property color hover: Qt.tint(raised, "#11ffffff")
    readonly property color line: strongContrast ? Qt.tint(raised, "#5cffffff") : finish.edge
    readonly property color soft: Qt.tint(tools, "#0bffffff")
    readonly property color panelBorder: strongContrast ? line : Qt.tint(tools, "#13ffffff")
    readonly property color grip: strongContrast ? "#979FAC" : "#505765"
    readonly property color text: strongContrast ? "#FFFFFF" : "#F5F5F3"
    readonly property color secondary: strongContrast ? "#E9ECF2" : "#C1C6D0"
    readonly property color muted: strongContrast ? "#CBD0DB" : "#A1AAB9"
    readonly property color gold: finish.accent
    readonly property color goldHover: Qt.tint(gold, "#36ffffff")
    readonly property color ink: "#141318"
    readonly property color focus: Qt.tint(gold, "#61ffffff")
    readonly property color teal: "#75DEC4"
    readonly property color violet: "#C8B2FF"
    readonly property color caution: "#FFB477"
    readonly property color ice: "#91C4FF"
    // Keys sit on a teal volume line, so they keep one color in every finish.
    readonly property color keyframe: "#F4C574"
    readonly property color well: Qt.tint(surround, "#06ffffff")
    readonly property color selected: Qt.tint(tools, Qt.alpha(gold, .13))
    readonly property color selectedEdge: Qt.tint(tools, Qt.alpha(gold, strongContrast ? .82 : .43))
    readonly property int feedbackMs: stillInterface ? 0 : 110
    readonly property var directionPhrases: [
        ["Camera", ["The camera holds completely still.", "The camera slowly pushes in.", "The camera slowly pulls back.", "The camera pans left.",
                    "The camera pans right.", "The camera moves alongside the subject.", "The camera follows close behind the subject.",
                    "The camera circles around the subject.", "The camera rises slowly.", "Handheld camera with gentle movement."]],
        ["Framing", ["Extreme wide shot.", "Wide shot.", "Medium shot.", "Close-up.", "Extreme close-up.", "Low angle looking up.",
                     "High angle looking down.", "Seen from directly overhead.", "Seen from behind the subject."]],
        ["Light", ["Golden hour light.", "Soft overcast light.", "Bright midday sun.", "Blue dusk light.", "Moonlit night.", "Warm lamplight.",
                   "Backlit with a glowing outline.", "Dark, high-contrast light."]],
        ["Focus", ["Shallow depth of field with a soft background.", "Everything stays in sharp focus.", "Focus moves from the foreground to the subject."]],
        ["Pace", ["Slow motion.", "Natural, real-time motion.", "Fast, energetic motion.", "Hold still for a moment before the action starts."]]
    ]
    function trackInk(audio, tag) {
        return [audio ? teal : ice, "#f4c574", "#f29b79", "#f79fc6", violet, "#87c8ff", "#78dcb3"][tag] ?? text;
    }
    readonly property string mono: Qt.platform.os === "osx" ? "Menlo" : "monospace"
    readonly property string readingFace: ["osx", "windows"].includes(Qt.platform.os) ? "Georgia" : "serif"
    // Names of rooms, films and windows are set like opening titles. Controls stay in the plain face.
    readonly property string titleFace: readingFace
    // Use a perceptual center-unity gain curve (0..4 mapped via sqrt(g)/2 so 100% / 0 dB sits at middle).
    function gainToY(gain, height, pad = 4) {
        const g = Math.max(0, Math.min(4, gain));
        const norm = Math.sqrt(g) / 2;
        return pad + (1 - norm) * Math.max(1, height - 2 * pad);
    }
    function yToGain(y, height, pad = 4) {
        const norm = Math.max(0, Math.min(1, 1 - (y - pad) / Math.max(1, height - 2 * pad)));
        const g = Math.round(400 * norm * norm) / 100;
        return Math.abs(g - 1) <= 0.03 ? 1.0 : g;
    }
    function gainLabel(gain) {
        if (gain <= 0.001)
            return "−∞ dB (0%)";
        const db = 20 * Math.log10(gain);
        return (db >= 0 ? "+" : "") + db.toFixed(1) + " dB  (" + Math.round(gain * 100) + "%)";
    }
    function envelope(ctx, points, unit, offset, width, height, clipGain = 1.0, keySize = 4.5) {
        ctx.clearRect(0, 0, width, height);
        const y = gain => gainToY(gain, height, 4);
        const x = key => key.frame * unit - offset;
        // Subtle dashed unity (0 dB / 100%) reference line centered vertically.
        ctx.save();
        ctx.strokeStyle = "#485261";
        ctx.lineWidth = 1;
        ctx.setLineDash([4, 4]);
        const uy = Math.round(y(1)) + 0.5;
        ctx.beginPath();
        ctx.moveTo(0, uy);
        ctx.lineTo(width, uy);
        ctx.stroke();
        ctx.restore();
        const hasKeys = points && points.length > 0;
        const baseGain = hasKeys ? (points[0]?.gain ?? 1) : (clipGain ?? 1);
        const tailGain = hasKeys ? (points[points.length - 1]?.gain ?? 1) : (clipGain ?? 1);
        ctx.beginPath();
        ctx.moveTo(-offset, y(baseGain));
        if (hasKeys) {
            for (const key of points)
                ctx.lineTo(x(key), y(key.gain));
            ctx.lineTo(Math.max(width, x(points[points.length - 1])), y(tailGain));
        } else {
            ctx.lineTo(width, y(baseGain));
        }
        ctx.strokeStyle = Theme.teal;
        ctx.lineWidth = 2;
        ctx.stroke();
        if (hasKeys) {
            ctx.fillStyle = Theme.keyframe;
            ctx.strokeStyle = Theme.ink;
            ctx.lineWidth = 1;
            for (const key of points) {
                const kx = x(key);
                const ky = y(key.gain);
                ctx.beginPath();
                ctx.moveTo(kx, ky - keySize);
                ctx.lineTo(kx + keySize, ky);
                ctx.lineTo(kx, ky + keySize);
                ctx.lineTo(kx - keySize, ky);
                ctx.closePath();
                ctx.fill();
                ctx.stroke();
            }
        }
    }
    function roomHint(room) {
        return ({
            Story: "Write or dictate the overall direction of your film.",
            Assets: "Build reusable character, place, object and style references.",
            Shots: "Choose a story passage or write a shot, then make or import video.",
            Edit: "Trim clips, arrange the timeline and adjust color or motion.",
            Graphics: "Design animated graphics on their own track, above your clips.",
            Sound: "Place sound effects, balance tracks and adjust individual cues."
        })[room] || room;
    }
    readonly property var panelHints: ({
        viewer: "Play and inspect the picture at the current frame.",
        timeline: "Arrange clips in time. Upper video layers cover lower ones.",
        bin: "Keep source footage, sound and saved takes ready to place in your edit.",
        inspector: "Select a clip to change its timing, color and motion.",
        audio: "Adjust clip volume, auto-level drop-offs, keyframe gain and shape EQ.",
        color: "Adjust the selected picture and read its brightness or color histogram.",
        motion: "Set keyframes for movement, scale and opacity over time.",
        words: "Edit the film by editing its transcript, and add captions.",
        scopes: "See how dark and bright areas are distributed in the current frame.",
        guide: "Practice importing, trimming and exporting a film.",
        mixer: "Set track volume, balance and clip fades.",
        sound: "Choose a sound effect or import audio and place it on the timeline.",
        cues: "Preview, keep and insert sound takes.",
        script: "Keep the full story here. Choose passages for individual shots in Shots.",
        planner: "Set running time and estimated spending before requesting media.",
        assets: "Collect reusable visual references for characters, places and objects.",
        views: "Make, import or replace the individual pictures for one subject.",
        shots: "Create a single shot or plan several from part of your story.",
        direction: "Choose what the camera sees, how long it runs and which model to use.",
        takes: "Review different versions of a shot before adding one to your cut."
    })
    readonly property var actionHints: ({
        "OK": "Dismiss this message.",
        "Stay": "Keep the active project open.",
        "Close anyway": "Close this project. Submitted requests can still be billed.",
        "Manage limits": "Change your spending controls before placing an order.",
        "Request ID…": "Match this job with a receipt in your provider account.",
        "Record charge": "Enter the amount charged by the provider to update the remaining budget.",
        "Record amount": "Save the provider’s actual charge against this project’s budget.",
        "Resume": "Continue an interrupted job from its last saved status.",
        "Connections": "Manage accounts and spending controls.",
        "Back to story": "Return to the full outline without changing the shot board.",
        "Add a reference": "Describe a character, place or object to reuse across shots.",
        "Cancel": "Return without applying this change.",
        "Done": "Close this panel and return to your work.",
        "Close": "Close this panel.",
        "Back": "Return to the previous step.",
        "Next": "Continue to the next step.",
        "Skip": "Leave this guide and keep the current edit.",
        "Skip setup": "Keep working offline. You can add accounts later in Connections.",
        "Change…": "Choose another folder for these files.",
        "Make copy": "Collect source files and edit history in a separate project folder.",
        "Show copy": "Reveal the new project folder on this device.",
        "Create project": "Save a new project in the selected folder.",
        "Add to timeline": "Import this file and place it in your edit.",
        "Verify and relink": "Check that the original matches, then reconnect it to this project.",
        "Apply trim": "Use the new clip boundaries. The original media stays intact.",
        "QuickTime MOV": "Use an MOV file with uncompressed audio.",
        "Share MP4": "Use a widely compatible MP4 with compressed audio.",
        "Export movie": "Render the current cut as a separate video file.",
        "Show in folder": "Reveal the exported movie on this device.",
        "Play movie": "Open the export in your default movie player.",
        "Restore a copy": "Open the saved snapshot in a separate project folder.",
        "Apply limit": "Use the selected limit for locally cached previews.",
        "Clear unused previews": "Recover disk space by removing previews the current edit does not need.",
        "Start ½ second earlier": "Start the sound before the picture changes.",
        "Continue ½ second": "Keep the sound playing after the picture ends.",
        "Apply sound": "Save the new start and end for this audio.",
        "Move clip": "Choose an exact track and time for this clip.",
        "Remove clip": "Remove this clip from the cut. The source stays available.",
        "Set range": "Adjust where this clip starts and ends.",
        "Create copy": "Duplicate this cut so you can try a different edit.",
        "Overwrite": "Place footage over the existing clip at the playhead.",
        "Project folder": "Reveal this project and its saved media.",
        "Import video": "Choose a video from this device.",
        "Choose video": "Start an edit from a movie or sound file on this device.",
        "Add a clip": "Import a movie or sound file into this cut.",
        "Locate original": "Find the missing source file so playback can resume.",
        "Try a sample": "Practice with the included balloon footage.",
        "Trim to 8 seconds": "Shorten the practice clip by two seconds. Undo restores it.",
        "Set duration": "Choose the clip start and length in frames or seconds.",
        "Save your movie": "Choose a movie format and destination for this cut.",
        "Scopes": "Show a graph of brightness or individual red, green and blue levels.",
        "Basic": "Adjust exposure, contrast, temperature, saturation and midtones.",
        "Advanced": "Adjust shadows, highlights, black and white levels and tint.",
        "Warmer": "Apply a warmer color temperature to the selected clip.",
        "Reset color": "Restore neutral color settings for this clip.",
        "Apply blend and fades": "Save how this clip overlaps other images and fades in or out.",
        "Clip": "Adjust timing and placement for the selected clip.",
        "Audio": "Adjust clip volume, level drop-offs, edit gain keyframes and EQ.",
        "Color": "Adjust light and color in the selected picture.",
        "Motion": "Animate position, size and opacity with keyframes.",
        "Words": "Read what is said, cut it from the film by choosing words, and add captions.",
        "All services": "Return to the list of video providers.",
        "All assistants": "Choose a writing or image service.",
        "Installation guide": "Open the provider’s instructions in your browser.",
        "Check again": "Look for newly installed provider clients on this device.",
        "Check key": "Verify access with the provider without ordering a generation.",
        "Turn on & check": "Allow online connections and verify this key without generating media.",
        "Use account": "Use this saved account for future requests to this provider.",
        "Add an account": "Find your provider’s key and save it on this device.",
        "Add another account": "Keep your current connection and link a second account.",
        "Save account": "Save this key securely in your system keychain without starting a generation.",
        "Disconnect": "Remove this connection from Aureon. Your provider subscription remains active.",
        "Start editing": "Close the setup guide and continue into your project.",
        "Save changes": "Keep these edits without starting a generation.",
        "Add only": "Save the description without creating images.",
        "Import": "Choose a file from this device.",
        "Import saved image": "Select the reference image you saved from the other app.",
        "Use this image": "Approve this picture for new shots without changing previous takes.",
        "Delete image": "Remove this picture from new work. Earlier shots keep their original versions.",
        "Discard": "Close this suggestion without changing the project.",
        "Play mix": "Preview all audible audio tracks together.",
        "Pause": "Pause playback at the current frame.",
        "Mute": "Silence this track while keeping its audio in the project.",
        "Solo": "Listen to this track in isolation.",
        "Apply mix": "Save the selected clip’s gain, pan and fades.",
        "Set edges and track": "Adjust when sound starts and stops and choose its track.",
        "Reset": "Clear the selected cue range and start again.",
        "Fit film": "Match the sound duration to the length of this film.",
        "Create sound": "Make a local sound effect for the selected duration.",
        "Review sound request": "Check the sound prompt, destination and estimated cost.",
        "Import audio": "Choose a local sound file for the current timeline.",
        "Keep": "Save a candidate in the project bin.",
        "Insert": "Place the chosen media into your edit.",
        "Kept": "This take is already in the project bin.",
        "Active": "This account is selected for requests to this provider.",
        "Check status": "Ask the provider about this receipt. This does not submit a new generation.",
        "Approve and send": "Submit the described request. The provider may charge your account.",
        "Open Image Playground": "Continue in Apple’s image creator to make this picture.",
        "Create preview": "Create a sample version to check the result.",
        "Play together": "Start both takes together to compare their timing.",
        "Review replacement": "Check the revised timing before replacing this picture.",
        "Show me": "Open the selected control or workspace.",
        "Stop & insert": "Finish dictation and insert the recognized words at the cursor.",
        "Play animation": "Resume the installation demonstration.",
        "Pause animation": "Pause the installation demonstration.",
        "Show disk in Finder": "Reveal the mounted installer disk.",
        "Quit": "Close the app."
    })
    readonly property var adjustments: ({
        "Exposure": "Brighten or darken the entire image.",
        "Contrast": "Increase or reduce the difference between light and dark.",
        "Temperature": "Move left for cooler blues or right for warmer yellows.",
        "Saturation": "Control color intensity. Zero makes the picture grayscale.",
        "Midtone curve": "Lighten or darken middle tones, keeping the extremes in place.",
        "Shadows": "Lift or deepen the darker areas of the picture.",
        "Highlights": "Adjust the brighter areas of the picture.",
        "Black level": "Set the darkest point to deepen blacks or open up detail.",
        "White level": "Adjust the brightest whites in the picture.",
        "Tint · green to magenta": "Correct a green or magenta cast.",
        "Horizontal": "Move the picture left or right.",
        "Vertical": "Move the picture up or down.",
        "Scale": "Change picture size without changing duration.",
        "Opacity": "Reduce opacity to reveal the layer underneath.",
        "Volume": "Change the loudness of the entire sound track.",
        "Pan": "Balance this track between left and right speakers.",
        "Lower under voices": "Automatically lower this track while speech or other tracks play. Set to 0 to turn off.",
        "Caption size": "Make captions larger or smaller.",
        "Clip volume": "Change the loudness of this clip only.",
        "Clip pan": "Place the clip’s sound between the left and right speakers."
    })
    function tip(value) {
        // Tooltips use automatic text formatting by default. Keep filenames,
        // account names and user-provided labels from turning into markup.
        return keys(value).replace(/</g, "‹").replace(/>/g, "›");
    }
    function showTip(anchor: Item, rawText: string, preferBelow: bool, beside: bool) {
        if (!anchor || !anchor.visible || !rawText)
            return;
        const tipPopup = anchor.T.ToolTip.toolTip;
        if (!tipPopup)
            return;
        const formatted = tip(rawText);
        tipPopup.font.pixelSize = 12;
        tipPopup.topPadding = 6;
        tipPopup.bottomPadding = 6;
        tipPopup.leftPadding = 10;
        tipPopup.rightPadding = 10;
        tipPopup.margins = 8;
        tipPopup.closePolicy = Popup.CloseOnEscape | Popup.CloseOnPressOutside;
        const bg = tipPopup.background as Rectangle;
        if (bg) {
            bg.color = Qt.alpha(raised, .98);
            bg.border.color = strongContrast ? focus : Qt.tint(line, "#1cffffff");
            bg.border.width = 1;
            bg.radius = 7;
        }
        const label = tipPopup.contentItem as Text;
        if (label) {
            label.color = text;
            label.wrapMode = Text.WordWrap;
        }
        tipPopup.width = undefined;
        anchor.T.ToolTip.show(formatted, tipDuration);
        const win = anchor.Window.window;
        const cap = win ? Math.min(tipMaxWidth, Math.max(180, win.width - 24)) : tipMaxWidth;
        if (tipPopup.implicitWidth > cap)
            tipPopup.width = cap;
        if (win && win.contentItem) {
            const pos = anchor.mapToItem(win.contentItem, 0, 0);
            const tipW = tipPopup.width;
            const tipH = tipPopup.height;
            const gap = 8;
            if (beside) {
                const fitsLeft = pos.x - tipW - gap >= 8;
                const targetSceneX = fitsLeft
                    ? (pos.x - tipW - gap)
                    : Math.min(win.width - tipW - 8, pos.x + anchor.width + gap);
                const targetSceneY = Math.max(8, Math.min(win.height - tipH - 8, pos.y + (anchor.height - tipH) / 2));
                tipPopup.x = targetSceneX - pos.x;
                tipPopup.y = targetSceneY - pos.y;
                return;
            }
            const spaceBelow = win.height - (pos.y + anchor.height + gap + 8);
            const spaceAbove = pos.y - gap - 8;
            const below = preferBelow ? (spaceBelow >= tipH || spaceBelow >= spaceAbove)
                                      : (spaceAbove < tipH && spaceBelow >= tipH);
            const targetSceneY = below
                ? Math.min(win.height - tipH - 8, pos.y + anchor.height + gap)
                : Math.max(8, pos.y - tipH - gap);
            const targetSceneX = Math.max(8, Math.min(win.width - tipW - 8, pos.x + (anchor.width - tipW) / 2));
            tipPopup.x = targetSceneX - pos.x;
            tipPopup.y = targetSceneY - pos.y;
        }
    }
    function hideTip(anchor: Item) {
        if (anchor && anchor.T.ToolTip.visible)
            anchor.T.ToolTip.hide();
    }
    function keys(text) {
        return Qt.platform.os === "osx" ? text :
                text.replace(/⇧⌘/g, "Ctrl+Shift+").replace(/⌥⌘/g, "Ctrl+Alt+").replace(/⌘/g, "Ctrl+").replace(/⇧/g, "Shift+").replace(/⌥/g, "Alt+")
    }
    readonly property var glyphs: ({
        "text":"M5 6 V4 H19 V6 M12 4 V20 M9 20 H15",
        "box":"M4 6 H20 V18 H4 Z",
        "circle":"M21 12 A9 9 0 1 0 3 12 A9 9 0 1 0 21 12",
        "line":"M4 19 L20 5",
        "path":"M3 18 C8 2 15 22 21 6",
        "image":"M3 5 H21 V19 H3 Z M3 16 L9 10 L14 15 L17 12 L21 16 M15 9 V9.4",
        "particles":"M6 6 V6.4 M17 4 V4.4 M12 10 V10.4 M20 12 V12.4 M4 15 V15.4 M10 18 V18.4 M17 19 V19.4",
        "stop":"M5 5 H19 V19 H5 Z",
        "pencil":"M4 16 L15 5 L19 9 L8 20 L3 21 Z M15 5 L17 3 Q18 2 19 3 L21 5 Q22 6 21 7 L19 9 M4 16 L8 20",
        "mic":"M8 5 A4 4 0 0 1 16 5 V11 A4 4 0 0 1 8 11 Z M5 10 V11 A7 7 0 0 0 19 11 V10 M12 18 V22 M9 22 H15",
        "search":"M17 10 A7 7 0 1 0 3 10 A7 7 0 0 0 17 10 M15 15 L21 21",
        "split":"M12 2 V6 M12 10 V14 M12 18 V22 M7 5 H3 V19 H7 M17 5 H21 V19 H17 M7 9 L10 12 L7 15 M17 9 L14 12 L17 15",
        "blade":"M5 7 H19 V17 H5 Z M5 10 H8 V14 H5 M19 10 H16 V14 H19 M12 2 V22",
        "marker":"M5 4 H19 V21 L12 16 L5 21 Z",
        "magnet":"M4 4 H9 V14 A3 3 0 0 0 15 14 V4 H20 V14 A8 8 0 0 1 4 14 Z M4 8 H9 M15 8 H20",
        "pop":"M13 4 H20 V11 M20 4 L10 14 M9 5 H4 V20 H19 V15",
        "dock":"M20 4 L11 13 M11 6 V13 H18 M7 4 H3 V21 H20 V17",
        "more":"M4 12 A1 1 0 1 0 4.1 12 M12 12 A1 1 0 1 0 12.1 12 M20 12 A1 1 0 1 0 20.1 12",
        "layers":"M2 8 L12 3 L22 8 L12 13 Z M2 12 L12 17 L22 12 M2 16 L12 21 L22 16",
        "copy":"M8 8 H21 V21 H8 Z M16 4 H4 V16",
        "clockwise":"M20 5 V11 H14 M20 11 A8.5 8.5 0 1 0 18 18",
        "spark":"M10 3 Q10 12 2 13 Q10 13 10 22 Q11 13 18 13 Q11 12 10 3 Z M19 2 V8 M16 5 H22",
        "color":"M11 3 A9 9 0 1 0 12 21 Q17 20 14 16 Q12 13 18 13 Q22 13 21 9 Q20 3 11 3 M7 11 V11.5 M11 7 V7.5 M16 8 V8.5",
        "diamond":"M12 3 L21 12 L12 21 L3 12 Z",
        "plus":"M12 5 V19 M5 12 H19",
        "minus":"M5 12 H19",
        "folder":"M2.5 6 Q2.5 4 4.5 4 H9 L11.5 7 H19.5 Q21.5 7 21.5 9 V18 Q21.5 20 19.5 20 H4.5 Q2.5 20 2.5 18 Z M3 10 H21",
        "film":"M3 4 H21 V20 H3 Z M7 4 V20 M17 4 V20 M3 9 H7 M3 15 H7 M17 9 H21 M17 15 H21",
        "video":"M3 7 Q3 5 5 5 H14 Q16 5 16 7 V17 Q16 19 14 19 H5 Q3 19 3 17 Z M16 10 L21 7 V17 L16 14",
        "play":"M6.5 4 L20 12 L6.5 20 Z",
        "pause":"M5 4 H10 V20 H5 Z M14 4 H19 V20 H14 Z",
        "previous":"M5 5 V19 M19 5 L8 12 L19 19 Z",
        "next":"M19 5 V19 M5 5 L16 12 L5 19 Z",
        "back":"M14.5 5 L7.5 12 L14.5 19",
        "forward":"M9 5 L16 12 L9 19",
        "up":"M6 15 L12 9 L18 15",
        "down":"M5 9 L12 16 L19 9",
        "close":"M6 6 L18 18 M6 18 L18 6",
        "check":"M4 12 L9 17 L20 6",
        "undo":"M8 5 L3 10 L8 15 M3 10 H15 C23 10 23 20 15 20 H13",
        "redo":"M16 5 L21 10 L16 15 M21 10 H9 C1 10 1 20 9 20 H11",
        "save":"M4 3 H16 L21 8 V20 Q21 21 20 21 H4 Q3 21 3 20 V4 Q3 3 4 3 Z M8 3 V9 H16 V3 M7 21 V14 H17 V21",
        "export":"M12 15 V3 M7 8 L12 3 L17 8 M4 13 V19 Q4 21 6 21 H18 Q20 21 20 19 V13",
        "import":"M12 3 V15 M7 10 L12 15 L17 10 M4 14 V19 Q4 21 6 21 H18 Q20 21 20 19 V14",
        "layout":"M3 4 H21 V20 H3 Z M3 15 H21 M9 4 V15",
        "info":"M12 2 A10 10 0 1 0 12.01 2 M12 11 V17 M12 7 V7.5",
        "help":"M12 2 A10 10 0 1 0 12.01 2 M9 9 C9 5 15.5 5 15.5 9 C15.5 11.5 12 11 12 14 M12 17 V17.4",
        "guide":"M3 5 Q8 3 12 6 Q16 3 21 5 V19 Q16 17 12 20 Q8 17 3 19 Z M12 6 V20",
        "settings":"M3 7 H8 M12 7 H21 M3 17 H13 M17 17 H21 M12 7 A2 2 0 1 0 8 7 A2 2 0 1 0 12 7 M17 17 A2 2 0 1 0 13 17 A2 2 0 1 0 17 17",
        "trim":"M8 3 H5 V21 H8 M16 3 H19 V21 H16 M9 12 H15 M12 9 L9 12 L12 15",
        "tall":"M4 4 H20 M4 20 H20 M12 8 V16 M9 10 L12 7 L15 10 M9 14 L12 17 L15 14",
        "fit":"M3 4 V20 M21 4 V20 M6 12 H18 M9 9 L6 12 L9 15 M15 9 L18 12 L15 15",
        "expand":"M3 9 V3 H9 M15 3 H21 V9 M21 15 V21 H15 M9 21 H3 V15",
        "collapse":"M3 9 H9 V3 M15 3 V9 H21 M21 15 H15 V21 M9 21 V15 H3",
        "volume":"M3 9 H7 L12 5 V19 L7 15 H3 Z M15.5 9 Q18 12 15.5 15 M18.5 6 Q24 12 18.5 18",
        "muted":"M3 9 H7 L12 5 V19 L7 15 H3 Z M16 10 L21 15 M16 15 L21 10",
        "audio":"M3 11 V13 M7 7 V17 M11 3 V21 M15 6 V18 M19 9 V15 M22 11 V13",
        "locked":"M5 10 H19 V21 H5 Z M8 10 V7 A4 4 0 0 1 16 7 V10 M12 14 V17",
        "unlocked":"M5 10 H19 V21 H5 Z M8 10 V7 A4 4 0 0 1 16 7 M12 14 V17",
        "link":"M9 15 L15 9 M7 11 L4.5 13.5 A4.25 4.25 0 0 0 10.5 19.5 L13 17 M11 7 L13.5 4.5 A4.25 4.25 0 0 1 19.5 10.5 L17 13",
        "unlink":"M9 15 L11 13 M13 11 L15 9 M7 11 L4.5 13.5 A4.25 4.25 0 0 0 10.5 19.5 L13 17 M11 7 L13.5 4.5 A4.25 4.25 0 0 1 19.5 10.5 L17 13 M4 4 L8 8 M16 16 L20 20",
        "fade":"M3 19 Q9 5 21 5 M3 19 H21",
        "dissolve":"M3 19 L21 5 M3 5 L21 19 M3 5 V19 M21 5 V19",
        "extend":"M4 6 V18 M12 6 V18 M12 12 H21 M17 8 L21 12 L17 16 M8 12 H4",
        "mend":"M3 12 Q6 6 9 12 T15 12 M15 12 Q17 8 19 10 M21 4 V10 M18 7 H24 M4 19 H20",
        "trash":"M3 6 H21 M9 6 V3 H15 V6 M5.5 6 L7 21 H17 L18.5 6 M10 10 V17 M14 10 V17",
        "clock":"M12 2 A10 10 0 1 0 12.01 2 M12 6 V12 L16 14",
        "keyboard":"M2 5 H22 V19 H2 Z M5.5 9 H6 M9.5 9 H10 M14 9 H14.5 M18 9 H18.5 M5.5 12 H6 M9.5 12 H10 M14 12 H14.5 M18 12 H18.5 M8 15.5 H16",
        "arrow":"M4 12 H20 M14 6 L20 12 L14 18",
        "disk":"M3 14 L6 5 H18 L21 14 V19 H3 Z M3 14 H21 M16 16.5 H17",
        "alert":"M12 3 L22 20 H2 Z M12 9 V13 M12 16 V16.4",
        "home":"M3 10 L12 3 L21 10 V20 H15 V14 H9 V20 H3 Z",
        "edit":"M4 5 H20 V10 H4 Z M4 14 H12 V19 H4 Z M16 14 H20 V19 H16 Z M9 2 V22"
    })
}
