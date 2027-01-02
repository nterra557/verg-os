import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Vergos.Disks
import Vergos.UI as UI

// The drives, those inside the PC first and what is plugged in under them.
Rectangle {
    id: side

    property bool compact: false
    property var current

    signal picked(var seq)

    readonly property var inside: Disks.drives.filter(d => !d.plugged)
    readonly property var plugged: Disks.drives.filter(d => d.plugged)

    implicitWidth: compact ? Look.sideFolded : Look.sideWidth
    color: Look.sideShade

    component Heading: UI.Label {
        Layout.fillWidth: true
        Layout.leftMargin: 18
        Layout.rightMargin: 12
        Layout.topMargin: 16
        Layout.bottomMargin: 6
        size: 12.5
        color: UI.Style.inkMuted
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignLeft
        Accessible.role: Accessible.Heading
    }
    component Rows: Repeater {
        DriveRow {
            required property var modelData
            Layout.fillWidth: true
            compact: side.compact
            iconName: Words.driveIcon(modelData)
            text: Words.driveName(modelData, Disks.drives)
            note: Words.driveKind(modelData)
            current: modelData.seq === side.current
            onClicked: side.picked(modelData.seq)
        }
    }

    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        x: LayoutMirroring.enabled ? 0 : parent.width - 1
        width: 1
        color: UI.Style.borderSubtle
    }

    Flickable {
        anchors.fill: parent
        contentHeight: column.implicitHeight + 16
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        T.ScrollBar.vertical: UI.ScrollBar {}

        ColumnLayout {
            id: column
            width: parent.width
            spacing: 0

            Heading {
                Layout.topMargin: 8
                visible: !side.compact && side.inside.length > 0
                text: qsTr("In this PC")
            }
            Item {
                visible: side.compact
                Layout.preferredHeight: 8
            }
            Rows {
                model: side.inside
            }
            Heading {
                visible: !side.compact && side.plugged.length > 0
                text: qsTr("Plugged in")
            }
            Rows {
                model: side.plugged
            }
        }
    }
}
