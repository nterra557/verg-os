pragma Singleton

import QtQuick
import Vergos.UI as UI

// What the board gives Disks that the system tokens do not have.
QtObject {
    readonly property color sideShade: UI.Style.contrast ? "#000000" : Qt.rgba(0, 0, 0, UI.Style.dark ? 0.12 : 0.03)
    // On the danger colour, which is light in the dark scheme.
    readonly property color overDanger: UI.Style.dark ? "#2b0d0a" : "#ffffff"
    readonly property int sideWidth: 224
    readonly property int sideFolded: 56
    // Under this the sidebar is its icons.
    readonly property int narrow: 900
}
