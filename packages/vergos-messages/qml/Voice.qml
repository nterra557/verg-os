import QtQuick
import Vergos.UI as UI

// A voice message: play it here, and how far it is.
Rectangle {
    id: voice

    required property var entry
    required property var recording
    required property bool mine
    property bool wanted: false
    readonly property var player: sound.item
    readonly property bool playing: player?.playing ?? false
    readonly property int seconds: recording.seconds ?? 0

    implicitWidth: 230
    implicitHeight: 48
    radius: 13
    color: mine ? Look.bubbleMine : Look.bubble

    function toggle(): void {
        if (player) {
            player.toggle();
        } else if (!wanted) {
            wanted = true;
            Phone.attachment(entry.id, recording, "play");
        }
    }
    Connections {
        target: Phone
        enabled: voice.wanted && !voice.player
        function onHeard(message, file) {
            if (message === voice.entry.id) {
                sound.setSource("Sound.qml", { source: file });
            }
        }
        function onSaid(what) {
            if (what === "not-fetched") {
                voice.wanted = false;
            }
        }
    }
    Loader {
        id: sound
    }

    UI.IconButton {
        id: button
        x: 7
        anchors.verticalCenter: parent.verticalCenter
        compact: true
        iconName: voice.playing ? "" : "play"
        glyph: voice.playing ? Look.pause : ""
        iconSize: 17
        iconColor: length.color
        tip: voice.playing ? qsTr("Pause") : qsTr("Play voice message")
        onClicked: voice.toggle()
    }
    Rectangle {
        id: track
        anchors.left: button.right
        anchors.leftMargin: 8
        anchors.right: length.left
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        height: 3
        radius: 1.5
        color: Qt.alpha(length.color, 0.25)
        Rectangle {
            width: parent.width * (voice.player?.progress ?? 0)
            height: parent.height
            radius: 1.5
            color: length.color
        }
    }
    UI.Label {
        id: length
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        size: 12.5
        text: Look.length(voice.playing ? Math.floor(voice.seconds * voice.player.progress) : voice.seconds)
        color: voice.mine ? Look.inkMine : UI.Style.ink
    }
}
