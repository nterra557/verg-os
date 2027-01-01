import QtQuick
import QtQuick.Templates as T
import Vergos.UI as UI

// The 44px round buttons at the bottom right of the Ctrl+Alt+Del screen
// (network, accessibility), solid like the boxes above, with an 18px icon.
// Each opens a VERGOS menu above it; its name shows as a tooltip.
T.AbstractButton {
    id: control

    property string iconName
    property string label
    property var entries: []

    signal navigate(int dx, int dy)

    implicitWidth: 44
    implicitHeight: 44
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.name: label
    Accessible.role: Accessible.ButtonMenu

    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    Keys.onLeftPressed: navigate(-1, 0)
    Keys.onRightPressed: navigate(1, 0)
    Keys.onUpPressed: navigate(0, -1)
    Keys.onDownPressed: navigate(0, 1)

    onClicked: {
        if (menu.opened) {
            menu.close();
            return;
        }
        menu.entries = control.entries;
        menu.open();
    }

    background: Rectangle {
        radius: 22
        color: UI.Style.contrast ? UI.Style.ground : UI.Style.dark ? Qt.tint(UI.Style.ground, UI.Style.surfaceTrack) : "#ffffff"
        border.width: 1
        border.color: UI.Style.dark ? UI.Style.borderOnWallpaperField : UI.Style.borderControl

        Rectangle {
            anchors.fill: parent
            radius: 22
            color: control.down ? UI.Style.accentBorder : control.hovered || control.activeFocus || menu.opened ? UI.Style.accentSelected : Qt.alpha(UI.Style.accentSelected, 0)
            Behavior on color {
                ColorAnimation { duration: UI.Style.hoverDuration }
            }
        }

        UI.FocusRing {
            visible: control.visualFocus
            targetRadius: 22
        }
    }

    contentItem: Item {
        UI.Icon {
            anchors.centerIn: parent
            name: control.iconName
            size: 18
            strokeWidth: 2
            color: UI.Style.iconInk
        }
    }

    UI.Tooltip {
        visible: control.hovered && !menu.opened
        text: control.label
        y: -implicitHeight - 8
    }

    UI.Menu {
        id: menu
        // Bound, as the menu only knows its size once its rows are made.
        x: control.width - width
        y: -height - 8
        minimumWidth: 220
        // Without this nothing holds the keyboard afterwards, and Escape no
        // longer closes the screen.
        onClosed: control.forceActiveFocus(Qt.PopupFocusReason)
    }
}
