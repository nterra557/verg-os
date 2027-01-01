import QtQuick
import WildOS.UI as UI

// The signed-in person at the top of Start, as the Verg OS concept draws
// it: a round picture and the name, opening the same account menu as the
// footer used to.
Item {
    id: header

    required property var launcher
    property bool accountMenuOpen: false
    property alias userButton: userButton

    signal accountRequested()
    signal leaveDown()

    readonly property string userName: {
        const full = String(launcher.user.fullName ?? "").trim();
        return full.length > 0 ? full : String(launcher.user.loginName ?? "");
    }

    implicitHeight: 52

    WButton {
        id: userButton
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        width: userRow.implicitWidth + 18
        height: 44
        radius: 22
        accessibleName: qsTr("Account options for %1").arg(header.userName)
        highlighted: header.accountMenuOpen
        onClicked: header.accountRequested()
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Down) {
                header.leaveDown();
                event.accepted = true;
            }
        }

        Row {
            id: userRow
            x: 6
            anchors.verticalCenter: parent.verticalCenter
            spacing: 10

            UI.Avatar {
                id: avatar
                property int revision: 0
                size: 36
                source: {
                    const url = header.launcher.user.faceIconUrl.toString();
                    return url.length > 0 ? url + "?v=" + revision : "";
                }

                Connections {
                    target: header.launcher.user
                    function onFaceIconUrlChanged() {
                        ++avatar.revision;
                    }
                }
                Connections {
                    target: header.launcher
                    function onExpandedChanged() {
                        if (header.launcher.expanded) {
                            ++avatar.revision;
                        }
                    }
                }
            }

            UI.Label {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, 380)
                size: 15
                font.weight: UI.Style.weightMedium
                text: header.userName
            }
        }
    }
}
