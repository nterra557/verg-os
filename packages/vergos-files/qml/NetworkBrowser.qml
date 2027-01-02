pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Vergos.Files
import Vergos.UI as UI

// The computers and NAS boxes on this network, and the folders of the one
// that is picked, for Map network drive. It keeps its size whatever it has
// found, and new computers go under the ones already there, so nothing moves
// while someone is about to click. It only looks between start() and stop().
ColumnLayout {
    id: browser

    // The folder that is filled in now, to show as picked.
    property string chosen
    // The computer whose folders are shown, and what it is called.
    property url computer
    property string computerName
    readonly property bool inside: computer.toString().length > 0
    readonly property var places: inside ? folders : computers
    readonly property bool available: computers.available
    // Rows shown before it scrolls.
    property real room: 164

    // A shared folder was picked, or picked again with it already filled in.
    signal picked(string address, bool again)
    // The computer only lists its folders to people it knows.
    signal passwordAsked()

    function start() {
        computers.clear();
        out();
        computers.find();
    }

    function stop() {
        computers.stop();
        folders.stop();
    }

    function out() {
        folders.stop();
        folders.clear();
        computer = "";
        computerName = "";
    }

    function openComputer(place, name) {
        computer = place;
        computerName = name;
        folders.list(place, name);
    }

    // The same computer, for someone it knows.
    function signIn(user, password) {
        folders.list(computer, computerName, user, password);
    }

    function focusList() {
        list.forceActiveFocus();
    }

    readonly property string folderState: folders.state
    readonly property string folderMessage: folders.message

    spacing: 6

    NetworkPlaces {
        id: computers
    }

    NetworkPlaces {
        id: folders
        onStateChanged: if (state === "password") browser.passwordAsked()
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.preferredHeight: 28
        spacing: 6

        UI.IconButton {
            Layout.preferredHeight: 28
            Layout.preferredWidth: 28
            Layout.leftMargin: -6
            visible: browser.inside
            iconName: LayoutMirroring.enabled ? "chevron-right" : "chevron-left"
            iconSize: 14
            tip: qsTr("Back")
            onClicked: {
                browser.out();
                list.forceActiveFocus();
            }
        }

        UI.Label {
            Layout.fillWidth: true
            text: browser.inside ? qsTr("Shared folders on %1").arg(browser.computerName) : qsTr("On your network")
            font.weight: UI.Style.weightMedium
            Accessible.role: Accessible.Heading
        }

        UI.Spinner {
            visible: browser.places.state === "searching"
        }

        UI.LinkButton {
            visible: browser.places.state === "done" || browser.places.state === "failed"
            text: qsTr("Search again")
            size: 12
            onClicked: browser.inside ? folders.list(browser.computer, browser.computerName) : computers.find()
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: browser.room
        radius: UI.Style.radiusMd
        color: UI.Style.surfaceRaised
        border.width: 1
        border.color: UI.Style.borderSubtle

        ListView {
            id: list
            anchors.fill: parent
            anchors.margins: 4
            clip: true
            model: browser.places
            boundsBehavior: Flickable.StopAtBounds
            T.ScrollBar.vertical: UI.ScrollBar {}
            keyNavigationEnabled: true
            activeFocusOnTab: count > 0
            onCountChanged: if (count > 0 && currentIndex < 0) currentIndex = 0
            Accessible.role: Accessible.List
            Accessible.name: browser.inside ? qsTr("Shared folders on %1").arg(browser.computerName) : qsTr("On your network")
            Keys.onReturnPressed: list.currentItem?.pick()
            Keys.onEnterPressed: list.currentItem?.pick()
            Keys.onSpacePressed: list.currentItem?.pick()
            Keys.onPressed: event => {
                if (browser.inside && event.key === Qt.Key_Backspace) {
                    browser.out();
                    event.accepted = true;
                }
            }

            delegate: T.AbstractButton {
                id: row

                required property int index
                required property string name
                required property url place
                required property string address
                readonly property bool chosen: address.length > 0 && address.toLowerCase() === browser.chosen.toLowerCase()

                function pick() {
                    if (address.length === 0) {
                        browser.openComputer(place, name);
                    } else {
                        browser.picked(address, chosen);
                    }
                }

                width: ListView.view.width
                height: Math.max(38, label.implicitHeight + 18)
                hoverEnabled: true
                focusPolicy: Qt.NoFocus
                Accessible.role: Accessible.ListItem
                Accessible.name: name
                Accessible.selected: chosen
                onClicked: {
                    list.currentIndex = index;
                    if (!chosen) {
                        pick();
                    }
                }
                onDoubleClicked: if (chosen) pick()

                background: Rectangle {
                    radius: UI.Style.radiusXs
                    // Fades in on hover and clears at once, so moving along
                    // the list never lights two of them.
                    Behavior on color {
                        enabled: row.hovered
                        ColorAnimation { duration: UI.Style.hoverDuration }
                    }
                    color: row.chosen ? UI.Style.accentSelected : row.down ? UI.Style.surfacePressed : row.hovered ? UI.Style.surfaceHover : UI.Style.surfaceHoverClear

                    UI.FocusRing {
                        visible: list.activeFocus && row.ListView.isCurrentItem
                        anchors.margins: 2
                        targetRadius: UI.Style.radiusXs - 2
                    }
                }

                contentItem: Item {
                    UI.Icon {
                        id: picture
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        name: row.address.length > 0 ? "folder" : "server"
                        size: 16
                    }

                    UI.Label {
                        id: label
                        anchors.left: picture.right
                        anchors.leftMargin: 12
                        anchors.right: arrow.left
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.name
                    }

                    UI.Icon {
                        id: arrow
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        visible: row.address.length === 0
                        name: LayoutMirroring.enabled ? "chevron-left" : "chevron-right"
                        size: 12
                        opacity: 0.6
                    }
                }
            }
        }

        UI.Label {
            anchors.fill: parent
            anchors.margins: 20
            visible: browser.places.count === 0
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: browser.places.state === "failed" ? browser.places.message
                : browser.places.state === "done" ? (browser.inside ? qsTr("%1 isn't sharing any folders.").arg(browser.computerName)
                                                                   : qsTr("Nothing found. You can type the address above instead."))
                : browser.inside ? qsTr("Looking for shared folders…") : qsTr("Looking for computers and NAS boxes…")
            size: 13
            color: UI.Style.inkMuted
            wrapMode: Text.Wrap
            elide: Text.ElideNone
        }
    }
}
