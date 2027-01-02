import QtQuick
import Vergos.Pictures
import Vergos.UI as UI

// One picture in the grid. The same few hundred of these are used again for
// whichever pictures are on screen, so nothing here is built per picture.
Item {
    id: tile

    // Which picture it shows now, or -1 when it is spare.
    property int at: -1
    property photo shown
    property bool ticked: false
    property bool choosing: false
    property bool showHeart: true
    property bool current: false

    signal opened()
    signal toggled(bool range)
    signal menuRequested(real x, real y)

    readonly property bool hot: area.containsMouse || tick.containsMouse

    visible: at >= 0
    Accessible.role: Accessible.Button
    Accessible.name: shown.name
    Accessible.checkable: choosing
    Accessible.checked: ticked
    Accessible.onPressAction: tile.opened()

    Item {
        id: sheet
        anchors.fill: parent
        scale: tile.ticked ? 0.93 : 1
        Behavior on scale {
            NumberAnimation { duration: UI.Style.motionFast; easing: UI.Style.easeOut }
        }

        Rectangle {
            anchors.fill: parent
            radius: 5
            color: UI.Style.surfaceRest
        }
        Image {
            id: picture
            anchors.fill: parent
            source: tile.at >= 0 ? tile.shown.thumb : ""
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
        // Nothing to draw: a clip, or a file that can't be read.
        UI.Icon {
            visible: tile.at >= 0 && picture.status === Image.Error
            anchors.centerIn: parent
            name: tile.shown.film ? "video" : "pictures"
            size: 26
            color: UI.Style.iconMuted
        }
        Rectangle {
            anchors.fill: parent
            radius: 5
            opacity: tile.hot || tile.ticked ? 1 : 0
            visible: opacity > 0
            gradient: Gradient {
                GradientStop { position: 0; color: Qt.rgba(0, 0, 0, 0.42) }
                GradientStop { position: 0.38; color: Qt.rgba(0, 0, 0, 0) }
            }
            Behavior on opacity {
                NumberAnimation { duration: UI.Style.hoverDuration }
            }
        }
        Loader {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 7
            active: tile.showHeart && tile.at >= 0 && tile.shown.favourite
            sourceComponent: UI.Glyph {
                width: 15
                height: 15
                fillPath: PicturesIcons.heart
                color: "#ffffff"
            }
        }
    }

    UI.FocusRing {
        visible: tile.current
        targetRadius: 5
    }

    MouseArea {
        id: area
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: event => {
            if (event.button === Qt.RightButton) {
                tile.menuRequested(event.x, event.y);
            } else if (tile.choosing || (event.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))) {
                tile.toggled((event.modifiers & Qt.ShiftModifier) !== 0);
            } else {
                tile.opened();
            }
        }
        onPressAndHold: tile.toggled(false)
    }

    MouseArea {
        id: tick
        x: LayoutMirroring.enabled ? tile.width - width : 0
        width: Math.min(37, tile.width)
        height: 37
        hoverEnabled: true
        onClicked: event => tile.toggled((event.modifiers & Qt.ShiftModifier) !== 0)

        Loader {
            x: 8
            y: 8
            active: tile.at >= 0 && (tile.hot || tile.choosing || tile.ticked)
            sourceComponent: Rectangle {
                width: 21
                height: 21
                radius: 6
                color: tile.ticked ? Look.tick : Qt.rgba(0, 0, 0, 0.25)
                border.width: 1.6
                border.color: tile.ticked ? Look.tick : "#ffffff"

                UI.Icon {
                    visible: tile.ticked
                    anchors.centerIn: parent
                    name: "check"
                    size: 14
                    strokeWidth: 3
                    color: "#0f1530"
                }
            }
        }
    }
}
