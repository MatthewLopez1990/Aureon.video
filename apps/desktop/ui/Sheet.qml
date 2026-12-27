pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: box
    property bool closable: closePolicy !== Popup.NoAutoClose
    readonly property bool compactSheet: parent ? parent.height < 720 : false
    readonly property real maxSheetHeight: parent ? Math.max(260, parent.height - 2 * margins) : 640
    default property alias sheetContent: bodyHost.data
    property alias sheetFooter: footerHost.data
    width: Math.min(470, parent ? parent.width - 36 : 470)
    height: Math.min(implicitHeight, maxSheetHeight)
    anchors.centerIn: parent
    margins: compactSheet ? 10 : 14
    modal: true
    focus: true
    leftPadding: compactSheet ? 18 : 24
    rightPadding: compactSheet ? 18 : 24
    topPadding: compactSheet ? 10 : 14
    bottomPadding: footerBar.hasFooter ? (compactSheet ? 10 : 14) : (compactSheet ? 16 : 22)
    closePolicy: Popup.CloseOnEscape
    onOpened: scroller.contentY = 0
    Overlay.modal: Rectangle {
        color: Qt.alpha(Theme.surround, .74)
    }
    background: Item {
        // Offset nested outlines give floating sheets a crisp edge, including on
        // the software renderer, without a live blur pass over the video.
        Rectangle {
            anchors.fill: parent
            anchors.margins: -7
            anchors.bottomMargin: -11
            radius: 22
            color: "#14000000"
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: -2
            radius: 17
            color: "#47000000"
        }
        Rectangle {
            anchors.fill: parent
            radius: 15
            border.color: Theme.strongContrast ? Theme.line : Qt.tint(Theme.line, "#1bffffff")
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.tint(Theme.tools, "#0effffff") }
                GradientStop { position: .28; color: Theme.tools }
                GradientStop { position: 1; color: Theme.tools }
            }
        }
    }
    header: Item {
        implicitHeight: headerRow.implicitHeight + (box.compactSheet ? 18 : 24)
        RowLayout {
            id: headerRow
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: box.compactSheet ? 18 : 24
            anchors.rightMargin: box.compactSheet ? 12 : 16
            anchors.topMargin: box.compactSheet ? 12 : 16
            spacing: 10
            LabelText {
                Layout.fillWidth: true
                font.pixelSize: box.compactSheet ? 19 : 23
                font.family: Theme.titleFace
                id: sheetTitle
                text: box.title
                Hint { text: sheetTitle.truncated ? box.title : "" }
            }
            Tool {
                objectName: "sheetClose"
                visible: box.closable
                glyph: "close"
                small: true
                quiet: true
                iconSize: 15
                hint: "Close  Esc"
                Accessible.name: "Close " + box.title
                onClicked: box.reject()
            }
        }
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: Theme.panelBorder
            Rectangle {
                x: box.leftPadding
                width: 34
                height: 2
                radius: 1
                color: Theme.gold
            }
        }
    }
    contentItem: Item {
        id: contentFrame
        implicitWidth: bodyHost.implicitWidth
        implicitHeight: bodyHost.implicitHeight
        Flickable {
            id: scroller
            anchors.fill: parent
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.VerticalFlick
            contentWidth: width
            contentHeight: bodyHost.implicitHeight
            interactive: contentHeight > height + 1
            Item {
                id: bodyHost
                width: scroller.width
                height: childrenRect.height
                implicitWidth: childrenRect.width
                implicitHeight: childrenRect.height
            }
            ScrollBar.vertical: sheetScrollBar
        }
        ScrollBar {
            id: sheetScrollBar
            anchors.left: scroller.right
            anchors.leftMargin: 3
            anchors.top: scroller.top
            anchors.bottom: scroller.bottom
            policy: scroller.contentHeight > scroller.height + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
        }
    }
    footer: Item {
        id: footerBar
        readonly property bool hasFooter: footerHost.children.length > 0
        visible: hasFooter
        implicitHeight: hasFooter ? footerHost.implicitHeight + (box.compactSheet ? 22 : 28) : 0
        Rectangle {
            visible: footerBar.hasFooter
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 1
            color: Theme.panelBorder
        }
        Item {
            id: footerHost
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.leftMargin: box.compactSheet ? 18 : 24
            anchors.rightMargin: box.compactSheet ? 18 : 24
            height: childrenRect.height
            implicitHeight: childrenRect.height
        }
    }
}
