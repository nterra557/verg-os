import QtQuick
import QtQuick.Layouts
import Vergos.UI as UI

// A row in the sidebar: 36px, an icon, the name and a count. The open one
// has the neutral selected fill and the accent pill at its edge.
Item {
    id: row

    property string iconName
    property string glyph
    property string text
    property string note
    property string tip: text
    property bool current: false
    // Only the icon, with the name as a hover label: the folded column.
    property bool compact: false

    signal clicked()
    signal menuRequested(real x, real y)

    implicitHeight: 38
    activeFocusOnTab: true
    Accessible.role: Accessible.ListItem
    Accessible.name: note.length > 0 ? qsTr("%1, %2").arg(text).arg(note) : text
    Accessible.selected: current
    Accessible.onPressAction: row.clicked()
    Keys.onReturnPressed: row.clicked()
    Keys.onEnterPressed: row.clicked()
    Keys.onSpacePressed: row.clicked()
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
            row.menuRequested(18, row.height);
            event.accepted = true;
        }
    }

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

            Item {
                Layout.preferredWidth: 17
                Layout.preferredHeight: 17
                Layout.alignment: row.compact ? Qt.AlignCenter : Qt.AlignVCenter

                UI.Icon {
                    visible: row.glyph.length === 0
                    anchors.centerIn: parent
                    name: row.iconName
                    size: 17
                    color: row.current ? UI.Style.iconInk : UI.Style.iconMuted
                }
                UI.Glyph {
                    visible: row.glyph.length > 0
                    anchors.centerIn: parent
                    width: 17
                    height: 17
                    path: row.glyph
                    strokeWidth: 1.8
                    color: row.current ? UI.Style.iconInk : UI.Style.iconMuted
                }
            }
            UI.Label {
                visible: !row.compact
                Layout.fillWidth: true
                text: row.text
                size: 13.5
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignLeft
                color: mouse.pressed ? UI.Style.inkPressed : UI.Style.ink
            }
            UI.Label {
                visible: row.note.length > 0 && !row.compact
                text: row.note
                size: 12
                color: UI.Style.inkSubtle
            }
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: sheet
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: event => {
            if (event.button === Qt.RightButton) {
                row.menuRequested(event.x, event.y);
            } else {
                row.clicked();
            }
        }
    }

    UI.Tooltip {
        visible: row.compact && mouse.containsMouse
        text: row.tip
    }
}
