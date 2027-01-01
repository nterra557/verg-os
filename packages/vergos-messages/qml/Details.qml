import QtQuick
import QtQuick.Controls.Basic
import Vergos.UI as UI

// Who the conversation is with, and its pictures.
Item {
    id: pane

    signal closeWanted()
    signal pictureWanted(var message, var part)

    readonly property var conversation: Phone.conversation
    readonly property var pictures: {
        const all = [];
        for (let i = 0; i < Phone.messages.count && all.length < 60; ++i) {
            const m = Phone.messages.at(i);
            for (const part of m.parts ?? []) {
                if ((part.mime ?? "").startsWith("image/") && !part.gone) {
                    all.push({ message: m, part: part });
                }
            }
        }
        return conversation, all;
    }

    component Row_: Rectangle {
        id: row
        property string title
        property alias checked: toggle.checked
        signal switched(bool on)
        width: parent.width
        height: Math.max(48, label.implicitHeight + 18)
        radius: 10
        color: UI.Style.surfaceRaised
        border.width: 1
        border.color: UI.Style.borderSubtle
        UI.Label {
            id: label
            x: 13
            width: parent.width - toggle.width - 38
            anchors.verticalCenter: parent.verticalCenter
            wrapMode: Text.Wrap
            text: row.title
        }
        UI.Toggle {
            id: toggle
            anchors.right: parent.right
            anchors.rightMargin: 13
            anchors.verticalCenter: parent.verticalCenter
            accessibleName: row.title
            onToggled: row.switched(checked)
        }
    }

    Rectangle {
        width: 1
        height: parent.height
        color: UI.Style.divider
    }
    UI.Label {
        x: 18
        height: 54
        text: qsTr("Details")
        font.weight: UI.Style.weightSemiBold
    }
    UI.IconButton {
        anchors.right: parent.right
        anchors.rightMargin: 10
        y: 10
        compact: true
        iconName: "close"
        stroke: 1.7
        iconColor: UI.Style.inkMuted
        tip: qsTr("Close details")
        onClicked: pane.closeWanted()
    }

    Flickable {
        y: 54
        width: parent.width
        height: parent.height - y
        clip: true
        contentHeight: all.height + 16
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: UI.ScrollBar {}

        Column {
            id: all
            x: 12
            width: parent.width - 24
            spacing: 4

            Item { width: 1; height: 2 }
            Face {
                anchors.horizontalCenter: parent.horizontalCenter
                size: 76
                name: pane.conversation.name ?? ""
                group: pane.conversation.group === true
                service: pane.conversation.service ?? ""
                badge: false
                photo: pane.conversation.photo ?? ""
            }
            UI.Label {
                width: parent.width
                topPadding: 6
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: pane.conversation.name ?? ""
                size: 17
                font.weight: UI.Style.weightSemiBold
            }
            UI.Label {
                visible: text.length > 0
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                text: {
                    return Look.under(pane.conversation);
                }
                size: 13
                color: Look.sub
            }
            Item { width: 1; height: 8 }
            Row_ {
                title: qsTr("Mute")
                checked: pane.conversation.muted === true
                onSwitched: on => Phone.setMuted(Phone.open, on)
            }
            Row_ {
                title: qsTr("Keep at the top")
                checked: pane.conversation.pinned === true
                onSwitched: on => Phone.setPinned(Phone.open, on)
            }
            UI.Label {
                visible: pane.pictures.length > 0
                leftPadding: 4
                topPadding: 10
                bottomPadding: 4
                text: qsTr("Pictures")
                size: 13
                font.weight: UI.Style.weightMedium
                color: UI.Style.inkMuted
            }
            Grid {
                id: grid
                columns: 3
                spacing: 5
                Repeater {
                    model: pane.pictures
                    delegate: Item {
                        id: cell
                        required property var modelData
                        width: (all.width - 10) / 3
                        height: width
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Open picture")
                        Image {
                            anchors.fill: parent
                            asynchronous: true
                            fillMode: Image.PreserveAspectCrop
                            sourceSize: Qt.size(180, 180)
                            source: "image://phone/" + [Phone.open, cell.modelData.message.id, cell.modelData.part.id].map(encodeURIComponent).join("/")
                            layer.enabled: true
                            layer.effect: Rounded {}
                        }
                        TapHandler {
                            onTapped: pane.pictureWanted(cell.modelData.message, cell.modelData.part)
                        }
                    }
                }
            }
        }
    }
}
