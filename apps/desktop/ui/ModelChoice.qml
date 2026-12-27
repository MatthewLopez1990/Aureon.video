pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Choice {
    id: choice
    textRole: "name"
    valueRole: "id"
    property real trailingSpace: 24
    readonly property var currentRow: model && currentIndex >= 0 ? model[currentIndex] : null
    function rating(row) {
        if (row?.elo)
            return "Elo " + row.elo;
        return row?.benchmark ? "Unrated" : "";
    }
    // Every length a video model can make, in the fewest words.
    function lengths(row) {
        const first = row?.minimum || 0, last = row?.maximum || 0, step = row?.durationStep || 1;
        if (!last)
            return "";
        if (step === 1)
            return first + "–" + last + " s";
        const every = [];
        for (let n = first; n <= last; n += step)
            every.push(n);
        return every.length < 5 ? every.join("/") + " s" : first + "–" + last + " s, every " + step + " s";
    }
    function pictures(row) {
        if (row?.referenceMode === "edit" || row?.referenceMode === "continue")
            return "Works from this clip";
        if (!row?.limit)
            return "Words only";
        if (row.referenceMode === "start")
            return row.limit > 1 ? "Opening and closing picture" : "Opening picture";
        return (row.minRefs === row.limit ? row.limit : (row.minRefs || 0) + "–" + row.limit) + " reference pictures";
    }
    function makesSound(row) {
        return !!row?.audioToggle || /native sound/.test(row?.format || "");
    }
    // What decides whether a model suits a shot. A known problem comes before the general limits.
    function facts(row) {
        if (row?.issue)
            return row.issue;
        if (!lengths(row))
            return "";
        return [lengths(row), pictures(row)].concat(makesSound(row) ? ["Sound"] : []).join("  ·  ");
    }
    displayText: currentText + (rating(currentRow) ? "  ·  " + rating(currentRow) : "")
    contentItem: Item {
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 7
            anchors.rightMargin: choice.trailingSpace
            spacing: 8
            LabelText {
                Layout.fillWidth: true
                text: choice.currentText
                color: choice.enabled ? Theme.text : Theme.secondary
                elide: Text.ElideRight
            }
            LabelText {
                objectName: choice.objectName ? "selectedElo-" + choice.objectName : ""
                visible: !!choice.rating(choice.currentRow)
                text: choice.rating(choice.currentRow)
                color: choice.currentRow?.elo ? Theme.teal : Theme.muted
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
        }
    }
    delegate: ItemDelegate {
        id: entry
        required property int index
        required property var modelData
        width: choice.popup.availableWidth
        highlighted: choice.highlightedIndex === index
        readonly property bool compact: width < 325
        readonly property bool rated: !!modelData.elo
        readonly property string board: modelData.referenceMode === "start" ? "Image to video"
            : modelData.referenceMode === "continue" ? "Continue video"
            : modelData.referenceMode === "edit" ? "Edit video"
            : modelData.maximum === 0 ? "Text to image" : "Text to video"
        text: modelData.name
        Accessible.name: text + (rated ? ", " + board + " Elo " + modelData.elo : "")
        readonly property string fact: choice.facts(modelData)
        implicitHeight: 40 + (compact && choice.rating(modelData) ? 12 : 0) + (fact ? 14 : 0)
        leftPadding: 11
        rightPadding: 13
        background: Rectangle {
            color: entry.highlighted ? Theme.hover : Theme.tools
        }
        contentItem: GridLayout {
            columns: entry.compact ? 1 : 2
            columnSpacing: 8
            rowSpacing: 0
            LabelText {
                Layout.fillWidth: true
                text: entry.text + (entry.modelData.maximum > 0 && entry.modelData.limit === 0 && entry.modelData.referenceMode === "none"
                                    && entry.modelData.online && entry.modelData.issue ? "  ·  words only" : "")
                color: entry.index === choice.currentIndex ? Theme.gold : Theme.text
                font.weight: entry.index === choice.currentIndex ? Font.DemiBold : Font.Normal
                elide: Text.ElideMiddle
            }
            LabelText {
                objectName: "elo-" + entry.modelData.id
                visible: !!choice.rating(entry.modelData)
                text: (entry.compact && entry.rated ? entry.board + "  ·  " : "") + choice.rating(entry.modelData)
                color: entry.rated ? Theme.teal : Theme.muted
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
            LabelText {
                objectName: "modelFact-" + entry.modelData.id
                Layout.fillWidth: true
                Layout.columnSpan: entry.compact ? 1 : 2
                visible: !!entry.fact
                text: entry.fact
                color: entry.modelData.issue ? Theme.caution : Theme.secondary
                font.pixelSize: 11
            }
        }
        Hint {
            text: entry.text + (entry.fact ? "\n" + entry.fact : "") + (entry.rated ? "\n" + entry.board + " · Elo " + entry.modelData.elo + " (Artificial Analysis, Dec 21, 2026 — higher is better)" : "")
        }
    }
}
