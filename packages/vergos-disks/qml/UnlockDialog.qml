import QtQuick
import QtQuick.Layouts
import Vergos.Disks
import Vergos.UI as UI

UI.Dialog {
    id: dialog

    property string dev
    property string name
    property bool busy: false
    property bool wrong: false

    function ask(volume) {
        dev = volume.dev;
        name = Words.volumeName(volume);
        busy = false;
        wrong = false;
        field.text = "";
        open();
        field.forceActiveFocus();
    }
    function submit() {
        if (field.text.length > 0 && !busy) {
            busy = true;
            wrong = false;
            Disks.unlock(dev, field.text);
        }
    }

    width: Math.min(440, parent ? parent.width - 32 : 440)
    title: qsTr("Unlock %1").arg(name)
    text: qsTr("Type the password it was locked with.")
    keepInHistory: false

    Connections {
        target: Disks
        enabled: dialog.busy
        function onUnlocked(error) {
            dialog.busy = false;
            if (error.length === 0) {
                dialog.close();
                return;
            }
            dialog.wrong = error === "password";
            field.forceActiveFocus();
            field.selectAll();
        }
    }

    ColumnLayout {
        width: parent ? parent.width : implicitWidth
        spacing: 6
        UI.TextField {
            id: field
            Layout.fillWidth: true
            Accessible.name: qsTr("Password")
            echoMode: TextInput.Password
            revealable: true
            error: dialog.wrong
            onAccepted: dialog.submit()
            onTextEdited: dialog.wrong = false
        }
        UI.Label {
            Layout.fillWidth: true
            visible: dialog.wrong
            text: qsTr("That password doesn't open it. Check Caps Lock and try again.")
            size: 12.5
            color: UI.Style.danger
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignLeft
        }
    }

    buttons: [
        UI.Button {
            text: qsTr("Cancel")
            onClicked: dialog.close()
        },
        UI.Button {
            text: qsTr("Unlock")
            kind: "primary"
            busy: dialog.busy
            enabled: field.text.length > 0
            onClicked: dialog.submit()
        }
    ]
}
