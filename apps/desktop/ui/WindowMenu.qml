pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls

Menu {
    id: menu
    required property var shell
    property bool systemMenu: false
    title: "Window"
    width: 250
    enabled: Studio.editing
    delegate: MenuItem {
        implicitHeight: 30
    }
    function control(name) {
        return systemMenu ? "native-" + name : name;
    }
    MenuItem {
        implicitHeight: 30
        objectName: menu.control("findPanel")
        text: Theme.keys("Find a tool…   ⌘K")
        Hint { text: "Search for a control and open its panel." }
        onTriggered: menu.shell.findTool()
    }
    MenuSeparator {}
    Instantiator {
        model: menu.shell.windowPanelIds
        delegate: MenuItem {
            implicitHeight: 30
            required property string modelData
            id: panelToggle
            objectName: menu.control(modelData + "Choice")
            text: modelData === "motion" ? "Motion and keyframes" : menu.shell.panelName(modelData)
            checkable: true
            checked: !!menu.shell.isShown(modelData)
            Hint { text: (panelToggle.checked ? "Hide " : "Show ") + panelToggle.text + " in your workspace." }
            enabled: modelData !== "guide" || (!Studio.readOnly && !Studio.unavailable)
            onTriggered: {
                if (!menu.systemMenu)
                    menu.close();
                menu.shell.togglePanel(modelData);
            }
        }
        onObjectAdded: (index, object) => menu.insertItem(index + 2, object)
        onObjectRemoved: (index, object) => menu.removeItem(object)
    }
    MenuSeparator {}
    MenuItem {
        implicitHeight: 30
        text: menu.shell.focusedViewer ? "Leave viewer focus" : "Focus viewer"
        Hint { text: "Toggle between the full viewer and your current layout. Press F to switch." }
        enabled: menu.shell.editRoom && !menu.shell.floatingPanels.includes("viewer")
        onTriggered: {
            menu.shell.hidePanel("viewer", false);
            menu.shell.focusedViewer = !menu.shell.focusedViewer;
        }
    }
    Menu {
        id: move
        title: "Detach or reattach"
        width: 265
        Instantiator {
            model: menu.shell.windowPanelIds
            delegate: MenuItem {
                implicitHeight: 30
                required property string modelData
                id: moveChoice
                readonly property bool floating: menu.shell.floatingPanels.includes(modelData)
                text: (floating ? "Reattach " : "Detach ") + menu.shell.panelName(modelData)
                Hint { text: moveChoice.floating ? "Return this panel to the workspace." : "Open this panel in its own movable window." }
                onTriggered: floating ? menu.shell.dockPanel(modelData) : menu.shell.floatPanel(modelData)
            }
            onObjectAdded: (index, object) => move.insertItem(index, object)
            onObjectRemoved: (index, object) => move.removeItem(object)
        }
    }
    MenuItem {
        implicitHeight: 30
        objectName: menu.control("bringAllBack")
        text: "Bring all panels back"
        Hint { text: "Dock all detached panels in the main window." }
        enabled: !!menu.shell.floatingPanels.length
        onTriggered: menu.shell.bringBack()
    }
    MenuItem {
        implicitHeight: 30
        objectName: menu.control("appearanceChoice")
        text: "Appearance…"
        enabled: !menu.systemMenu || menu.shell.appMenuReady
        Hint { text: "Choose the interface palette, contrast and animation settings." }
        onTriggered: menu.shell.dialogs.appearance()
    }
    Menu {
        title: "Workspace"
        width: 245
        MenuItem {
            implicitHeight: 30
            text: "Guided"
            Hint { text: "Start with a simple viewer, timeline and step-by-step editing strip." }
            checkable: true
            checked: menu.shell.prefs.preset === text
            onTriggered: menu.shell.setPreset(text)
        }
        MenuItem {
            implicitHeight: 30
            text: "Creator"
            Hint { text: "Keep the inspector and project bin open alongside the viewer." }
            checkable: true
            checked: menu.shell.prefs.preset === text
            onTriggered: menu.shell.setPreset(text)
        }
        MenuItem {
            implicitHeight: 30
            text: "Pro"
            Hint { text: "Show advanced color controls and scopes alongside the timeline." }
            checkable: true
            checked: menu.shell.prefs.preset === text
            onTriggered: menu.shell.setPreset(text)
        }
        MenuSeparator {}
        MenuItem {
            implicitHeight: 30
            text: "Save my layout"
            Hint { text: "Remember the current panel positions on this device." }
            onTriggered: menu.shell.saveLayout()
        }
        MenuItem {
            implicitHeight: 30
            text: "Use my layout"
            Hint { text: "Restore your saved panel positions on this device." }
            enabled: !!menu.shell.prefs.custom.preset
            onTriggered: menu.shell.loadLayout()
        }
        MenuItem {
            implicitHeight: 30
            text: "Restore separate windows"
            Hint { text: "Reopen detached panels next time when their displays are available." }
            checkable: true
            checked: menu.shell.prefs.restore
            onTriggered: menu.shell.prefs.restore = !menu.shell.prefs.restore
        }
    }
    MenuItem {
        implicitHeight: 30
        objectName: menu.control("resetChoice")
        text: "Reset layout"
        Hint { text: "Restore the default layout for this workspace preset." }
        onTriggered: menu.shell.resetLayout()
    }
}
