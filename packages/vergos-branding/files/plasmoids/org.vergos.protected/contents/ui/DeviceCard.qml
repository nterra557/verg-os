import QtQuick
import Vergos.UI as UI

// A blocked USB device, with "Allow once" and "Keep blocked", the safe
// choice filled. Allowing lasts until the device is unplugged.
ProblemCard {
    id: card

    required property var security
    required property var device
    readonly property bool busy: security.busy[device.port] === true

    // What the device says it is, in words. A keyboard is called out because
    // a "memory stick" that types is the classic USB attack.
    function describe(kind: string): string {
        switch (kind) {
        case "keyboard": return qsTr("Says it's a keyboard");
        case "mouse": return qsTr("Mouse");
        case "input": return qsTr("Input device");
        case "storage": return qsTr("USB drive");
        case "network": return qsTr("Network adapter");
        case "wireless": return qsTr("Wireless adapter");
        case "camera": return qsTr("Camera");
        case "phone": return qsTr("Phone or camera");
        case "audio": return qsTr("Audio device");
        case "printer": return qsTr("Printer");
        case "hub": return qsTr("USB hub");
        }
        return qsTr("USB device");
    }

    iconName: device.kind === "keyboard" ? "keyboard" : "usb"
    title: device.name.length > 0 ? device.name : qsTr("Unnamed USB device")
    detail: busy ? qsTr("Waiting for permission") : describe(device.kind) + "\n" + qsTr("Only allow it if you know it.")
    error: security.errors[device.port] || ""

    UI.Button {
        text: qsTr("Allow once")
        enabled: !card.busy
        Accessible.name: card.device.name ? qsTr("Allow %1 once").arg(card.device.name) : qsTr("Allow this device once")
        onClicked: card.security.allowDevice(card.device.port)
    }

    UI.Button {
        text: qsTr("Keep blocked")
        kind: "primary"
        enabled: !card.busy
        Accessible.name: card.device.name ? qsTr("Keep %1 blocked").arg(card.device.name) : qsTr("Keep this device blocked")
        onClicked: card.security.keepBlocked(card.device.port)
    }
}
