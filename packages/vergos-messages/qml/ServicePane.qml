import QtQuick
import QtQuick.Controls.Basic
import org.kde.prison as Prison
import Vergos.UI as UI

// Connecting a messenger, step by step as its service asks, and the account
// once it is.
Item {
    id: pane

    property string service
    readonly property var about: Phone.services.find(s => s.id === service) ?? ({})
    readonly property string title: about.title ?? ""
    readonly property string step: Phone.installing === service && service.length > 0 ? "installing" : !about.installed ? "get"
        : about.connected && about.state === "ready" ? "ready" : about.state ?? "begin"
    readonly property bool telegram: service === "telegram"
    // A page of its own, which does its own signing in.
    readonly property bool web: about.web === true
    // Signal's older chats, which only the phone has and hands over once.
    readonly property string history: about.history ?? ""
    readonly property bool coming: step === "ready" && (history === "waiting" || history === "coming")
    property bool leaving: false
    // The end of a sign-in is said, an account opened from Settings is not.
    property bool fresh: false

    signal back()

    function begin(which: string): void {
        service = which;
        leaving = false;
        fresh = !about.connected;
        if (about.installed && !about.connected) {
            Phone.connectService(which);
        }
    }
    // Left half way, it is as if it had not been started.
    function end(): void {
        if (service.length > 0 && about.installed && !about.connected) {
            Phone.signIn(service, "cancel");
        }
        service = "";
    }
    onStepChanged: {
        field.clear();
        if (["phone", "code", "password"].includes(step) && visible) {
            field.forceActiveFocus();
        }
    }
    onTitleChanged: field.clear()

    readonly property string wrong: {
        switch (about.error ?? "") {
        case "": return "";
        case "number": return qsTr("That does not look like a phone number. Start with + and the country code.");
        case "no-account": return qsTr("There is no %1 account with that number. Make one in the app on your phone first.").arg(title);
        case "banned": return qsTr("%1 has blocked that number.").arg(title);
        case "code": return qsTr("That is not the right code.");
        case "code-old": return qsTr("That code is too old. Ask for a new one.");
        case "password": return qsTr("That is not the right password.");
        case "too-often": return qsTr("Too many tries. %1 asks you to wait a while.").arg(title);
        case "offline": return qsTr("No connection to %1. Check your internet.").arg(title);
        }
        return qsTr("%1 did not accept that. Try again.").arg(title);
    }

    PaneHead {
        id: head
        width: parent.width
        slim: true
        title: pane.title
        onBack: {
            pane.end();
            pane.back();
        }
    }

    component Words: UI.Label {
        width: parent.width
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
    }

    Flickable {
        anchors.top: head.bottom
        anchors.bottom: parent.bottom
        width: parent.width
        clip: true
        contentHeight: all.height + 40
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: UI.ScrollBar {}

        Column {
            id: all
            anchors.horizontalCenter: parent.horizontalCenter
            y: 26
            width: Math.min(parent.width - 48, 340)
            spacing: 14

            ServiceLogo {
                anchors.horizontalCenter: parent.horizontalCenter
                size: 56
                service: pane.service
            }
            Words {
                size: 18
                font.weight: UI.Style.weightSemiBold
                text: {
                    switch (pane.step) {
                    case "get": case "installing": return qsTr("%1 in Messages").arg(pane.title);
                    case "scan": return qsTr("Scan this with your phone");
                    case "phone": return qsTr("Your phone number");
                    case "code": return qsTr("Enter the code");
                    case "password": return qsTr("Your password");
                    case "ready": return pane.fresh ? qsTr("%1 is connected").arg(pane.title) : pane.about.name || pane.title;
                    case "elsewhere": return qsTr("Finish this on your phone");
                    case "signed-out": return qsTr("Signed out");
                    case "broken": case "unavailable": return qsTr("%1 is not working right now").arg(pane.title);
                    }
                    return qsTr("Connecting to %1").arg(pane.title);
                }
            }
            Words {
                visible: text.length > 0
                color: UI.Style.inkMuted
                text: {
                    switch (pane.step) {
                    case "get": return qsTr("Your %1 chats, beside your texts. They come straight from %1, so your phone does not have to be near.").arg(pane.title);
                    case "installing": return qsTr("Getting what it needs");
                    case "scan": return pane.telegram ? qsTr("In Telegram, open Settings, Devices, then Link Desktop Device.") : qsTr("In Signal, open Settings, Linked devices, then link a new device.");
                    case "phone": return qsTr("The one your %1 account has, with the country code.").arg(pane.title);
                    case "code": return pane.about.by === "telegram" ? qsTr("Telegram sent it to the app on your other devices.")
                        : pane.about.by === "call" ? qsTr("Telegram is calling %1 with it.").arg(pane.about.number ?? "") : qsTr("Telegram sent it to %1.").arg(pane.about.number ?? "");
                    case "password": return pane.about.hint ? qsTr("Your account has a second password. Hint: %1").arg(pane.about.hint) : qsTr("Your account has a second password.");
                    case "ready": return pane.history === "waiting" ? qsTr("Your phone is getting your chats ready. Keep Signal open on it until they start to come in.")
                        : pane.history === "coming" || pane.fresh && pane.telegram ? qsTr("Your chats are coming in now.")
                        : !pane.fresh ? pane.about.number ?? ""
                        : pane.history === "done" ? qsTr("Your chats are here. Older pictures come from your phone as you look at them.")
                        : pane.history === "failed" ? qsTr("New messages show up here. Your older ones did not come over. To try again, disconnect and connect again.")
                        : qsTr("New messages show up here. For older ones, disconnect and connect again, and choose on your phone to transfer your messages.");
                    case "elsewhere": return qsTr("%1 wants something this app cannot do. Open it on your phone, then try again.").arg(pane.title);
                    case "signed-out": return qsTr("Your chats are gone from this PC. They are still on your phone.");
                    case "broken": case "unavailable": return qsTr("Try again after the next update.");
                    }
                    return "";
                }
            }

            UI.Spinner {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: ["begin", "starting"].includes(pane.step) || pane.step === "ready" && pane.history === "waiting"
                large: true
            }
            UI.ProgressBar {
                visible: pane.step === "installing"
                width: parent.width
                indeterminate: Phone.installed < 0
                from: 0
                to: 100
                value: Math.max(0, Phone.installed)
            }

            UI.ProgressBar {
                visible: pane.coming && pane.history === "coming"
                width: parent.width
                from: 0
                to: 100
                value: pane.about.percent ?? 0
            }

            Rectangle {
                visible: pane.step === "scan"
                anchors.horizontalCenter: parent.horizontalCenter
                width: 250
                height: 250
                radius: 14
                color: "#ffffff"
                Prison.Barcode {
                    anchors.fill: parent
                    // It brings its own white edge.
                    anchors.margins: 2
                    barcodeType: Prison.Barcode.QRCode
                    content: pane.step === "scan" ? pane.about.link ?? "" : ""
                    foregroundColor: "#000000"
                    backgroundColor: "#ffffff"
                    Accessible.role: Accessible.Graphic
                    Accessible.name: qsTr("Code to scan with your phone")
                }
            }

            Words {
                visible: pane.step === "scan" && !pane.telegram
                size: 13
                color: UI.Style.inkMuted
                text: qsTr("If your phone asks about your messages, choose to transfer them.")
            }

            UI.TextField {
                id: field
                visible: ["phone", "code", "password"].includes(pane.step)
                width: parent.width
                enabled: !pane.about.busy
                echoMode: pane.step === "password" ? TextInput.Password : TextInput.Normal
                inputMethodHints: pane.step === "phone" ? Qt.ImhDialableCharactersOnly : pane.step === "code" ? Qt.ImhDigitsOnly : Qt.ImhNone
                placeholderText: pane.step === "phone" ? "+44 7700 900123" : pane.step === "code" ? qsTr("Code") : qsTr("Password")
                accessibleName: pane.step === "phone" ? qsTr("Phone number") : placeholderText
                onAccepted: if (next.enabled) next.clicked()
                // The last figure is as good as Next.
                onTextEdited: if (pane.step === "code" && pane.about.length > 0 && text.trim().length === pane.about.length) next.clicked()
            }
            Words {
                visible: field.visible && pane.wrong.length > 0 && !pane.about.busy
                size: 13
                color: UI.Style.danger
                text: pane.wrong
            }

            UI.Button {
                id: next
                anchors.horizontalCenter: parent.horizontalCenter
                visible: field.visible
                kind: "primary"
                enabled: field.text.trim().length > 0 && !pane.about.busy
                text: pane.about.busy ? qsTr("One moment") : qsTr("Next")
                onClicked: Phone.signIn(pane.service, pane.step, field.text)
            }
            UI.Button {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: pane.step === "get"
                kind: "primary"
                text: qsTr("Install")
                onClicked: Phone.connectService(pane.service)
            }
            UI.Button {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: ["signed-out", "elsewhere"].includes(pane.step)
                kind: "primary"
                text: qsTr("Connect again")
                onClicked: {
                    pane.fresh = true;
                    if (pane.step === "elsewhere") {
                        Phone.signIn(pane.service, "cancel");
                    }
                    Phone.connectService(pane.service);
                }
            }
            UI.LinkButton {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: pane.telegram && (pane.step === "scan" || pane.step === "phone")
                text: pane.step === "scan" ? qsTr("Use my phone number instead") : qsTr("Scan a code instead")
                onClicked: Phone.signIn(pane.service, pane.step === "scan" ? "by-phone" : "qr")
            }
            UI.LinkButton {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: pane.step === "code" && pane.about.again === true && !pane.about.busy
                text: qsTr("Send another code")
                onClicked: Phone.signIn(pane.service, "resend")
            }

            Row {
                visible: pane.web && pane.step === "ready"
                width: parent.width
                spacing: 12
                Column {
                    width: parent.width - stay.width - 12
                    UI.Label {
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: qsTr("Keep WhatsApp running")
                    }
                    UI.Label {
                        width: parent.width
                        wrapMode: Text.Wrap
                        size: 12.5
                        color: Look.sub
                        text: qsTr("New messages pop up with Messages closed, from when the PC starts. Uses about half a gigabyte of memory.")
                    }
                }
                UI.Toggle {
                    id: stay
                    accessibleName: qsTr("Keep WhatsApp running")
                    checked: WhatsApp.keep
                    onToggled: WhatsApp.keep = checked
                }
            }
            UI.Button {
                anchors.horizontalCenter: parent.horizontalCenter
                visible: pane.step === "ready"
                text: pane.leaving ? qsTr("Yes, disconnect") : qsTr("Disconnect")
                onClicked: {
                    if (pane.leaving) {
                        Phone.disconnectService(pane.service);
                        pane.service = "";
                        pane.back();
                    }
                    pane.leaving = !pane.leaving;
                }
            }
            Words {
                visible: pane.step === "ready" && pane.leaving
                size: 13
                color: UI.Style.inkMuted
                text: pane.web ? qsTr("This deletes the sign-in from this PC. On your phone, remove it under Linked devices too.") : qsTr("This signs out here and deletes the chats from this PC. They stay on your phone.")
            }
            Words {
                size: 12.5
                color: Look.sub
                topPadding: 10
                text: pane.web ? qsTr("Messages is not made by WhatsApp, which can limit accounts that are used in apps it did not make.") : pane.telegram ? qsTr("Messages is an unofficial app that uses the Telegram API. Calls need Telegram's own app.") : qsTr("Messages is not made by Signal. Calls need Signal's own app.")
            }
        }
    }
}
