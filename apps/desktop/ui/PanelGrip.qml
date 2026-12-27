pragma ComponentBehavior: Bound
import QtQuick

Tool {
    id: grip
    required property var shell
    required property string panelId
    readonly property bool detached: shell.floatingPanels.includes(panelId)
    objectName: detached ? "dock-" + panelId : "detach" + panelId.charAt(0).toUpperCase() + panelId.slice(1)
    text: detached ? "Reattach" : "Detach"
    glyph: detached ? "dock" : "pop"
    hint: text + " " + shell.panelName(panelId) + (drag.enabled ? ". Drag to reposition this panel." : "")
    Accessible.name: hint
    small: true
    iconSize: 14
    quiet: !hovered && !detached
    active: detached
    onClicked: detached ? shell.dockPanel(panelId) : shell.floatPanel(panelId)
    DragHandler {
        id: drag
        target: null
        enabled: !grip.detached && ["bin", "inspector", "viewer", "timeline"].includes(grip.panelId)
        onActiveChanged: {
            if (active)
            grip.shell.draggingPanel = grip.panelId;
            else if (grip.shell.draggingPanel === grip.panelId)
            grip.shell.finishDock();
        }
        onCentroidChanged: if (active) {
            const p = grip.mapToItem(grip.shell.contentItem, centroid.position.x, centroid.position.y);
            grip.shell.dockPoint = Qt.point(p.x, p.y);
        }
    }
}
