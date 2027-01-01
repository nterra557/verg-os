import QtQuick
import Vergos.UI as UI

// A subject in the side column: 36px, its icon and name, with the neutral
// selected fill and the accent pill the other apps' side columns have.
// `compact` is the icon alone, for the row across the top of a narrow window.
Item {
    id: row

    property string iconName
    property string text
    property bool current: false
    property bool compact: false

    signal clicked()

    implicitHeight: 36
    implicitWidth: 38
    activeFocusOnTab: true
    Accessible.role: Accessible.PageTab
    Accessible.name: text
    Accessible.selected: current
    Accessible.focusable: true
    Accessible.onPressAction: row.clicked()
    Keys.onReturnPressed: row.clicked()
    Keys.onEnterPressed: row.clicked()
    Keys.onSpacePressed: row.clicked()

    Rectangle {
        anchors.fill: parent
        radius: UI.Style.radiusXs
        color: mouse.pressed ? UI.Style.surfaceControlPressed : row.current ? UI.Style.surfaceSelected : mouse.containsMouse ? UI.Style.surfaceHover : UI.Style.surfaceHoverClear
        Behavior on color {
            ColorAnimation { duration: UI.Style.hoverDuration }
        }

        UI.SelectionPill {
            visible: !row.compact
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            current: row.current
            length: parent.height - 18
        }

        UI.FocusRing {
            visible: row.activeFocus
            targetRadius: UI.Style.radiusXs
        }
    }

    UI.Icon {
        id: icon
        anchors.left: parent.left
        anchors.leftMargin: row.compact ? (row.width - width) / 2 : 11
        anchors.verticalCenter: parent.verticalCenter
        name: row.iconName
        size: 18
        color: row.current ? UI.Style.iconInk : UI.Style.inkMuted
    }
    UI.Label {
        visible: !row.compact
        anchors.left: icon.right
        anchors.leftMargin: 11
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        horizontalAlignment: Text.AlignLeft
        text: row.text
        size: 13
        color: mouse.pressed ? UI.Style.inkPressed : UI.Style.ink
        Accessible.ignored: true
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: row.clicked()
    }

    UI.Tooltip {
        visible: row.compact && (mouse.containsMouse || row.activeFocus)
        text: row.text
    }
}
