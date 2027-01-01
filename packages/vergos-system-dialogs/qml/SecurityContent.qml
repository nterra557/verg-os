import QtQuick
import Vergos.UI as UI
import Vergos.SystemDialogs.Backend

// What the Ctrl+Alt+Del screen shows: the power screen's row of boxes
// (Logout.qml in vergos-branding) under your picture and name, with
// Change password and Cancel below, and network and accessibility in the
// corner. Options the computer cannot offer (no display manager to switch
// user, no Task Manager) are left out rather than shown dead. The arrow
// keys move between them, Escape cancels.
FocusScope {
    id: content

    property bool previewHover: false
    property bool pointerInUse: previewHover
    property point pointerRest: Qt.point(-1, -1)

    readonly property var buttons: [lockBox, switchBox, signOutBox, taskBox, sleepBox, hibernateBox, restartBox, shutDownBox,
                                    passwordButton, cancelButton, networkButton, accessButton]

    readonly property var session: [lockBox, switchBox, signOutBox, taskBox].filter(b => b.offered)
    readonly property var power: [sleepBox, hibernateBox, restartBox, shutDownBox].filter(b => b.offered)
    readonly property real room: width - 48
    readonly property int gap: compact ? 8 : 12

    function widthOf(boxes, tight) {
        return boxes.reduce((sum, b) => sum + (tight ? b.compactWidth : b.fullWidth), (boxes.length - 1) * (tight ? 8 : 12));
    }

    // One row as on the power screen while it fits, then the same row with
    // less room in each box, then the power choices on a row of their own.
    readonly property bool oneRow: widthOf(session, false) + widthOf(power, false) + 36 <= room
    readonly property bool stacked: !oneRow && widthOf(session, true) + widthOf(power, true) + 28 > room
    readonly property bool compact: !oneRow && (!stacked || Math.max(widthOf(session, false), widthOf(power, false)) > room)
    readonly property real boxHeight: Math.max(...session.concat(power).map(b => b.implicitHeight))

    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    function takeFocus() {
        pointerInUse = previewHover;
        pointerRest = Qt.point(-1, -1);
        lockBox.forceActiveFocus();
    }

    // By where things are on the screen, so it holds with the boxes on one
    // row or two and in languages that run right to left.
    function navigate(from, dx, dy) {
        const middle = item => item.mapToItem(content, item.width / 2, item.height / 2);
        const start = middle(from);
        const others = buttons.filter(b => b.visible).map(b => ({ button: b, at: middle(b) }));
        let next = null;
        if (dx !== 0) {
            const row = others.filter(o => Math.abs(o.at.y - start.y) < 10).sort((a, b) => a.at.x - b.at.x);
            const i = row.findIndex(o => o.button === from);
            next = row[(i + dx + row.length) % row.length];
        } else {
            const ahead = others.filter(o => (o.at.y - start.y) * dy >= 10);
            const near = Math.min(...ahead.map(o => Math.abs(o.at.y - start.y)));
            next = ahead.filter(o => Math.abs(o.at.y - start.y) < near + 10)
                        .sort((a, b) => Math.abs(a.at.x - start.x) - Math.abs(b.at.x - start.x))[0];
        }
        if (next) {
            next.button.forceActiveFocus(Qt.TabFocusReason);
        }
    }

    Keys.onEscapePressed: Security.close()

    HoverHandler {
        onPointChanged: {
            const at = point.position;
            if (content.pointerRest.x < 0) {
                content.pointerRest = Qt.point(at.x, at.y);
            } else if (Math.abs(at.x - content.pointerRest.x) + Math.abs(at.y - content.pointerRest.y) > 2) {
                content.pointerInUse = true;
            }
        }
    }

    Column {
        id: options

        // The picture is the first to go on a short screen, and the rest
        // shrinks only if it still does not fit.
        readonly property real rest: name.height + 32 + choices.height + 28 + below.height
        readonly property bool pictured: content.height - 48 >= rest + 106
        readonly property real fit: Math.min(1, (content.height - 48) / Math.max(1, height), content.room / Math.max(1, choices.width, below.width))

        anchors.centerIn: parent
        anchors.verticalCenterOffset: -Math.min(24, Math.max(0, (content.height - height) / 2 - 24))
        scale: fit

        UI.Avatar {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: options.pictured
            size: 88
            ring: true
            source: Security.userPicture
        }

        Item { width: 1; height: 18; visible: options.pictured }

        UI.Label {
            id: name
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(implicitWidth, content.room)
            text: Security.userName
            size: 18
            font.weight: UI.Style.weightSemiBold
        }

        Item { width: 1; height: 32 }

        Grid {
            id: choices
            anchors.horizontalCenter: parent.horizontalCenter
            columns: content.stacked ? 1 : 3
            spacing: content.gap
            horizontalItemAlignment: Grid.AlignHCenter

            Row {
                spacing: content.gap

                Box {
                    id: lockBox
                    text: qsTr("Lock")
                    iconName: "lock"
                    onClicked: Security.lock()
                }

                Box {
                    id: switchBox
                    offered: Security.canSwitchUser
                    text: qsTr("Switch user")
                    iconName: "switch-user"
                    onClicked: Security.switchUser()
                }

                Box {
                    id: signOutBox
                    offered: Security.canSignOut
                    text: qsTr("Sign out")
                    iconName: "sign-out"
                    onClicked: Security.signOut()
                }

                Box {
                    id: taskBox
                    offered: Security.canTaskManager
                    text: qsTr("Task Manager")
                    iconName: "task-manager"
                    previewHover: content.previewHover
                    onClicked: Security.taskManager()
                }
            }

            Item {
                width: content.compact ? 4 : 12
                height: content.boxHeight
                visible: !content.stacked && content.power.length > 0

                Rectangle {
                    anchors.centerIn: parent
                    width: 1
                    height: 64
                    color: UI.Style.borderMenu
                }
            }

            Row {
                spacing: content.gap
                visible: content.power.length > 0

                Box {
                    id: sleepBox
                    offered: Security.canSleep
                    text: qsTr("Sleep")
                    iconName: "moon"
                    onClicked: Security.sleep()
                }

                Box {
                    id: hibernateBox
                    offered: Security.canHibernate
                    text: qsTr("Hibernate")
                    iconName: "hibernate"
                    onClicked: Security.hibernate()
                }

                Box {
                    id: restartBox
                    offered: Security.canRestart
                    text: qsTr("Restart")
                    iconName: "restart"
                    onClicked: Security.restart()
                }

                Box {
                    id: shutDownBox
                    offered: Security.canShutDown
                    text: qsTr("Shut down")
                    iconName: "power"
                    onClicked: Security.shutDown()
                }
            }
        }

        Item { width: 1; height: 28 }

        Row {
            id: below
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8

            SolidButton {
                id: passwordButton
                visible: Security.canChangePassword
                text: qsTr("Change password")
                onClicked: Security.changePassword()
                onNavigate: (dx, dy) => content.navigate(passwordButton, dx, dy)
            }

            SolidButton {
                id: cancelButton
                text: qsTr("Cancel")
                onClicked: Security.close()
                onNavigate: (dx, dy) => content.navigate(cancelButton, dx, dy)
            }
        }
    }

    Row {
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: 28
        anchors.bottomMargin: 26
        spacing: 10

        CornerButton {
            id: networkButton
            visible: Security.networkAvailable
            iconName: Security.networkConnected ? "wifi" : "wifi-off"
            label: qsTr("Network")
            onNavigate: (dx, dy) => content.navigate(networkButton, dx, dy)
            entries: [
                { text: Security.networkText, enabled: false },
                { separator: true },
                { text: qsTr("Network settings"), icon: "cog", run: () => Security.networkSettings() }
            ]
        }

        CornerButton {
            id: accessButton
            iconName: "accessibility"
            label: qsTr("Accessibility")
            onNavigate: (dx, dy) => content.navigate(accessButton, dx, dy)
            entries: {
                const list = [
                    { text: qsTr("Magnifier"), checked: Security.magnifier, run: () => Security.setMagnifier(!Security.magnifier) },
                    { text: qsTr("Sticky keys"), checked: Security.stickyKeys, run: () => Security.setStickyKeys(!Security.stickyKeys) }
                ];
                if (Security.screenReaderAvailable) {
                    list.push({ text: qsTr("Screen reader"), checked: Security.screenReader, run: () => Security.setScreenReader(!Security.screenReader) });
                }
                return list;
            }
        }
    }

    component Box: ChoiceBox {
        id: box
        height: content.boxHeight
        compact: content.compact
        pointerInUse: content.pointerInUse
        onNavigate: (dx, dy) => content.navigate(box, dx, dy)
    }
}
