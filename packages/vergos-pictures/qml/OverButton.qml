import QtQuick
import Vergos.UI as UI

// An icon button over a picture: light on black in either scheme.
UI.IconButton {
    id: button

    property bool on: false

    implicitWidth: 34
    implicitHeight: 34
    iconColor: button.on ? Look.overAccent : Look.overInk
    iconSize: 17
    opacity: enabled ? 1 : 0.35

    background: Rectangle {
        radius: UI.Style.radiusSm
        color: button.down ? Look.overPressed : button.on ? Look.overChecked : button.lit ? Look.overHover : Qt.rgba(1, 1, 1, 0)

        Rectangle {
            visible: button.visualFocus
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.width: 2
            border.color: "#ffffff"
        }
    }
}
