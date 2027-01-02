import QtQuick
import QtQuick.Layouts
import Vergos.Disks
import Vergos.UI as UI

// A new volume, or a fresh start for one: its name, how big, what has to be
// able to open it, and whether it is locked with a password.
ColumnLayout {
    id: form

    property var drive
    property var volume
    // In free space, so it has a size to choose; if not, what is there goes.
    readonly property bool making: volume.free
    readonly property bool plugged: drive.plugged
    property string fs: plugged ? "exfat" : "ext4"
    readonly property bool locking: fs === "ext4" && lock.checked
    readonly property bool nameOk: Disks.nameFits(name.text, fs)
    readonly property bool matches: password.text === again.text
    readonly property bool ready: nameOk && (!locking || (password.text.length > 0 && matches))

    signal added(var change)
    signal cancelled()

    readonly property var choices: [
        { fs: "ext4", title: qsTr("VERGOS only"), text: qsTr("The fastest and safest choice here. Windows and Macs can't open it.") },
        { fs: "ntfs", title: qsTr("VERGOS and Windows"), text: qsTr("For a drive you share with a Windows PC.") },
        { fs: "exfat", title: qsTr("Anything"), text: qsTr("Works with Windows, Macs, TVs, consoles and cameras.") }
    ]

    function submit() {
        if (ready) {
            added({ what: making ? "new" : "format", start: volume.start, size: making ? size.bytes : volume.size, fs: fs, name: name.text, lock: locking, password: locking ? password.text : "" });
        }
    }

    spacing: 0
    Component.onCompleted: {
        if (!making && Disks.nameFits(volume.label, fs)) {
            name.text = volume.label;
        }
        name.forceActiveFocus();
        name.selectAll();
    }

    component Caption: UI.Label {
        Layout.fillWidth: true
        size: 13
        color: UI.Style.inkMuted
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignLeft
    }

    UI.Label {
        Layout.fillWidth: true
        text: form.making ? qsTr("New volume") : qsTr("Erase and format %1").arg(Words.volumeName(form.volume))
        size: 17
        font.weight: UI.Style.weightMedium
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignLeft
        Accessible.role: Accessible.Heading
    }
    Caption {
        Layout.topMargin: 3
        size: 13.5
        text: form.making ? qsTr("Uses some or all of the %1 of free space.").arg(Disks.size(form.volume.size))
            : form.volume.used > 0 ? qsTr("Everything on it goes, all %1 of it. Copy anything you want to keep first.").arg(Disks.size(form.volume.used))
            : qsTr("Everything on it goes. Copy anything you want to keep first.")
    }

    GridLayout {
        Layout.fillWidth: true
        Layout.topMargin: 16
        columns: form.width < 480 ? 1 : 2
        columnSpacing: 14
        rowSpacing: 12

        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            spacing: 6
            Caption {
                text: qsTr("Name")
            }
            UI.TextField {
                id: name
                Layout.fillWidth: true
                Accessible.name: qsTr("Name")
                placeholderText: form.making ? qsTr("For example, Projects") : ""
                error: !form.nameOk
                onAccepted: form.submit()
            }
            Caption {
                visible: !form.nameOk
                color: UI.Style.danger
                text: qsTr("That name is too long, or has something in it that a volume can't be called.")
            }
        }
        ColumnLayout {
            visible: form.making
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            spacing: 6
            Caption {
                text: qsTr("Size")
            }
            SizeSlider {
                id: size
                Layout.fillWidth: true
                Layout.preferredHeight: name.implicitHeight
                accessibleName: qsTr("Size")
                least: Math.min(32 * 1048576, form.volume.size)
                most: form.volume.size
                bytes: form.volume.size
            }
        }
        Item {
            visible: !form.making && parent.columns === 2
            Layout.fillWidth: true
            Layout.preferredWidth: 1
        }
    }

    Caption {
        Layout.topMargin: 16
        text: qsTr("What will open it?")
    }
    ColumnLayout {
        Layout.fillWidth: true
        Layout.topMargin: 6
        spacing: 6
        Repeater {
            model: form.choices
            UI.ChoiceCard {
                required property var modelData
                Layout.fillWidth: true
                title: modelData.title
                description: modelData.text
                showIndicator: true
                checked: form.fs === modelData.fs
                onClicked: form.fs = modelData.fs
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.topMargin: 16
        spacing: 14
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 1
            UI.Label {
                Layout.fillWidth: true
                text: qsTr("Lock it with a password")
                size: 14
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignLeft
            }
            Caption {
                size: 12.5
                text: form.fs === "ext4" ? qsTr("You type it each time you open the drive.") : qsTr("Only for VERGOS volumes.")
            }
        }
        UI.Toggle {
            id: lock
            enabled: form.fs === "ext4"
            accessibleName: qsTr("Lock it with a password")
        }
    }
    GridLayout {
        visible: form.locking
        Layout.fillWidth: true
        Layout.topMargin: 12
        columns: form.width < 480 ? 1 : 2
        columnSpacing: 14
        rowSpacing: 12
        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            spacing: 6
            Caption {
                text: qsTr("Password")
            }
            UI.TextField {
                id: password
                Layout.fillWidth: true
                Accessible.name: qsTr("Password")
                echoMode: TextInput.Password
                revealable: true
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            spacing: 6
            Caption {
                text: qsTr("Password again")
            }
            UI.TextField {
                id: again
                Layout.fillWidth: true
                Accessible.name: qsTr("Password again")
                echoMode: TextInput.Password
                revealable: true
                error: text.length > 0 && !form.matches
                onAccepted: form.submit()
            }
        }
        Caption {
            Layout.columnSpan: parent.columns
            size: 12.5
            color: again.error ? UI.Style.danger : UI.Style.inkMuted
            text: again.error ? qsTr("The two passwords aren't the same.") : qsTr("Keep it somewhere safe. Nobody can open the volume without it.")
        }
    }

    ActionRow {
        Layout.fillWidth: true
        Layout.topMargin: 18
        UI.Button {
            text: qsTr("Add to the list")
            kind: "primary"
            enabled: form.ready
            onClicked: form.submit()
        }
        UI.Button {
            text: qsTr("Cancel")
            onClicked: form.cancelled()
        }
    }
}
