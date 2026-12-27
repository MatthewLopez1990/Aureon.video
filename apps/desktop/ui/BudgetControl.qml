pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

ColumnLayout {
    id: budget
    required property string task
    required property string modelId
    property int count: 1
    property int seconds: 0
    property bool sound: false
    readonly property bool blocked: !!price.info.budgetBlocked
    readonly property string quantity: count > 1 ? count + (task === "image" ? " views" : " videos") : task === "image" ? "1 view" : "1 video"
    readonly property real suggestion: price.info.suggestedLimit || 0
    visible: blocked && !Studio.readOnly
    Layout.fillWidth: true
    spacing: 5
    GenerationQuote {
        id: price
        modelId: budget.modelId
        count: budget.count
        seconds: budget.seconds
        sound: budget.sound
    }
    LabelText {
        Layout.fillWidth: true
        text: !budget.suggestion ? (price.issue || "Check the project limit and try another model.")
              : (Film.budget === 0 ? "Free only" : "Limit " + Film.spending.limit) + "  ·  " + budget.quantity + " est. " + (price.info.price || "")
        font.pixelSize: 12
        color: Theme.gold
        wrapMode: Text.Wrap
    }
    RowLayout {
        spacing: 6
        Tool {
            objectName: "allowEstimate-" + budget.task
            visible: budget.suggestion > 0
            small: true
            enabled: !Studio.busy
            text: "Set $" + budget.suggestion.toFixed(2) + " limit"
            hint: "Raise the project limit to cover this estimate and existing reservations. This does not request media."
            onClicked: Film.budget = budget.suggestion
        }
        Tool {
            objectName: "useFree-" + budget.task
            small: true
            text: budget.task === "image" ? "Free sample" : "Free preview"
            hint: budget.task === "image" ? "Switch to sample art included with Aureon. No purchase."
                                         : "Switch to a local storyboard preview. No purchase."
            onClicked: Film.prefer(budget.task, budget.task === "image" ? "local.study" : "local.story")
        }
    }
}
