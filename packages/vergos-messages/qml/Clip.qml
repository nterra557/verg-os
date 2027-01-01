import QtQuick
import QtMultimedia

// A GIF or a video going round, silent until its sound is asked for, or the
// first moment of a film that came without a picture of its own. Made only while it is on the screen.
Item {
    id: clip

    property url source
    property bool still: false
    property bool loud: false
    readonly property bool running: player.playbackState === MediaPlayer.PlayingState && screen.sourceRect.width > 0
    readonly property bool sounds: player.hasAudio
    readonly property int remaining: Math.ceil((player.duration - player.position) / 1000)
    property int reached: 0
    property AudioOutput output: null

    // It has played with its sound to the end; the next time round is silent.
    signal ended()

    // Only once it is wanted, so a chat does not wait for the sound system.
    onLoudChanged: if (loud && !output) output = speaker.createObject(clip)
    Component {
        id: speaker
        AudioOutput {
            // Follows the default; by itself it stays on the first one.
            property MediaDevices devices: MediaDevices {}
            device: devices.defaultAudioOutput
            volume: Look.sound.level
            muted: !clip.loud
        }
    }

    MediaPlayer {
        id: player
        source: clip.source
        videoOutput: screen
        audioOutput: clip.output
        onPositionChanged: {
            if (position < clip.reached - 500) {
                clip.ended();
            }
            clip.reached = position;
        }
        loops: MediaPlayer.Infinite
        onMediaStatusChanged: if (clip.still && mediaStatus === MediaPlayer.LoadedMedia) pause()
    }
    VideoOutput {
        id: screen
        anchors.fill: parent
        fillMode: VideoOutput.PreserveAspectCrop
    }
    Component.onCompleted: if (!still) player.play()
}
