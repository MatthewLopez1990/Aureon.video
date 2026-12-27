pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: production
    required property var shell
    anchors.fill: parent
    readonly property bool opened: videoLibrary.visible || review.visible || compare.visible || jobs.visible || accounts.visible || receipt.visible
                                   || leave.visible

    readonly property var request: Film.review
    function showJobs(jobId = "") {
        jobs.focusId = jobId;
        jobs.open();
        Qt.callLater(() => tasks.positionViewAtBeginning());
    }
    Connections {
        target: Film
        function onShowGenerationJob(id) { production.showJobs(id); }
        function onBrowseModels(task) {
            Studio.player.pause();
            videoLibrary.browse(task, Film.textPlan ? 4 : 0);
        }
        function onConnectionSaved(provider, name) {
            if (production.requestedModel && production.requestedProvider === provider) {
                Film.prefer(videoLibrary.task, production.requestedModel);
                production.requestedModel = "";
            }
        }
        function onReviewChanged() {
            if (Film.review.route)
                review.open();
            else
                review.close();
        }
        function onComparisonChanged() {
            if (Film.comparing)
                compare.open();
            else
                compare.close();
        }
        function onInserted() {
            production.shell.go("Edit");
        }
    }

    component Body: LabelText {
        color: Theme.secondary
        wrapMode: Text.Wrap
        lineHeight: 1.15
        Layout.fillWidth: true
    }
    property string requestedModel: ""
    property string requestedProvider: ""
    VideoLibrary {
        id: videoLibrary
        onConnectModel: (provider, modelId) => {
            production.requestedModel = modelId;
            production.requestedProvider = provider;
            accounts.showService(provider);
        }
    }
    Accounts {
        id: accounts
        onClosed: {
            production.requestedModel = "";
            production.requestedProvider = "";
        }
    }
    function connectAccounts(page = 0, guided = false) {
        Studio.player.pause();
        accounts.show(page, guided);
    }
    property bool allowExit: false
    function closeProject(exitApp) {
        if (Film.working || Film.pendingRemote) {
            leave.exitApp = exitApp;
            leave.open();
            return;
        }
        Studio.closeProject();
    }
    Sheet {
        id: leave
        property bool exitApp: false
        title: "Work is still in progress"
        ColumnLayout {
            width: parent.width
            spacing: 12
            Body {
                text: Film.pendingRemote
                      ? "Submitted jobs may finish and charge your account after closing. Reopen this project and choose Generation history to check their status. No request will be sent twice." :
                        "Your current local preview will be interrupted. Reopen the project and resume it from Generation history."
            }
            RowLayout {
                Item {
                    Layout.fillWidth: true
                }
                Tool {
                    text: "Stay"
                    onClicked: leave.close()
                }
                Tool {
                    text: "Close anyway"
                    onClicked: {
                        leave.close();
                        if (leave.exitApp) {
                            production.allowExit = true;
                            production.shell.close();
                        } else
                        Studio.closeProject();
                    }
                }
            }
        }
    }
    Sheet {
        id: receipt
        property string operation: ""
        property bool billing: false
        title: billing ? "Record the actual charge" : "Check provider history"
        onOpened: {
            receiptField.text = "";
            receiptField.forceActiveFocus();
        }
        ColumnLayout {
            width: parent.width
            spacing: 12
            Body {
                text: receipt.billing
                      ? "Enter the final amount shown on your provider bill, in USD. This replaces the project's reserved estimate." :
                        "If the provider accepted the request, copy its request ID here. This checks the existing job without paying for another submission."
            }
            Field {
                id: receiptField
                Layout.fillWidth: true
                numeric: receipt.billing
                Accessible.name: receipt.billing ? "Amount in dollars" : "Provider request ID"
                placeholderText: receipt.billing ? "0.00" : "Request ID"
                maximumLength: 128
            }
            RowLayout {
                Item {
                    Layout.fillWidth: true
                }
                Tool {
                    text: "Cancel"
                    onClicked: receipt.close()
                }
                Tool {
                    text: receipt.billing ? "Record amount" : "Check status"
                    primary: true
                    enabled: !!receiptField.text.trim()
                    onClicked: {
                        receipt.close();
                        if (receipt.billing)
                        Film.confirmCharge(receipt.operation, Number(receiptField.text));
                        else
                        Film.checkReceipt(receipt.operation, receiptField.text);
                    }
                }
            }
        }
    }
    Sheet {
        id: review
        width: Math.min(640, parent.width - 46)
        title: production.request.remote ? "Review before sending" : "Review local preview"
        readonly property bool plan: !!production.request.subscription
        readonly property int inputs: production.request.references?.length || 0
        readonly property string files: production.request.videoEdit ? "the text and " + production.request.seconds + " s of silent video"
                                        : production.request.videoInput ? "the text and 1 video clip"
                                        : inputs === 0 ? "the text" : inputs === 1 ? "the text and 1 image" : "the text and " + inputs + " images"

        onRejected: Film.discardReview()
        onOpened: {
            consent.checked = false;
            reviewScroll.contentItem.contentY = 0;
        }
        ColumnLayout {
            width: parent.width
            spacing: production.height < 685 ? 8 : 12
            ScrollView {
                id: reviewScroll
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(requestData.implicitHeight, Math.max(145, production.height - (production.request.remote
                                                                                                                ? 317 : 215)))
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    id: requestData
                    width: reviewScroll.availableWidth - 10
                    spacing: production.height < 685 ? 7 : 10
                    LabelText {
                        text: production.request.title || ""
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        Layout.fillWidth: true
                    }
                    Body {
                        text: review.plan ? (production.request.account || "") + "   ·   Images via Codex" :
                              (production.request.provider || "") + "  ·  " + (production.request.model || "") + "  ·  " + (
                                  production.request.format || "")
                    }
                    TextBox {
                        Layout.fillWidth: true
                        Layout.preferredHeight: production.height < 685 ? 65 : 83
                        readOnly: true
                        name: "Request text"
                        text: production.request.prompt || ""
                    }
                    Body {
                        visible: !!production.request.falInputs
                        text: "fal inputs  " + (production.request.falInputs || "")
                        wrapMode: Text.WrapAnywhere
                    }
                    Refs {
                        model: production.request.references || []
                    }
                    Body {
                        visible: !!production.request.remote && !review.plan
                        text: (production.request.account || "") + "   ·   " + (production.request.destination || "") + "\n" + (
                                  production.request.endpoint || "")
                        wrapMode: Text.WrapAnywhere
                    }
                    Body {
                        visible: !production.request.remote
                        text: production.request.route === "local.playground"
                              ? "Opens Apple’s Image Playground with the text and any reference shown. Choose an illustration, animation or sketch, or cancel to keep the current view." :
                                production.request.route === "local.study"
                                ? "Uses a built-in film reference for this view. Import your own image for a specific subject." :
                                  "Made on this device. No uploads or charges. You decide whether to keep or insert the result."
                    }
                    Body {
                        text: (production.request.seconds ? production.request.seconds + " seconds  ·  " : "") + "1 result" + (
                                  production.request.sound ? "  ·  Generated sound included" : "") + (production.request.remote
                                                                                                      && !review.plan && production.request.knownPrice
                                                                                                      ? "  ·  "
                                                                                                        + production.request.unitCost
                                                                                                        + " per "
                                                                                                        + production.request.basis :
                                                                                                        "")
                    }
                    Body {
                        visible: !!production.request.remote
                        text: review.plan ? "Codex chooses the image model. ChatGPT plan limits and any extra usage you enable apply separately from the project’s API limit." :
                              production.request.falInputs ? "Variable pricing—check fal’s rate before submitting. Your custom inputs are saved with this project." :
                              "Pricing checked " + (production.request.asOf || "") + ". The provider sets the final charge." + (
                                  review.inputs ? " Uploaded images may be stored online and accessible by link." :
                                                  " The provider may retain your text.")
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: Theme.line
            }
            RowLayout {
                Layout.fillWidth: true
                LabelText {
                    objectName: "estimateTotal"
                    Layout.fillWidth: true
                    text: review.plan ? "ChatGPT plan usage" : production.request.remote ? (production.request.knownPrice ? "Estimated total   " + production.request.price
                                                                                       + " USD" : "Total price unknown") :
                                                      "Free on this device"
                    font.pixelSize: 15
                    font.weight: Font.DemiBold
                    color: Theme.text
                }
                LabelText {
                    visible: !!production.request.remote && !review.plan
                    text: "Limit " + (production.request.limit || "") + "  ·  Reserved " + (production.request.reserved || "")
                    color: Theme.secondary
                }
            }
            Body {
                visible: !!production.request.issue
                text: production.request.issue || ""
                color: Theme.caution
            }
            Tick {
                id: consent
                objectName: "reviewConsent"
                visible: !!production.request.remote
                Layout.fillWidth: true
                text: review.plan ? "Send this prompt to ChatGPT using my plan." : "I approve sending " + review.files + " and accept the possible charge."
                Accessible.name: text
                Hint { text: "Review the destination, price and attached media before approving this request." }
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            spacing: 8
            Item {
                Layout.fillWidth: true
            }
            Tool {
                visible: !!production.request.issue && !!production.request.remote && !review.plan
                text: "Manage limits"
                objectName: "reviewLimits"
                onClicked: {
                    Film.discardReview();
                    production.connectAccounts(2);
                }
            }
            Tool {
                objectName: "cancelRequest"
                text: "Cancel"
                quiet: true
                onClicked: Film.discardReview()
            }
            Tool {
                objectName: "approveRequest"
                text: production.request.remote ? "Approve and send" : production.request.route === "local.playground"
                                                  ? "Open Image Playground" : "Create preview"
                primary: true
                enabled: !production.request.issue && !Studio.busy && !Film.working && (!production.request.remote
                                                                                        || consent.checked)
                onClicked: Film.approveReview()
            }
        }
    }
    Sheet {
        id: compare
        title: "Review takes"
        width: Math.min(1130, parent.width - 62)
        onRejected: Film.stopComparison()
        ColumnLayout {
            width: parent.width
            spacing: 13
            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                Repeater {
                    model: 2
                    Rectangle {
                        required property int index
                        color: Theme.surround
                        radius: 8
                        visible: index === 0 || Film.pair
                        Layout.fillWidth: true
                        Layout.preferredWidth: 450
                        Layout.preferredHeight: Math.min(415, production.height * .49)
                        Picture {
                            id: display
                            objectName: parent.index === 0 ? "compareA" : "compareB"
                            anchors.fill: parent
                            frame: parent.index === 0 ? Film.left : Film.right
                        }
                        LabelText {
                            objectName: "audioPrompt"
                            anchors.centerIn: parent
                            visible: Film.soundOnly
                            text: Film.playing ? "Playing sound…" : "Press play to hear this sound."
                            color: Theme.secondary
                        }
                        LabelText {
                            x: 12
                            y: 10
                            text: parent.index === 0 ? "A" : "B"
                            color: Theme.gold
                            font.pixelSize: 18
                            font.weight: Font.Bold
                        }
                    }
                }
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            spacing: 10
            Tool {
                objectName: "audition"
                glyph: Film.playing ? "pause" : "play"
                hint: Film.playing ? "Pause" : "Play together"
                onClicked: Film.toggleCompare()
            }
            Slider {
                Layout.fillWidth: true
                from: 0
                to: Math.max(1, Film.compareLength - 1)
                value: Film.compareAt
                stepSize: 1
                onMoved: Film.seek(Math.round(value))
                Accessible.name: "Review position"
                Hint { text: "Drag to compare both takes at the same frame." }
            }
            LabelText {
                text: "Frame " + Film.compareAt
                font.family: Theme.mono
            }
            Tool {
                objectName: "closeComparison"
                text: "Done"
                primary: true
                onClicked: Film.stopComparison()
            }
        }
    }
    Sheet {
        id: jobs
        width: Math.min(610, parent.width - 52)
        title: "Generation history"
        property string focusId: ""
        ColumnLayout {
            width: parent.width
            spacing: 12
            Body {
                text: Film.historyIssue || (!Film.online && Film.pendingRemote ?
                    "Online access is off. Enable it in Connections to check saved receipts." :
                    "Resume checks an existing job with your provider without ordering a duplicate. Unsent items can be generated separately.")
                color: Film.historyIssue ? Theme.caution : Theme.secondary
            }
            ListView {
                id: tasks
                Layout.fillWidth: true
                implicitHeight: Math.max(120, Math.min(360, production.height * .46))
                spacing: 6
                clip: true
                model: {
                    if (!jobs.visible)
                        return [];
                    const priority = j => j.id === jobs.focusId ? 0 : j.blocked && !j.active ? 1 : j.active ? 2 : 3;
                    return Film.jobs.slice().sort((a, b) => priority(a) - priority(b));
                }
                ScrollBar.vertical: ScrollBar {}
                delegate: Rectangle {
                    id: job
                    required property var modelData
                    width: tasks.width - 4
                    height: taskContent.implicitHeight + 24
                    radius: 7
                    color: Theme.raised
                    ColumnLayout {
                        id: taskContent
                        width: parent.width - 26
                        anchors.centerIn: parent
                        spacing: 5
                        RowLayout {
                            Layout.fillWidth: true
                            LabelText {
                                text: job.modelData.name
                                font.weight: Font.DemiBold
                                Layout.fillWidth: true
                            }
                            LabelText {
                                text: job.modelData.status
                                color: job.modelData.status === "Ready" ? Theme.teal : Theme.caution
                            }
                        }
                        Body {
                            text: job.modelData.service + "  ·  " + job.modelData.route + "  ·  " + job.modelData.estimate
                        }
                        Body {
                            visible: !!job.modelData.remote
                            text: "Receipt  " + (job.modelData.remote || "")
                            wrapMode: Text.WrapAnywhere
                            font.pixelSize: 11
                        }
                        Body {
                            visible: !!job.modelData.issue
                            text: job.modelData.issue
                            color: Theme.caution
                        }
                        RowLayout {
                            visible: job.modelData.canCancel || job.modelData.canResume || job.modelData.uncertain
                                     || job.modelData.canSettle
                            Item {
                                Layout.fillWidth: true
                            }
                            Tool {
                                small: true
                                text: "Request ID…"
                                hint: "Use a request ID from your provider’s history to recover a result without ordering another."
                                visible: job.modelData.uncertain
                                enabled: Film.online && !Film.working
                                onClicked: {
                                    receipt.billing = false;
                                    receipt.operation = job.modelData.id;
                                    receipt.open();
                                }
                            }
                            Tool {
                                small: true
                                text: job.modelData.charged || "Record charge"
                                hint: "Enter the amount on your provider’s receipt to replace the estimate in this project. No payment is sent."
                                visible: job.modelData.canSettle
                                enabled: !Film.working
                                onClicked: {
                                    receipt.billing = true;
                                    receipt.operation = job.modelData.id;
                                    receipt.open();
                                }
                            }
                            Tool {
                                small: true
                                text: "Cancel"
                                hint: "Stop this request. Your provider may charge for work already started."
                                visible: job.modelData.canCancel
                                onClicked: Film.cancelJob(job.modelData.id)
                            }
                            Tool {
                                small: true
                                objectName: "resume-" + job.modelData.id
                                text: "Resume"
                                hint: job.modelData.online ? "Check the saved request at your provider without submitting again." : "Continue the interrupted local job."
                                visible: job.modelData.canResume
                                enabled: !Studio.busy && !Film.working && (!job.modelData.online || Film.online)
                                onClicked: Film.resumeJob(job.modelData.id)
                            }
                        }
                    }
                }
            }
        }
        sheetFooter: RowLayout {
            width: parent.width
            Tool {
                text: "Connections"
                quiet: true
                onClicked: production.connectAccounts(2)
            }
            Item {
                Layout.fillWidth: true
            }
            Tool {
                text: "Done"
                onClicked: jobs.close()
            }
        }
    }
}
