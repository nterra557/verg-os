import QtQuick
import QtQuick.Layouts
import Vergos.UI as UI

// A file on the Malware check page. Its words come from the file itself, so
// they are always plain text: a name with markup in it must not be drawn as
// such, let alone fetch a picture. What is at the end goes under the words
// when there is no room beside them.
Item {
    id: row

    property string title
    property bool strong: false
    property var lines: []
    property string iconName
    property color iconColor: UI.Style.iconInk
    property bool busy: false
    property bool divider: false
    default property alias trailing: end.data

    // Also when long words on the buttons would leave the text no room.
    readonly property bool narrow: width < 560 || width - 88 - end.implicitWidth < 200
    implicitHeight: Math.max(48, grid.implicitHeight + 20)

    Rectangle {
        width: parent.width
        height: 1
        visible: row.divider
        color: UI.Style.divider
    }

    GridLayout {
        id: grid
        anchors.verticalCenter: parent.verticalCenter
        x: 18
        width: parent.width - 36
        columns: 3
        columnSpacing: 15
        rowSpacing: 10

        Item {
            Layout.preferredWidth: 22
            Layout.preferredHeight: 22
            visible: row.busy || row.iconName.length > 0

            UI.Spinner {
                anchors.centerIn: parent
                size: 20
                visible: row.busy
            }

            UI.Icon {
                anchors.centerIn: parent
                visible: !row.busy
                name: row.iconName
                size: 22
                color: row.iconColor
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.columnSpan: row.narrow ? 2 : 1
            spacing: 2

            UI.Label {
                Layout.fillWidth: true
                text: row.title
                textFormat: Text.PlainText
                font.weight: row.strong ? UI.Style.weightSemiBold : UI.Style.weightRegular
                wrapMode: Text.Wrap
                maximumLineCount: 3
            }

            Repeater {
                model: row.lines

                UI.Label {
                    required property string modelData
                    Layout.fillWidth: true
                    text: modelData
                    textFormat: Text.PlainText
                    size: 12
                    color: UI.Style.inkMuted
                    wrapMode: Text.Wrap
                    maximumLineCount: 4
                }
            }
        }

        Row {
            id: end
            Layout.row: row.narrow ? 1 : 0
            Layout.column: row.narrow ? 1 : 2
            Layout.columnSpan: row.narrow ? 2 : 1
            visible: children.length > 0
            spacing: 10
        }
    }
}
