import QtQuick
import Vergos.UI as UI

// Which messenger something is from: its own logo on white, round on a
// person's picture and square in a row of choices.
Rectangle {
    id: logo

    property string service
    property real size: 22
    property bool round: false
    readonly property var about: Look.logos[service] ?? { colour: "transparent", path: "" }

    implicitWidth: size
    implicitHeight: size
    radius: round ? size / 2 : size * 0.32
    color: "#ffffff"
    visible: about.path.length > 0

    UI.Glyph {
        anchors.centerIn: parent
        width: Math.round(logo.size * 0.73)
        height: width
        fillPath: logo.about.path
        color: logo.about.colour
    }
}
