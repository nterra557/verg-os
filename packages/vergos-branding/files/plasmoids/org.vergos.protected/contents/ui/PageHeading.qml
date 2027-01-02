import QtQuick
import Vergos.UI as UI

// The heading of a page inside the drawer: Back where the summary has its
// icon.
UI.DrawerHeading {
    id: heading

    signal back()

    function focusFirst(): void {
        backButton.forceActiveFocus(Qt.TabFocusReason);
    }

    UI.IconButton {
        id: backButton
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -3
        width: 34
        height: 34
        iconName: LayoutMirroring.enabled ? "forward" : "back"
        iconSize: 20
        tip: qsTr("Back to security")
        onClicked: heading.back()
    }
}
