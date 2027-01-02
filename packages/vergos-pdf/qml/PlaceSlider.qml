import QtQuick
import QtQuick.Templates as T
import Vergos.UI as UI

// How far through a book or comic you are, in the ink of its page. Dragging
// says where letting go will land.
T.Slider {
    id: control

    property color ink
    property string accessibleName
    property string tipText

    implicitHeight: 28
    implicitWidth: 200
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.name: accessibleName

    background: Item {
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: 4
            radius: 2
            color: Qt.alpha(control.ink, 0.2)
        }
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            x: control.mirrored ? parent.width - width : 0
            width: control.position * (control.availableWidth - 18) + 9
            height: 4
            radius: 2
            color: Qt.alpha(control.ink, 0.7)
        }
    }
    handle: Rectangle {
        x: control.leftPadding + control.visualPosition * (control.availableWidth - width)
        y: (control.height - height) / 2
        width: 18
        height: 18
        radius: 9
        color: "#ffffff"
        border.width: 1
        border.color: Qt.rgba(0, 0, 0, 0.25)
        scale: control.pressed ? 1.12 : 1
        Behavior on scale {
            NumberAnimation { duration: 120 }
        }
        Rectangle {
            visible: control.visualFocus
            anchors.fill: parent
            anchors.margins: -4
            radius: 13
            color: "transparent"
            border.width: 2
            border.color: UI.Style.accent
        }

        Rectangle {
            visible: control.pressed && control.tipText.length > 0
            // Never past either end of the slider.
            x: Math.max(-parent.x, Math.min((parent.width - width) / 2, control.width - parent.x - width))
            y: -height - 10
            width: Math.min(tip.implicitWidth + 20, 320)
            height: tip.implicitHeight + 12
            radius: UI.Style.radiusXs
            color: UI.Style.glassMenu
            border.width: 1
            border.color: UI.Style.borderMenu
            UI.Label {
                id: tip
                anchors.centerIn: parent
                width: Math.min(implicitWidth, 300)
                text: control.tipText
                size: 12.5
            }
        }
    }
}
