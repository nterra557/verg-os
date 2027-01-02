import QtQuick
import QtQuick.Layouts
import Vergos.Pictures
import Vergos.UI as UI

// A smaller or larger copy, keeping its shape.
UI.Dialog {
    id: dialog

    property string path
    property int fullWidth: 0
    property int fullHeight: 0
    property int newWidth: 0
    readonly property int newHeight: fullWidth > 0 ? Math.max(1, Math.round(newWidth * fullHeight / fullWidth)) : 0
    readonly property var steps: [75, 50, 25]

    function ask(file, w, h) {
        path = file;
        fullWidth = w;
        fullHeight = h;
        newWidth = Math.round(w / 2);
        wide.text = newWidth;
        tall.text = newHeight;
        open();
    }
    function set(w) {
        newWidth = Math.max(0, Math.min(30000, w));
    }

    title: qsTr("Resize")
    text: qsTr("Saves a copy in the new size. The original stays as it is.")

    ColumnLayout {
        width: parent ? parent.width : implicitWidth
        spacing: 14

        UI.Segments {
            even: true
            Layout.fillWidth: true
            accessibleName: qsTr("Size")
            model: dialog.steps.map(step => ({ value: step, text: Number(step).toLocaleString(Qt.locale(), "f", 0) + "%" }))
            current: dialog.fullWidth > 0 ? dialog.steps.find(step => Math.round(dialog.fullWidth * step / 100) === dialog.newWidth) : undefined
            onPicked: value => {
                dialog.set(Math.round(dialog.fullWidth * value / 100));
                wide.text = dialog.newWidth;
                tall.text = dialog.newHeight;
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 12
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: 6
                UI.Label {
                    text: qsTr("Width")
                    size: 13
                    color: UI.Style.inkMuted
                }
                UI.TextField {
                    id: wide
                    Layout.fillWidth: true
                    Accessible.name: qsTr("Width")
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 1; top: 30000 }
                    onTextEdited: {
                        dialog.set(parseInt(text) || 0);
                        tall.text = dialog.newWidth > 0 ? dialog.newHeight : "";
                    }
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                spacing: 6
                UI.Label {
                    text: qsTr("Height")
                    size: 13
                    color: UI.Style.inkMuted
                }
                UI.TextField {
                    id: tall
                    Layout.fillWidth: true
                    Accessible.name: qsTr("Height")
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 1; top: 30000 }
                    onTextEdited: {
                        const h = parseInt(text) || 0;
                        dialog.set(Math.round(h * dialog.fullWidth / Math.max(1, dialog.fullHeight)));
                        wide.text = dialog.newWidth > 0 ? dialog.newWidth : "";
                    }
                }
            }
        }
    }

    buttons: [
        UI.Button {
            text: qsTr("Save a copy")
            kind: "primary"
            enabled: dialog.newWidth > 0
            onClicked: {
                dialog.close();
                PicturesApp.resize(dialog.path, dialog.newWidth, dialog.newHeight);
            }
        },
        UI.Button {
            text: qsTr("Cancel")
            onClicked: dialog.close()
        }
    ]
}
