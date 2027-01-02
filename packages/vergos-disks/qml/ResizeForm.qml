import QtQuick
import QtQuick.Layouts
import Vergos.Disks
import Vergos.UI as UI

// A volume made bigger or smaller. How small it can go comes from the
// volume itself, so it is asked first.
ColumnLayout {
    id: form

    property var drive
    property var volume
    property real smallest: -1
    property bool asked: false
    readonly property string name: Words.volumeName(volume)
    readonly property bool grows: volume.canGrow
    readonly property bool shrinks: volume.canShrink && smallest > 0 && smallest < volume.size
    readonly property bool possible: drive.canRelayout && grows && (shrinks || volume.room > 0)
    readonly property real change: slider.bytes - volume.size

    signal added(var change)
    signal cancelled()

    function submit() {
        if (change !== 0 && (!volume.encrypted || password.text.length > 0)) {
            added({ what: "resize", start: volume.start, size: slider.bytes, password: volume.encrypted ? password.text : "" });
        }
    }

    readonly property string about: {
        if (!drive.canRelayout) {
            return drive.readonly ? qsTr("This drive can't be written to. Look for a lock switch on its side.") : qsTr("This drive's volumes are laid out in an older way that Disks can't resize.");
        }
        if (!grows) {
            return qsTr("A volume in %1 can't change size. Copy your files off it, remove it, and make a new one the size you want.").arg(Words.formatName(volume.fs));
        }
        const beside = volume.room > 0 ? qsTr("There is %1 free beside it to grow into.").arg(Disks.size(volume.room)) : qsTr("There is no free space beside it to grow into.");
        const small = !volume.canShrink ? qsTr("A volume in %1 can grow but not shrink.").arg(Words.formatName(volume.fs))
            : shrinks ? (volume.used >= 0 ? qsTr("It holds %1, and the smallest it can go is %2.").arg(Disks.size(volume.used)).arg(Disks.size(smallest)) : qsTr("The smallest it can go is %1.").arg(Disks.size(smallest)))
            : smallest > 0 ? qsTr("It is as small as its files let it go.") : qsTr("It can't be made smaller until it has been checked for errors.");
        return qsTr("%1 %2").arg(small).arg(beside);
    }

    spacing: 0
    Component.onCompleted: {
        if (volume.canShrink && drive.canRelayout) {
            Disks.askLimit(drive.seq, volume.start);
        } else {
            asked = true;
        }
    }
    Connections {
        target: Disks
        function onLimit(seq, start, smallest) {
            if (seq === form.drive.seq && start === form.volume.start) {
                form.smallest = smallest;
                form.asked = true;
            }
        }
    }

    UI.Label {
        Layout.fillWidth: true
        text: qsTr("Resize %1").arg(form.name)
        size: 17
        font.weight: UI.Style.weightMedium
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignLeft
        Accessible.role: Accessible.Heading
    }
    RowLayout {
        visible: !form.asked
        Layout.topMargin: 14
        Layout.bottomMargin: 6
        spacing: 10
        UI.Spinner {
            size: 16
        }
        UI.Label {
            Layout.fillWidth: true
            text: qsTr("Seeing how much room its files need")
            size: 13.5
            color: UI.Style.inkMuted
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignLeft
        }
    }
    UI.Label {
        visible: form.asked
        Layout.fillWidth: true
        Layout.maximumWidth: 620
        Layout.topMargin: 3
        text: form.about
        size: 13.5
        color: UI.Style.inkMuted
        wrapMode: Text.Wrap
        lineHeight: 1.35
        horizontalAlignment: Text.AlignLeft
    }
    SizeSlider {
        id: slider
        visible: form.asked && form.possible
        Layout.fillWidth: true
        Layout.topMargin: 14
        accessibleName: qsTr("New size")
        textSize: 17
        least: form.shrinks ? form.smallest : form.volume.size
        most: form.volume.size + form.volume.room
        bytes: form.volume.size
    }
    UI.Label {
        visible: slider.visible
        Layout.fillWidth: true
        Layout.topMargin: 6
        size: 13
        color: UI.Style.inkMuted
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignLeft
        readonly property string over: Disks.size(form.volume.room - form.change)
        text: {
            const what = form.change === 0 ? qsTr("No change yet.")
                : form.change > 0 ? qsTr("%1 bigger, leaving %2 free.").arg(Disks.size(form.change)).arg(over)
                : qsTr("%1 smaller, leaving %2 free.").arg(Disks.size(-form.change)).arg(over);
            const stay = form.volume.places.length > 0 ? qsTr("Your files stay where they are, but it has to close while it is resized.") : qsTr("Your files stay where they are.");
            return qsTr("%1 %2").arg(what).arg(stay);
        }
    }
    ColumnLayout {
        visible: slider.visible && form.volume.encrypted
        Layout.fillWidth: true
        Layout.maximumWidth: 380
        Layout.topMargin: 14
        spacing: 6
        UI.Label {
            Layout.fillWidth: true
            text: qsTr("The password that opens it")
            size: 13
            color: UI.Style.inkMuted
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignLeft
        }
        UI.TextField {
            id: password
            Layout.fillWidth: true
            Accessible.name: qsTr("The password that opens it")
            echoMode: TextInput.Password
            revealable: true
            onAccepted: form.submit()
        }
    }
    ActionRow {
        Layout.fillWidth: true
        Layout.topMargin: 18
        UI.Button {
            visible: !form.asked || form.possible
            text: qsTr("Add to the list")
            kind: "primary"
            enabled: form.asked && form.change !== 0 && (!form.volume.encrypted || password.text.length > 0)
            onClicked: form.submit()
        }
        UI.Button {
            text: form.asked && !form.possible ? qsTr("Close") : qsTr("Cancel")
            onClicked: form.cancelled()
        }
    }
}
