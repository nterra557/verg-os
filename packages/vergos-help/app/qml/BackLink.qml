import QtQuick
import QtQuick.Templates as T
import Vergos.UI as UI

// The way back, over a guide's name.
T.AbstractButton {
    id: control

    implicitWidth: row.implicitWidth + 8
    implicitHeight: Math.max(24, row.implicitHeight + 4)
    focusPolicy: Qt.StrongFocus
    hoverEnabled: true
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Back to %1").arg(text)
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    HoverHandler {
        cursorShape: Qt.PointingHandCursor
    }
    background: Item {
        UI.FocusRing {
            visible: control.visualFocus
            targetRadius: UI.Style.radiusXs
        }
    }
    contentItem: Item {
        Row {
            id: row
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6

            UI.Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "back"
                size: 14
                color: label.color
                rotation: control.mirrored ? 180 : 0
            }
            UI.Label {
                id: label
                anchors.verticalCenter: parent.verticalCenter
                text: control.text
                size: 13
                color: control.hovered ? UI.Style.ink : UI.Style.inkMuted
            }
        }
    }
}
