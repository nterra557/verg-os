import QtQuick
import QtQuick.Layouts
import Vergos.UI as UI

// A drive in the sidebar: an icon, its name and what it is. The open one has
// the neutral selected fill and the accent pill at its edge.
Item {
    id: row

    property string iconName
    property string text
    property string note
    property bool current: false
    // Only the icon, with the name as a hover label: the folded column.
    property bool compact: false

    signal clicked()

    implicitHeight: compact ? 42 : Math.max(48, words.implicitHeight + 16)
    activeFocusOnTab: true
    Accessible.role: Accessible.ListItem
    Accessible.name: qsTr("%1, %2").arg(text).arg(note)
    Accessible.selected: current
    Accessible.onPressAction: row.clicked()
    Keys.onReturnPressed: row.clicked()
    Keys.onEnterPressed: row.clicked()
    Keys.onSpacePressed: row.clicked()

    Rectangle {
        id: sheet
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        anchors.bottomMargin: 2
        radius: UI.Style.radiusXs
        color: mouse.pressed ? UI.Style.surfaceControlPressed : row.current ? UI.Style.surfaceSelected : mouse.containsMouse ? UI.Style.surfaceHover : UI.Style.surfaceHoverClear
        Behavior on color {
            ColorAnimation { duration: UI.Style.hoverDuration }
        }

        UI.SelectionPill {
            x: LayoutMirroring.enabled ? parent.width - width : 0
            anchors.verticalCenter: parent.verticalCenter
            current: row.current
            length: 16
        }
        UI.FocusRing {
            visible: row.activeFocus
            targetRadius: UI.Style.radiusXs
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: row.compact ? 0 : 10
            anchors.rightMargin: row.compact ? 0 : 10
            spacing: 11

            UI.Icon {
                Layout.alignment: row.compact ? Qt.AlignCenter : Qt.AlignVCenter
                name: row.iconName
                size: 17
                color: row.current ? UI.Style.iconInk : UI.Style.iconMuted
            }
            ColumnLayout {
                id: words
                visible: !row.compact
                Layout.fillWidth: true
                spacing: 1
                UI.Label {
                    Layout.fillWidth: true
                    text: row.text
                    size: 13.5
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignLeft
                }
                UI.Label {
                    Layout.fillWidth: true
                    text: row.note
                    size: 12
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignLeft
                    color: UI.Style.inkSubtle
                }
            }
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: sheet
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: row.clicked()
    }
    UI.Tooltip {
        visible: mouse.containsMouse && (row.compact || words.children[0].truncated)
        text: row.compact ? qsTr("%1, %2").arg(row.text).arg(row.note) : row.text
    }
}
