import QtQuick
import Vergos.Pictures
import Vergos.UI as UI

// A picture fitted in its place, zoomed at the pointer and moved by hand.
// The small one from the grid shows at once, the picture at the size of the
// screen a moment later, and all its pixels only when zoomed in on.
Item {
    id: stage

    property photo shown
    property size wholeSize: Qt.size(0, 0)
    property bool animated: false
    property string before
    property string after
    property real sides: 0
    // 1 is the whole picture in view.
    property real zoom: 1
    property point offset: Qt.point(0, 0)

    signal contextMenu(real x, real y)
    signal doubleTapped()
    signal tapped()

    readonly property real ratio: Screen.devicePixelRatio
    readonly property real roomWidth: Math.max(1, width - sides * 2)
    readonly property real roomHeight: Math.max(1, height - (sides > 0 ? 8 : 0))
    readonly property real shape: wholeSize.height > 0 ? wholeSize.width / wholeSize.height
        : big.status === Image.Ready ? big.implicitWidth / Math.max(1, big.implicitHeight)
        : small.status === Image.Ready ? small.implicitWidth / Math.max(1, small.implicitHeight) : 1.5
    // Small pictures keep their own size.
    readonly property real fitWidth: {
        const fitted = Math.min(roomWidth, roomHeight * shape);
        return wholeSize.width > 0 ? Math.min(fitted, wholeSize.width / ratio) : fitted;
    }
    readonly property real wholeZoom: wholeSize.width > 0 ? Math.max(1, wholeSize.width / ratio / Math.max(1, fitWidth)) : 4
    readonly property real mostZoom: Math.max(8, wholeZoom * 4)
    // In steps, so a window being resized doesn't load it again each pixel.
    readonly property size screenSize: Qt.size(Math.ceil(roomWidth * ratio / 256) * 256, Math.ceil(roomHeight * ratio / 256) * 256)

    clip: true
    Accessible.role: Accessible.Graphic
    Accessible.name: shown.name

    function reset() {
        zoom = 1;
        offset = Qt.point(0, 0);
    }
    function settle(x, y) {
        const w = fitWidth * zoom, h = fitWidth / shape * zoom;
        const mx = Math.max(0, (w - width) / 2 + (w > width ? 24 : 0));
        const my = Math.max(0, (h - height) / 2 + (h > height ? 24 : 0));
        offset = Qt.point(Math.max(-mx, Math.min(mx, x)), Math.max(-my, Math.min(my, y)));
    }
    function zoomAt(factor, x, y) {
        const next = Math.max(1, Math.min(mostZoom, zoom * factor));
        const cx = x - width / 2, cy = y - height / 2;
        const share = next / zoom;
        const ox = cx - (cx - offset.x) * share, oy = cy - (cy - offset.y) * share;
        zoom = next;
        settle(ox, oy);
    }
    function toWhole(x, y) {
        zoomAt(wholeZoom / zoom, x, y);
    }

    Item {
        id: frame
        x: (stage.width - width) / 2 + stage.offset.x
        y: (stage.height - height) / 2 + stage.offset.y
        width: stage.fitWidth * stage.zoom
        height: width / stage.shape

        Image {
            id: small
            anchors.fill: parent
            source: stage.shown.thumb
            asynchronous: true
            visible: big.status !== Image.Ready && !moving.visible
        }
        Image {
            id: big
            anchors.fill: parent
            source: stage.shown.full
            sourceSize: stage.screenSize
            asynchronous: true
            mipmap: true
            retainWhileLoading: false
            visible: status === Image.Ready && whole.status !== Image.Ready && !moving.visible
        }
        Image {
            id: whole
            anchors.fill: parent
            // One real pixel for each of the picture's at 100%.
            readonly property bool wanted: stage.zoom * stage.fitWidth * stage.ratio > big.implicitWidth * 1.1 && big.status === Image.Ready
                && (stage.wholeSize.width === 0 || stage.wholeSize.width > big.implicitWidth)
            property bool kept: false
            onWantedChanged: if (wanted) kept = true
            source: kept ? stage.shown.full : ""
            sourceSize: Qt.size(12000, 12000)
            asynchronous: true
            smooth: stage.zoom < stage.wholeZoom * 2.5
            mipmap: stage.zoom < stage.wholeZoom
        }
        AnimatedImage {
            id: moving
            anchors.fill: parent
            source: stage.animated ? stage.shown.url : ""
            visible: status === AnimatedImage.Ready
        }
    }
    onShownChanged: whole.kept = false

    // The ones either side are read ahead, so the arrows never wait.
    Image {
        visible: false
        asynchronous: true
        source: big.status === Image.Ready ? stage.after : ""
        sourceSize: stage.screenSize
    }
    Image {
        visible: false
        asynchronous: true
        source: big.status === Image.Ready ? stage.before : ""
        sourceSize: stage.screenSize
    }

    UI.Spinner {
        anchors.centerIn: parent
        visible: big.status === Image.Loading && small.status !== Image.Ready
        size: 28
        color: "#ffffff"
    }
    UI.Label {
        anchors.centerIn: parent
        width: Math.min(420, parent.width - 160)
        visible: big.status === Image.Error && stage.shown.path.length > 0 && !moving.visible
        text: qsTr("This picture is damaged or isn't a kind Pictures can open.")
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        color: Look.overMuted
    }

    MouseArea {
        id: hand
        property point from
        property point started
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: stage.zoom > 1 ? (pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor) : Qt.ArrowCursor
        onPressed: mouse => {
            from = Qt.point(mouse.x, mouse.y);
            started = stage.offset;
        }
        onPositionChanged: mouse => {
            if (stage.zoom > 1 && (pressedButtons & Qt.LeftButton)) {
                stage.settle(started.x + mouse.x - from.x, started.y + mouse.y - from.y);
            }
        }
        onClicked: mouse => {
            if (mouse.button === Qt.RightButton) {
                stage.contextMenu(mouse.x, mouse.y);
            } else {
                stage.tapped();
            }
        }
        onDoubleClicked: mouse => {
            if (mouse.button !== Qt.LeftButton) {
                return;
            }
            if (stage.zoom > 1) {
                stage.reset();
            } else {
                stage.zoomAt(Math.max(2, stage.wholeZoom), mouse.x, mouse.y);
            }
            stage.doubleTapped();
        }
    }
    WheelHandler {
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: event => {
            const finger = event.device.type === PointerDevice.TouchPad;
            if (finger && !(event.modifiers & Qt.ControlModifier) && stage.zoom > 1) {
                stage.settle(stage.offset.x + event.pixelDelta.x, stage.offset.y + event.pixelDelta.y);
            } else {
                stage.zoomAt(Math.pow(1.0015, event.angleDelta.y), event.x, event.y);
            }
        }
    }
    PinchHandler {
        id: pinch
        target: null
        property real last: 1
        onActiveChanged: last = 1
        onActiveScaleChanged: {
            if (active) {
                stage.zoomAt(activeScale / last, centroid.position.x, centroid.position.y);
                last = activeScale;
            }
        }
    }
}
