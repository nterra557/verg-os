import QtQuick
import QtQuick.Layouts
import Vergos.Files
import Vergos.UI as UI

// Map network drive, as in File Explorer: a shared folder on another
// computer or a NAS joins This computer and the sidebar, and opens at
// once. A Windows or NAS share (\\nas\Media) becomes a real folder in
// Network in the Home folder, which every app can open, and comes back by
// itself at start-up. A share that needs a user name and password asks for
// them here, the first time and whenever they stop working.
//
// Under the address are the computers and NAS boxes on the network and the
// folders they share, looked for only while this is open: picking a folder
// fills in its address, as Browse does on Windows.
UI.Dialog {
    id: dialog

    property bool tried: false
    // The share being connected, and what it needs next.
    property url address
    property bool busy: false
    property bool login: false
    property string problem
    // The password is for seeing which folders a computer shares, rather
    // than for a share itself.
    property bool browsing: false
    // Who that computer knows: { computer, user, password, works, server },
    // so mapping one of its folders (all under server) doesn't ask again.
    property var known: null
    readonly property var check: FileOps.checkNetworkDrive(addressBox.text)
    readonly property string shareText: dialog.address.toString().length > 0
        ? "\\\\" + decodeURIComponent(dialog.address.toString().replace(/^smb:\/\//, "")).replace(/\//g, "\\")
        : ""
    readonly property string loginText: browsing ? "\\\\" + browser.computerName : shareText

    signal mapped(url address)

    title: login ? qsTr("Enter network password") : qsTr("Map network drive")
    text: login ? qsTr("Type the user name and password for %1.").arg(loginText)
                : qsTr("A shared folder on another computer or a NAS, listed with your drives.")

    function startOver() {
        tried = false;
        busy = false;
        login = false;
        browsing = false;
        known = null;
        problem = "";
        address = "";
        nameBox.text = "";
        userBox.text = "";
        passwordBox.text = "";
    }

    function show() {
        startOver();
        addressBox.text = "";
        open();
        addressBox.forceActiveFocus();
        look();
    }

    // A public network keeps other computers out, and says so instead.
    function look() {
        if (publicNote.needed) {
            browser.stop();
        } else {
            browser.start();
        }
    }

    function askToBrowse() {
        if (login) {
            busy = false;
            problem = qsTr("The user name or password is not right. Check them and try again.");
            passwordBox.selectAll();
            passwordBox.forceActiveFocus();
            return;
        }
        if (known !== null && known.works && known.computer === browser.computer.toString()) {
            known.works = false;
            browser.signIn(known.user, known.password);
            return;
        }
        browsing = true;
        login = true;
        problem = "";
        userBox.text = "";
        passwordBox.text = "";
        userBox.forceActiveFocus();
    }

    // Back from the password to the list, with nothing signed in to.
    function stopBrowsing() {
        browsing = false;
        login = false;
        busy = false;
        problem = "";
        browser.out();
    }

    onClosed: {
        browser.stop();
        known = null;
        passwordBox.text = "";
    }

    // A mapped drive that needs its password again.
    function askPassword(share, message) {
        startOver();
        address = share;
        addressBox.text = shareText;
        login = true;
        problem = message;
        open();
        userBox.forceActiveFocus();
    }

    function keepName(share) {
        if (share.toString().length > 0 && nameBox.text.trim().length > 0) {
            FileOps.nameNetworkDrive(share, nameBox.text);
        }
    }

    function map() {
        if (busy) {
            return;
        }
        if (login) {
            if (userBox.text.trim().length === 0) {
                userBox.forceActiveFocus();
                return;
            }
            problem = "";
            busy = true;
            if (browsing) {
                known = { computer: browser.computer.toString(), user: userBox.text.trim(), password: passwordBox.text, works: false, server: "" };
                browser.signIn(known.user, known.password);
                return;
            }
            FileOps.connectNetworkDrive(address, userBox.text.trim(), passwordBox.text);
            return;
        }
        tried = true;
        if (!check.ok) {
            addressBox.forceActiveFocus();
            return;
        }
        const mine = known !== null && known.server.length > 0 && addressBox.text.trim().toLowerCase().startsWith(known.server);
        const share = mine ? FileOps.mapNetworkDrive(addressBox.text, known.user, known.password)
                           : FileOps.mapNetworkDrive(addressBox.text);
        if (share.toString().length > 0 && FileOps.isFolderShare(share)) {
            problem = "";
            address = share;
            busy = true;
            return;
        }
        keepName(share);
        close();
        if (share.toString().length > 0) {
            dialog.mapped(share);
        }
    }

    Connections {
        target: FileOps
        enabled: dialog.visible && dialog.busy
        function onNetworkDriveResult(share, state, message, folder) {
            // One of the two can write a space as %20 (#535).
            if (decodeURIComponent(share.toString()) !== decodeURIComponent(dialog.address.toString())) {
                return;
            }
            dialog.busy = false;
            if (state === "connected") {
                dialog.keepName(dialog.address);
                dialog.close();
                dialog.mapped(folder);
            } else if (state === "password") {
                const first = !dialog.login;
                dialog.login = true;
                dialog.problem = message;
                if (first) {
                    userBox.forceActiveFocus();
                } else {
                    passwordBox.selectAll();
                    passwordBox.forceActiveFocus();
                }
            } else {
                dialog.problem = message;
            }
        }
    }

    UI.Label {
        Layout.fillWidth: true
        visible: !dialog.login
        text: qsTr("Folder")
        font.weight: UI.Style.weightMedium
    }

    UI.TextField {
        id: addressBox
        Layout.fillWidth: true
        visible: !dialog.login
        enabled: !dialog.busy
        Accessible.name: qsTr("Folder")
        placeholderText: "\\\\nas\\Media"
        error: dialog.tried && !dialog.check.ok
        Keys.onReturnPressed: dialog.map()
        Keys.onEnterPressed: dialog.map()
    }

    UI.Label {
        Layout.fillWidth: true
        visible: !dialog.login
        text: qsTr("Name (optional)")
        font.weight: UI.Style.weightMedium
    }

    UI.TextField {
        id: nameBox
        Layout.fillWidth: true
        visible: !dialog.login
        enabled: !dialog.busy
        maximumLength: 64
        Accessible.name: qsTr("Name (optional)")
        placeholderText: dialog.check.ok ? dialog.check.name : ""
        Keys.onReturnPressed: dialog.map()
        Keys.onEnterPressed: dialog.map()
    }

    UI.Label {
        Layout.fillWidth: true
        visible: !dialog.login
        text: dialog.busy ? qsTr("Connecting to %1…").arg(dialog.shareText)
              : dialog.problem.length > 0 ? dialog.problem
              : dialog.tried && !dialog.check.ok ? (dialog.check.message ?? "")
              : dialog.check.ok ? qsTr("It will show as %1").arg(nameBox.text.trim().length > 0 ? nameBox.text.trim() : dialog.check.name)
              : qsTr("The computer's name and the shared folder, such as %1").arg("\\\\nas\\Media")
        font.pixelSize: UI.Style.px(12)
        color: !dialog.busy && (dialog.problem.length > 0 || (dialog.tried && !dialog.check.ok)) ? UI.Style.danger : UI.Style.inkMuted
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }

    NetworkBrowser {
        id: browser
        Layout.fillWidth: true
        Layout.topMargin: 6
        visible: available && !dialog.login && !publicNote.needed
        enabled: !dialog.busy
        // Shorter in a short window, so the buttons stay in it.
        room: Math.max(84, Math.min(164, (dialog.parent?.height ?? 720) - 420))
        chosen: addressBox.text.trim()
        onPicked: (address, again) => {
            dialog.tried = false;
            dialog.problem = "";
            addressBox.text = address;
            if (dialog.known !== null && dialog.known.computer === computer.toString()) {
                dialog.known.server = address.slice(0, address.lastIndexOf("\\") + 1).toLowerCase();
            }
            if (again) {
                dialog.map();
            }
        }
        onPasswordAsked: dialog.askToBrowse()
        onFolderStateChanged: {
            if (folderState !== "done" && folderState !== "failed") {
                return;
            }
            if (dialog.known !== null && dialog.known.computer === computer.toString()) {
                dialog.known.works = folderState === "done";
            }
            if (!dialog.browsing) {
                return;
            }
            dialog.busy = false;
            if (folderState === "failed") {
                dialog.problem = folderMessage;
                return;
            }
            dialog.browsing = false;
            dialog.login = false;
            dialog.problem = "";
            passwordBox.text = "";
            Qt.callLater(focusList);
        }
    }

    // Names such as nas are looked up by asking the network, which a public
    // one keeps out.
    UI.PublicNetworkNote {
        id: publicNote
        Layout.fillWidth: true
        onNeededChanged: if (dialog.visible && !dialog.login) dialog.look()
        visible: needed && !dialog.login
        onChangeAsked: dialog.close()
    }

    UI.Label {
        Layout.fillWidth: true
        visible: dialog.login
        text: qsTr("User name")
        font.weight: UI.Style.weightMedium
    }

    UI.TextField {
        id: userBox
        Layout.fillWidth: true
        visible: dialog.login
        enabled: !dialog.busy
        Accessible.name: qsTr("User name")
        Keys.onReturnPressed: passwordBox.forceActiveFocus()
        Keys.onEnterPressed: passwordBox.forceActiveFocus()
    }

    UI.Label {
        Layout.fillWidth: true
        visible: dialog.login
        text: qsTr("Password")
        font.weight: UI.Style.weightMedium
    }

    UI.TextField {
        id: passwordBox
        Layout.fillWidth: true
        visible: dialog.login
        enabled: !dialog.busy
        revealable: true
        Accessible.name: qsTr("Password")
        error: dialog.login && dialog.problem.length > 0
        Keys.onReturnPressed: dialog.map()
        Keys.onEnterPressed: dialog.map()
    }

    UI.Label {
        Layout.fillWidth: true
        visible: dialog.login
        text: dialog.busy ? qsTr("Connecting to %1…").arg(dialog.loginText)
              : dialog.problem.length > 0 ? dialog.problem
              : dialog.browsing ? qsTr("Used to see its shared folders, and kept for the one you map.")
              : qsTr("Kept on this PC so the drive connects by itself after a restart.")
        font.pixelSize: UI.Style.px(12)
        color: !dialog.busy && dialog.problem.length > 0 ? UI.Style.danger : UI.Style.inkMuted
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }

    buttons: [
        UI.Button {
            text: dialog.browsing ? qsTr("Back") : qsTr("Cancel")
            onClicked: dialog.browsing ? dialog.stopBrowsing() : dialog.close()
        },
        UI.Button {
            kind: "primary"
            text: dialog.login ? qsTr("Connect") : qsTr("Map")
            enabled: !dialog.busy && (dialog.login ? userBox.text.trim().length > 0 : addressBox.text.trim().length > 0)
            onClicked: dialog.map()
        }
    ]
}
