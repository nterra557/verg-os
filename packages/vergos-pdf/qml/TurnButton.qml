import QtQuick
import Vergos.UI as UI

// The arrow at either side of a page. The same way round in every language:
// it points where the page goes.
UI.IconButton {
    id: button

    property bool onLeft: false
    property color ink: "#ffffff"
    property int inset: 18
    // Over a picture, where an arrow alone could be lost.
    property bool backed: false

    anchors.verticalCenter: parent.verticalCenter
    // Not mirrored, so never by an anchor.
    x: onLeft ? inset : parent.width - width - inset
    LayoutMirroring.enabled: false
    implicitWidth: 40
    implicitHeight: 56
    iconName: onLeft ? "chevron-left" : "chevron-right"
    iconSize: 20
    iconColor: Qt.alpha(ink, hovered ? 1 : 0.7)
    background: Rectangle {
        radius: UI.Style.radiusSm
        color: button.backed ? Qt.rgba(0, 0, 0, button.hovered ? 0.7 : 0.45) : Qt.alpha(button.ink, button.down ? 0.16 : button.hovered ? 0.09 : 0)
        Rectangle {
            visible: button.visualFocus
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.width: 2
            border.color: UI.Style.accent
        }
    }
}
