pragma ComponentBehavior: Bound

import QtQuick
import Vergos.Pictures
import Vergos.UI as UI

// The pictures either side of the one shown, with it in the middle.
Item {
    id: strip

    property PhotoSource source
    property int index: 0
    readonly property int reach: Math.ceil(width / 2 / 49) + 1

    signal picked(int index)

    clip: true

    Repeater {
        model: strip.reach * 2 + 1
        delegate: Item {
            id: one
            required property int index
            // The same picture keeps the same item as the strip moves on.
            readonly property int at: {
                const n = strip.reach * 2 + 1;
                const first = strip.index - strip.reach;
                return first + ((index - first) % n + n) % n;
            }
            readonly property int away: at - strip.index
            readonly property bool here: at === strip.index
            readonly property photo shown: strip.source && strip.source.revision >= 0 ? strip.source.at(at) : undefined
            readonly property real place: strip.width / 2 - 37 + (away < 0 ? away * 49 : away > 0 ? 79 + (away - 1) * 49 : 0)

            visible: shown.valid
            x: strip.LayoutMirroring.enabled ? strip.width - place - width : place
            anchors.verticalCenter: parent.verticalCenter
            width: here ? 74 : 44
            height: 52
            opacity: here || spot.containsMouse ? 1 : 0.55
            Accessible.role: Accessible.Button
            Accessible.name: shown.name
            Accessible.onPressAction: strip.picked(at)

            Image {
                id: picture
                anchors.fill: parent
                source: one.shown.thumb
                asynchronous: true
                mipmap: true
                visible: false
            }
            ShaderEffect {
                anchors.fill: parent
                visible: picture.status === Image.Ready
                readonly property Image source: picture
                readonly property real ratio: Screen.devicePixelRatio
                readonly property real radius: 5
                readonly property size itemSize: Qt.size(width, height)
                readonly property size pictureSize: Qt.size(picture.implicitWidth, picture.implicitHeight)
                fragmentShader: "shaders/tile.frag.qsb"
            }
            Rectangle {
                visible: picture.status !== Image.Ready
                anchors.fill: parent
                radius: 5
                color: Qt.rgba(1, 1, 1, 0.08)
            }
            Rectangle {
                visible: one.here
                anchors.fill: parent
                anchors.margins: -2
                radius: 7
                color: "transparent"
                border.width: 2
                border.color: "#ffffff"
            }
            MouseArea {
                id: spot
                anchors.fill: parent
                hoverEnabled: true
                onClicked: strip.picked(one.at)
            }
        }
    }
    WheelHandler {
        property real turned: 0
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        orientation: Qt.Vertical
        onWheel: event => {
            turned += event.angleDelta.y + event.angleDelta.x;
            const steps = Math.trunc(turned / 120);
            if (steps !== 0) {
                turned -= steps * 120;
                strip.picked(Math.max(0, Math.min(strip.source.count - 1, strip.index - steps)));
            }
        }
    }
}
