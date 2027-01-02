import QtQuick
import Vergos.UI as UI

// A GIF or a video, which goes round where it is while somebody can see it.
// A video is silent until the speaker in its corner is clicked, as in
// Telegram, and opens over the chat with everything to control it.
Item {
    id: film

    required property var part
    required property string conversation
    required property string message
    property bool gif: false
    property bool onScreen: false
    property real radius: 13
    property color empty: Look.bubble
    // A GIF somebody with reduced motion asked for, or a large one.
    property bool asked: false

    readonly property string still: part.still ?? ""
    readonly property bool light: (part.size ?? 0) < 20 * 1024 * 1024
    readonly property bool moves: asked || (light && !UI.Style.reducedMotion)
    readonly property bool wanted: onScreen && (moves || (!gif && still.length === 0 && !part.thumbnail && light))
    property url source
    readonly property string key: conversation + "/" + message + "/" + part.id
    readonly property bool loud: !gif && Look.loud === key
    // Not named as a Clip, which would load the video player with the chat.
    readonly property var clip: playing.item
    readonly property bool sounds: !gif && moves && clip !== null && clip.running && clip.sounds

    function speak(): void {
        if (Look.sound.volume === 0) {
            Look.sound.volume = 0.5;
        }
        Look.loud = loud ? "" : key;
    }
    function hush(): void {
        if (loud) {
            Look.loud = "";
        }
    }
    Component.onDestruction: hush()

    signal tapped()

    onWantedChanged: {
        fetch();
        if (!wanted) {
            hush();
        }
    }
    Component.onCompleted: fetch()
    function fetch(): void {
        if (wanted && source.toString().length === 0) {
            Phone.film(conversation, message, part.id, address => {
                if (film) {
                    film.source = address;
                }
            });
        }
    }

    Item {
        anchors.fill: parent
        layer.enabled: true
        layer.effect: Rounded { radius: film.radius }
        Rectangle {
            anchors.fill: parent
            color: film.empty
        }
        Image {
            anchors.fill: parent
            visible: poster.status !== Image.Ready
            fillMode: Image.PreserveAspectCrop
            source: film.part.thumbnail ? "data:image/jpeg;base64," + film.part.thumbnail : ""
        }
        Picture {
            id: poster
            anchors.fill: parent
            sourceSize: Qt.size(film.width * Screen.devicePixelRatio, film.height * Screen.devicePixelRatio)
            from: film.still.length > 0 ? film.conversation : ""
            message: film.message
            part: film.still
        }
        Loader {
            id: playing
            anchors.fill: parent
            readonly property bool on: film.wanted && film.source.toString().length > 0
            onOnChanged: {
                if (on) {
                    setSource("Clip.qml", { source: film.source, still: !film.moves });
                    item.loud = Qt.binding(() => film.loud);
                    item.ended.connect(film.hush);
                } else {
                    source = "";
                }
            }
        }
    }

    Rectangle {
        visible: film.gif ? !film.moves : !(film.moves && film.clip !== null && film.clip.running)
        anchors.centerIn: parent
        width: Math.min(46, film.height * 0.5)
        height: width
        radius: width / 2
        color: Qt.rgba(16 / 255, 18 / 255, 24 / 255, over.hovered ? 0.85 : 0.65)
        UI.Label {
            visible: film.gif
            anchors.centerIn: parent
            text: "GIF"
            size: 12
            color: "#ffffff"
            font.weight: UI.Style.weightSemiBold
        }
        UI.Icon {
            visible: !film.gif
            anchors.centerIn: parent
            name: "play"
            size: 20
            color: "#ffffff"
        }
    }
    Rectangle {
        id: corner
        readonly property bool round: film.part.round === true
        visible: !film.gif && ((film.part.seconds ?? 0) > 0 && !round || film.sounds)
        x: round ? (film.width - width) / 2 : 8
        y: round ? film.height - height - 8 : 8
        width: inside.implicitWidth + 14
        height: 24
        radius: 7
        color: Qt.rgba(16 / 255, 18 / 255, 24 / 255, press.containsMouse ? 0.85 : 0.65)
        Accessible.role: Accessible.Button
        Accessible.ignored: !film.sounds
        Accessible.name: press.says
        Accessible.onPressAction: film.speak()
        // A MouseArea keeps the click from also opening the video.
        MouseArea {
            id: press
            readonly property string says: film.loud ? qsTr("Mute") : qsTr("Unmute")
            anchors.fill: parent
            anchors.margins: -8
            enabled: film.sounds
            hoverEnabled: true
            onClicked: film.speak()
        }
        UI.LazyTooltip {
            shown: press.containsMouse
            text: press.says
        }
        Row {
            id: inside
            anchors.centerIn: parent
            spacing: 5
            UI.Label {
                anchors.verticalCenter: parent.verticalCenter
                visible: !corner.round
                text: Look.length(film.sounds ? film.clip.remaining : film.part.seconds ?? 0)
                size: 11.5
                color: "#ffffff"
            }
            UI.Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: film.sounds
                name: film.loud ? "sound" : "sound-off"
                size: 14
                color: "#ffffff"
            }
        }
    }
    HoverHandler {
        id: over
    }
    TapHandler {
        onTapped: {
            if (film.gif && !film.moves) {
                film.asked = true;
            } else {
                film.tapped();
            }
        }
    }
}
