import QtQuick
import Vergos.UI as UI

// Who wrote the message that is answered, and how it begins.
Item {
    id: quote

    property var reply
    property color ink: UI.Style.ink
    property color bar: UI.Style.accent
    readonly property string who: reply?.out ? qsTr("You") : reply?.by ?? ""
    readonly property string words: reply ? Look.kindOf(reply) || (reply.text ?? "").replace(/\s+/g, " ") || (reply.by || reply.out ? "" : qsTr("Deleted message")) : ""

    implicitWidth: Math.max(name.visible ? name.implicitWidth : 0, line.implicitWidth) + 12
    implicitHeight: lines.height

    Rectangle {
        width: 3
        height: parent.height
        radius: 1.5
        color: quote.bar
    }
    Column {
        id: lines
        x: 11
        width: parent.width - 11
        UI.Label {
            id: name
            visible: text.length > 0
            width: parent.width
            text: quote.who
            size: 12.5
            font.weight: UI.Style.weightSemiBold
            color: quote.bar
        }
        UI.Label {
            id: line
            width: parent.width
            text: quote.words
            size: 13
            color: quote.ink
            opacity: 0.8
            tipWhenTruncated: false
        }
    }
}
