pragma Singleton

import QtQuick
import Vergos.UI as UI

// The values Help needs that the system tokens do not have, at Backup's, and
// the subjects in the design's order.
QtObject {
    readonly property color sideShade: UI.Style.contrast ? "#000000" : Qt.rgba(0, 0, 0, UI.Style.dark ? 0.12 : 0.06)
    readonly property color hairline: UI.Style.contrast ? UI.Style.contrastDivider : UI.Style.dark ? Qt.rgba(1, 1, 1, 0.08) : Qt.rgba(0, 0, 0, 0.062)
    readonly property string icon: "qrc:/qt/qml/Vergos/Help/data/org.vergos.help.svg"

    readonly property var subjects: [
        { id: "home", icon: "home", text: qsTr("Home") },
        { id: "getting-started", icon: "star", text: qsTr("Getting started") },
        { id: "using", icon: "desktop", text: qsTr("Using VERGOS") },
        { id: "apps", icon: "apps", text: qsTr("Apps and the Store") },
        { id: "windows-mode", icon: "windowsapps", text: qsTr("Windows mode") },
        { id: "security", icon: "shield", text: qsTr("Security and privacy") },
        { id: "updates", icon: "update", text: qsTr("Updates") },
        { id: "troubleshooting", icon: "wand", text: qsTr("Fixing problems") },
        { id: "install", icon: "drive", text: qsTr("Installing") }
    ]

    function subjectName(id: string): string {
        const found = subjects.find(s => s.id === id);
        return found ? found.text : "";
    }
}
