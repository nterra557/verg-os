import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Vergos.Disks
import Vergos.UI as UI

// The list while it runs, and how it went when it stopped. It can't be
// closed while anything is being written.
UI.Dialog {
    id: dialog

    readonly property bool working: Disks.state === "asking" || Disks.state === "working"
    readonly property bool failed: Disks.state === "failed"
    readonly property bool refused: Disks.state === "refused"
    readonly property var broken: Disks.steps.find(s => s.state === "failed" || s.state === "refused") ?? null
    readonly property bool anyDone: Disks.steps.some(s => s.state === "done")

    width: Math.min(500, parent ? parent.width - 32 : 500)
    closePolicy: working ? Popup.NoAutoClose : Popup.CloseOnEscape
    keepInHistory: false
    title: working ? qsTr("Making your changes") : refused ? qsTr("Nothing was changed") : failed ? (anyDone ? qsTr("Not everything was changed") : qsTr("That didn't work")) : qsTr("All done")
    text: working ? qsTr("Don't turn off your PC or unplug the drive.")
        : refused ? qsTr("%1. Your drives are as they were.").arg(broken ? Words.reason(broken) : "")
        : failed ? [Words.partly(broken), qsTr("It stopped at the first thing that went wrong, and nothing after that was started.")].join(" ").trim() : ""
    onClosed: Disks.finish()

    ColumnLayout {
        visible: !dialog.refused
        width: parent ? parent.width : implicitWidth
        ChangeList {
            Layout.fillWidth: true
            changes: Disks.changes
            steps: Disks.steps
        }
    }

    buttons: [
        UI.Button {
            visible: (dialog.failed || dialog.refused) && (dialog.broken?.detail ?? "").length > 0
            text: qsTr("Copy the details")
            onClicked: Disks.copy(dialog.broken.detail)
        },
        UI.Button {
            visible: !dialog.working
            text: qsTr("Close")
            kind: "primary"
            onClicked: dialog.close()
        }
    ]
}
