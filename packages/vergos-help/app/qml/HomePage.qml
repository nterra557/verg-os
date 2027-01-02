import QtQuick
import Vergos.Help
import Vergos.UI as UI

// The front page: what isn't set up on this PC yet, and a few things people
// miss.
Page {
    id: page

    readonly property var setup: ({
        backup: { icon: "drive", topic: "apps/backup#set-it-up", title: qsTr("Back up your files"), text: qsTr("To a USB drive or disk of your own") },
        fingerprint: { icon: "fingerprint", topic: "security/fingerprint#setting-it-up", title: qsTr("Sign in with your fingerprint"), text: qsTr("Or stay with your password") },
        phone: { icon: "phone", topic: "page:phone", title: qsTr("Link your phone"), text: qsTr("Notifications, the clipboard and files") },
        mail: { icon: "mail", topic: "using/mail#adding-an-account", title: qsTr("Add your email"), text: qsTr("Gmail, Outlook, iCloud and others, in Mail") },
        windows: { icon: "windowsapps", topic: "windows-mode/set-up", title: qsTr("Set up Windows mode"), text: qsTr("For Office and other Windows programs") }
    })

    PageHeading {
        text: qsTr("Help")
    }
    UI.Label {
        width: parent.width
        topPadding: 4
        text: qsTr("Ask for what you want to do, or pick a subject.")
        color: UI.Style.inkMuted
        horizontalAlignment: Text.AlignLeft
        wrapMode: Text.Wrap
    }

    PageHeading {
        section: true
        visible: SetupState.missing.length > 0
        text: qsTr("Not set up yet")
    }
    Repeater {
        model: SetupState.missing
        delegate: GuideRow {
            required property string modelData
            readonly property var what: page.setup[modelData]
            iconName: what.icon
            name: what.title
            about: what.text
            onClicked: page.app.openTopic(what.topic)
        }
    }

    PageHeading {
        section: true
        text: qsTr("Worth knowing")
    }
    Repeater {
        model: [
            { icon: "paste", guide: "using/emoji-and-clipboard#clipboard-history", title: qsTr("Paste something you copied earlier"), text: qsTr("Windows + V") },
            { icon: "multitasking", guide: "using/windows-and-snapping#snap-layouts", title: qsTr("Put two windows side by side"), text: qsTr("Windows + Z shows the layouts") },
            { icon: "pencil", guide: "apps/pdf#signing", title: qsTr("Sign a PDF without printing it"), text: qsTr("Draw, type or add a picture of your signature") },
            { icon: "restore", guide: "troubleshooting/go-back-to-an-earlier-version", title: qsTr("Go back to before an update"), text: qsTr("Your files stay as they are") }
        ]
        delegate: GuideRow {
            required property var modelData
            iconName: modelData.icon
            name: modelData.title
            about: modelData.text
            onClicked: page.app.openGuide(modelData.guide)
        }
    }
}
