pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: target
    required property var shell
    Layout.fillWidth: true
    spacing: 8
    component Range: Slider {
        id: range
        Layout.fillWidth: true
        Layout.minimumWidth: 80
        required property real extent
        property real dragExtent: extent
        to: pressed ? dragExtent : extent
        onPressedChanged: if (pressed) dragExtent = extent
        stepSize: 1
        snapMode: Slider.SnapAlways
        implicitHeight: 26
        leftPadding: 4
        rightPadding: 4
        background: Rectangle {
            x: range.leftPadding
            y: (range.height - height) / 2
            width: range.availableWidth
            height: 5
            radius: 3
            color: "#393D42"
            Rectangle {
                height: parent.height
                width: range.visualPosition * parent.width
                radius: 3
                color: Theme.gold
            }
        }
        handle: Rectangle {
            width: 16
            height: 16
            radius: 8
            y: (range.height - height) / 2
            x: range.leftPadding + range.visualPosition * (range.availableWidth - width)
            color: range.pressed ? Theme.focus : Theme.gold
            border.width: range.visualFocus ? 2 : 0
            border.color: Theme.text
        }
        enabled: !Studio.readOnly
        Hint {
            text: range.Accessible.name + " · " + Number(range.value.toFixed(2)) + ". Drag or use arrow keys. Type an exact value beside the slider."
            preferBelow: true
        }
    }
    component NumberBox: Field {
        numeric: true
        Layout.preferredWidth: 78
        horizontalAlignment: TextInput.AlignHCenter
        implicitHeight: 32
        padding: 5
        enabled: !Studio.readOnly
        selectByMouse: true
        onActiveFocusChanged: if (activeFocus) selectAll()
    }
    RowLayout {
        Layout.fillWidth: true
        LabelText {
            text: "Film aspect ratio"
            font.weight: Font.DemiBold
            Layout.fillWidth: true
        }
        LabelText { color: Theme.gold; text: Film.aspectRatio }
    }
    Choice {
        objectName: "projectAspectRatio"
        Accessible.name: "Film aspect ratio"
        Layout.fillWidth: true
        model: Film.aspectRatios
        textRole: "label"
        valueRole: "id"
        currentIndex: Math.max(0, Film.aspectRatios.findIndex(r => r.id === Film.aspectRatio))
        enabled: !Studio.readOnly
        onActivated: if (currentValue) Film.aspectRatio = String(currentValue)
    }
    SetupNote {
        font.pixelSize: 12
        text: "Sets the frame shape for videos and locations. Character reference images stay appearance guides and won’t change your movie’s framing."
    }
    RowLayout {
        Layout.fillWidth: true
        LabelText {
            text: "Project API budget"
            font.weight: Font.DemiBold
            Layout.fillWidth: true
        }
        Tool {
            text: Film.budget < 0 ? "No limit" : Film.budget === 0 ? "Free only" : "USD"
            glyph: "settings"
            small: true
            quiet: true
            hint: "Manage spending in Connections"
            onClicked: target.shell.production.connectAccounts(2)
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Range {
            objectName: "planBudget"
            Accessible.name: "Project API spending limit in US dollars"
            from: 0
            extent: Math.max(100, Math.ceil(Film.budget))
            value: Math.max(0, Film.budget)
            stepSize: 0.25
            onMoved: Film.budget = Math.round(value * 4) / 4
        }
        LabelText { text: "$"; color: Theme.secondary }
        NumberBox {
            objectName: "budgetDollars"
            Accessible.name: "Maximum estimated project spend in US dollars"
            placeholderText: "No limit"
            function display() { return Film.budget < 0 ? "" : String(Film.budget); }
            text: display()
            validator: RegularExpressionValidator { regularExpression: /[0-9]{1,6}(\.[0-9]{0,2})?/ }
            onEditingFinished: {
                if (acceptableInput)
                    Film.budget = Number(text);
                text = Qt.binding(() => display());
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: 4
        Repeater {
            model: [0, 0.25, 5, 30]
            Tool {
                id: preset
                required property real modelData
                objectName: modelData === 0 ? "budgetFree" : modelData === .25 ? "budgetQuarter" : "budgetPreset-" + modelData
                small: true
                Layout.fillWidth: true
                text: modelData === 0 ? "Free only" : "$" + modelData
                hint: modelData === 0 ? "Keep paid API requests off. Local previews and linked plan tools remain available."
                                     : "Set the project’s estimated spending limit to $" + modelData + ". This starts no generation."
                active: Film.budget === modelData
                enabled: !Studio.readOnly && !Studio.busy
                onClicked: Film.budget = modelData
            }
        }
    }
    SetupNote {
        font.pixelSize: 11
        visible: Film.budget !== 0 || !!Film.spending.unknown
        text: Film.spending.reserved + " reserved · " + Film.spending.settled + " charged. Provider totals may vary."
    }
}
