import QtQuick
import Vergos.UI as UI

// How many are unread.
Rectangle {
    id: badge

    property int count: 0

    visible: count > 0
    implicitHeight: Math.max(16, words.implicitHeight + 2)
    implicitWidth: Math.max(implicitHeight, words.implicitWidth + 8)
    radius: height / 2
    color: UI.Style.accent

    Text {
        id: words
        anchors.centerIn: parent
        text: badge.count > 99 ? "99+" : badge.count
        color: UI.Style.textOnAccent
        font.family: UI.Style.fontFamily
        font.weight: UI.Style.weightBold
        font.pixelSize: UI.Style.px(10)
    }
}
