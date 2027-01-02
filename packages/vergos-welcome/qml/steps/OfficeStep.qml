import QtQuick
import QtQuick.Layouts
import Vergos.Welcome
import Vergos.UI as UI

StepPage {
    id: page

    signal next()
    signal back()

    property bool wantOffice: false

    title: qsTr("LibreOffice")
    subtitle: qsTr("Write, Tables and Slides already open Word, Excel and PowerPoint files. You can add the rest of LibreOffice if you want it.")
    note: FirstSetup.online ? "" : qsTr("This PC is offline, so extra LibreOffice apps cannot be downloaded now.")
    Component.onCompleted: focusQuietly(continueButton)

    UI.Card {
        Layout.fillWidth: true
        UI.CheckBox {
            id: officeBox
            text: qsTr("Install LibreOffice Draw and Math")
            checked: page.wantOffice
            enabled: FirstSetup.online && !FirstSetup.busy
            onToggled: page.wantOffice = checked
        }
    }

    buttons: [
        UI.Button { text: qsTr("Back"); enabled: !FirstSetup.busy; onClicked: page.back() },
        UI.Button { text: qsTr("Skip"); enabled: !FirstSetup.busy; onClicked: page.next() },
        UI.Button {
            id: continueButton
            text: qsTr("Continue")
            kind: "primary"
            busy: FirstSetup.busy
            onClicked: {
                if (page.wantOffice && FirstSetup.online) {
                    FirstSetup.install(false, true, false, false, false)
                } else {
                    page.next()
                }
            }
        }
    ]

    Connections {
        target: FirstSetup
        function onFinished(ok) {
            if (ok && page.visible) {
                page.next()
            }
        }
    }
}
