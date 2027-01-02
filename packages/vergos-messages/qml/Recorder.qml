import QtQuick
import QtMultimedia

// The microphone, from the moment a voice message is begun until it is sent
// or thrown away.
Item {
    id: recorder

    property string ending: "ogg"
    readonly property int seconds: Math.floor(tape.duration / 1000)
    property bool keep: false
    property bool over: false
    property url packing

    signal done(url file, int seconds)
    signal failed(string why)

    function finish(send: bool): void {
        keep = send;
        over = true;
        tape.stop();
    }

    CaptureSession {
        audioInput: AudioInput {}
        recorder: MediaRecorder {
            id: tape
            property int length: 0
            onDurationChanged: if (duration > 0) length = duration
            // Qt cannot write Opus into an Ogg file, which is what Telegram
            // plays, so the sound is packed once it is all there.
            mediaFormat {
                fileFormat: MediaFormat.Wave
                audioCodec: MediaFormat.AudioCodec.Wave
            }
            audioChannelCount: 1
            audioSampleRate: 48000
            onRecorderStateChanged: {
                if (recorderState !== MediaRecorder.StoppedState || !recorder.over) {
                    return;
                }
                // Shorter than this was a slip of the hand.
                if (recorder.keep && length >= 700) {
                    recorder.packing = actualLocation;
                    Phone.packRecording(actualLocation, recorder.ending);
                } else {
                    Phone.dropRecording(actualLocation);
                    recorder.done("", 0);
                }
            }
            onErrorOccurred: {
                Phone.dropRecording(actualLocation);
                recorder.failed("not-recorded");
            }
        }
    }
    Connections {
        target: Phone
        function onPacked(file, from) {
            if (from.toString() !== recorder.packing.toString()) {
                return;
            }
            recorder.packing = "";
            if (file.toString().length > 0) {
                recorder.done(file, Math.max(1, Math.round(tape.length / 1000)));
            } else {
                recorder.failed("not-recorded");
            }
        }
    }
    // Another chat was opened: nobody asked to keep it.
    Component.onDestruction: if (!over) Phone.dropRecording(tape.actualLocation)
    MediaDevices {
        id: devices
    }
    Component.onCompleted: {
        if (devices.audioInputs.length === 0) {
            Qt.callLater(recorder.failed, "no-microphone");
            return;
        }
        tape.outputLocation = "file://" + Phone.recordingPath("wav");
        tape.record();
    }
}
