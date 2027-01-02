import QtQuick
import QtQuick.Layouts
import Vergos.Welcome
import Vergos.UI as UI

// Drivers come first: the wizard names the graphics card, Wi-Fi, Bluetooth
// and printers it found, then installs after confirmation.
StepPage {
    id: page

    signal next()
    signal back()
    property bool canGoBack: true

    title: qsTr("Drivers for this PC")
    subtitle: qsTr("VERGOS checks the graphics card, Wi-Fi, Bluetooth and printers, and installs drivers from Debian after you confirm.")
    note: FirstSetup.error.length > 0 ? FirstSetup.error
        : FirstSetup.online ? qsTr("Nothing is installed until you choose Install.")
        : qsTr("This PC is offline. Drivers already on the image stay; extra packages wait until you are online.")
    noteColor: FirstSetup.error.length > 0 ? UI.Style.warning : UI.Style.inkMuted
    Component.onCompleted: {
        FirstSetup.refresh()
        focusQuietly(continueButton)
    }

    Repeater {
        model: FirstSetup.items
        UI.Card {
            required property var modelData
            Layout.fillWidth: true
            Column {
                width: parent.width
                spacing: 4
                UI.Label {
                    width: parent.width
                    text: modelData.kind === "gpu" ? qsTr("Graphics")
                        : modelData.kind === "wifi" ? qsTr("Wi-Fi")
                        : modelData.kind === "bluetooth" ? qsTr("Bluetooth")
                        : qsTr("Printers")
                    size: 13
                    color: UI.Style.inkMuted
                }
                UI.Label {
                    width: parent.width
                    text: modelData.name
                    size: 15
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                }
                UI.Label {
                    width: parent.width
                    visible: modelData.packages && modelData.packages.length > 0
                    text: qsTr("Packages: %1").arg((modelData.packages || []).join(", "))
                    size: 13
                    color: UI.Style.inkStatus
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                }
            }
        }
    }

    UI.ProgressBar {
        Layout.fillWidth: true
        visible: FirstSetup.busy
        value: FirstSetup.progress / 100
        indeterminate: FirstSetup.progress <= 0
    }

    Connections {
        target: FirstSetup
        function onFinished(ok) {
            if (ok) {
                page.next()
            }
        }
    }

    buttons: [
        UI.Button {
            text: qsTr("Back")
            visible: page.canGoBack
            enabled: !FirstSetup.busy
            onClicked: page.back()
        },
        UI.Button {
            text: qsTr("Skip")
            enabled: !FirstSetup.busy
            onClicked: page.next()
        },
        UI.Button {
            id: continueButton
            text: qsTr("Install")
            kind: "primary"
            busy: FirstSetup.busy
            enabled: !FirstSetup.busy
            onClicked: FirstSetup.install(true, false, false, false, false)
        }
    ]
}
