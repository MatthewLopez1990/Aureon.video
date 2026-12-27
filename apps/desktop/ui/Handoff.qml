pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Dialogs as File
import QtQuick.Layouts

// Take the cut to another editor, a reviewer or a video page. Only a list or a page is saved, never footage.
Sheet {
    id: sheet
    objectName: "handoffSheet"
    required property var shell
    readonly property var formats: [
        { key: "otio", name: "Timeline", file: "timeline", suffix: "otio", filter: "OpenTimelineIO", needs: "clip",
          use: "Move the whole edit to another editor.",
          carries: "Every picture and sound track, with names, trims, gaps, dissolves, crossfades, speed changes and markers. The program starts at 00:00:00:00.",
          limits: "For apps that open OpenTimelineIO files. Relink the footage there. Color, motion, graphics and captions stay behind. Level, pan and any fade that meets another clip are only noted inside the file, with a list of what was left out." },
        { key: "edl", name: "EDL", file: "EDL", suffix: "edl", filter: "CMX3600 edit list", needs: "clip",
          use: "Rebuild the picture edit in another editor.",
          carries: "Shots, gaps and dissolves on V1, with file names and source timecode. The program starts at 01:00:00:00.",
          limits: "V1 only, at 23.976, 24, 25, 29.97 or 30 fps. Every V1 shot must match the cut’s frame rate and play at 100%. Files with drop-frame timecode or a variable frame rate are refused. Sound, upper tracks, color, motion, fades and graphics stay behind." },
        { key: "clips", name: "Clip list", file: "clips", suffix: "csv", filter: "Spreadsheet", needs: "clip",
          use: "Check or log every picture and sound event.",
          carries: "All tracks, with program and source times, speed, transitions, fades, level and pan.",
          limits: "For reading. It does not rebuild the edit. Color, motion and level changes inside a clip are not listed." },
        { key: "markers", name: "Markers", file: "markers", suffix: "csv", filter: "Spreadsheet", needs: "marker",
          use: "Share a cue list for notes, music or effects.",
          carries: "Each marker’s name, color, timecode, seconds and frame, with the picture showing there.",
          limits: "Name your cues in Markers and chapters before export. You can add more notes in the spreadsheet." },
        { key: "chapters", name: "Chapters", file: "chapters", suffix: "txt", filter: "Text", needs: "marker",
          use: "Paste chapters into a video description.",
          carries: "A start at 0:00 and one chapter per marker, using the marker name or a clip label where available.",
          limits: "Needs at least three chapters of 10 seconds or more. Check the names before you publish." },
        { key: "media", name: "Media list", file: "media", suffix: "csv", filter: "Spreadsheet", needs: "clip",
          use: "Gather the right files to send with a timeline or EDL.",
          carries: "Every file in the project, whether this cut uses it, its size, rate, start timecode and checksum.",
          limits: "The files themselves are not copied. Copies inside the project folder have coded names, shown in the list." },
        { key: "review", name: "Review page", file: "review", suffix: "html", filter: "Web page", needs: "clip",
          use: "Read or print the whole edit with room for notes.",
          carries: "A map of the tracks with markers, clips, graphics and files. It opens in any browser without a connection.",
          limits: "No pictures, sound or playback. Notes are for paper and do not come back into the project." }
    ]
    property int picked: 0
    readonly property var format: formats[picked]
    readonly property string blocked: !Studio.clipCount ? "Add a clip to the timeline first."
        : format.needs === "marker" && !Studio.markers.length ? "Add a marker to the timeline first." : ""
    // The version of the cut that was open when the file was named.
    property string cut: ""
    title: "Hand off this cut"
    width: Math.min(700, parent.width - 36)
    readonly property bool wide: width >= 600

    function version() {
        return [Studio.folder, Studio.sequenceId, Studio.revision].join("|");
    }
    function show() {
        if (!Studio.clipCount) {
            shell.tell("Add a clip to the timeline first.");
            return;
        }
        Studio.player.pause();
        open();
    }
    function choose() {
        if (blocked || Studio.busy)
            return;
        const current = Studio.sequenceList.find(item => item.id === Studio.sequenceId);
        const name = [Studio.title, current ? current.title : "", format.file, "r" + Studio.revision].filter(part => !!part).join(" - ");
        const safe = name.replace(/[\/\\:*?"<>|\x00-\x1f]/g, "-").slice(0, 120);
        cut = version();
        target.key = format.key;
        target.defaultSuffix = format.suffix;
        target.nameFilters = [format.filter + " (*." + format.suffix + ")"];
        target.selectedFile = Studio.movieFolder(Studio.suggestedMovie()) + "/" + encodeURIComponent(safe + "." + format.suffix);
        target.open();
    }
    function save(file, key) {
        if (cut !== version()) {
            shell.tell("The cut changed while you chose a place. Nothing was saved. Try again.");
            return;
        }
        if (Studio.busy) {
            shell.tell("Aureon is still working. Nothing was saved. Try again in a moment.");
            return;
        }
        close();
        Studio.writeHandoff(file, key);
    }
    Connections {
        target: Studio
        enabled: sheet.visible
        function onChanged() {
            if (!Studio.editing)
                sheet.close();
        }
    }
    File.FileDialog {
        id: target
        objectName: "handoffTarget"
        property string key: ""
        title: "Save the handoff file"
        fileMode: File.FileDialog.SaveFile
        // An existing file is never replaced, so do not offer to.
        options: File.FileDialog.DontConfirmOverwrite
        onAccepted: sheet.save(selectedFile, key)
    }

    component Part: RowLayout {
        id: part
        required property string name
        required property string detail
        required property string glyph
        property color tone: Theme.secondary
        Layout.fillWidth: true
        spacing: 11
        Glyph {
            Layout.alignment: Qt.AlignTop
            name: part.glyph
            ink: part.tone
            size: 16
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            LabelText {
                text: part.name
                font.weight: Font.DemiBold
            }
            SetupNote {
                text: part.detail
                font.pixelSize: 12
                lineHeight: 1.25
            }
        }
    }

    ColumnLayout {
        width: parent.width
        spacing: 13
        GridLayout {
            Layout.fillWidth: true
            columns: sheet.wide ? 2 : 1
            columnSpacing: 16
            rowSpacing: 13
            GridLayout {
                Layout.fillWidth: !sheet.wide
                Layout.preferredWidth: sheet.wide ? 194 : -1
                Layout.alignment: Qt.AlignTop
                columns: sheet.wide ? 1 : sheet.width < 420 ? 2 : 3
                columnSpacing: 4
                rowSpacing: 4
                Repeater {
                    model: sheet.formats
                    Tool {
                        id: pick
                        required property var modelData
                        required property int index
                        objectName: "handoff_" + modelData.key
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        text: modelData.name
                        hint: modelData.use
                        quiet: true
                        active: sheet.picked === index
                        Accessible.role: Accessible.RadioButton
                        Accessible.checkable: true
                        Accessible.checked: active
                        onClicked: sheet.picked = index
                        contentItem: RowLayout {
                            LabelText {
                                Layout.fillWidth: true
                                text: pick.text
                                font: pick.font
                                color: pick.tint
                            }
                            LabelText {
                                text: "." + pick.modelData.suffix
                                font.family: Theme.mono
                                font.pixelSize: 11
                                color: pick.active ? Theme.gold : Theme.muted
                            }
                        }
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                implicitHeight: Math.max(sheet.wide ? 276 : 0, sheetOfFormat.implicitHeight + 36)
                radius: 10
                color: Theme.surround
                border.color: Theme.line
                ColumnLayout {
                    id: sheetOfFormat
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 18
                    spacing: 15
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 5
                        LabelText {
                            objectName: "handoffUse"
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            font.pixelSize: 17
                            font.weight: Font.DemiBold
                            text: sheet.format.use
                        }
                        LabelText {
                            text: sheet.format.filter
                            font.pixelSize: 12
                            color: Theme.gold
                        }
                    }
                    Part {
                        name: "What it carries"
                        detail: sheet.format.carries
                        glyph: "check"
                        tone: Theme.teal
                    }
                    Part {
                        name: "What to know"
                        detail: sheet.format.limits
                        glyph: "info"
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 9
            Glyph {
                Layout.alignment: Qt.AlignTop
                name: "locked"
                size: 15
            }
            SetupNote {
                objectName: "handoffPrivacy"
                text: "File, clip and project names are included. Account keys and folder locations on this device are not."
                font.pixelSize: 12
            }
        }
        RowLayout {
            visible: !!sheet.blocked
            Layout.fillWidth: true
            spacing: 9
            Glyph {
                name: "alert"
                ink: Theme.caution
                size: 15
            }
            SetupNote {
                objectName: "handoffBlocked"
                text: sheet.blocked
                color: Theme.caution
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
        Item { Layout.fillWidth: true }
        Tool {
            objectName: "saveHandoff"
            primary: true
            glyph: "export"
            text: "Save " + sheet.format.name + "…"
            hint: "Choose where to save it. The cut does not change."
            enabled: !sheet.blocked && !Studio.busy
            onClicked: sheet.choose()
        }
    }
}
