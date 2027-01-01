pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Vergos.Files
import Vergos.UI as UI

// Add a cloud drive: OneDrive, Google Drive, Dropbox or a Nextcloud server,
// signed in to in the browser, then a folder in Home that every app can open, listed in the
// sidebar and This computer as File Explorer lists OneDrive. Files stay
// online until they are opened.
UI.Dialog {
    id: dialog

    property string kind: "onedrive"
    // "choose", "signin" (waiting for the browser) or "connecting". Nextcloud
    // asks for its server first: "address", "checking", and "insecure" when
    // that server has no https. Google Drive only opens with a key the
    // person makes: "why", then "key" with the steps and two boxes for it.
    property string step: "choose"
    // The drive that gets a key, when it's one there already.
    property string renewing
    property url signInUrl
    property string problem

    signal added(url folder)

    readonly property bool waiting: step === "signin" || step === "connecting" || step === "checking"
    // The logo stands to the left of the heading while waiting.
    readonly property int logoRoom: 62
    readonly property string service: CloudDrives.serviceName(kind)

    title: step === "choose" ? qsTr("Add a cloud drive")
        : step === "insecure" ? qsTr("This connection isn't secure")
        : step === "why" ? qsTr("Google Drive needs a key of your own")
        : step === "key" ? qsTr("Make your Google key")
        : step === "connecting" ? qsTr("Opening %1").arg(service)
        : qsTr("Sign in to %1").arg(service)
    text: step === "choose" ? qsTr("Your files show in a folder in Home and stay online until you open them.")
        : step === "insecure" ? problem
        : step === "why" && renewing.length > 0 ? qsTr("This drive uses a key that many people share, and Google limits it from 1 April 2027. After that it can be slow or stop opening your files. A key you make yourself keeps it working. It's free and takes a few minutes, once.")
        : step === "why" ? qsTr("Google only lets apps open your Drive with a key. One key shared by everyone on VERGOS could cost more than a free system can pay, so Google Drive works with a key you make yourself. It's free and takes a few minutes, once.")
        : step === "key" ? qsTr("Use the Google account whose Drive you want here. The key only works for that account, and it stays on this PC.")
        : kind === "nextcloud" && (step === "address" || step === "checking") ? qsTr("Type the address you use to open Nextcloud in your browser.")
        : step === "signin" ? qsTr("Sign in and allow access in your browser, then come back here.")
        : qsTr("Your files stay online until you open them.")
    width: Math.min(Math.max(step === "key" ? 560 : 452, Math.ceil(contentNeed) + leftPadding + rightPadding), 600, parent ? parent.width - 48 : 600)
    leftPadding: step !== "choose" ? 24 + logoRoom : 24

    CloudLogo {
        parent: dialog.contentItem.parent
        visible: dialog.step !== "choose"
        x: 24
        y: 24
        width: 46
        height: 42
        service: dialog.kind
    }

    function show() {
        kind = "onedrive";
        step = "choose";
        signInUrl = "";
        problem = "";
        renewing = "";
        addressBox.text = "";
        idBox.text = "";
        secretBox.text = "";
        open();
        choices.itemAt(0).forceActiveFocus();
    }

    // Opens on the waiting step, for a service already chosen.
    function connectTo(service) {
        show();
        start(service);
    }

    // A key of their own for a Google Drive that uses the shared one.
    function renew(udi) {
        show();
        kind = "drive";
        renewing = udi;
        step = "why";
        makeButton.forceActiveFocus();
    }

    function start(service) {
        if (step !== "choose" || !CloudDrives.canAdd()) {
            return;
        }
        kind = service;
        problem = "";
        signInUrl = "";
        if (kind === "nextcloud") {
            askAddress("");
            return;
        }
        step = kind === "drive" ? "checking" : "signin";
        CloudDrives.add(kind);
    }

    function askKey(message) {
        problem = message;
        step = "key";
        idBox.forceActiveFocus();
    }

    readonly property bool keyGiven: /^\s*\d+(-\w+)?\.apps\.googleusercontent\.com\s*$/.test(idBox.text) && secretBox.text.trim().length >= 10

    function useKey() {
        if (!keyGiven) {
            (idBox.text.trim().length === 0 || secretBox.text.trim().length > 0 ? idBox : secretBox).forceActiveFocus();
            return;
        }
        problem = "";
        signInUrl = "";
        step = "checking";
        if (renewing.length > 0) {
            CloudDrives.rekey(renewing, idBox.text, secretBox.text);
        } else {
            CloudDrives.addWithKey(idBox.text, secretBox.text);
        }
    }

    // The file Google offers to download has both parts in it.
    function takeBoth(text) {
        const id = /"client_id"\s*:\s*"([^"]+)"/.exec(text);
        const secret = /"client_secret"\s*:\s*"([^"]+)"/.exec(text);
        if (id && secret) {
            idBox.text = id[1];
            secretBox.text = secret[1];
        }
    }

    function askAddress(message) {
        problem = message;
        step = "address";
        addressBox.forceActiveFocus();
        addressBox.selectAll();
    }

    function look(insecure) {
        if (addressBox.text.trim().length === 0) {
            addressBox.forceActiveFocus();
            return;
        }
        problem = "";
        signInUrl = "";
        step = "checking";
        CloudDrives.add(kind, addressBox.text, insecure);
    }

    function moveChoice(service, by) {
        const next = choices.itemAt(choices.model.indexOf(service) + by);
        if (next) {
            next.forceActiveFocus(by > 0 ? Qt.TabFocusReason : Qt.BacktabFocusReason);
        }
    }

    onClosed: {
        if (step !== "choose") {
            CloudDrives.cancelAdd();
            step = "choose";
        }
    }

    Connections {
        target: CloudDrives
        enabled: dialog.visible
        function onAddProgress(step, url, message, folder) {
            if (step === "browser") {
                dialog.signInUrl = url;
                dialog.step = "signin";
            } else if (step === "insecure") {
                dialog.problem = message;
                dialog.step = "insecure";
                backButton.forceActiveFocus();
            } else if (step === "key") {
                if (message.length > 0) {
                    dialog.askKey(message);
                } else {
                    dialog.step = "why";
                    makeButton.forceActiveFocus();
                }
            } else if (step === "connecting") {
                dialog.step = "connecting";
            } else if (step === "done") {
                dialog.step = "choose";
                dialog.close();
                dialog.added(folder);
            } else if (step === "failed" && dialog.kind === "nextcloud" && dialog.step !== "connecting") {
                dialog.askAddress(message);
            } else if (step === "failed" && dialog.kind === "drive" && idBox.text.length > 0) {
                dialog.askKey(message);
            } else if (step === "failed") {
                dialog.step = "choose";
                dialog.problem = message;
                choices.itemAt(Math.max(0, choices.model.indexOf(dialog.kind))).forceActiveFocus();
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: dialog.step === "choose"
        spacing: 8

        Repeater {
            id: choices
            model: ["onedrive", "drive", "dropbox", "nextcloud"]

            delegate: T.AbstractButton {
                id: choice

                required property string modelData

                Layout.fillWidth: true
                implicitHeight: Math.max(64, words.implicitHeight + 24)
                enabled: CloudDrives.canAdd()
                opacity: enabled ? 1 : 0.55
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.role: Accessible.Button
                Accessible.name: CloudDrives.serviceName(modelData)
                Accessible.description: about.text
                onClicked: dialog.start(modelData)
                Keys.onReturnPressed: click()
                Keys.onEnterPressed: click()
                Keys.onUpPressed: dialog.moveChoice(modelData, -1)
                Keys.onDownPressed: dialog.moveChoice(modelData, 1)

                background: Rectangle {
                    radius: UI.Style.radiusMd
                    // Fades in on hover and clears at once, so moving along
                    // the list never lights two of them.
                    Behavior on color {
                        enabled: choice.hovered
                        ColorAnimation { duration: UI.Style.hoverDuration }
                    }
                    color: choice.down ? UI.Style.surfacePressed : choice.hovered ? UI.Style.surfaceHover : UI.Style.surfaceRaised
                    border.width: 1
                    border.color: UI.Style.borderSubtle

                    UI.FocusRing {
                        visible: choice.visualFocus
                        targetRadius: UI.Style.radiusMd
                    }
                }

                contentItem: Item {
                    CloudLogo {
                        id: logo
                        x: 16
                        anchors.verticalCenter: parent.verticalCenter
                        width: 32
                        height: 28
                        service: choice.modelData
                    }

                    Column {
                        id: words
                        anchors.left: logo.right
                        anchors.leftMargin: 14
                        anchors.right: arrow.left
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2

                        UI.Label {
                            width: parent.width
                            text: choice.Accessible.name
                            size: 14
                            font.weight: UI.Style.weightSemiBold
                        }

                        UI.Label {
                            id: about
                            width: parent.width
                            text: choice.modelData === "onedrive" ? qsTr("A Microsoft account, personal or from work or school")
                                : choice.modelData === "drive" ? qsTr("A Google account, with a free key you make once")
                                : choice.modelData === "dropbox" ? qsTr("A Dropbox account")
                                : qsTr("Your own server, or one someone runs for you")
                            size: 12
                            color: UI.Style.inkMuted
                            wrapMode: Text.Wrap
                            elide: Text.ElideNone
                        }
                    }

                    UI.Icon {
                        id: arrow
                        anchors.right: parent.right
                        anchors.rightMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        name: "chevron-right"
                        size: 12
                        opacity: 0.6
                    }
                }
            }
        }
    }

    UI.Label {
        Layout.fillWidth: true
        visible: dialog.step === "insecure"
        text: qsTr("Connect only if you trust everyone on this network.")
        font.weight: UI.Style.weightMedium
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }

    UI.Label {
        Layout.fillWidth: true
        Layout.leftMargin: -dialog.logoRoom
        visible: addressBox.visible
        text: qsTr("Server address")
        font.weight: UI.Style.weightMedium
    }

    UI.TextField {
        id: addressBox
        Layout.fillWidth: true
        Layout.leftMargin: -dialog.logoRoom
        // Stays where it is while the server is looked for.
        visible: dialog.kind === "nextcloud" && (dialog.step === "address" || dialog.step === "checking")
        enabled: dialog.step === "address"
        inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        Accessible.name: qsTr("Server address")
        placeholderText: "cloud.example.com"
        error: dialog.step === "address" && dialog.problem.length > 0
        onTextEdited: dialog.problem = ""
        Keys.onReturnPressed: dialog.look(false)
        Keys.onEnterPressed: dialog.look(false)
    }

    Flickable {
        id: stepList
        Layout.fillWidth: true
        Layout.leftMargin: -dialog.logoRoom
        // A short window scrolls the steps and keeps the boxes in view.
        Layout.preferredHeight: Math.min(contentHeight, Math.max(120, (dialog.parent ? dialog.parent.height : 700) - 400))
        visible: dialog.step === "key"
        contentWidth: width
        contentHeight: stepColumn.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: contentHeight > height
        T.ScrollBar.vertical: UI.ScrollBar {}

        ColumnLayout {
            id: stepColumn
            width: stepList.width - (stepList.contentHeight > stepList.height ? 14 : 0)
            spacing: 12
            Accessible.role: Accessible.List

            Repeater {
                // The words in quotes are on Google's pages, which hl=en keeps
                // in English. Google calls this kind of key Personal mode: it
                // needs no check by Google and doesn't run out after a week.
                model: [
                    { page: "https://console.cloud.google.com/auth/overview/personal?hl=en", words: qsTr("Choose “Create a new project” and “Desktop app”, agree to the terms, then choose “Continue”.") },
                    { page: "", words: qsTr("Copy the client ID and the client secret into the boxes below before you close that window. Google shows the secret only once.") },
                    { page: "https://console.cloud.google.com/apis/library/drive.googleapis.com?hl=en", words: qsTr("Choose “Enable” to turn on Google Drive for the key. The name at the top of the page should be “personal-mode-app”.") }
                ]

                RowLayout {
                    id: entry
                    required property int index
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 12
                    Accessible.role: Accessible.ListItem
                    Accessible.name: (index + 1) + ". " + modelData.words

                    Rectangle {
                        Layout.alignment: Qt.AlignTop
                        implicitWidth: 24
                        implicitHeight: 24
                        radius: 12
                        color: UI.Style.surfaceSelected

                        UI.Label {
                            anchors.centerIn: parent
                            text: entry.index + 1
                            size: 12
                            font.weight: UI.Style.weightSemiBold
                        }
                    }

                    UI.Label {
                        Layout.fillWidth: true
                        Layout.topMargin: 3
                        Layout.alignment: Qt.AlignTop
                        text: entry.modelData.words
                        size: 13
                        wrapMode: Text.Wrap
                        elide: Text.ElideNone
                    }

                    UI.LinkButton {
                        Layout.alignment: Qt.AlignTop
                        visible: entry.modelData.page.length > 0
                        text: qsTr("Open page")
                        Accessible.description: entry.modelData.words
                        onClicked: Qt.openUrlExternally(entry.modelData.page)
                    }
                }
            }
        }
    }

    component KeyBox: ColumnLayout {
        property alias box: field
        property alias text: field.text
        property string label

        function forceActiveFocus() {
            field.forceActiveFocus();
        }

        Layout.fillWidth: true
        Layout.leftMargin: -dialog.logoRoom
        visible: dialog.step === "key"
        spacing: 6

        UI.Label {
            Layout.fillWidth: true
            text: parent.label
            font.weight: UI.Style.weightMedium
        }

        UI.TextField {
            id: field
            Layout.fillWidth: true
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
            Accessible.name: parent.label
            error: dialog.problem.length > 0
            onTextEdited: {
                dialog.problem = "";
                dialog.takeBoth(text);
            }
            Keys.onReturnPressed: dialog.useKey()
            Keys.onEnterPressed: dialog.useKey()
        }
    }

    KeyBox {
        id: idBox
        label: qsTr("Client ID")
        box.placeholderText: "….apps.googleusercontent.com"
    }

    KeyBox {
        id: secretBox
        label: qsTr("Client secret")
        box.placeholderText: "GOCSPX-…"
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: -dialog.logoRoom
        visible: dialog.waiting
        spacing: 10

        UI.Spinner {
            Layout.alignment: Qt.AlignTop
        }

        UI.Label {
            Layout.fillWidth: true
            text: dialog.step === "signin" ? qsTr("Waiting for you to sign in…")
                : dialog.step === "checking" && dialog.kind === "nextcloud" ? qsTr("Looking for your server…") : qsTr("Connecting your drive…")
            wrapMode: Text.Wrap
            elide: Text.ElideNone
        }
    }

    UI.Label {
        Layout.fillWidth: true
        Layout.leftMargin: -dialog.logoRoom
        visible: dialog.step === "signin" && dialog.signInUrl.toString().length > 0
        text: qsTr("If your browser didn't open, open this page in it: %1").arg(dialog.signInUrl.toString())
        font.pixelSize: UI.Style.px(12)
        color: UI.Style.inkMuted
        textFormat: Text.PlainText
        wrapMode: Text.WrapAnywhere
        elide: Text.ElideNone
    }

    // Google turns any other account away on its own page, which Files
    // can't see.
    UI.Label {
        Layout.fillWidth: true
        Layout.leftMargin: -dialog.logoRoom
        visible: dialog.step === "signin" && dialog.kind === "drive"
        text: qsTr("Sign in with the Google account you made the key with. Google turns other accounts away.")
        font.pixelSize: UI.Style.px(12)
        color: UI.Style.inkMuted
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }

    UI.Label {
        Layout.fillWidth: true
        Layout.leftMargin: dialog.step === "choose" ? 0 : -dialog.logoRoom
        visible: dialog.step === "address" || dialog.step === "key" ? dialog.problem.length > 0 : dialog.step === "choose" && (dialog.problem.length > 0 || !CloudDrives.canAdd())
        text: dialog.problem.length > 0 ? dialog.problem : qsTr("Cloud drives need rclone, which is not installed on this PC.")
        font.pixelSize: UI.Style.px(12)
        color: UI.Style.danger
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }

    buttons: [
        UI.Button {
            text: qsTr("Open sign-in page")
            visible: dialog.step === "signin" && dialog.signInUrl.toString().length > 0
            onClicked: Qt.openUrlExternally(dialog.signInUrl)
        },
        UI.Button {
            text: qsTr("Connect anyway")
            visible: dialog.step === "insecure"
            onClicked: dialog.look(true)
        },
        UI.Button {
            id: backButton
            kind: "primary"
            text: qsTr("Back")
            visible: dialog.step === "insecure"
            onClicked: dialog.askAddress("")
        },
        UI.Button {
            text: qsTr("Use it in the browser")
            visible: dialog.step === "why" && dialog.renewing.length === 0
            onClicked: {
                dialog.close();
                Qt.openUrlExternally("https://drive.google.com");
            }
        },
        UI.Button {
            text: qsTr("Cancel")
            visible: dialog.step !== "insecure"
            onClicked: dialog.close()
        },
        UI.Button {
            kind: "primary"
            text: qsTr("Connect")
            visible: dialog.kind === "nextcloud" && (dialog.step === "address" || dialog.step === "checking")
            enabled: dialog.step === "address" && addressBox.text.trim().length > 0
            onClicked: dialog.look(false)
        },
        UI.Button {
            id: makeButton
            kind: "primary"
            text: qsTr("Make a key")
            visible: dialog.step === "why"
            onClicked: dialog.askKey("")
        },
        UI.Button {
            kind: "primary"
            text: qsTr("Connect")
            visible: dialog.step === "key"
            enabled: dialog.keyGiven
            onClicked: dialog.useKey()
        }
    ]
}
