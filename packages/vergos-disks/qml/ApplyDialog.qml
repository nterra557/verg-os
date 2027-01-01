import QtQuick
import QtQuick.Layouts
import Vergos.Disks
import Vergos.UI as UI

// The last look before anything is written.
UI.Dialog {
    id: dialog

    readonly property int count: Disks.changes.length
    readonly property bool erases: Disks.changes.some(c => c.erases)
    readonly property bool ready: !erases || copied.checked

    signal agreed()

    width: Math.min(500, parent ? parent.width - 32 : 500)
    title: count === 1 ? qsTr("Make this change?") : qsTr("Make these %n changes?", "", count)
    readonly property bool slow: Disks.changes.some(c => c.what === "resize")
    text: slow ? (count > 1 ? qsTr("They run in this order. Resizing a full volume can take an hour, so keep your PC plugged in.")
                            : qsTr("Resizing a full volume can take an hour, so keep your PC plugged in."))
        : count > 1 ? qsTr("They run in this order. Keep your PC on until they are done.") : qsTr("Keep your PC on until it is done.")
    keepInHistory: false
    onAboutToShow: copied.checked = false

    ColumnLayout {
        width: parent ? parent.width : implicitWidth
        spacing: 16
        ChangeList {
            Layout.fillWidth: true
            changes: Disks.changes
        }
        UI.CheckBox {
            id: copied
            visible: dialog.erases
            Layout.fillWidth: true
            size: 14
            text: qsTr("I have a copy of anything I want to keep")
        }
    }

    buttons: [
        UI.Button {
            text: qsTr("Not yet")
            onClicked: dialog.close()
        },
        UI.Button {
            visible: !dialog.erases
            text: qsTr("Apply")
            kind: "primary"
            onClicked: dialog.agreed()
        },
        DangerButton {
            visible: dialog.erases
            enabled: dialog.ready
            text: qsTr("Erase and apply")
            onClicked: dialog.agreed()
        }
    ]
}
