import QtQuick
import QtQuick.Layouts
import Vergos.Disks
import Vergos.UI as UI

// The foot of the window while changes wait to be made.
Rectangle {
    id: tray

    property bool narrow: false
    readonly property int count: Disks.changes.length
    readonly property bool tight: width - side * 2 < 250 + buttons.natural + 24
    readonly property int side: narrow ? 18 : 28

    signal undoRequested()
    signal applyRequested()

    implicitHeight: grid.implicitHeight + 28
    color: Look.sideShade

    Rectangle {
        width: parent.width
        height: 1
        color: UI.Style.borderSubtle
    }
    GridLayout {
        id: grid
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: tray.side
        anchors.rightMargin: tray.side
        anchors.verticalCenter: parent.verticalCenter
        columns: tray.tight ? 1 : 2
        columnSpacing: 24
        rowSpacing: 12

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 1
            UI.Label {
                Layout.fillWidth: true
                text: tray.count === 1 ? qsTr("1 change waiting") : qsTr("%n changes waiting", "", tray.count)
                size: 14
                font.weight: UI.Style.weightMedium
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignLeft
                Accessible.role: Accessible.AlertMessage
            }
            UI.Label {
                Layout.fillWidth: true
                text: qsTr("Nothing on your drives has changed yet.")
                size: 13
                color: UI.Style.inkMuted
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignLeft
            }
        }
        ActionRow {
            id: buttons
            Layout.fillWidth: tray.tight
            UI.Button {
                text: qsTr("Undo the last one")
                onClicked: tray.undoRequested()
            }
            UI.Button {
                text: qsTr("Look over and apply")
                kind: "primary"
                onClicked: tray.applyRequested()
            }
        }
    }
}
