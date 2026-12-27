pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Dialogs as File

Sheet {
    id: share
    property bool recovery: false
    property url movie
    property url cover
    property url subtitles
    // Captions come from the cut, so they only fit a movie exported from its present version.
    readonly property bool current: Studio.lastExport.revision === Studio.revision
                                    && !!Studio.lastExport.movie && Studio.lastExport.movie.toString() === movie.toString()
    File.FileDialog {
        id: coverPicker
        title: "Choose a YouTube thumbnail"
        nameFilters: ["Thumbnail (*.png *.jpg *.jpeg)"]
        onAccepted: share.useCover(selectedFile)
    }
    // Signed in or not, the thumbnail can change until the upload starts.
    function useCover(file) {
        cover = file;
        upload.attachments(cover, subtitles, language.text);
    }
    signal connectRequested()
    ThumbnailSheet {
        id: designer
        parent: share.parent
        onChosen: file => share.useCover(file)
        onConnectRequested: {
            designer.close();
            share.close();
            share.connectRequested();
        }
    }
    File.FileDialog {
        id: subtitlePicker
        title: "Choose edited captions"
        nameFilters: ["Subtitles (*.srt *.vtt)"]
        onAccepted: share.subtitles=selectedFile
    }
    title: "Publish to YouTube"
    width: Math.min(540, parent.width - 36)
    onOpened: {
        recovery = upload.savedTransfer(movie);
        cover = Film.savedCover(movie); subtitles = ""; confirmAccount.active=false;
        titleField.text = Studio.title.slice(0,100);
        description.text = "";
        privacy.currentIndex = audience.currentIndex = altered.currentIndex = 0;
    }
    onClosed: upload.cancel()
    YouTubeUpload { id: upload }
    File.FileDialog {
        id: credentials
        title: "Choose Google Desktop OAuth credentials"
        nameFilters: ["Desktop client (*.json)"]
        onAccepted: upload.configure(selectedFile)
    }
    ColumnLayout {
        width: parent.width
        spacing: 10
        SetupNote { text: Studio.localPath(share.movie); wrapMode: Text.WrapAnywhere }
        SetupNote {
            visible: !upload.configured
            text: "In Google Cloud, enable YouTube Data API v3, create a Desktop app OAuth client, and choose its downloaded JSON file here. Credentials stay out of your project."
        }
        RowLayout {
            visible: !upload.signedIn && !upload.running
            Tool {
                text: upload.configured ? "Change client" : "Choose client JSON…"
                small: true
                onClicked: credentials.open()
            }
            Tool {
                visible: !upload.configured
                small: true
                quiet: true
                text: "Google Cloud ↗"
                onClicked: Qt.openUrlExternally("https://console.cloud.google.com/auth/clients")
            }
            Tool {
                visible: share.recovery && upload.configured && !upload.resumable
                text: "Restore transfer"
                primary: true
                onClicked: upload.restore(share.movie)
            }
            Tool {
                objectName: "youtubeLogin"
                visible: upload.configured && (!share.recovery || upload.resumable)
                primary: true
                text: "Sign in with Google"
                onClicked: {
                    upload.attachments(share.cover,share.subtitles,language.text);
                    if (!upload.message) upload.signIn();
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            visible: !upload.running && !upload.video.toString()
            spacing: 12
            Rectangle {
                Layout.preferredWidth: 144
                Layout.preferredHeight: 81
                radius: 6
                color: Theme.surround
                border.color: Theme.line
                Image {
                    objectName: "youtubeCover"
                    anchors.fill: parent
                    anchors.margins: 1
                    source: share.cover
                    sourceSize.width: 288
                    fillMode: Image.PreserveAspectFit
                }
                LabelText {
                    anchors.centerIn: parent
                    visible: !share.cover.toString()
                    text: "No thumbnail"
                    font.pixelSize: 12
                    color: Theme.secondary
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6
                Tool {
                    objectName: "createThumbnail"
                    small: true
                    glyph: "spark"
                    text: share.cover.toString() ? "Change thumbnail…" : "Create thumbnail…"
                    hint: "Use a frame from the film, or have ChatGPT or an image model make one."
                    onClicked: designer.openFor(share.movie)
                }
                RowLayout {
                    spacing: 6
                    Tool { small: true; quiet: true; text: "Choose file…"; onClicked: coverPicker.open() }
                    Tool { objectName: "clearThumbnail"; visible: !!share.cover.toString(); small: true; quiet: true; text: "Remove"; onClicked: share.useCover("") }
                }
            }
        }
        RowLayout {
            visible: !upload.signedIn && !upload.running
            Tool { small: true; text: share.subtitles.toString() ? "Remove captions" : "Captions file…"; onClicked: share.subtitles.toString() ? share.subtitles="" : subtitlePicker.open() }
            Tool {
                objectName: "useFilmCaptions"
                visible: !share.subtitles.toString() && Dialogue.wordCount > 0 && share.current
                small: true
                text: "Use this film's captions"
                hint: "Save the transcript as an SRT file beside the movie and attach it."
                onClicked: {
                    share.subtitles = Dialogue.captionsBeside(share.movie);
                    language.text = Dialogue.language || "en";
                }
            }
            Field { id: language; visible: !!share.subtitles.toString(); Layout.preferredWidth: 86; Accessible.name: "Caption language"; text: "en" }
        }
        SetupNote {
            visible: !upload.signedIn || !!share.subtitles.toString()
            text: share.subtitles.toString() ? Studio.localPath(share.subtitles)
                                             : "Add captions before signing in. YouTube asks for permission to manage your videos when you do."
            wrapMode: Text.Wrap
        }
        ColumnLayout {
            Layout.fillWidth: true
            visible: !upload.resumable
            enabled: !upload.running && !upload.video.toString()
            spacing: 9
            Field {
                id: titleField
                objectName: "youtubeTitle"
                Layout.fillWidth: true
                placeholderText: "Video title"
                maximumLength: 100
            }
            TextBox {
                id: description
                objectName: "youtubeDescription"
                name: "YouTube description"
                Layout.fillWidth: true
                Layout.preferredHeight: 90
                placeholder: "Description and credits…"
            }
            Choice {
                id: privacy
                objectName: "youtubeVisibility"
                Layout.fillWidth: true
                Accessible.name: "Visibility"
                model: ["Private", "Unlisted", "Public"]
            }
            Choice {
                id: audience
                Layout.fillWidth: true
                Accessible.name: "Audience"
                model: ["Is this video made for kids?", "Yes, made for kids", "No, general audience"]
            }
            Choice {
                id: altered
                Layout.fillWidth: true
                Accessible.name: "Altered or synthetic content"
                model: ["Realistic altered or synthetic content?", "Yes, disclose it", "No"]
            }
            SetupNote { text: "Subscriber notifications are turned off by default. If an upload is interrupted, reopen your latest export from the project bin to resume where it left off." }
        }
        SetupNote {
            visible: !!upload.channel
            text: upload.channel + "   ·   " + (upload.resumable ? upload.visibility : privacy.currentText)
            color: Theme.teal
        }
        Tool {
            id: confirmAccount
            visible: !!upload.channel && !upload.video.toString() && !upload.running
            text: active ? "Channel and visibility confirmed" : "Confirm channel and visibility"
            onClicked: active=!active
        }
        Connections {
            target: upload
            function onChanged() {
                if (!upload.channel || !upload.signedIn) confirmAccount.active=false;
                if (!upload.resumable && !upload.running) share.recovery=upload.savedTransfer(share.movie);
            }
        }
        Connections {
            target: privacy
            function onCurrentIndexChanged() { confirmAccount.active=false; }
        }
        SetupNote { visible: !!upload.message; text: upload.message; color: Theme.gold }
    }
    sheetFooter: RowLayout {
        width: parent.width
        Tool { text: upload.running ? "Cancel" : "Close"; quiet: true; onClicked: share.close() }
        Item { Layout.fillWidth: true }
        Tool {
            visible: !!upload.video.toString()
            primary: true
            text: "View on YouTube"
            onClicked: Qt.openUrlExternally(upload.video)
        }
        Tool {
            objectName: "youtubeUpload"
            visible: !upload.video.toString()
            enabled: confirmAccount.active && !!upload.channel && upload.signedIn && !upload.running &&
                     (upload.resumable || (!!titleField.text.trim() && audience.currentIndex > 0 && altered.currentIndex > 0))
            primary: true
            text: upload.resumable ? "Resume upload" : "Upload · " + privacy.currentText
            onClicked: upload.resumable ? upload.resume() : upload.publish(share.movie, titleField.text, description.text,
                                      privacy.currentText.toLowerCase(), audience.currentIndex === 1,
                                      altered.currentIndex === 1)
        }
    }
}
