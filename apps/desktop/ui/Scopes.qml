pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: scope
    required property var shell
    readonly property bool floating: shell.floatingPanels.includes("scopes")
    // Mode, button label and what the graph shows.
    readonly property var modes: [
        ["luma", "Luma", "Luminance histogram"],
        ["rgb", "RGB", "Red, green and blue histograms"],
        ["wave", "Wave", "Waveform. Brightness across the picture, left to right"],
        ["parade", "Parade", "RGB parade. A waveform for each of red, green and blue"],
        ["vector", "Vector", "Vectorscope. Hue is the direction and saturation the distance from the center"]
    ]
    property string mode: "luma"
    readonly property string explained: modes.find(entry => entry[0] === mode)[2]
    readonly property bool histogram: isHistogram(mode)
    readonly property bool roomy: width >= 400
    readonly property var inks: ["#D9DADD", "#FF7079", "#74D9A1", "#68A7FF"] // Brightness has no hue.
    // Bins of a held frame, drawn over the current one and used to match another shot.
    property var reference: null
    // What the picture on screen measures, or null without one.
    property var reading: null
    Layout.fillWidth: true
    implicitHeight: 168
    color: Theme.tools
    radius: 8

    function isHistogram(name) {
        return name === "luma" || name === "rgb";
    }
    // Histogram bars are square roots of counts. Squaring them gives back each bin's share.
    function shares(bins) {
        const counts = Array.from(bins, bar => bar * bar);
        const total = counts.reduce((sum, count) => sum + count, 0);
        return total ? counts.map(count => count / total) : [];
    }
    function mean(share) {
        return share.reduce((sum, part, i) => sum + part * (4 * i + 1.5), 0);
    }
    // The 0–255 level that this fraction of the picture lies below.
    function levelAt(share, fraction) {
        let below = 0;
        for (let i = 0; i < share.length; ++i) {
            if (share[i] > 0 && below + share[i] >= fraction)
                return 4 * (i + (fraction - below) / share[i]);
            below += share[i];
        }
        return 255;
    }
    function currentBins() {
        return [0, 1, 2, 3].map(channel => Array.from(Studio.histogram(channel)));
    }
    // Light between two fractions of the picture, clipping, and the average or middle color.
    function measure(bins, edge = .02, center = mean) {
        const [luma, red, green, blue] = bins.map(shares);
        if (!luma.length)
            return null;
        const r = center(red), g = center(green), b = center(blue);
        return {
            low: levelAt(luma, edge),
            high: levelAt(luma, 1 - edge),
            black: luma[0],
            white: luma[63],
            warm: r - b,
            magenta: (r + b) / 2 - g
        };
    }
    // Clipped pixels hide how far they moved, so compare two frames by the parts neither has clipped.
    function measurePair(bins, others) {
        const ends = [measure(bins), measure(others)];
        const clipped = Math.max(...ends.map(end => Math.max(end?.black ?? 0, end?.white ?? 0)));
        const edge = Math.min(.4, Math.max(.05, clipped + .03));
        return [bins, others].map(each => measure(each, edge, share => levelAt(share, .5)));
    }
    function describe(seen) {
        if (!seen)
            return "";
        const warm = Math.round(seen.warm), magenta = Math.round(seen.magenta);
        if (Math.max(Math.abs(warm), Math.abs(magenta)) < 3)
            return "Neutral";
        return Math.abs(warm) >= Math.abs(magenta) ? (warm > 0 ? "Warm " : "Cool ") + Math.abs(warm) :
                                                     (magenta > 0 ? "Magenta " : "Green ") + Math.abs(magenta);
    }
    function percent(share) {
        const value = 100 * share;
        return (value >= .05 && value < 9.95 ? value.toFixed(1) : Math.round(value)) + "%";
    }
    function hold() {
        reference = currentBins();
    }
    function release() {
        reference = null;
    }
    function refresh() {
        if (!visible)
            return;
        reading = measure(currentBins());
        // A changed mode arrives here before the histogram property follows it.
        if (isHistogram(mode))
            graph.requestPaint();
        else
            tap.sampleSoon();
    }
    onModeChanged: refresh()
    onReferenceChanged: graph.requestPaint()
    onVisibleChanged: refresh()
    Component.onCompleted: refresh()
    Connections {
        target: Studio.player
        function onPictureChanged() {
            scope.refresh();
        }
    }

    component ModeTool: Tool {
        required property var entry
        small: true
        quiet: true
        padding: 7
        text: entry[1]
        hint: entry[2]
        active: scope.mode === entry[0]
        onClicked: scope.mode = entry[0]
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: scope.floating ? 14 : 3
        spacing: 3
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Repeater {
                model: scope.modes
                ModeTool {
                    required property var modelData
                    required property int index
                    entry: modelData
                    objectName: modelData[0] + "Scopes"
                    visible: index < 2 || scope.roomy
                }
            }
            Tool {
                objectName: "scopeMore"
                visible: !scope.roomy
                small: true
                quiet: true
                implicitWidth: 28
                iconSize: 14
                glyph: "down"
                hint: scope.histogram ? "Waveform, parade and vectorscope" : scope.explained
                Accessible.name: "More scopes"
                active: !scope.histogram
                onClicked: more.popup(this, 0, height + 3)
                Menu {
                    id: more
                    width: 190
                    onAboutToShow: Theme.openMenu = more
                    onAboutToHide: if (Theme.openMenu === more)
                                       Theme.openMenu = null
                    Instantiator {
                        model: scope.modes.slice(2)
                        delegate: MenuItem {
                            required property var modelData
                            objectName: "scope-" + modelData[0]
                            text: modelData[2].split(".")[0]
                            checkable: true
                            checked: scope.mode === modelData[0]
                            onTriggered: scope.mode = modelData[0]
                        }
                        onObjectAdded: (index, object) => more.insertItem(index, object)
                        onObjectRemoved: (index, object) => more.removeItem(object)
                    }
                }
            }
            Item {
                Layout.fillWidth: true
            }
            PanelGrip {
                shell: scope.shell
                panelId: "scopes"
            }
            Tool {
                objectName: "close-scopes"
                visible: !scope.floating
                small: true
                quiet: true
                implicitWidth: 24
                implicitHeight: 24
                iconSize: 13
                glyph: "close"
                hint: "Close Video scopes"
                Accessible.name: "Close Video scopes"
                onClicked: scope.shell.togglePanel("scopes")
            }
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            // A small copy of the picture. The graph covers it and reads its pixels.
            Picture {
                id: tap
                readonly property real ratio: Studio.canvasRatio > 0 ? Studio.canvasRatio : 16 / 9
                property var shot: null
                property bool waiting: false
                visible: !scope.histogram
                width: ratio >= 1 ? 128 : 72
                height: Math.max(16, Math.min(128, Math.round(width / ratio)))
                crop: true
                frame: Studio.player.picture
                onVisibleChanged: waiting = false
                function sampleSoon() {
                    if (!pace.running)
                        pace.start();
                }
                function sample() {
                    if (!visible || !Studio.ready)
                        return;
                    if (waiting)
                        return pace.start();
                    waiting = tap.grabToImage(result => {
                        tap.waiting = false;
                        tap.shot = result;
                        graph.take(String(result.url));
                    }, Qt.size(width, height));
                }
                Timer {
                    id: pace
                    interval: Studio.player.playing ? 160 : 30
                    onTriggered: tap.sample()
                }
            }
            Canvas {
                id: graph
                objectName: "scopeGraph"
                anchors.fill: parent
                property string source: ""
                property var trace: null
                // The mode of the trace on screen, once its picture has been read.
                readonly property string sampled: trace ? trace.mode : ""
                Hint {
                    text: scope.histogram ?
                              "Darker pixels are on the left and brighter pixels on the right. Taller peaks mean more pixels." :
                              scope.explained + "."
                }
                Accessible.role: Accessible.Graphic
                Accessible.name: scope.explained
                function take(url) {
                    if (source)
                        unloadImage(source);
                    source = url;
                    loadImage(url);
                    read();
                }
                function read() {
                    if (!source || !available || !isImageLoaded(source) || scope.histogram)
                        return;
                    const image = getContext("2d").createImageData(source);
                    trace = digest(image.data, image.width, image.height, scope.mode);
                    requestPaint();
                }
                // Counts of picture columns by level, or of blue and red difference for the vectorscope.
                function digest(pixels, columns, rows, mode) {
                    const planes = mode === "parade" ? 3 : 1;
                    const across = mode === "vector" ? 64 : columns;
                    const counts = new Uint16Array(planes * across * 64);
                    for (let i = 0, at = 0; i < columns * rows; ++i, at += 4) {
                        const rgb = [pixels[at], pixels[at + 1], pixels[at + 2]];
                        const luma = (54 * rgb[0] + 183 * rgb[1] + 19 * rgb[2]) / 256;
                        if (mode === "vector") {
                            const x = Math.max(0, Math.min(63, Math.round(32 + (rgb[2] - luma) / 7.42)));
                            const y = Math.max(0, Math.min(63, Math.round(32 + (rgb[0] - luma) / 6.3)));
                            ++counts[x * 64 + y];
                        } else {
                            for (let plane = 0; plane < planes; ++plane)
                                ++counts[(plane * across + i % columns) * 64 + ((planes === 3 ? rgb[plane] : luma) >> 2)];
                        }
                    }
                    return { mode, planes, across, counts, rows };
                }
                function drawGrid(context) {
                    context.fillStyle = Theme.line;
                    for (let k = 1; k < 4; ++k) {
                        if (scope.histogram)
                            context.fillRect(k * width / 4, 0, 1, height);
                        context.fillRect(0, k * height / 4, width, 1);
                    }
                }
                function drawHistogram(context) {
                    const step = width / 64;
                    const channels = scope.mode === "rgb" ? [1, 2, 3] : [0];
                    for (const channel of channels) {
                        const bins = Studio.histogram(channel);
                        context.fillStyle = scope.inks[channel];
                        context.globalAlpha = channels.length > 1 ? .62 : 1;
                        for (let i = 0; i < bins.length; i++) {
                            const size = bins[i] * (height - 8);
                            context.fillRect(i * step, height - size, Math.max(1, step - 1), size);
                        }
                    }
                    context.globalAlpha = 1;
                    if (!scope.reference)
                        return;
                    context.lineWidth = 1.5;
                    for (const channel of channels) {
                        context.strokeStyle = channel ? scope.inks[channel] : Theme.gold;
                        context.beginPath();
                        scope.reference[channel].forEach((bar, i) => context.lineTo((i + .5) * step, height - bar * (height - 8)));
                        context.stroke();
                    }
                }
                function drawWave(context) {
                    const cell = width / (trace.planes * trace.across);
                    const row = height / 64;
                    for (let plane = 0; plane < trace.planes; ++plane) {
                        context.fillStyle = scope.inks[trace.planes === 3 ? plane + 1 : 0];
                        for (let i = 0; i < trace.across * 64; ++i) {
                            const count = trace.counts[plane * trace.across * 64 + i];
                            if (!count)
                                continue;
                            context.globalAlpha = Math.min(1, .3 + 5 * count / trace.rows);
                            context.fillRect((plane * trace.across + Math.floor(i / 64)) * cell, height - (i % 64 + 1) * row,
                                             Math.max(1, cell), Math.max(1, row));
                        }
                        context.globalAlpha = 1;
                        if (plane) {
                            context.fillStyle = Theme.grip;
                            context.fillRect(plane * width / 3, 0, 1, height);
                        }
                    }
                }
                function drawVector(context) {
                    const side = Math.min(width, height) - 4;
                    const cx = width / 2, cy = height / 2, cell = side / 64;
                    context.lineWidth = 1;
                    context.strokeStyle = Theme.line;
                    context.beginPath();
                    context.arc(cx, cy, side / 2, 0, 2 * Math.PI);
                    context.moveTo(cx - side / 2, cy);
                    context.lineTo(cx + side / 2, cy);
                    context.moveTo(cx, cy - side / 2);
                    context.lineTo(cx, cy + side / 2);
                    context.stroke();
                    // Skin of every shade falls near this line.
                    context.strokeStyle = "#9A7B42";
                    context.beginPath();
                    context.moveTo(cx, cy);
                    context.lineTo(cx - .545 * side / 2, cy - .839 * side / 2);
                    context.stroke();
                    // Where fully saturated colors at three quarters of full level land.
                    context.font = "9px sans-serif";
                    const names = ["R", "Yl", "G", "Cy", "B", "Mg"];
                    [[1, 0, 0], [1, 1, 0], [0, 1, 0], [0, 1, 1], [0, 0, 1], [1, 0, 1]].forEach((rgb, i) => {
                        const luma = .2126 * rgb[0] + .7152 * rgb[1] + .0722 * rgb[2];
                        const x = cx + .75 * (rgb[2] - luma) / 1.8556 * side;
                        const y = cy - .75 * (rgb[0] - luma) / 1.5748 * side;
                        context.strokeStyle = "#5A616D";
                        context.strokeRect(x - 2.5, y - 2.5, 5, 5);
                        context.fillStyle = Theme.muted;
                        context.fillText(names[i], x + 5, y + 3);
                    });
                    context.fillStyle = scope.inks[0];
                    trace.counts.forEach((count, i) => {
                        if (!count)
                            return;
                        context.globalAlpha = Math.min(1, .35 + count / 24);
                        context.fillRect(cx + (Math.floor(i / 64) - 32) * cell, cy - (i % 64 - 31) * cell, Math.max(1, cell), Math.max(1, cell));
                    });
                    context.globalAlpha = 1;
                }
                onImageLoaded: read()
                onAvailableChanged: read()
                onPaint: {
                    const context = getContext("2d");
                    context.globalAlpha = 1;
                    context.fillStyle = Theme.surround;
                    context.fillRect(0, 0, width, height);
                    if (scope.mode !== "vector")
                        drawGrid(context);
                    if (scope.histogram)
                        drawHistogram(context);
                    else if (trace && trace.mode === scope.mode)
                        scope.mode === "vector" ? drawVector(context) : drawWave(context);
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Reading {
                objectName: "blackReading"
                text: "Black " + scope.percent(scope.reading?.black ?? 0)
                alert: (scope.reading?.black ?? 0) > .05
                explain: "How much of the picture is at or next to black, with little detail left. Raise Black level or Shadows to bring some back."
            }
            Item {
                Layout.fillWidth: true
            }
            Reading {
                objectName: "castReading"
                text: scope.describe(scope.reading)
                explain: "The average color of the picture. Zero is neutral gray. Balance removes it, and a sunset should keep some."
            }
            Item {
                Layout.fillWidth: true
            }
            Reading {
                objectName: "whiteReading"
                text: "White " + scope.percent(scope.reading?.white ?? 0)
                alert: (scope.reading?.white ?? 0) > .05
                explain: "How much of the picture is at or next to white, with little detail left. Lower White level or Exposure to bring some back."
            }
        }
    }
    component Reading: LabelText {
        id: figure
        required property string explain
        property bool alert: false
        font.pixelSize: 11
        font.weight: alert ? Font.DemiBold : Font.Normal
        color: alert ? Theme.gold : Theme.secondary
        Hint { text: figure.explain }
    }
}
