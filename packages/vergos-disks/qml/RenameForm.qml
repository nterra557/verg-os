import QtQuick
import QtQuick.Layouts
import Vergos.Disks
import Vergos.UI as UI

ColumnLayout {
    id: form

    property var drive
    property var volume
    readonly property bool fits: Disks.nameFits(field.text, volume.fs)

    signal added(var change)
    signal cancelled()

    function submit() {
        if (fits && field.text.trim() !== volume.label) {
            added({ what: "rename", start: volume.start, name: field.text });
        }
    }

    spacing: 0
    Component.onCompleted: {
        field.text = volume.label;
        field.forceActiveFocus();
        field.selectAll();
    }

    UI.Label {
        Layout.fillWidth: true
        text: qsTr("Rename %1").arg(Words.volumeName(form.volume))
        size: 17
        font.weight: UI.Style.weightMedium
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignLeft
        Accessible.role: Accessible.Heading
    }
    UI.TextField {
        id: field
        Layout.fillWidth: true
        Layout.maximumWidth: 380
        Layout.topMargin: 14
        Accessible.name: qsTr("Name")
        error: !form.fits
        onAccepted: form.submit()
    }
    UI.Label {
        Layout.fillWidth: true
        Layout.topMargin: 6
        size: 13
        color: form.fits ? UI.Style.inkMuted : UI.Style.danger
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignLeft
        text: form.fits ? qsTr("Your files stay where they are.") : qsTr("That name is too long, or has something in it that a volume can't be called.")
    }
    ActionRow {
        Layout.fillWidth: true
        Layout.topMargin: 18
        UI.Button {
            text: qsTr("Add to the list")
            kind: "primary"
            enabled: form.fits && field.text.trim() !== form.volume.label
            onClicked: form.submit()
        }
        UI.Button {
            text: qsTr("Cancel")
            onClicked: form.cancelled()
        }
    }
}
