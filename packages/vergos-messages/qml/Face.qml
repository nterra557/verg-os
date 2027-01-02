import QtQuick
import QtQuick.Shapes
import Vergos.UI as UI

// The round picture of a conversation: the first letters of a name on a
// colour of its own.
Item {
    id: face

    property string name
    property bool group: false
    // Someone not in the contacts yet, in New message.
    property bool adding: false
    property real size: 42
    // A messenger, whose logo sits in the corner. Not for a text.
    property string service
    property bool badge: true
    // The person's own picture, where the messenger has one.
    property string photo
    readonly property string letters: group || adding ? "" : Phone.initials(name)
    readonly property var colours: Look.faces[group || adding ? 7 : Phone.colourOf(name)]

    implicitWidth: size
    implicitHeight: size

    Shape {
        width: face.size
        height: face.size
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeWidth: 0
            strokeColor: "transparent"
            fillGradient: LinearGradient {
                // 160 degrees, as the design draws it.
                x1: face.size * 0.33
                y1: 0
                x2: face.size * 0.67
                y2: face.size
                GradientStop { position: 0; color: face.colours[0] }
                GradientStop { position: 1; color: face.colours[1] }
            }
            PathAngleArc {
                centerX: face.size / 2
                centerY: face.size / 2
                radiusX: face.size / 2
                radiusY: face.size / 2
                startAngle: 0
                sweepAngle: 360
            }
        }
    }

    Text {
        anchors.centerIn: parent
        visible: face.letters.length > 0
        text: face.letters
        color: "#ffffff"
        font.family: UI.Style.fontFamily
        font.weight: UI.Style.weightSemiBold
        font.pixelSize: Math.round(face.size * 0.34)
    }

    Picture {
        anchors.fill: parent
        z: 1
        visible: status === Image.Ready
        from: face.photo.length > 0 && face.service.length > 0 ? face.service + ":0" : ""
        part: face.photo
        round: true
        sourceSize: Qt.size(Math.ceil(face.size * Screen.devicePixelRatio), Math.ceil(face.size * Screen.devicePixelRatio))
    }

    Loader {
        z: 2
        active: face.badge && face.service.length > 0 && face.service !== "sms"
        readonly property bool small: face.size < 40
        x: face.size - width + (small ? 5 : 4)
        y: face.size - height + (small ? 4 : 3)
        sourceComponent: Rectangle {
            width: logo.size + 3
            height: width
            radius: width / 2
            color: UI.Style.windowOpaque
            ServiceLogo {
                id: logo
                anchors.centerIn: parent
                round: true
                service: face.service
                size: face.size < 40 ? 15 : 19
            }
        }
    }

    Loader {
        anchors.centerIn: parent
        active: face.letters.length === 0
        sourceComponent: face.adding ? plus : people
    }
    Component {
        id: people
        UI.Icon {
            name: face.group ? "people" : "account"
            size: Math.round(face.size * 0.47)
            strokeWidth: 1.7
            color: "#ffffff"
        }
    }
    Component {
        id: plus
        UI.Glyph {
            path: Look.person
            width: Math.round(face.size * 0.47)
            height: width
            strokeWidth: 1.7
            color: "#ffffff"
        }
    }
}
