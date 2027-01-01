import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Vergos.Disks
import Vergos.UI as UI

// VERGOS Disks: the drives at the side, the chosen one drawn to scale, and
// under it the chosen volume with what can be done to it.
UI.AppWindow {
    id: window
    mirrorPopups: rightToLeft

    readonly property bool narrow: width < Look.narrow
    readonly property var drives: Disks.drives
    // The kernel's number for a drive, and the byte a volume starts at: both
    // stay the same while the lists are read again.
    property var driveSeq: -1
    property real volumeStart: -1
    readonly property var drive: drives.find(d => d.seq === driveSeq) ?? drives.find(d => d.system) ?? drives[0] ?? null
    readonly property int volumeIndex: {
        const list = drive?.volumes ?? [];
        // The volume chosen, or whatever now covers where it was.
        const at = list.findIndex(v => volumeStart >= v.start && volumeStart < v.start + v.size);
        if (at >= 0) {
            return at;
        }
        // At first, the biggest one that something can be done to.
        const open = list.map((v, i) => ({ i: i, size: v.free || v.why.length > 0 ? -1 : v.size }));
        const best = open.reduce((a, b) => b.size > a.size ? b : a, { i: 0, size: -1 });
        return best.size >= 0 ? best.i : Math.max(0, list.reduce((a, v, i) => v.size > list[a].size ? i : a, 0));
    }
    readonly property var volume: drive?.volumes[volumeIndex] ?? null
    property string form
    property var health: ({})
    property string ejecting

    width: 1240
    height: 800
    minimumWidth: 500
    minimumHeight: 440
    title: qsTr("Disks")

    function chooseDrive(seq) {
        form = "";
        volumeStart = -1;
        driveSeq = seq;
        ask();
        scroller.contentY = 0;
    }
    function chooseVolume(index) {
        form = "";
        // Pinned, so what comes and goes elsewhere doesn't move the choice.
        driveSeq = drive.seq;
        volumeStart = drive.volumes[index].start;
    }
    function ask() {
        if (drive && health[drive.seq] === undefined) {
            Disks.askHealth(drive.seq);
        }
    }
    function add(change) {
        const start = change.start;
        const done = Disks.add(Object.assign({ id: drive.id, seq: drive.seq, subject: Words.volumeName(volume), driveName: Words.driveName(drive, drives) }, change));
        form = "";
        if (done) {
            driveSeq = drive.seq;
            volumeStart = start;
        } else {
            toast.show(qsTr("That can't be done to this volume"));
        }
    }
    function eject() {
        if (Disks.changes.some(c => c.seq === drive.seq)) {
            toast.show(qsTr("Changes are waiting for this drive. Apply or undo them first"));
            return;
        }
        ejecting = Words.driveName(drive, drives);
        Disks.eject(drive.seq);
    }
    function more(item) {
        menu.entries = [
            { text: qsTr("Look again"), icon: "refresh", shortcut: "F5", run: () => Disks.refresh() },
            { text: qsTr("Eject"), icon: "eject", enabled: drive.plugged, run: () => eject() },
            { separator: true },
            { text: qsTr("Erase this drive"), icon: "trash", danger: true, enabled: canWipe, run: () => add({ what: "wipe", start: 0 }) }
        ];
        menu.popup(item, 0, item.height + 4);
    }
    readonly property bool canWipe: drive !== null && !drive.readonly && drive.held.length === 0 && !drive.system && !drive.volumes.some(v => !v.free && (v.why.length > 0 || v.listed || v.note === "new"))
        && (drive.volumes.some(v => !v.free) || !["", "gpt", "dos"].includes(drive.table))

    onDriveChanged: {
        ask();
        if (drive === null) {
            form = "";
        }
    }
    onVolumeChanged: {
        // What the form was about is gone, or isn't what it was.
        if (volume === null || (form === "new") !== volume.free) {
            form = "";
        }
    }
    onClosing: close => {
        // The helper would carry on alone, and nobody would hear how it went.
        if (Disks.state === "working") {
            close.accepted = false;
        } else if (Disks.changes.length > 0 && !leaving.sure) {
            close.accepted = false;
            leaving.open();
        }
    }

    Shortcut {
        sequences: [StandardKey.Refresh]
        onActivated: Disks.refresh()
    }
    Shortcut {
        sequences: [StandardKey.Undo]
        enabled: Disks.changes.length > 0 && Disks.state === ""
        onActivated: Disks.undo()
    }
    Shortcut {
        sequence: "Escape"
        enabled: window.form.length > 0
        onActivated: window.form = ""
    }

    Connections {
        target: Disks
        function onHealth(seq, facts) {
            const next = Object.assign({}, window.health);
            next[seq] = facts;
            window.health = next;
        }
        function onStateChanged() {
            if (Disks.state === "working" || Disks.state === "refused") {
                if (!working.opened) {
                    working.open();
                }
            } else if (Disks.state === "done" && !Disks.steps.some(s => s.note === "bad" || s.note === "mended" || s.note === "clean")) {
                const count = Disks.changes.length;
                working.close();
                toast.show(count === 1 ? qsTr("Done. The change was made") : qsTr("Done. All %n changes were made", "", count));
            }
        }
        function onListDropped() {
            window.form = "";
            toast.show(qsTr("A drive changed, so the waiting list was emptied. Nothing was written"));
        }
        function onEjected(name, error) {
            toast.show(error === "open" ? qsTr("Something on %1 is still open. Close it and try again").arg(window.ejecting)
                : error === "stays" ? qsTr("%1 is closed and safe to unplug").arg(window.ejecting) : qsTr("You can unplug %1 now").arg(window.ejecting));
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        UI.TitleBar {
            Layout.fillWidth: true
            frame: window.frame
            showTitle: false

            Row {
                anchors.left: parent.left
                anchors.leftMargin: -2
                anchors.verticalCenter: parent.verticalCenter
                spacing: 10
                Image {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 20
                    height: 20
                    source: "qrc:/qt/qml/Vergos/Disks/data/vergos-disks.svg"
                    sourceSize.width: 40
                    sourceSize.height: 40
                }
                UI.Label {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Disks")
                    size: 13.5
                    color: window.active ? UI.Style.ink : UI.Style.inkMuted
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            LayoutMirroring.enabled: window.rightToLeft
            LayoutMirroring.childrenInherit: true
            spacing: 0

            Sidebar {
                Layout.fillHeight: true
                Layout.preferredWidth: implicitWidth
                compact: window.narrow
                current: window.drive?.seq ?? -1
                onPicked: seq => window.chooseDrive(seq)
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                Flickable {
                    id: scroller
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentHeight: page.implicitHeight + 48
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    T.ScrollBar.vertical: UI.ScrollBar {}

                    ColumnLayout {
                        id: page
                        readonly property int side: window.narrow ? 18 : 28
                        visible: window.drive !== null
                        x: side
                        y: 20
                        width: scroller.width - side * 2
                        spacing: 0

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            UI.Label {
                                Layout.fillWidth: true
                                text: window.drive ? Words.driveName(window.drive, window.drives) : ""
                                size: 24
                                font.weight: UI.Style.weightMedium
                                elide: Text.ElideRight
                                horizontalAlignment: Text.AlignLeft
                                Accessible.role: Accessible.Heading
                            }
                            UI.Button {
                                text: qsTr("Drive health")
                                onClicked: healthDialog.open()
                            }
                            UI.IconButton {
                                id: moreButton
                                iconName: "more"
                                tip: qsTr("More")
                                onClicked: window.more(moreButton)
                            }
                        }
                        UI.Label {
                            readonly property var facts: window.drive ? window.health[window.drive.seq] : null
                            Layout.fillWidth: true
                            Layout.topMargin: 2
                            text: window.drive ? Words.driveLine(window.drive, facts) : ""
                            size: 13.5
                            color: facts?.state === "failing" ? UI.Style.danger : UI.Style.inkMuted
                            wrapMode: Text.Wrap
                            horizontalAlignment: Text.AlignLeft
                        }
                        DriveMap {
                            Layout.fillWidth: true
                            Layout.topMargin: 16
                            volumes: window.drive?.volumes ?? []
                            current: window.volumeIndex
                            onPicked: index => window.chooseVolume(index)
                        }
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.topMargin: 16
                            implicitHeight: card.implicitHeight + 42
                            radius: 12
                            color: UI.Style.surfaceRaised
                            border.width: 1
                            border.color: UI.Style.borderSubtle

                            Loader {
                                id: card
                                x: 22
                                y: 21
                                width: parent.width - 44
                                active: window.volume !== null || window.drive !== null
                                sourceComponent: window.volume === null ? unknown : window.form === "size" ? resizing : window.form === "rename" ? renaming
                                    : window.form === "new" || window.form === "format" ? formatting : showing
                            }
                        }
                    }
                    UI.Label {
                        visible: Disks.loaded && window.drive === null
                        anchors.centerIn: parent
                        text: qsTr("No drives were found")
                        size: 14
                        color: UI.Style.inkMuted
                    }
                }
                WaitingTray {
                    // One thing at a time: a form has its own way on and
                    // back, and on a short window needs the room.
                    visible: count > 0 && window.form.length === 0
                    Layout.fillWidth: true
                    narrow: window.narrow
                    onUndoRequested: Disks.undo()
                    onApplyRequested: applying.open()
                }
            }
        }
    }

    // The forms keep what they were opened with: the lists are read again
    // whenever anything on the PC changes.
    Component {
        id: showing
        VolumeFacts {
            drive: window.drive
            volume: window.volume
            onFormRequested: form => window.form = form
            onAdded: change => window.add(change)
            onUnlockRequested: unlocking.ask(window.volume)
            onEjectRequested: window.eject()
        }
    }
    Component {
        id: formatting
        FormatForm {
            Component.onCompleted: { drive = window.drive; volume = window.volume; }
            drive: window.drive
            volume: window.volume
            onAdded: change => window.add(change)
            onCancelled: window.form = ""
        }
    }
    Component {
        id: resizing
        ResizeForm {
            Component.onCompleted: { drive = window.drive; volume = window.volume; }
            drive: window.drive
            volume: window.volume
            onAdded: change => window.add(change)
            onCancelled: window.form = ""
        }
    }
    Component {
        id: renaming
        RenameForm {
            Component.onCompleted: { drive = window.drive; volume = window.volume; }
            drive: window.drive
            volume: window.volume
            onAdded: change => window.add(change)
            onCancelled: window.form = ""
        }
    }
    Component {
        id: unknown
        UI.Label {
            text: window.drive && window.drive.held.length > 0 ? Words.leftAlone(window.drive.held)
                : qsTr("Disks can't read how this drive is laid out. If you don't need what is on it, More has Erase this drive.")
            size: 13.5
            color: UI.Style.inkMuted
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignLeft
        }
    }

    ApplyDialog {
        id: applying
        onAgreed: {
            close();
            Disks.apply();
        }
    }
    WorkingDialog {
        id: working
    }
    HealthDialog {
        id: healthDialog
        drive: window.drive
        facts: window.drive ? window.health[window.drive.seq] : null
    }
    UnlockDialog {
        id: unlocking
    }
    UI.Dialog {
        id: leaving
        property bool sure: false
        title: qsTr("Close without making the changes?")
        text: qsTr("The list is forgotten. Nothing on your drives has changed.")
        keepInHistory: false
        buttons: [
            UI.Button {
                text: qsTr("Close Disks")
                onClicked: {
                    leaving.sure = true;
                    window.close();
                }
            },
            UI.Button {
                text: qsTr("Go back")
                kind: "primary"
                onClicked: leaving.close()
            }
        ]
    }
    UI.Menu {
        id: menu
    }
    UI.Toast {
        id: toast
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Disks.changes.length > 0 ? 92 : 24
        z: 6
    }
}
