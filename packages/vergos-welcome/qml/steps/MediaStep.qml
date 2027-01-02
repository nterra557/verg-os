import QtQuick
import QtQuick.Layouts
import Vergos.Welcome
import Vergos.UI as UI

StepPage {
    id: page

    signal next()
    signal back()
    property bool wantMedia: true

    title: qsTr("Multimedia")
    subtitle: qsTr("Codecs, a video player and a music player. These are selected unless you turn them off.")
    note: FirstSetup.online ? "" : qsTr("This PC is offline, so multimedia packages cannot be downloaded now.")
    Component.onCompleted: focusQuietly(continueButton)

    UI.Card {
        Layout.fillWidth: true
        Column {
            width: parent.width
            spacing: 8
            UI.CheckBox {
                text: qsTr("GStreamer plugins (good, bad, ugly and libav) and FFmpeg")
                checked: page.wantMedia
                enabled: FirstSetup.online && !FirstSetup.busy
                onToggled: page.wantMedia = checked
            }
            UI.CheckBox {
                text: qsTr("Haruna or VLC for video, and Elisa for music")
                checked: page.wantMedia
                enabled: FirstSetup.online && !FirstSetup.busy
                onToggled: page.wantMedia = checked
            }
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
                if (page.wantMedia && FirstSetup.online) {
                    FirstSetup.install(false, false, true, false, false)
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
