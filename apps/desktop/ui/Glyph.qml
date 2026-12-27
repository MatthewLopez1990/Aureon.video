import QtQuick

Item {
    id: symbol
    property string name: ""
    property color ink: Theme.secondary
    property int size: 18
    objectName: "glyph-" + name
    implicitWidth: size
    implicitHeight: size
    Accessible.ignored: true
    GlyphStroke {
        width: symbol.size
        height: symbol.size
        anchors.centerIn: parent
        stroke: symbol.ink
        filled: symbol.name === "play" || symbol.name === "pause"
        pathData: Theme.glyphs[symbol.name] || ""
    }
}
