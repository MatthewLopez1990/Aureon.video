pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Column {
    id: meter
    property real leftPeak: 0
    property real rightPeak: 0
    // Markers that fall slowly, so a short peak can still be read.
    property real leftHold: 0
    property real rightHold: 0
    // The loudest peak and the number of overloads since the last reset.
    property real highest: 0
    property int overs: 0
    property bool overloaded: false
    readonly property real full: .999
    // Fixed colors. The accent of the interface can change, a warning cannot.
    readonly property color caution: "#F4C574"
    readonly property color alarm: "#FF7A5C"
    readonly property int gutter: 16
    readonly property int lampRoom: 14
    Layout.fillWidth: true
    spacing: 3
    function sample() {
        leftPeak = Studio.player.playing ? Studio.meter(0) : 0;
        rightPeak = Studio.player.playing ? Studio.meter(1) : 0;
        if (Studio.player.playing)
            note(leftPeak, rightPeak);
        else
            leftHold = rightHold = 0;
    }
    function note(left, right) {
        const peak = Math.max(left, right);
        leftHold = Math.max(left, leftHold * .95);
        rightHold = Math.max(right, rightHold * .95);
        highest = Math.max(highest, peak);
        // A run of loud frames is one overload.
        if (peak >= full && !overloaded)
            ++overs;
        overloaded = peak >= full;
    }
    function clear() {
        leftHold = rightHold = highest = overs = 0;
        overloaded = false;
    }
    function place(peak) {
        return Math.min(1, Math.max(0, 1 + Math.log10(Math.max(.0001, peak)) / 2.5));
    }
    function decibels(peak) {
        return peak > .0001 ? (20 * Math.log10(peak)).toFixed(1).replace("-", "−") + " dB" : "−∞ dB";
    }
    Connections {
        target: Studio.player
        function onMoved() {
            if (meter.visible)
                meter.sample();
        }
        function onStateChanged() {
            meter.sample();
        }
    }
    readonly property string cut: Studio.sequenceId
    onCutChanged: clear()
    Item {
        width: meter.width
        height: 22
        LabelText {
            id: caption
            visible: meter.highest > 0
            height: parent.height
            text: "Highest peak"
            font.pixelSize: 11
            color: Theme.secondary
        }
        LabelText {
            objectName: "meterReadout"
            readonly property Item meter: meter
            anchors.left: caption.visible ? caption.right : parent.left
            anchors.leftMargin: caption.visible ? 8 : 0
            anchors.right: clearPeaks.visible ? clearPeaks.left : parent.right
            anchors.rightMargin: 6
            height: parent.height
            text: meter.highest > 0 ? meter.decibels(meter.highest) : "Play to read peaks"
            font.family: meter.highest > 0 ? Theme.mono : caption.font.family
            font.pixelSize: meter.highest > 0 ? 15 : 11
            font.weight: meter.highest > 0 ? Font.DemiBold : Font.Normal
            color: meter.overs ? meter.alarm : meter.highest > 0 ? Theme.text : Theme.secondary
        }
        Tool {
            id: clearPeaks
            objectName: "meterReset"
            anchors.right: parent.right
            visible: meter.highest > 0
            implicitHeight: 22
            small: true
            quiet: true
            font.pixelSize: 11
            active: meter.overs > 0
            accentTone: meter.alarm
            text: meter.overs ? "Over × " + meter.overs : "Clear"
            hint: meter.overs ? "The mix reached full scale. Lower a track or turn on the limiter. Click to clear."
                              : "Forget the highest peak and start again."
            onClicked: meter.clear()
        }
    }
    Repeater {
        model: 2
        Item {
            id: line
            required property int index
            width: meter.width
            height: 10
            Hint { text: (line.index ? "Right" : "Left") + " channel peak. Turn down the gain if the meter reaches red." }
            LabelText {
                height: parent.height
                text: line.index ? "R" : "L"
                color: Theme.secondary
                font.family: Theme.mono
                font.pixelSize: 10
            }
            Item {
                id: bar
                x: meter.gutter
                width: parent.width - meter.gutter - meter.lampRoom
                height: parent.height
                readonly property real peak: line.index ? meter.rightPeak : meter.leftPeak
                readonly property real hold: line.index ? meter.rightHold : meter.leftHold
                // The colors stay still. Only the shade over the silent part moves with the sound.
                Repeater {
                    model: [[0, .5, Theme.teal], [.5, .891, meter.caution], [.891, 1, meter.alarm]]
                    Rectangle {
                        required property var modelData
                        readonly property real from: Math.round(bar.width * meter.place(modelData[0]))
                        x: from
                        width: Math.round(bar.width * meter.place(modelData[1])) - from
                        height: bar.height
                        color: modelData[2]
                    }
                }
                Rectangle {
                    anchors.right: parent.right
                    width: parent.width - Math.round(parent.width * meter.place(bar.peak))
                    height: parent.height
                    color: Theme.well
                    opacity: .84
                }
                Rectangle {
                    visible: bar.hold > .001
                    x: Math.max(0, bar.width * meter.place(bar.hold) - width)
                    width: 2
                    height: parent.height
                    color: bar.hold > .891 ? meter.alarm : Theme.text
                }
            }
            // Stays lit after an overload until the peaks are cleared.
            Rectangle {
                anchors.right: parent.right
                width: 9
                height: parent.height
                color: meter.overs ? meter.alarm : Theme.soft
                border.width: meter.overs ? 0 : 1
                border.color: Theme.line
            }
        }
    }
    Item {
        id: scale
        x: meter.gutter
        width: meter.width - meter.gutter - meter.lampRoom
        height: 16
        Repeater {
            model: [[-48, 1], [-36, 1], [-24, 1], [-18, 0], [-12, 1], [-6, 1], [-3, 0], [0, 1]]
            Item {
                id: step
                required property var modelData
                readonly property real at: Math.min(scale.width - 1, Math.round(scale.width * meter.place(Math.pow(10, modelData[0] / 20))))
                Rectangle {
                    x: step.at
                    width: 1
                    height: 4
                    color: Theme.grip
                }
                LabelText {
                    visible: step.modelData[1] || scale.width > 330
                    x: Math.min(scale.width - width, step.at - width / 2)
                    y: 4
                    text: String(step.modelData[0]).replace("-", "−")
                    font.family: Theme.mono
                    font.pixelSize: 10
                    color: Theme.muted
                    Accessible.ignored: true
                }
            }
        }
    }
}
