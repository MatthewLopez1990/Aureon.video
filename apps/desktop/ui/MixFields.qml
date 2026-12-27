import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Shared by the inspector and mixer. These controls do not capture an enclosing clip.
QtObject {
    // A number that can be typed. Return saves it, Esc keeps the old one.
    component Entry: Field {
        id: entry
        property real amount: 0
        // Report a typed number even when it matches, for example to add a key at this level.
        property bool repeats: false
        signal entered(real next)
        function format(value) { return String(value); }
        function parse(typed) { return Number(typed); }
        function show() { text = format(amount); }
        onAmountChanged: if (!activeFocus) show()
        Component.onCompleted: show()
        onActiveFocusChanged: if (activeFocus) selectAll()
        Keys.onShortcutOverride: event => { if (event.key === Qt.Key_Escape) show(); }
        onEditingFinished: {
            const typed = text;
            show();
            focus = false;
            if (typed === text)
                return;
            const next = parse(typed.trim().toLowerCase().replace(/−/g, "-").replace(/\s/g, ""));
            if (Number.isFinite(next) && (repeats || next !== amount))
                entered(next);
        }
        numeric: true
        padding: 5
        implicitHeight: 28
        font.pixelSize: 11
        horizontalAlignment: TextInput.AlignHCenter
    }
    component LevelEntry: Entry {
        property real most: 4
        implicitWidth: 72
        function format(value) {
            if (value <= .00001)
                return "-∞ dB";
            const db = Math.round(200 * Math.log10(value)) / 10;
            return (db > 0 ? "+" : "") + (db === 0 ? 0 : db).toFixed(1) + " dB";
        }
        function parse(typed) {
            if (/^-(inf|∞)(db)?$/.test(typed))
                return 0;
            const match = /^([+-]?\d*\.?\d+)(db|%)?$/.exec(typed);
            if (!match || match[2] === "%" && Number(match[1]) < 0)
                return NaN;
            return Math.min(most, match[2] === "%" ? match[1] / 100 : Math.pow(10, match[1] / 20));
        }
    }
    component PanEntry: Entry {
        implicitWidth: 46
        Accessible.name: "Pan"
        Hint { text: "Type L30, R30 or C. Return saves." }
        function format(value) {
            const side = Math.round(value * 100);
            return side === 0 ? "C" : (side < 0 ? "L" : "R") + Math.abs(side);
        }
        function parse(typed) {
            if (/^(c|center|centre)$/.test(typed))
                return 0;
            const match = /^(l|r)?([+-]?\d+)$/.exec(typed);
            if (!match)
                return NaN;
            return Math.max(-1, Math.min(1, (match[1] === "l" ? -1 : 1) * match[2] / 100));
        }
    }
    // An exact level with a 1 dB step on each side.
    component LevelBox: Row {
        id: box
        property real level: 1
        property real most: 4
        // Clips store whole percents, so a small level still has to move by one.
        property real grid: .01
        property string subject: "Clip"
        property string entryName
        property string downName
        property string upName
        signal picked(real level)
        spacing: 2
        function step(db) {
            let next = Math.max(level, db > 0 ? .001 : 0) * Math.pow(10, db / 20);
            if (grid) {
                next = Math.round(next / grid) * grid;
                if (Math.abs(next - level) < grid / 2)
                    next = level + Math.sign(db) * grid;
            }
            picked(Math.max(0, Math.min(most, next)));
        }
        Tool {
            objectName: box.downName
            small: true
            quiet: true
            implicitWidth: 24
            implicitHeight: 28
            text: "−"
            hint: box.subject + " volume down 1 dB"
            Accessible.name: hint
            enabled: box.level > 0
            onClicked: box.step(-1)
        }
        LevelEntry {
            objectName: box.entryName
            amount: box.level
            most: box.most
            Accessible.name: box.subject + " volume in decibels"
            Hint { text: "Type a level such as -6 or 50%. Return saves, Esc cancels." }
            onEntered: next => box.picked(next)
        }
        Tool {
            objectName: box.upName
            small: true
            quiet: true
            implicitWidth: 24
            implicitHeight: 28
            text: "+"
            hint: box.subject + " volume up 1 dB"
            Accessible.name: hint
            enabled: box.level < box.most
            onClicked: box.step(1)
        }
    }
    component Heading: RowLayout {
        id: heading
        property string text
        Layout.fillWidth: true
        spacing: 6
        LabelText {
            text: heading.text
            font.weight: Font.DemiBold
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.leftMargin: 4
            implicitHeight: 1
            color: Theme.line
        }
    }
    // A switch that stays on, with a lamp. Plain buttons do something once.
    component Latch: Tool {
        id: latch
        property color lit: Theme.teal
        small: true
        tint: active ? lit : hovered ? Theme.text : Theme.secondary
        background: Rectangle {
            radius: 5
            color: latch.active ? Qt.tint(Theme.well, Qt.alpha(latch.lit, latch.hovered ? .28 : .2))
                                : latch.hovered || latch.down ? Theme.hover : Theme.well
            border.width: latch.visualFocus ? 2 : 1
            border.color: latch.visualFocus ? Theme.focus : latch.active ? Qt.alpha(latch.lit, .7) : Theme.line
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 3
                width: 12
                height: 2
                radius: 1
                color: latch.active ? latch.lit : Theme.grip
            }
        }
    }
    component Rail: Item {
        required property Slider fader
        required property int travel
        function spot(at) {
            return fader.handle.width / 2 + (at - fader.from) / (fader.to - fader.from) * (width - fader.handle.width);
        }
    }
    // A console fader. Marks are [value, text] pairs engraved below the slot.
    component Fader: Slider {
        id: slider
        property string label
        property color ink: Theme.teal
        property real origin: from
        property var marks: []
        property bool large: false
        readonly property int travel: large ? 28 : 22
        readonly property string hint: (Theme.adjustments[label] || "Adjust " + label + ".") + " Drag or use the arrow keys."
        signal settled(real position)
        padding: 0
        implicitWidth: 120
        implicitHeight: travel + (marks.length ? 14 : 0)
        Accessible.name: label
        Accessible.description: hint
        Hint { text: slider.hint; preferBelow: true }
        onMoved: if (!pressed) saveKeys.restart()
        onPressedChanged: if (!pressed) {
                              saveKeys.stop();
                              settled(value);
                          }
        Timer {
            id: saveKeys
            interval: 180
            onTriggered: slider.settled(slider.value)
        }
        background: Rail {
            id: rail
            fader: slider
            travel: slider.travel
            Rectangle {
                x: slider.handle.width / 2 - 2
                y: (slider.travel - height) / 2
                width: parent.width - slider.handle.width + 4
                height: 6
                radius: 3
                color: Theme.well
                border.color: Theme.grip
            }
            Rectangle {
                readonly property real edge: rail.spot(slider.value)
                readonly property real start: rail.spot(slider.origin)
                x: Math.min(edge, start)
                y: (slider.travel - height) / 2
                width: Math.abs(edge - start)
                height: 2
                color: slider.enabled ? slider.ink : Theme.grip
            }
            Repeater {
                model: slider.marks
                Item {
                    id: mark
                    required property var modelData
                    readonly property Rail rail: parent as Rail
                    readonly property real at: rail ? Math.round(rail.spot(modelData[0])) : 0
                    readonly property bool home: modelData[1] === "0"
                    Rectangle {
                        x: mark.at
                        y: (mark.rail?.travel ?? 0) / 2 + 5
                        width: 1
                        height: (mark.rail?.travel ?? 0) / 2 - 4
                        color: mark.home ? Theme.secondary : Theme.grip
                    }
                    LabelText {
                        x: Math.max(0, Math.min((mark.rail?.width ?? 0) - width, mark.at - width / 2))
                        y: (mark.rail?.travel ?? 0) + 1
                        text: mark.modelData[1]
                        font.family: Theme.mono
                        font.pixelSize: 10
                        color: mark.home ? Theme.text : Theme.muted
                        Accessible.ignored: true
                    }
                }
            }
        }
        handle: Rectangle {
            x: slider.visualPosition * (slider.width - width)
            y: (slider.travel - height) / 2
            width: slider.large ? 18 : 12
            height: slider.large ? 26 : 18
            radius: 3
            opacity: slider.enabled ? 1 : .5
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.tint(Theme.raised, slider.pressed ? "#58ffffff" : "#42ffffff") }
                GradientStop { position: .5; color: Qt.tint(Theme.raised, "#1cffffff") }
                GradientStop { position: 1; color: Theme.raised }
            }
            border.width: slider.visualFocus ? 2 : 1
            border.color: slider.visualFocus ? Theme.focus : Theme.surround
            Rectangle {
                anchors.centerIn: parent
                width: 2
                height: parent.height - 8
                color: slider.pressed || slider.hovered ? Theme.gold : Theme.text
            }
        }
    }
    // A named fader and its number on one line, or on two where there is no room.
    component Setting: Item {
        id: setting
        property alias controlName: slot.objectName
        property alias label: slot.label
        property alias from: slot.from
        property alias to: slot.to
        property alias step: slot.stepSize
        property alias value: slot.value
        property alias origin: slot.origin
        property alias marks: slot.marks
        property alias ink: slot.ink
        property string unit: ""
        property int decimals: step < 1 ? 1 : 0
        property bool signed: false
        property int labelWidth: 100
        property int readingWidth: 52
        property bool stacked: width < labelWidth + readingWidth + 76
        signal released(real position)
        Layout.fillWidth: true
        implicitWidth: 180
        implicitHeight: slot.y + slot.implicitHeight
        LabelText {
            width: setting.stacked ? parent.width - setting.readingWidth : setting.labelWidth
            height: setting.stacked ? 18 : slot.travel
            text: setting.label
            font.pixelSize: 12
            color: Theme.secondary
        }
        LabelText {
            anchors.right: parent.right
            width: setting.readingWidth
            height: setting.stacked ? 18 : slot.travel
            horizontalAlignment: Text.AlignRight
            text: (setting.signed && setting.value > 0 ? "+" : "")
                  + setting.value.toFixed(setting.decimals).replace("-", "−") + setting.unit
            font.family: Theme.mono
            font.pixelSize: 11
        }
        Fader {
            id: slot
            x: setting.stacked ? 0 : setting.labelWidth
            y: setting.stacked ? 18 : 0
            width: setting.width - x - (setting.stacked ? 0 : setting.readingWidth)
            onSettled: position => setting.released(position)
        }
    }
    // An exact level and a pan slot. Pan takes its own line where there is no room.
    component Balance: Flow {
        id: balance
        property alias level: box.level
        property alias most: box.most
        property alias grid: box.grid
        property alias subject: box.subject
        property alias entryName: box.entryName
        property alias downName: box.downName
        property alias upName: box.upName
        property alias panLabel: slide.label
        property alias panName: slide.objectName
        property alias panEntryName: exact.objectName
        property alias side: slide.value
        property alias ink: slide.ink
        property real pan: 0
        readonly property real spare: width - box.width - spacing
        signal levelPicked(real level)
        signal panReleased(real position)
        signal panPicked(real pan)
        Layout.fillWidth: true
        spacing: 12
        LevelBox {
            id: box
            onPicked: level => balance.levelPicked(level)
        }
        Item {
            width: balance.spare >= 130 ? balance.spare : balance.width
            height: 28
            LabelText {
                id: left
                height: parent.height
                text: "L"
                font.family: Theme.mono
                font.pixelSize: 10
                color: Theme.muted
                Accessible.ignored: true
            }
            Fader {
                id: slide
                anchors.left: left.right
                anchors.right: right.left
                anchors.margins: 4
                anchors.verticalCenter: parent.verticalCenter
                from: -100
                to: 100
                stepSize: 1
                origin: 0
                onSettled: position => balance.panReleased(position)
            }
            LabelText {
                id: right
                anchors.right: exact.left
                anchors.rightMargin: 8
                height: parent.height
                text: "R"
                font.family: Theme.mono
                font.pixelSize: 10
                color: Theme.muted
                Accessible.ignored: true
            }
            PanEntry {
                id: exact
                anchors.right: parent.right
                amount: slide.pressed ? slide.value / 100 : balance.pan
                onEntered: next => balance.panPicked(next)
            }
        }
    }
}
