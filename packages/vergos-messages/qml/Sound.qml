import QtQuick
import QtMultimedia

// Made the first time a voice message is played, so opening Messages does
// not wait for the sound system.
Item {
    property alias source: player.source
    readonly property bool playing: player.playbackState === MediaPlayer.PlayingState
    readonly property real progress: player.duration > 0 ? player.position / player.duration : 0

    function toggle(): void {
        if (playing) {
            player.pause();
        } else {
            // Qt's audio clock falls behind while paused and plays silence
            // to catch up, unless told where it is.
            if (player.playbackState === MediaPlayer.PausedState) {
                player.position = player.position;
            }
            player.play();
        }
    }
    MediaPlayer {
        id: player
        audioOutput: AudioOutput {
            // Follows the default; by itself it stays on the first one.
            property MediaDevices devices: MediaDevices {}
            device: devices.defaultAudioOutput
        }
    }
    Component.onCompleted: player.play()
}
