import QtQuick
import QtQuick.Window
import Vergos.UI as UI

// The 44px bar on top. At the side it has Keep open, Open as a window and
// Close; as a window, Move to the side before the usual three.
Item {
    id: strip

    property bool windowed: false
    property bool pinned: false
    property real corner: UI.Style.windowRadius

    signal pinClicked()
    signal windowClicked()
    signal sideClicked()
    signal closeClicked()
    signal grabbed(point at)
    signal dragged(point at)
    signal dropped()

    implicitHeight: UI.Style.titleBarHeightTall

    component StripButton: Item {
        id: button
        property string iconName
        property string glyph
        property string tip
        property bool on: false
        signal clicked()

        width: 44
        height: strip.height
        Accessible.role: Accessible.Button
        Accessible.name: tip
        Accessible.onPressAction: clicked()

        Rectangle {
            anchors.fill: parent
            color: area.pressed ? UI.Style.surfaceSubtlePressed : area.containsMouse ? UI.Style.surfaceSubtleHover : UI.Style.surfaceSubtleHoverClear
            Behavior on color { ColorAnimation { duration: UI.Style.hoverDuration } }
        }
        UI.Icon {
            visible: button.iconName.length > 0
            anchors.centerIn: parent
            name: button.iconName
            size: 16
            strokeWidth: 1.7
            color: button.on ? UI.Style.accent : area.containsMouse ? UI.Style.ink : UI.Style.inkMuted
        }
        UI.Glyph {
            visible: button.glyph.length > 0
            anchors.centerIn: parent
            width: 16
            height: 16
            path: button.glyph
            strokeWidth: 1.7
            color: area.containsMouse ? UI.Style.ink : UI.Style.inkMuted
        }
        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            onClicked: button.clicked()
        }
        UI.LazyTooltip {
            text: button.tip
            shown: area.containsMouse && !area.pressed
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        property point origin
        property bool moving: false
        // Dragged off the side it becomes a window while still held, and
        // the drag stays this bar's until it is let go.
        property bool ours: false
        onPressed: mouse => {
            origin = Qt.point(mouse.x, mouse.y);
            moving = false;
        }
        onPositionChanged: mouse => {
            if (pressedButtons !== Qt.LeftButton) {
                return;
            }
            // The bar moves with the panel, so where the pointer is comes
            // from the window it is in.
            const at = mapToItem(null, mouse.x, mouse.y);
            if (!moving && Math.abs(mouse.x - origin.x) + Math.abs(mouse.y - origin.y) > 4) {
                moving = true;
                ours = !strip.windowed;
                if (!ours) {
                    strip.Window.window.startSystemMove();
                } else {
                    strip.grabbed(mapToItem(null, origin.x, origin.y));
                }
            }
            if (moving && ours) {
                strip.dragged(at);
            }
        }
        onReleased: {
            if (moving && ours) {
                strip.dropped();
            }
            moving = false;
        }
        onCanceled: {
            if (moving && ours) {
                strip.dropped();
            }
            moving = false;
        }
        onDoubleClicked: mouse => {
            if (mouse.button !== Qt.LeftButton) {
                return;
            }
            if (strip.windowed) {
                strip.Window.window.frame.toggleMaximised();
            } else {
                strip.windowClicked();
            }
        }
        onClicked: mouse => {
            if (mouse.button === Qt.RightButton && strip.windowed && UI.System.hasWindowMenu()) {
                UI.System.showWindowMenu();
            }
        }
    }

    Row {
        x: 14
        height: parent.height
        spacing: 10
        UI.ThemeIcon {
            anchors.verticalCenter: parent.verticalCenter
            width: 20
            height: 20
            name: "vergos-messages"
        }
        UI.Label {
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Messages")
            font.weight: UI.Style.weightMedium
        }
    }

    Row {
        anchors.right: parent.right
        height: parent.height

        StripButton {
            visible: strip.windowed
            glyph: Look.side
            tip: qsTr("Move to the side")
            onClicked: strip.sideClicked()
        }
        StripButton {
            visible: !strip.windowed
            iconName: "pin"
            on: strip.pinned
            tip: strip.pinned ? qsTr("Close when I click away") : qsTr("Keep open")
            onClicked: strip.pinClicked()
        }
        StripButton {
            visible: !strip.windowed
            glyph: Look.enlarge
            tip: qsTr("Open as a window")
            onClicked: strip.windowClicked()
        }
        UI.WindowButton {
            visible: !strip.windowed
            kind: "close"
            width: 44
            height: strip.height
            cornerRadius: strip.corner
            onClicked: strip.closeClicked()
        }
        UI.WindowButtons {
            visible: strip.windowed
            frame: strip.windowed ? strip.Window.window?.frame ?? null : null
            buttonHeight: strip.height
            cornerRadius: strip.corner
        }
    }
}
