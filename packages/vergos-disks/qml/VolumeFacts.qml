import QtQuick
import QtQuick.Layouts
import Vergos.Disks
import Vergos.UI as UI

// The chosen volume: what it is, how full, and what can be done to it.
ColumnLayout {
    id: facts

    property var drive
    property var volume
    readonly property bool fixed: volume.why.length > 0
    // Not on the drive yet, so there is nothing more to do to it.
    readonly property bool pending: volume.note === "new"

    signal formRequested(string form)
    signal added(var change)
    signal unlockRequested()
    signal ejectRequested()

    spacing: 0

    component Fact: ColumnLayout {
        property alias name: caption.text
        property alias value: said.text
        visible: said.text.length > 0
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        Layout.alignment: Qt.AlignTop
        spacing: 1
        UI.Label {
            id: caption
            Layout.fillWidth: true
            size: 12.5
            color: UI.Style.inkSubtle
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignLeft
        }
        UI.Label {
            id: said
            Layout.fillWidth: true
            size: 14
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignLeft
        }
    }

    UI.Label {
        Layout.fillWidth: true
        text: facts.volume.free ? qsTr("%1 of free space").arg(Disks.size(facts.volume.size)) : Words.volumeName(facts.volume)
        size: 17
        font.weight: UI.Style.weightMedium
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignLeft
        Accessible.role: Accessible.Heading
    }
    UI.Label {
        Layout.fillWidth: true
        Layout.maximumWidth: 620
        Layout.topMargin: 3
        size: 13.5
        color: UI.Style.inkMuted
        wrapMode: Text.Wrap
        lineHeight: 1.35
        horizontalAlignment: Text.AlignLeft
        text: {
            const v = facts.volume;
            if (v.free) {
                return facts.drive.canAdd ? qsTr("Nothing uses this yet. Make a volume to keep files on it, or grow the one beside it.")
                    : facts.drive.readonly ? qsTr("This drive can't be written to. Look for a lock switch on its side.")
                    : facts.drive.extended ? qsTr("This drive's volumes are laid out in an older way, and Disks can't make another here.")
                    : qsTr("This drive can only hold four volumes. Remove one to make another.");
            }
            if (facts.pending) {
                return qsTr("Not made yet. It is waiting in the list.");
            }
            if (v.locked && v.note !== "erased") {
                return qsTr("This volume is locked. Unlock it to see how full it is or to change it.");
            }
            const line = Words.volumeLine(v);
            return v.listed && !facts.fixed ? qsTr("%1. Your PC opens it each time it starts, so it can't be erased or removed.").arg(line) : line;
        }
    }

    GridLayout {
        visible: !facts.volume.free && !(facts.volume.locked && !facts.pending && facts.volume.note !== "erased")
        Layout.fillWidth: true
        Layout.topMargin: 14
        columns: Math.max(1, Math.min(4, Math.floor(facts.width / 150)))
        columnSpacing: 14
        rowSpacing: 14
        Fact {
            name: qsTr("Used")
            value: facts.volume.used > 0 && !facts.volume.free ? Disks.size(facts.volume.used) : ""
        }
        Fact {
            name: qsTr("Size")
            value: Disks.size(facts.volume.size)
        }
        Fact {
            name: qsTr("Format")
            value: facts.volume.free ? "" : facts.pending || facts.volume.note === "erased"
                ? (facts.volume.encrypted ? qsTr("%1, locked with a password").arg(Words.formatName(facts.volume.fs)) : Words.formatName(facts.volume.fs)) : Words.format(facts.volume)
        }
        Fact {
            name: qsTr("Opens at")
            value: facts.volume.free || facts.volume.places.length === 0 ? "" : facts.volume.places.includes("/") ? "/" : facts.volume.places[0]
        }
    }

    ActionRow {
        id: actions
        Layout.fillWidth: true
        Layout.topMargin: shown.length > 0 ? 18 : 0
        readonly property var v: facts.volume
        readonly property bool open: !v.free && !facts.pending && !facts.drive.readonly
        readonly property bool shut: v.locked && v.note !== "erased"
        readonly property bool fresh: v.note === "erased"

        UI.Button {
            visible: actions.v.free && facts.drive.canAdd
            text: qsTr("New volume")
            kind: "primary"
            onClicked: facts.formRequested("new")
        }
        UI.Button {
            visible: actions.open && actions.shut && !facts.fixed
            text: qsTr("Unlock")
            kind: "primary"
            onClicked: facts.unlockRequested()
        }
        UI.Button {
            visible: actions.open && !facts.fixed && !actions.shut && !actions.fresh && facts.volume.fs.length > 0
            text: qsTr("Resize")
            onClicked: facts.formRequested("size")
        }
        UI.Button {
            visible: actions.open && !facts.fixed && !actions.fresh && facts.volume.canRename
            text: qsTr("Rename")
            onClicked: facts.formRequested("rename")
        }
        UI.Button {
            visible: actions.open && !actions.fresh && facts.volume.canCheck && facts.volume.why !== "held" && facts.volume.why !== "set"
            text: qsTr("Check for errors")
            onClicked: facts.added({ what: "check", start: facts.volume.start })
        }
        UI.Button {
            visible: actions.open && !facts.fixed && !facts.volume.listed
            text: qsTr("Erase and format")
            onClicked: facts.formRequested("format")
        }
        UI.Button {
            visible: actions.open && !facts.fixed && !facts.volume.listed && facts.drive.canRelayout
            text: qsTr("Remove")
            onClicked: facts.added({ what: "remove", start: facts.volume.start })
        }
        UI.Button {
            visible: !facts.volume.free && facts.drive.plugged && !facts.pending
            text: qsTr("Eject")
            onClicked: facts.ejectRequested()
        }
    }
}
