pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

// The last look before a film goes out. Nothing here changes the cut by itself.
Sheet {
    id: sheet
    objectName: "filmCheckSheet"
    required property var shell
    readonly property var report: Studio.filmCheck
    readonly property var findings: report.findings || []
    readonly property string summary: report.running ? "Checking the film…  " + (report.percent || 0) + "%"
        : report.issue ? report.issue
        : !report.findings ? ""
        : findings.length ? findings.length + (findings.length > 1 ? " things to look at" : " thing to look at")
        : "No problems found"
    title: "Check film"
    width: Math.min(600, parent.width - 36)
    readonly property bool clean: !!report.findings && !findings.length && !report.issue
    readonly property color tone: clean ? Theme.teal : report.running ? Theme.secondary : Theme.caution
    readonly property var moments: findings.slice(0, 40).filter(finding => !finding.whole)
    readonly property bool heard: report.loudness > -70
    readonly property var marks: ({ motion: "mend", black: "film", blink: "film", clipping: "volume", loudness: "volume" })
    onOpened: Studio.checkFilm()
    function show(at) {
        Studio.player.pause();
        Studio.player.seek(at);
        close();
    }
    // The sheet stays open. Any change to the cut starts a new check of it.
    function repair(finding) {
        Studio.player.pause();
        if (!finding.whole) Studio.player.seek(finding.at);
        Studio.applyFinding(finding.fix.token);
    }
    Connections {
        target: Studio
        enabled: sheet.visible
        function onFilmChecked() { if (!Studio.filmCheck.running && !Studio.filmCheck.findings) Studio.checkFilm(); }
    }
    ColumnLayout {
        width: parent.width
        spacing: 12
        RowLayout {
            Layout.fillWidth: true
            spacing: 14
            Rectangle {
                visible: !!sheet.summary
                implicitWidth: 40
                implicitHeight: 40
                radius: 20
                color: Qt.alpha(sheet.tone, .1)
                border.color: Qt.alpha(sheet.tone, .45)
                Glyph {
                    anchors.centerIn: parent
                    name: sheet.clean ? "check" : sheet.report.running ? "search" : "alert"
                    ink: sheet.tone
                    size: 19
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                SetupNote {
                    objectName: "filmCheckSummary"
                    text: sheet.summary
                    color: sheet.clean ? Theme.teal : Theme.text
                    font.pixelSize: 17
                    font.weight: Font.DemiBold
                }
                SetupNote {
                    visible: sheet.findings.length > 0
                    text: "Each fix can be undone."
                    font.pixelSize: 12
                }
            }
            // The level of the whole mix, on a scale with the usual level of online video.
            ColumnLayout {
                visible: sheet.heard
                Layout.fillWidth: false
                Layout.preferredWidth: 172
                spacing: 5
                Accessible.role: Accessible.StaticText
                Accessible.name: "Loudness of the whole mix: " + level.text
                RowLayout {
                    Layout.fillWidth: true
                    LabelText {
                        Layout.fillWidth: true
                        text: "Whole mix"
                        font.pixelSize: 11
                        color: Theme.secondary
                    }
                    LabelText {
                        id: level
                        text: Number(sheet.report.loudness || 0).toFixed(1).replace("-", "−") + " LUFS"
                        font.family: Theme.mono
                        font.pixelSize: 12
                    }
                }
                Item {
                    id: scale
                    function spot(value) { return Math.max(0, Math.min(1, (value + 36) / 36)) * width; }
                    Layout.fillWidth: true
                    implicitHeight: 10
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width
                        height: 4
                        radius: 2
                        color: Theme.hover
                    }
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: scale.spot(sheet.report.loudness || -36)
                        height: 4
                        radius: 2
                        color: Theme.teal
                    }
                    Rectangle { x: scale.spot(-14) - 1; width: 2; height: parent.height; radius: 1; color: Theme.text }
                    Hint { text: "The white line is −14 LUFS, where most online video plays." }
                }
            }
        }
        Rectangle {
            visible: !!sheet.report.running
            Layout.fillWidth: true
            implicitHeight: 4
            radius: 2
            color: Theme.hover
            Rectangle {
                width: parent.width * Math.min(1, (sheet.report.percent || 0) / 100)
                height: parent.height
                radius: 2
                color: Theme.gold
            }
        }
        // The whole film from left to right, with a line at every moment to look at.
        Rectangle {
            id: reel
            visible: sheet.moments.length > 0 && Studio.duration > 0
            Layout.fillWidth: true
            implicitHeight: 30
            radius: 6
            color: Theme.surround
            border.color: Theme.line
            Accessible.ignored: true
            Hint { text: "The whole film, from start to end. Each line is a moment to look at." }
            Repeater {
                model: 2
                Row {
                    required property int index
                    x: 7
                    y: index ? reel.height - 6 : 3
                    spacing: 6
                    Repeater {
                        model: Math.max(0, Math.floor((reel.width - 8) / 12))
                        Rectangle { width: 6; height: 3; radius: 1; color: Theme.hover }
                    }
                }
            }
            Repeater {
                model: reel.visible ? sheet.moments : []
                Rectangle {
                    required property var modelData
                    x: 6 + (reel.width - 14) * Math.min(1, modelData.at / Studio.duration)
                    y: 8
                    width: 2
                    height: reel.height - 16
                    radius: 1
                    color: Theme.caution
                }
            }
        }
        ColumnLayout {
            visible: sheet.findings.length > 0
            Layout.fillWidth: true
            spacing: 0
            Repeater {
                model: sheet.findings.slice(0, 40)
                ColumnLayout {
                    id: row
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true
                    spacing: 0
                    Rectangle {
                        visible: row.index > 0
                        Layout.fillWidth: true
                        implicitHeight: 1
                        color: Theme.soft
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 11
                        Layout.bottomMargin: 11
                        spacing: 8
                        Rectangle {
                            Layout.alignment: Qt.AlignTop
                            Layout.rightMargin: 6
                            implicitWidth: 34
                            implicitHeight: 34
                            radius: 8
                            color: Qt.alpha(Theme.caution, .1)
                            Glyph {
                                anchors.centerIn: parent
                                name: sheet.marks[row.modelData.kind] || "alert"
                                ink: Theme.caution
                                size: 17
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3
                            LabelText {
                                Layout.fillWidth: true
                                text: row.modelData.text
                                wrapMode: Text.Wrap
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                            SetupNote {
                                text: row.modelData.advice
                                font.pixelSize: 12
                            }
                            LabelText {
                                text: row.modelData.whole ? "Whole film" : row.modelData.time
                                font.family: row.modelData.whole ? sheet.font.family : Theme.mono
                                font.pixelSize: 11
                                color: row.modelData.whole ? Theme.muted : Theme.caution
                            }
                        }
                        Tool {
                            objectName: "showFinding" + row.index
                            visible: !row.modelData.whole
                            small: true
                            quiet: true
                            text: "Show"
                            hint: "Move the playhead to this moment."
                            onClicked: {
                                const {clip, at} = row.modelData;
                                if (clip)
                                    Studio.selectClip(clip);
                                sheet.show(at);
                            }
                        }
                        Tool {
                            objectName: "fixFinding" + row.index
                            visible: row.modelData.kind === "motion"
                            small: true
                            text: "Fix…"
                            enabled: !Studio.busy && !Studio.readOnly
                            onClicked: {
                                const clip = row.modelData.clip;
                                sheet.show(row.modelData.at);
                                Studio.selectClip(clip);
                                sheet.shell.dialogs.fixShot(clip);
                            }
                        }
                        Tool {
                            objectName: "levelFinding" + row.index
                            visible: row.modelData.kind === "loudness"
                            small: true
                            text: (sheet.report.loudness || 0) < -14 ? "Turn up" : "Turn down"
                            hint: "Bring the whole mix as close to −14 LUFS as its peaks allow, with the limiter on. The balance between clips stays. Undo brings it back."
                            enabled: !Studio.busy && !Studio.readOnly
                            onClicked: Studio.matchLoudness()
                        }
                        Tool {
                            objectName: "limitFinding" + row.index
                            visible: row.modelData.kind === "clipping" && !Studio.limiting
                            small: true
                            text: "Use limiter"
                            hint: "Turn on the mix limiter. Undo turns it off."
                            enabled: !Studio.busy && !Studio.readOnly
                            onClicked: Studio.limitMix()
                        }
                        Tool {
                            objectName: "applyFinding" + row.index
                            visible: !!row.modelData.fix.label
                            small: true
                            text: row.modelData.fix.label || ""
                            hint: "Fix this in the timeline. Undo brings it back."
                            enabled: !Studio.busy && !Studio.readOnly
                            onClicked: sheet.repair(row.modelData)
                        }
                    }
                }
            }
        }
        SetupNote {
            text: "Looks at motion, joins and black frames, at titles and tracks, at clicks, holes and levels in the sound, and at how the movie will export."
            color: Theme.muted
            font.pixelSize: 12
        }
        SetupNote {
            visible: sheet.findings.length > 40
            text: "and " + (sheet.findings.length - 40) + " more"
        }
    }
    sheetFooter: RowLayout {
        width: parent.width
        Tool {
            text: "Close"
            quiet: true
            onClicked: sheet.close()
        }
        Item { Layout.fillWidth: true }
        Tool {
            objectName: "exportFromCheck"
            text: "Export movie…"
            glyph: "export"
            primary: true
            enabled: Studio.ready && !Studio.exporting
            onClicked: {
                sheet.close();
                sheet.shell.dialogs.exportDialog();
            }
        }
    }
}
