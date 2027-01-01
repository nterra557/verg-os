import QtQuick
import Vergos.UI as UI

// The bar over a book or comic, the same band as the PDF toolbar: buttons at
// each end and the title in the middle of the window, moved aside or cut
// only when the buttons need the room.
Rectangle {
    id: bar

    property string title
    property alias leading: leftRow.data
    property alias trailing: rightRow.data
    readonly property real leftRoom: leftRow.width + 24
    readonly property real rightRoom: rightRow.width + 24

    height: 46
    color: UI.Style.shade(0.2, 0.02)

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: UI.Style.divider
    }
    Row {
        id: leftRow
        anchors.left: parent.left
        anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 4
    }
    UI.Label {
        readonly property real room: bar.width - bar.leftRoom - bar.rightRoom
        readonly property real start: bar.LayoutMirroring.enabled ? bar.rightRoom : bar.leftRoom
        visible: room > 60
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(implicitWidth, room)
        x: Math.max(start, Math.min((bar.width - width) / 2, start + room - width))
        text: bar.title
        size: 13.5
        color: UI.Style.inkMuted
    }
    Row {
        id: rightRow
        anchors.right: parent.right
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 4
    }
}
