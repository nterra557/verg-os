import QtQuick
import Vergos.Pictures
import Vergos.UI as UI

// The pictures one after another over the whole screen. The pointer brings
// up its few buttons; any arrow steps on by hand.
FocusScope {
    id: show

    property PhotoSource source
    property int index: 0
    property bool playing: true
    // The two that fade into each other take turns.
    property bool second: false

    signal closed()

    function start(at) {
        index = at;
        playing = true;
        second = false;
        one.shown = source.at(at);
        one.opacity = 1;
        two.opacity = 0;
        forceActiveFocus();
        next.restart();
    }
    function go(by) {
        if (!source || source.count === 0) {
            closed();
            return;
        }
        index = (index + by + source.count) % source.count;
        const coming = second ? one : two;
        const going = second ? two : one;
        coming.shown = source.at(index);
        coming.opacity = 1;
        going.opacity = 0;
        second = !second;
        if (playing) {
            next.restart();
        }
    }

    Keys.onPressed: event => {
        event.accepted = true;
        const ahead = show.LayoutMirroring.enabled ? -1 : 1;
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_F5) {
            closed();
        } else if (event.key === Qt.Key_Right || event.key === Qt.Key_PageDown) {
            go(event.key === Qt.Key_Right ? ahead : 1);
        } else if (event.key === Qt.Key_Left || event.key === Qt.Key_PageUp) {
            go(event.key === Qt.Key_Left ? -ahead : -1);
        } else if (event.key === Qt.Key_Space) {
            playing = !playing;
        } else {
            event.accepted = false;
        }
    }

    Timer {
        id: next
        interval: 5000
        repeat: false
        running: show.visible && show.playing
        onTriggered: show.go(1)
    }
    onPlayingChanged: if (playing) next.restart(); else next.stop()

    Rectangle {
        anchors.fill: parent
        color: "#000000"
    }

    component Slide: Image {
        property photo shown
        anchors.fill: parent
        source: shown.full
        sourceSize: Qt.size(Math.ceil(show.width * Screen.devicePixelRatio), Math.ceil(show.height * Screen.devicePixelRatio))
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        mipmap: true
        Behavior on opacity {
            NumberAnimation { duration: UI.Style.reducedMotion ? 0 : 700 }
        }
    }
    Slide { id: one }
    Slide { id: two; opacity: 0 }
    // Read ahead, so the fade never lands on an empty screen.
    Image {
        visible: false
        asynchronous: true
        source: show.visible && show.source && show.source.count > 0 ? show.source.at((show.index + 1) % show.source.count).full : ""
        sourceSize: one.sourceSize
    }

    MouseArea {
        id: area
        property point last
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: controls.shown ? Qt.ArrowCursor : Qt.BlankCursor
        onPositionChanged: mouse => {
            // Some screens report a pointer that hasn't moved.
            if (Math.abs(mouse.x - last.x) + Math.abs(mouse.y - last.y) > 3) {
                controls.shown = true;
                rest.restart();
            }
            last = Qt.point(mouse.x, mouse.y);
        }
        onClicked: show.go(1)
    }
    Timer {
        id: rest
        interval: 2500
        onTriggered: controls.shown = controls.hovered
    }

    Rectangle {
        id: controls
        property bool shown: false
        readonly property bool hovered: over.hovered
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 32
        width: buttons.width + 16
        height: 50
        radius: 12
        color: Qt.rgba(20 / 255, 22 / 255, 28 / 255, 0.92)
        opacity: shown ? 1 : 0
        visible: opacity > 0
        Behavior on opacity {
            NumberAnimation { duration: UI.Style.motionNormal }
        }
        HoverHandler {
            id: over
        }
        Row {
            id: buttons
            anchors.centerIn: parent
            spacing: 4
            OverButton {
                iconName: show.LayoutMirroring.enabled ? "chevron-right" : "chevron-left"
                tip: qsTr("Previous")
                focusPolicy: Qt.NoFocus
                onClicked: show.go(-1)
            }
            OverButton {
                glyph: show.playing ? PicturesIcons.pause : PicturesIcons.play
                tip: show.playing ? qsTr("Pause") : qsTr("Play")
                focusPolicy: Qt.NoFocus
                onClicked: show.playing = !show.playing
            }
            OverButton {
                iconName: show.LayoutMirroring.enabled ? "chevron-left" : "chevron-right"
                tip: qsTr("Next")
                focusPolicy: Qt.NoFocus
                onClicked: show.go(1)
            }
            OverButton {
                iconName: "close"
                tip: qsTr("Close")
                focusPolicy: Qt.NoFocus
                onClicked: show.closed()
            }
        }
    }
}
