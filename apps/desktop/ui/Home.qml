pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: home
    required property var shell
    readonly property bool compact: height < 740
    readonly property bool returning: Studio.recent.length > 0
    property int cacheRevision: 0
    Connections {
        target: Studio
        function onCacheChanged() { home.cacheRevision++ }
    }
    readonly property int gutter: Math.round(Math.max(36, width * .05, (width - 1760) * .5))
    readonly property url artwork: "qrc:/brand/poster.jpg"
    readonly property bool previewRain: (example.hovered || example.visualFocus) && !Theme.stillInterface
    readonly property bool showingRain: previewRain && rain.status === Image.Ready
    function veil(strength) {
        return Qt.alpha(Theme.surround, strength);
    }

    // The still runs under the title bar and dissolves into the window on its left and lower edges.
    Item {
        id: still
        x: Math.round(Math.max(230, home.width * .2))
        width: home.width - x
        height: Math.round(shelf.y + (home.returning ? 24 : shelf.height * .5))
        Image {
            objectName: "practiceArt"
            anchors.fill: parent
            source: home.artwork
            fillMode: Image.PreserveAspectCrop
            horizontalAlignment: Image.AlignLeft
            verticalAlignment: Image.AlignTop
            clip: true
            mipmap: true
            asynchronous: true
        }
        // Both sample buttons still open their projects directly. Focus lets a
        // visitor see the other film without writing a project or loading a movie.
        Image {
            id: rain
            anchors.fill: parent
            source: home.previewRain ? "qrc:/films/rain-wide.webp" : ""
            fillMode: Image.PreserveAspectCrop
            clip: true
            mipmap: true
            asynchronous: true
            opacity: home.showingRain ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.feedbackMs } }
        }
        Rectangle {
            width: parent.width * .36
            height: parent.height
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: home.veil(1) }
                GradientStop { position: .12; color: home.veil(.98) }
                GradientStop { position: .26; color: home.veil(.87) }
                GradientStop { position: .42; color: home.veil(.62) }
                GradientStop { position: .58; color: home.veil(.33) }
                GradientStop { position: .76; color: home.veil(.1) }
                GradientStop { position: 1; color: home.veil(0) }
            }
        }
        Rectangle {
            width: parent.width
            height: 150
            gradient: Gradient {
                GradientStop { position: 0; color: home.veil(.86) }
                GradientStop { position: .42; color: home.veil(.58) }
                GradientStop { position: .75; color: home.veil(.18) }
                GradientStop { position: 1; color: home.veil(0) }
            }
        }
        Rectangle {
            width: parent.width
            anchors.bottom: parent.bottom
            height: parent.height * .62
            gradient: Gradient {
                GradientStop { position: 0; color: home.veil(0) }
                GradientStop { position: .22; color: home.veil(.14) }
                GradientStop { position: .5; color: home.veil(.56) }
                GradientStop { position: .78; color: home.veil(.9) }
                GradientStop { position: 1; color: home.veil(1) }
            }
        }
    }
    MouseArea {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 56
        acceptedButtons: Qt.LeftButton
        onPressed: home.shell.startSystemMove()
        onDoubleClicked: home.shell.toggleWindowZoom()
    }
    RowLayout {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: Math.max(home.gutter, home.shell.trafficLightInset > 0 ? home.shell.trafficLightInset + 10 : 0)
        anchors.rightMargin: home.gutter - 9
        anchors.topMargin: home.shell.macUnifiedTitlebar ? (home.compact ? 4 : 10) : (home.compact ? 10 : 20)
        height: 52
        spacing: 8
        Image {
            Layout.preferredWidth: home.width < 970 ? 142 : 178
            Layout.preferredHeight: 52
            Layout.leftMargin: home.width < 970 ? -5 : -15 // The artwork has clear space around the mark.
            fillMode: Image.PreserveAspectFit
            source: "qrc:/brand/logo.png"
            sourceSize.width: 520
            mipmap: true
            Accessible.name: "Aureon.video"
            Accessible.role: Accessible.Graphic
        }
        LabelText {
            objectName: "betaLabel"
            Layout.leftMargin: -18 // Sit beside the name, inside the artwork's clear space.
            text: "beta"
            color: Theme.gold
            font.pixelSize: home.width < 970 ? 14 : 17
            font.weight: Font.DemiBold
        }
        Item {
            Layout.fillWidth: true
        }
        Tool {
            objectName: "homeConnections"
            glyph: "link"
            text: Film.setupNeeded ? "Set up video & AI" : "Connections"
            active: Film.setupNeeded
            quiet: !Film.setupNeeded
            tint: Film.setupNeeded ? Theme.gold : Theme.text
            hint: "Connect video services and writing subscriptions"
            onClicked: home.shell.production.connectAccounts()
        }
        Tool {
            objectName: "homeTutorial"
            text: "Tutorials"
            glyph: "guide"
            quiet: true
            tint: Theme.text
            hint: "Follow a guided edit or learn how to make a film with AI."
            onClicked: home.shell.showTutorials()
        }
        Tool {
            visible: home.width >= 900
            text: Theme.keys("Find a tool   ⌘K")
            hint: "Search for an editor action or panel.  ⌘K"
            glyph: "search"
            quiet: true
            tint: Theme.text
            onClicked: home.shell.findTool()
        }
        Tool {
            objectName: "homeHelp"
            glyph: "help"
            hint: "Open tutorials, settings, shortcuts and version information."
            quiet: true
            tint: Theme.text
            onClicked: home.shell.helpMenu.popup(this, width - 180, height + 4)
            Rectangle {
                objectName: "updateDot"
                visible: home.shell.releaseChecker.ready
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

    // Both columns stand on the same line, like a title card over its frame.
    ColumnLayout {
        id: opening
        anchors.left: parent.left
        anchors.leftMargin: home.gutter
        anchors.bottom: shelf.top
        anchors.bottomMargin: home.compact ? 26 : 48
        width: home.compact || home.width < 1200 ? 290 : 340
        spacing: 10
        LabelText {
            Layout.leftMargin: home.compact ? -1 : -3
            text: "Projects"
            font.pixelSize: home.compact ? 46 : 68
            font.family: Theme.titleFace
            font.letterSpacing: home.compact ? -.8 : -1.6
        }
        LabelText {
            Layout.fillWidth: true
            Layout.bottomMargin: home.compact ? 8 : 18
            text: "Plan a film from the first line, or go straight to your footage."
            color: Theme.secondary
            font.pixelSize: home.compact ? 14 : 16
            wrapMode: Text.WordWrap
            lineHeight: 1.25
        }
        Tool {
            objectName: "newProject"
            Layout.fillWidth: true
            implicitHeight: home.compact ? 44 : 50
            primary: true
            text: "New project"
            glyph: "plus"
            font.pixelSize: 15
            hint: "Start with a story outline and optional AI tools.  ⌘N"
            onClicked: home.shell.dialogs.newProject()
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Tool {
                objectName: "footageProject"
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.minimumWidth: implicitWidth
                implicitHeight: 40
                text: "Start in Edit"
                hint: "Open a blank timeline for your footage, skipping story and AI planning."
                glyph: "film"
                onClicked: home.shell.dialogs.newProject(false)
            }
            Tool {
                objectName: "openProject"
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.minimumWidth: implicitWidth
                implicitHeight: 40
                text: "Open project"
                glyph: "folder"
                hint: "Open a project folder  ⌘O"
                onClicked: home.shell.dialogs.openProject()
            }
        }
    }
    ColumnLayout {
        anchors.right: parent.right
        anchors.rightMargin: home.gutter - 13
        anchors.bottom: opening.bottom
        spacing: 4
        LabelText {
            objectName: "practiceName"
            text: home.showingRain ? "Before the Rain" : "Golden Hour"
            font.pixelSize: home.compact ? 22 : 28
            font.family: Theme.titleFace
        }
        LabelText {
            text: home.showingRain ? "Explore the shots and mix  ·  12 seconds" :
                  home.width > 1090 ? "Practice a trim and export  ·  10 seconds" : "10-second walkthrough"
            color: Theme.text
            opacity: .82
        }
        RowLayout {
            Layout.topMargin: 10
            spacing: 6
            Tool {
                id: trySample
                objectName: "trySample"
                tipBelow: true
                text: "Try a sample"
                hint: "Practice with a ten-second film on this device. No account or credits required."
                glyph: "play"
                iconSize: 16
                implicitHeight: 40
                onClicked: Studio.trySample()
                font.weight: Font.DemiBold
                tint: Theme.ink
                background: Rectangle {
                    color: trySample.down ? Theme.secondary : trySample.hovered ? "white" : Theme.text
                    radius: trySample.rounding
                    border.width: trySample.visualFocus ? 3 : 0
                    border.color: Theme.gold
                }
            }
            Tool {
                id: example
                objectName: "exampleButton"
                text: home.width < 1050 ? "Example film" : "Explore example"
                tipBelow: true
                glyph: "film"
                quiet: true
                tint: Theme.text
                implicitHeight: 40
                hint: "Open Before the Rain with its shots, assets and sound mix"
                onClicked: Studio.example()
            }
        }
    }

    Item {
        id: shelf
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: home.gutter
        anchors.rightMargin: home.gutter
        anchors.bottomMargin: home.returning ? 8 : (home.compact ? 24 : 44)
        height: home.returning ? recents.y + recents.height : (home.compact ? 92 : 124)

        // A viewfinder frame marks where a file can land.
        Item {
            visible: !home.returning
            anchors.fill: parent
            Repeater {
                model: 4
                Item {
                    id: corner
                    required property int index
                    readonly property bool onRight: index % 2 === 1
                    readonly property bool low: index > 1
                    width: 18
                    height: 18
                    x: onRight ? parent.width - width : 0
                    y: low ? parent.height - height : 0
                    Rectangle {
                        width: parent.width
                        height: 1.5
                        y: corner.low ? parent.height - height : 0
                        color: Theme.secondary
                    }
                    Rectangle {
                        width: 1.5
                        height: parent.height
                        x: corner.onRight ? parent.width - width : 0
                        color: Theme.secondary
                    }
                }
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: home.compact ? 26 : 36
                anchors.rightMargin: home.compact ? 26 : 36
                spacing: 14
                Glyph {
                    name: "film"
                    size: 24
                    ink: Theme.trackInk(false, 0)
                }
                Glyph {
                    name: "audio"
                    size: 24
                    ink: Theme.trackInk(true, 0)
                }
                ColumnLayout {
                    Layout.leftMargin: 8
                    spacing: 5
                    LabelText {
                        text: "Drop a movie or sound file here"
                        font.pixelSize: 16
                        font.weight: Font.Medium
                    }
                    LabelText {
                        text: "Phone and camera clips  ·  up to 36 minutes"
                        color: Theme.secondary
                    }
                }
                Item {
                    Layout.fillWidth: true
                }
                Tool {
                    objectName: "chooseVideo"
                    text: "Choose video"
                    glyph: "import"
                    implicitHeight: 40
                    onClicked: home.shell.dialogs.pick(false)
                }
            }
        }

        RowLayout {
            id: shelfTitle
            visible: home.returning
            width: parent.width
            height: 32
            LabelText {
                text: "Recent projects"
                font.weight: Font.DemiBold
                font.pixelSize: 17
            }
            Item {
                Layout.fillWidth: true
            }
            Tool {
                objectName: "toggleProjectPreviews"
                text: home.shell.prefs.showProjectPosters ? "Hide previews" : "Show previews"
                hint: "Use cached frames to skim recent projects. Turn off to hide the pictures."
                glyph: "image"
                quiet: true
                small: true
                active: !home.shell.prefs.showProjectPosters
                onClicked: home.shell.prefs.showProjectPosters = !home.shell.prefs.showProjectPosters
            }
            Tool {
                objectName: "importVideo"
                Layout.rightMargin: -padding
                text: "Import video"
                glyph: "import"
                quiet: true
                small: true
                onClicked: home.shell.dialogs.pick(false)
            }
        }
        GridView {
            id: recents
            readonly property int columns: count > 3 && shelf.width >= 980 ? 2 : 1
            readonly property int gap: columns === 2 ? 36 : 0
            readonly property int rows: Math.ceil(count / columns)
            y: shelfTitle.height + 8
            width: parent.width + gap
            height: Math.min(rows * cellHeight + bottomMargin, Math.round(home.height * (home.compact ? .33 : .36)))
            bottomMargin: home.compact ? 4 : 20
            cellWidth: Math.floor(width / columns)
            cellHeight: 74
            clip: true
            visible: count > 0
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            model: Studio.recent
            ScrollBar.vertical: ScrollBar {}
            delegate: Item {
                id: recent
                required property var modelData
                required property int index
                width: recents.cellWidth - recents.gap
                height: recents.cellHeight
                Rectangle {
                    height: 1
                    width: parent.width
                    color: Theme.line
                }
                Button {
                    id: recentButton
                    objectName: "recent" + recent.index
                    anchors.fill: parent
                    anchors.topMargin: 1
                    anchors.rightMargin: 44
                    leftPadding: 0
                    topPadding: 0
                    bottomPadding: 0
                    Accessible.name: "Open " + recent.modelData.title
                    readonly property string location: Studio.localPath(recent.modelData.folder)
                    readonly property string detail: {
                        const file = recent.modelData;
                        const sameTitle = Studio.recent.some((p, i) => i !== recent.index && p.title === file.title);
                        if (sameTitle || file.clips === undefined) return location;
                        const folder = location.replace(/\\/g, "/").split("/").slice(-2, -1).join("");
                        const pieces = [];
                        if (file.clips) pieces.push(file.clips + (file.clips === 1 ? " clip" : " clips"));
                        if (file.cuts > 1) pieces.push(file.cuts + " cuts");
                        if (folder) pieces.push(folder);
                        return pieces.join("   ·   ") || location;
                    }
                    Accessible.description: location
                    readonly property var covers: recent.modelData.covers || []
                    readonly property int previewIndex: skim.hovered && covers.length > 1 ?
                        Math.max(0, Math.min(covers.length - 1, Math.floor(skim.point.position.x * covers.length / width))) : 0
                    HoverHandler {
                        id: skim
                        enabled: home.shell.prefs.showProjectPosters && !Theme.stillInterface
                        blocking: false
                    }
                    Hint { text: "Open " + recentButton.location }
                    focusPolicy: Qt.TabFocus
                    onClicked: Studio.openProject(recent.modelData.folder)
                    onVisualFocusChanged: if (visualFocus)
                        recents.positionViewAtIndex(recent.index, GridView.Contain)
                    background: Rectangle {
                        color: recentButton.down ? Theme.hover : recentButton.hovered ? Theme.tools : "transparent"
                    }
                    // Drawn over the still so the whole ring stays visible.
                    Rectangle {
                        z: 1
                        anchors.fill: parent
                        visible: recentButton.visualFocus
                        color: "transparent"
                        border.width: 2
                        border.color: Theme.focus
                    }
                    contentItem: RowLayout {
                        spacing: 18
                        Rectangle {
                            implicitWidth: 100
                            implicitHeight: 56
                            gradient: Gradient {
                                GradientStop { position: 0; color: Theme.raised }
                                GradientStop { position: 1; color: Theme.tools }
                            }
                            border.width: 1
                            border.color: Theme.line
                            Glyph {
                                anchors.centerIn: parent
                                visible: !photo.hasPicture
                                name: "film"
                                size: 20
                                ink: Theme.muted
                            }
                            Image {
                                id: photo
                                objectName: "projectPoster" + recent.index
                                anchors.fill: parent
                                property url loadedProject
                                onStatusChanged: if (status === Image.Ready) loadedProject = recent.modelData.folder
                                retainWhileLoading: loadedProject === recent.modelData.folder
                                readonly property bool hasPicture: (status === Image.Ready && sourceSize.width > 1)
                                                                   || (status === Image.Loading && retainWhileLoading)
                                visible: hasPicture
                                cache: false
                                source: {
                                    if (!home.visible || !home.shell.prefs.showProjectPosters) return "";
                                    const key = recentButton.covers[recentButton.previewIndex];
                                    return key ? "image://recent/" + key + "#" + home.cacheRevision :
                                                 (recent.modelData.sample ? home.artwork : "");
                                }
                                fillMode: Image.PreserveAspectCrop
                                clip: true
                                mipmap: true
                                asynchronous: true
                            }
                            Row {
                                visible: skim.hovered && photo.hasPicture && recentButton.covers.length > 1
                                anchors.bottom: parent.bottom
                                anchors.horizontalCenter: parent.horizontalCenter
                                anchors.bottomMargin: 4
                                spacing: 2
                                Repeater {
                                    model: recentButton.covers.length
                                    Rectangle {
                                        required property int index
                                        width: 16
                                        height: 3
                                        radius: 1
                                        color: index === recentButton.previewIndex ? Theme.gold : "#bc16191f"
                                    }
                                }
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 5
                            LabelText {
                                text: recent.modelData.title
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }
                            LabelText {
                                text: recentButton.detail
                                color: Theme.muted
                                font.pixelSize: 12
                                Layout.fillWidth: true
                                elide: Text.ElideMiddle
                            }
                        }
                        LabelText {
                            color: Theme.secondary
                            text: recent.modelData.detail
                        }
                    }
                }
                Tool {
                    objectName: "forget" + recent.index
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    glyph: "close"
                    quiet: true
                    small: true
                    hint: "Remove from recent projects"
                    onClicked: Studio.forget(recent.modelData.folder)
                }
            }
        }
    }
}
