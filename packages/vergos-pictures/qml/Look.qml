pragma Singleton

import QtQuick
import Vergos.UI as UI

// What the board gives Pictures that the system tokens do not have. The
// ground behind a picture is black in both schemes, so what sits on it has
// colours of its own; the panel beside it follows the scheme.
QtObject {
    readonly property color sideShade: UI.Style.contrast ? "#000000" : Qt.rgba(0, 0, 0, UI.Style.dark ? 0.12 : 0.03)
    readonly property color ground: UI.Style.contrast ? "#000000" : "#0b0c10"
    readonly property color panel: UI.Style.contrast ? "#000000" : UI.Style.dark ? "#14161c" : "#f3f3f3"
    readonly property color overInk: "#ffffff"
    readonly property color overMuted: Qt.rgba(1, 1, 1, UI.Style.contrast ? 1 : 0.62)
    readonly property color overHover: Qt.rgba(1, 1, 1, 0.11)
    readonly property color overPressed: Qt.rgba(1, 1, 1, 0.07)
    readonly property color overChecked: Qt.rgba(1, 1, 1, 0.14)
    readonly property color overAccent: UI.Style.contrast ? UI.Style.accent : UI.Style.systemAccent
    readonly property color tick: UI.Style.contrast ? UI.Style.accent : UI.Style.systemAccent
    readonly property int sideWidth: 224
    readonly property int sideFolded: 56
    // Under this the sidebar is its icons and the panels are narrower.
    readonly property int narrow: 900
}
