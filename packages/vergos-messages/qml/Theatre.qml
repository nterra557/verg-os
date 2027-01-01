import QtQuick
import QtMultimedia
import Vergos.UI as UI

// A video with its sound, in the viewer.
Item {
    id: theatre

    readonly property var sound: Look.sound
    property url source
    property real roomWidth
    property real roomHeight
    readonly property size natural: output.sourceRect.width > 0 ? Qt.size(output.sourceRect.width, output.sourceRect.height) : Qt.size(480, 270)
    readonly property real fit: Math.min(1.6, roomWidth / natural.width, (roomHeight - 52) / natural.height)
    readonly property bool playing: player.playbackState === MediaPlayer.PlayingState

    // A tall or small video still gets a bar its controls fit in.
    implicitWidth: Math.max(300, Math.min(roomWidth, 460), natural.width * fit)
    implicitHeight: natural.height * fit + 52

    function toggle(): void {
        if (playing) {
            player.pause();
        } else {
            // As in Sound.qml: no silence after a pause.
            if (player.playbackState === MediaPlayer.PausedState) {
                player.position = player.position;
            }
            player.play();
        }
    }

    function mute(): void {
        if (theatre.sound.muted && theatre.sound.volume === 0) {
            theatre.sound.volume = 0.5;
        }
        theatre.sound.muted = !theatre.sound.muted;
    }
    function louder(step: real): void {
        theatre.sound.volume = Math.max(0, Math.min(1, theatre.sound.volume + step));
        theatre.sound.muted = theatre.sound.volume === 0;
    }

    MediaPlayer {
        id: player
        source: theatre.source
        videoOutput: output
        audioOutput: AudioOutput {
            // Follows the default; by itself it stays on the first one.
            property MediaDevices devices: MediaDevices {}
            device: devices.defaultAudioOutput
            volume: theatre.sound.level
            muted: theatre.sound.muted
        }
    }
    Component.onCompleted: player.play()

    VideoOutput {
        id: output
        anchors.horizontalCenter: parent.horizontalCenter
        width: theatre.natural.width * theatre.fit
        height: theatre.natural.height * theatre.fit
        TapHandler {
            onTapped: theatre.toggle()
        }
    }
    Item {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 40
        UI.IconButton {
            id: button
            anchors.verticalCenter: parent.verticalCenter
            compact: true
            iconName: theatre.playing ? "" : "play"
            glyph: theatre.playing ? Look.pause : ""
            iconSize: 18
            iconColor: "#ffffff"
            tip: theatre.playing ? qsTr("Pause") : qsTr("Play")
            onClicked: theatre.toggle()
        }
        UI.Slider {
            anchors.left: button.right
            anchors.leftMargin: 8
            anchors.right: time.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            from: 0
            to: Math.max(1, player.duration)
            value: player.position
            accessibleName: qsTr("Position")
            valueText: Look.length(Math.floor(value / 1000))
            onMoved: player.position = value
        }
        UI.Label {
            id: time
            anchors.right: speaker.left
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            size: 12.5
            color: "#ffffff"
            text: Look.length(Math.floor(player.position / 1000)) + " / " + Look.length(Math.round(player.duration / 1000))
        }
        UI.IconButton {
            id: speaker
            anchors.right: level.left
            anchors.rightMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            compact: true
            iconName: theatre.sound.muted ? "sound-off" : "sound"
            iconSize: 18
            iconColor: "#ffffff"
            tip: theatre.sound.muted ? qsTr("Unmute") : qsTr("Mute")
            onClicked: theatre.mute()
        }
        UI.Slider {
            id: level
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: 76
            wheelEnabled: true
            stepSize: 5
            value: theatre.sound.muted ? 0 : theatre.sound.volume * 100
            accessibleName: qsTr("Volume")
            onMoved: {
                theatre.sound.volume = value / 100;
                theatre.sound.muted = value === 0;
            }
        }
    }
}
