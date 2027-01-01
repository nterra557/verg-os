import QtQuick
import QtQuick.Window
import Vergos.UI as UI

// The app's opening: a dark metal honeycomb over the window that clears cell by cell to show
// it. The window is live behind it and loads as it always does. The whole of this is thrown
// away when it is over.
Item {
    id: opening

    // What it clears to show.
    required property Item scene
    // Says whether the scene has its pictures.
    required property var ready
    required property var frame
    // The whole opening, or the honeycomb already lit and clearing at once.
    property bool full: true
    property real corner: 0
    property bool showButtons: true
    signal finished()

    // Seconds. A frame that took long counts as a short one, so that work done behind the
    // opening slows it for a moment and does not make it jump.
    readonly property real traced: 0.55
    readonly property real zoomFrom: 0.46
    readonly property real zoomed: 1.7
    readonly property real clears: full ? 0.95 : 0.6
    readonly property real least: full ? zoomed + 0.12 : 0.22
    readonly property int longestWait: 6000
    property real elapsed: -0.16
    property real clearedFrom: -1
    property bool hurried: false
    property double startedAt: 0

    // Drawn smaller above 1440p, and smaller again on a graphics card that falls behind.
    readonly property real wide: width * Screen.devicePixelRatio
    readonly property real high: height * Screen.devicePixelRatio
    property real quality: 1
    readonly property real share: quality * Math.min(1, 1440 / Math.max(1, high), Math.sqrt(6000000 / Math.max(1, wide * high)))
    readonly property size drawn: Qt.size(Math.max(1, Math.ceil(wide * share)), Math.max(1, Math.ceil(high * share)))
    property var frames: []

    function skip() {
        hurried = true;
    }

    function step(took: real) {
        const now = Date.now();
        if (startedAt === 0) {
            startedAt = now;
        }
        elapsed += Math.min(0.05, took);
        if (clearedFrom < 0) {
            const due = elapsed >= least || (hurried && elapsed > 0.05);
            if (due && (now - startedAt >= longestWait || ready())) {
                clearedFrom = elapsed;
            }
        } else if (elapsed > clearedFrom + clears + 0.05) {
            finished();
            return;
        }
        watchSpeed(took);
    }

    // The middle one of the last dozen, so that a few long frames while the library loads do
    // not count against the graphics card.
    function watchSpeed(took: real) {
        frames.push(took);
        if (frames.length < 12) {
            return;
        }
        const middle = frames.sort((a, b) => a - b)[6];
        frames = [];
        if (middle < 0.04) {
            return;
        }
        if (quality === 1) {
            quality = 0.5;
        } else {
            hurried = true;
        }
    }

    // All there is until the graphics card is known to be one, so that the processor is never
    // asked to draw the honeycomb.
    Rectangle {
        anchors.fill: parent
        visible: !effect.visible
        radius: opening.corner
        color: "#030407"
    }

    FrameAnimation {
        running: OpeningPlan.cardDrawing
        onTriggered: opening.step(frameTime)
    }

    ShaderEffectSource {
        id: live
        visible: false
        sourceItem: opening.scene
        hideSource: effect.visible && effect.clearing < 0.84
        textureSize: opening.drawn
    }

    ShaderEffect {
        id: effect
        anchors.fill: parent
        visible: OpeningPlan.cardDrawing
        layer.enabled: opening.share < 1
        layer.smooth: true
        layer.textureSize: opening.drawn

        function clamped(x: real): real {
            return Math.max(0, Math.min(1, x));
        }
        function eased(x: real): real {
            return x < 0.5 ? 8 * Math.pow(x, 4) : 1 - Math.pow(-2 * x + 2, 4) / 2;
        }

        readonly property real now: Math.max(0, opening.elapsed)
        readonly property real drawing: clamped((now - 0.04) / (opening.traced - 0.04))
        property var window: live
        property size area: opening.drawn
        property real time: opening.full ? now : now + 1.3
        property real clearing: opening.clearedFrom < 0 ? 0 : clamped((opening.elapsed - opening.clearedFrom) / opening.clears)
        property real depth: opening.full
            ? eased(clamped((now - opening.zoomFrom) / (opening.zoomed - opening.zoomFrom))) + Math.max(0, now - opening.zoomed) * 0.012
            : 1 + 0.02 * now
        property real trace: now < 0.04 ? 0 : drawing < 1 ? drawing * drawing * (3 - 2 * drawing) * 0.9999 : 1 + (now - opening.traced) * 1.6
        property real front: opening.full ? Math.pow(clamped(now - opening.zoomFrom - 0.05), 1.5) * 15 : 9 + time * 30
        property real lit: opening.full ? 0 : 1
        property real corner: opening.corner * Screen.devicePixelRatio * opening.share
        fragmentShader: "qrc:/qt/qml/Vergos/Games/shaders/opening.frag.qsb"
    }

    // Nothing pressed during the opening reaches the window under it. The keys and a
    // controller are kept back by OpeningPlan.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onPressed: opening.skip()
        onWheel: event => event.accepted = true
    }

    Connections {
        target: OpeningPlan
        function onPressed() { opening.skip() }
    }

    UI.WindowButtons {
        anchors.right: parent.right
        visible: opening.showButtons
        frame: opening.frame
        buttonHeight: UI.Style.titleBarHeightTall
    }
}
