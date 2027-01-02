pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Vergos.Pictures
import Vergos.UI as UI

// One picture on black, with the ones around it along the foot.
FocusScope {
    id: viewer

    property PhotoSource source
    property int index: -1
    property bool narrow: false
    property bool detailsOpen: false
    // Opened from Files: there is no library behind to go back to.
    property bool canGoBack: true
    readonly property photo shown: source && source.revision >= 0 ? source.at(index) : undefined
    readonly property string path: shown.path
    property var details: null
    // No room for the word on Edit and the picture's name both.
    readonly property bool tight: narrow && detailsOpen

    signal back()
    signal moved(int index)
    signal editRequested()
    signal shareRequested(Item item)
    signal menuRequested(Item item, real x, real y)
    signal binRequested()
    signal fullScreenRequested()

    function go(by) {
        const next = index + by;
        if (source && next >= 0 && next < source.count) {
            moved(next);
        }
    }
    function zoomBy(factor) {
        stage.zoomAt(factor, stage.width / 2, stage.height / 2);
    }
    function askDetails() {
        if (path.length > 0) {
            PicturesApp.askDetails(path);
        }
    }

    onPathChanged: {
        details = null;
        stage.reset();
        askDetails();
    }
    Connections {
        target: PicturesApp
        function onDetailsReady(path, details) {
            if (path === viewer.path) {
                viewer.details = details;
            }
        }
    }
    Connections {
        target: viewer.source
        // Saved over, turned, or its location taken out.
        function onChanged() {
            viewer.askDetails();
        }
    }

    Keys.onPressed: event => {
        const ahead = viewer.LayoutMirroring.enabled ? -1 : 1;
        event.accepted = true;
        if (event.key === Qt.Key_Right) {
            go(ahead);
        } else if (event.key === Qt.Key_Left) {
            go(-ahead);
        } else if (event.key === Qt.Key_PageDown || event.key === Qt.Key_Space) {
            go(1);
        } else if (event.key === Qt.Key_PageUp || event.key === Qt.Key_Backspace) {
            go(-1);
        } else if (event.key === Qt.Key_Home) {
            moved(0);
        } else if (event.key === Qt.Key_End) {
            moved(source.count - 1);
        } else if (event.key === Qt.Key_Plus || event.key === Qt.Key_Equal) {
            zoomBy(1.25);
        } else if (event.key === Qt.Key_Minus) {
            zoomBy(0.8);
        } else if (event.key === Qt.Key_0) {
            stage.reset();
        } else if (event.key === Qt.Key_1) {
            stage.toWhole(stage.width / 2, stage.height / 2);
        } else if (event.key === Qt.Key_Delete) {
            binRequested();
        } else if (event.key === Qt.Key_F && !(event.modifiers & Qt.ControlModifier)) {
            PicturesApp.setFavourite([path], !shown.favourite);
        } else if (event.key === Qt.Key_R && (event.modifiers & Qt.ControlModifier)) {
            PicturesApp.rotate([path]);
        } else if (event.key === Qt.Key_E && (event.modifiers & Qt.ControlModifier)) {
            editRequested();
        } else if (event.key === Qt.Key_I && !(event.modifiers & Qt.ControlModifier)) {
            detailsOpen = !detailsOpen;
        } else if (event.key === Qt.Key_Escape) {
            back();
        } else {
            event.accepted = false;
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Look.ground
    }

    ColumnLayout {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: side.left
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(50, words.implicitHeight + 8)
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            spacing: 4

            OverButton {
                iconName: viewer.LayoutMirroring.enabled ? "forward" : "back"
                visible: viewer.canGoBack
                tip: qsTr("Back to pictures")
                onClicked: viewer.back()
            }
            ColumnLayout {
                id: words
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                spacing: 0

                UI.Label {
                    Layout.fillWidth: true
                    text: viewer.shown.name
                    font.weight: UI.Style.weightMedium
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignLeft
                    color: Look.overInk
                }
                UI.Label {
                    Layout.fillWidth: true
                    // The details beside a narrow picture say it in full.
                    visible: !(viewer.narrow && viewer.detailsOpen)
                    text: viewer.details ? viewer.details.when : " "
                    size: 12
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignLeft
                    color: Look.overMuted
                }
            }
            OverButton {
                visible: !viewer.narrow
                iconName: "minus"
                tip: qsTr("Zoom out")
                enabled: stage.zoom > 1
                onClicked: viewer.zoomBy(0.8)
            }
            OverButton {
                visible: !viewer.narrow
                iconName: "plus"
                tip: qsTr("Zoom in")
                onClicked: viewer.zoomBy(1.25)
            }
            OverButton {
                visible: viewer.tight
                iconName: "pencil"
                tip: qsTr("Edit")
                enabled: viewer.path.length > 0
                onClicked: viewer.editRequested()
            }
            UI.Button {
                visible: !viewer.tight
                Layout.leftMargin: 4
                Layout.rightMargin: 4
                text: qsTr("Edit")
                iconName: "pencil"
                onWallpaper: true
                iconColor: Look.overInk
                enabled: viewer.path.length > 0
                onClicked: viewer.editRequested()
            }
            OverButton {
                glyph: PicturesIcons.heart
                on: viewer.shown.favourite
                tip: viewer.shown.favourite ? qsTr("Remove from favourites") : qsTr("Favourite")
                enabled: viewer.path.length > 0
                onClicked: PicturesApp.setFavourite([viewer.path], !viewer.shown.favourite)
            }
            OverButton {
                glyph: PicturesIcons.turn
                tip: qsTr("Rotate")
                enabled: !PicturesApp.working && viewer.path.length > 0
                onClicked: PicturesApp.rotate([viewer.path])
            }
            OverButton {
                id: shareButton
                iconName: "share"
                tip: qsTr("Share")
                enabled: viewer.path.length > 0
                onClicked: viewer.shareRequested(shareButton)
            }
            OverButton {
                iconName: "delete"
                tip: qsTr("Move to the Recycle Bin")
                enabled: viewer.path.length > 0
                onClicked: viewer.binRequested()
            }
            OverButton {
                iconName: "info"
                tip: qsTr("Details")
                on: viewer.detailsOpen
                onClicked: viewer.detailsOpen = !viewer.detailsOpen
            }
            OverButton {
                id: moreButton
                iconName: "more"
                tip: qsTr("More")
                enabled: viewer.path.length > 0
                onClicked: viewer.menuRequested(moreButton, 0, moreButton.height + 4)
            }
        }

        Stage {
            id: stage
            Layout.fillWidth: true
            Layout.fillHeight: true
            shown: viewer.shown
            wholeSize: viewer.details && viewer.details.width ? Qt.size(viewer.details.width, viewer.details.height) : Qt.size(0, 0)
            animated: viewer.details ? viewer.details.animated === true : false
            before: viewer.source && viewer.source.revision >= 0 ? viewer.source.at(viewer.index - 1).full : ""
            after: viewer.source && viewer.source.revision >= 0 ? viewer.source.at(viewer.index + 1).full : ""
            sides: 60
            onContextMenu: (x, y) => viewer.menuRequested(stage, x, y)
            onDoubleTapped: viewer.forceActiveFocus()

            UI.Label {
                anchors.centerIn: parent
                width: Math.min(420, parent.width - 160)
                visible: viewer.visible && !viewer.shown.valid && viewer.source && !viewer.source.busy
                text: qsTr("This picture isn't there any more.")
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                color: Look.overMuted
            }

            OverButton {
                anchors.verticalCenter: parent.verticalCenter
                x: 10
                width: 42
                height: 62
                iconSize: 22
                iconName: viewer.LayoutMirroring.enabled ? "chevron-right" : "chevron-left"
                tip: viewer.LayoutMirroring.enabled ? qsTr("Next") : qsTr("Previous")
                readonly property int by: viewer.LayoutMirroring.enabled ? 1 : -1
                visible: viewer.source && viewer.source.count > 1
                enabled: viewer.source && viewer.index + by >= 0 && viewer.index + by < viewer.source.count
                focusPolicy: Qt.NoFocus
                onClicked: viewer.go(by)
            }
            OverButton {
                anchors.verticalCenter: parent.verticalCenter
                x: parent.width - width - 10
                width: 42
                height: 62
                iconSize: 22
                iconName: viewer.LayoutMirroring.enabled ? "chevron-left" : "chevron-right"
                tip: viewer.LayoutMirroring.enabled ? qsTr("Previous") : qsTr("Next")
                readonly property int by: viewer.LayoutMirroring.enabled ? -1 : 1
                visible: viewer.source && viewer.source.count > 1
                enabled: viewer.source && viewer.index + by >= 0 && viewer.index + by < viewer.source.count
                focusPolicy: Qt.NoFocus
                onClicked: viewer.go(by)
            }
        }

        Strip {
            Layout.fillWidth: true
            Layout.preferredHeight: 78
            visible: viewer.source && viewer.source.count > 1
            source: viewer.source
            index: viewer.index
            onPicked: index => viewer.moved(index)
        }
    }

    Rectangle {
        id: side
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: viewer.detailsOpen ? (viewer.narrow ? 256 : 304) : 0
        visible: width > 0
        clip: true
        color: Look.panel

        Rectangle {
            width: 1
            height: parent.height
            color: UI.Style.divider
        }
        DetailsPanel {
            anchors.fill: parent
            anchors.leftMargin: 1
            path: viewer.path
            details: viewer.details
        }
    }
}
