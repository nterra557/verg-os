import QtQuick
import QtQuick.Window
import Vergos.UI as UI
import Vergos.SystemDialogs
import Vergos.SystemDialogs.Backend

// The Ctrl+Alt+Del screen on the desktop. The session service keeps it
// loaded and hidden, so it appears the moment KWin sees the keys, and it
// never runs inside the desktop shell, so a frozen shell or app cannot
// stop it. A layer surface over every screen: the desktop blurred under the
// page's own colour, strong enough that the name reads on any wallpaper.
Window {
    id: window

    visible: false
    color: "transparent"
    title: qsTr("Security options")

    Surface {
        id: surface
        window: window
        role: "overlay"
        scope: "vergos-security"
    }

    Rectangle {
        id: dim
        anchors.fill: parent
        color: Qt.alpha(UI.Style.ground, surface.blurAvailable ? 0.7 : 0.92)
    }

    MouseArea {
        anchors.fill: parent
    }

    SecurityContent {
        id: content
        anchors.fill: parent
        focus: true
    }

    ParallelAnimation {
        id: arrive
        NumberAnimation { target: dim; property: "opacity"; from: 0; to: 1; duration: UI.Style.motionFast; easing: UI.Style.easeOut }
        NumberAnimation { target: content; property: "opacity"; from: 0; to: 1; duration: UI.Style.motionFast; easing: UI.Style.easeOut }
    }

    Instantiator {
        model: Qt.application.screens
        delegate: Backdrop {
            required property var modelData
            required property int index
            tint: UI.Style.ground
            dim: 0.7
            // From the list itself (see PermissionPrompt.qml).
            targetScreen: Qt.application.screens[index]
            open: surface.host.length > 0 && !shares(surface.host)
        }
    }

    function sync() {
        if (Security.open) {
            surface.show();
            content.takeFocus();
            arrive.restart();
        } else {
            surface.hide();
        }
    }

    Connections {
        target: Security
        function onOpenChanged() {
            window.sync();
        }
    }

    Component.onCompleted: sync()
}
