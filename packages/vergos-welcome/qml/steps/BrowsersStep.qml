import QtQuick
import QtQuick.Layouts
import Vergos.Welcome
import Vergos.UI as UI

StepPage {
    id: page

    signal next()
    signal back()
    property bool last: false
    property bool wantChrome: false
    property bool wantOpera: false

    title: qsTr("Browsers")
    subtitle: qsTr("Google Chrome and Opera are optional. They install from the makers' own signed repositories.")
    note: FirstSetup.online ? qsTr("Leave both unticked to keep browsing for later.")
        : qsTr("This PC is offline, so Chrome and Opera cannot be downloaded now.")
    Component.onCompleted: focusQuietly(continueButton)

    UI.Card {
        Layout.fillWidth: true
        Column {
            width: parent.width
            spacing: 8
            UI.CheckBox {
                text: FirstSetup.chromeInstalled ? qsTr("Google Chrome (already installed)") : qsTr("Google Chrome")
                checked: page.wantChrome || FirstSetup.chromeInstalled
                enabled: FirstSetup.online && !FirstSetup.busy && !FirstSetup.chromeInstalled
                onToggled: page.wantChrome = checked
            }
            UI.CheckBox {
                text: FirstSetup.operaInstalled ? qsTr("Opera (already installed)") : qsTr("Opera")
                checked: page.wantOpera || FirstSetup.operaInstalled
                enabled: FirstSetup.online && !FirstSetup.busy && !FirstSetup.operaInstalled
                onToggled: page.wantOpera = checked
            }
        }
    }

    buttons: [
        UI.Button { text: qsTr("Back"); enabled: !FirstSetup.busy; onClicked: page.back() },
        UI.Button { text: qsTr("Skip"); enabled: !FirstSetup.busy; onClicked: page.next() },
        UI.Button {
            id: continueButton
            text: page.last ? qsTr("Finish") : qsTr("Continue")
            kind: "primary"
            busy: FirstSetup.busy
            onClicked: {
                if ((page.wantChrome || page.wantOpera) && FirstSetup.online) {
                    FirstSetup.install(false, false, false, page.wantChrome, page.wantOpera)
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
