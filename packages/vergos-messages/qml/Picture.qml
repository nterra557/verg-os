import QtQuick

// A picture from a chat. One that did not come, as when the connection was
// away for a moment, is asked for again.
Image {
    id: picture

    property string from
    property string message
    property string part
    property bool round: false
    property int tries: 0
    property bool held: false

    asynchronous: true
    fillMode: Image.PreserveAspectCrop
    source: held ? "" : Phone.picture(from, message, part, round)
    onPartChanged: tries = 0
    onStatusChanged: if (status === Image.Error && tries < 5) again.start()

    Timer {
        id: again
        interval: 2000 * (picture.tries + 1)
        onTriggered: {
            picture.tries += 1;
            picture.held = true;
            picture.held = false;
        }
    }
}
