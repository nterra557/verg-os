import QtQuick
import QtQuick.Layouts
import Vergos.Disks
import Vergos.UI as UI

// What the drive says about itself.
UI.Dialog {
    id: dialog

    property var drive: null
    property var facts: null
    readonly property var numerals: Qt.locale(UI.RegionFormat.numeric)

    function number(value) {
        return Number(value).toLocaleString(numerals, "f", 0);
    }
    readonly property var rows: {
        const f = facts ?? {}, out = [];
        const row = (name, value) => out.push({ name: name, value: value });
        if (f.temperature > 0) {
            row(qsTr("Temperature"), Words.degrees(f.temperature));
        }
        if (f.worn !== undefined && f.worn !== null) {
            row(qsTr("Worn"), number(f.worn) + "%");
        }
        if (f.bad !== undefined && f.bad !== null) {
            row(qsTr("Damaged places"), number(f.bad));
        }
        if (f.written > 0) {
            row(qsTr("Written so far"), Disks.size(f.written));
        }
        if (f.hours > 0) {
            row(qsTr("Time switched on"), f.hours < 48 ? (f.hours === 1 ? qsTr("1 hour") : qsTr("%n hours", "", f.hours)) : qsTr("%n days", "", Math.round(f.hours / 24)));
        }
        if (drive && drive.model.length > 0) {
            row(qsTr("Model"), drive.model);
        }
        if (f.serial) {
            row(qsTr("Serial number"), f.serial);
        }
        if (f.firmware) {
            row(qsTr("Firmware"), f.firmware);
        }
        return out;
    }

    width: Math.min(460, parent ? parent.width - 32 : 460)
    title: qsTr("Drive health")
    keepInHistory: false
    text: {
        switch (facts?.state) {
        case "good": return qsTr("This drive says it is healthy.");
        case "worry": return qsTr("This drive still works, but it is wearing out. Keep a copy of anything on it that matters.");
        case "failing": return qsTr("This drive says it is failing. Copy your files off it now, and don't put anything new on it.");
        default: return facts ? qsTr("This drive doesn't say how healthy it is. Many USB sticks and memory cards don't.") : qsTr("Asking the drive");
        }
    }

    ColumnLayout {
        width: parent ? parent.width : implicitWidth
        visible: dialog.rows.length > 0
        UI.Card {
            Layout.fillWidth: true
            contentItem: ColumnLayout {
                spacing: 0
                Repeater {
                    model: dialog.rows
                    UI.ListRow {
                        required property var modelData
                        Layout.fillWidth: true
                        minHeight: 40
                        title: modelData.name
                        status: modelData.value
                        statusSize: 13
                    }
                }
            }
        }
    }

    buttons: UI.Button {
        text: qsTr("Close")
        kind: "primary"
        onClicked: dialog.close()
    }
}
