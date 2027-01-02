import QtQuick
import Vergos.UI as UI

// The 54px bar over the chat, New message and Settings, with the way back
// to the list where there is no room for both.
Item {
    id: head

    property bool slim: false
    property string title
    property string detail
    property int waiting: 0
    default property alias content: extra.data
    property alias lead: front.data

    signal back()

    implicitHeight: Math.max(54, words.implicitHeight + 14)

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: UI.Style.divider
    }

    Row {
        id: left
        x: head.slim ? 6 : 16
        height: parent.height
        spacing: 10

        Item {
            visible: head.slim
            width: chevron.width + (count.visible ? count.width + 9 : 0)
            height: 34
            anchors.verticalCenter: parent.verticalCenter
            UI.IconButton {
                id: button
                anchors.fill: parent
                tip: qsTr("Back to conversations")
                onClicked: head.back()
            }
            Item {
                id: chevron
                width: 26
                height: parent.height
                UI.Icon {
                    anchors.centerIn: parent
                    name: "chevron-left"
                    size: 18
                    strokeWidth: 1.7
                    color: UI.Style.inkMuted
                }
            }
            Badge {
                id: count
                x: 27
                anchors.verticalCenter: parent.verticalCenter
                count: head.waiting
            }
        }
        Row {
            id: front
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    Column {
        id: words
        anchors.left: left.right
        anchors.leftMargin: front.children.length > 0 || head.slim ? 10 : 0
        anchors.right: extra.left
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        UI.Label {
            width: parent.width
            text: head.title
            font.weight: UI.Style.weightSemiBold
        }
        UI.Label {
            visible: text.length > 0
            width: parent.width
            text: head.detail
            // Under the name, whichever way its own words run.
            horizontalAlignment: Text.AlignLeft
            size: 12
            color: Look.sub
        }
    }

    Row {
        id: extra
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
    }
}
