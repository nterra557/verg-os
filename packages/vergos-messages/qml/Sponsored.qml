import QtQuick
import Vergos.UI as UI

// Telegram asks every app that shows its channels to show what it sells
// there, marked as what it is.
Rectangle {
    id: card

    required property var message

    width: Math.min(parent.width, 500)
    height: words.height + 24
    radius: 13
    color: Look.bubble
    Component.onCompleted: Phone.sponsor(message.id, false)

    Column {
        id: words
        x: 13
        y: 12
        width: parent.width - 26
        spacing: 4
        UI.Label {
            text: qsTr("Sponsored")
            size: 12
            color: Look.sub
        }
        UI.Label {
            width: parent.width
            wrapMode: Text.Wrap
            text: card.message.title ?? ""
            font.weight: UI.Style.weightSemiBold
        }
        UI.Label {
            width: parent.width
            wrapMode: Text.Wrap
            text: card.message.text ?? ""
        }
        UI.Label {
            visible: text.length > 0
            width: parent.width
            wrapMode: Text.Wrap
            text: card.message.about ?? ""
            size: 12
            color: Look.sub
        }
        Item { width: 1; height: 4 }
        UI.Button {
            visible: /^https:/.test(card.message.url ?? "")
            size: "small"
            text: card.message.button || qsTr("Open")
            onClicked: {
                Phone.sponsor(card.message.id, true);
                Qt.openUrlExternally(card.message.url);
            }
        }
    }
}
