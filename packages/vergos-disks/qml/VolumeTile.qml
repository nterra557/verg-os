import QtQuick
import QtQuick.Shapes
import Vergos.Disks
import Vergos.UI as UI

// One volume in the picture of the drive: its name, its size, what is
// waiting for it, and how full it is along the foot. Free space is striped.
Item {
    id: tile

    property var volume: null
    property bool current: false
    readonly property bool isFree: volume?.free ?? false
    readonly property string name: volume ? Words.volumeName(volume) : ""
    readonly property string note: volume && !isFree ? Words.noteWord(volume.note) : ""

    signal clicked()

    activeFocusOnTab: current
    Accessible.role: Accessible.ListItem
    Accessible.name: volume ? [name, Disks.size(volume.size), note].filter(t => t.length > 0).join(", ") : ""
    Accessible.selected: current
    Accessible.onPressAction: tile.clicked()
    Keys.onSpacePressed: tile.clicked()
    Keys.onReturnPressed: tile.clicked()

    Rectangle {
        anchors.fill: parent
        radius: 9
        color: mouse.containsMouse ? UI.Style.surfaceHover : tile.isFree ? "transparent" : UI.Style.surfaceRaised
        Behavior on color {
            ColorAnimation { duration: UI.Style.hoverDuration }
        }
    }
    Item {
        anchors.fill: parent
        anchors.margins: 1
        clip: true
        visible: tile.isFree
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: UI.Style.surfaceTrack
                strokeWidth: 5
                fillColor: "transparent"
                PathSvg {
                    path: {
                        let out = "";
                        for (let x = 4; x < tile.width + tile.height; x += 16) {
                            // Kept inside the rounded corners by their own ends.
                            const top = Math.max(0, x - tile.width + 3), bottom = Math.min(tile.height - 2, x - 3);
                            if (bottom > top) {
                                out += "M" + (x - top) + " " + top + "L" + (x - bottom) + " " + bottom;
                            }
                        }
                        return out;
                    }
                }
            }
        }
    }
    // How full it is, in the rounded foot of the tile.
    Item {
        visible: !tile.isFree && (tile.volume?.used ?? -1) >= 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 5
        clip: true
        Rectangle {
            width: tile.width
            height: tile.height
            y: parent.height - height
            radius: 9
            color: UI.Style.surfaceTrack
        }
        Item {
            x: LayoutMirroring.enabled ? parent.width - width : 0
            width: tile.volume ? parent.width * Math.min(1, tile.volume.used / tile.volume.size) : 0
            height: parent.height
            clip: true
            Rectangle {
                x: parent.LayoutMirroring.enabled ? parent.width - width : 0
                width: tile.width
                height: tile.height
                y: parent.height - height
                radius: 9
                color: tile.current ? UI.Style.accent : UI.Style.iconMuted
            }
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: 9
        color: "transparent"
        border.width: tile.current ? 2 : 1
        border.color: tile.current ? UI.Style.accent : UI.Style.borderSubtle
    }
    UI.FocusRing {
        visible: tile.activeFocus
        targetRadius: 9
    }

    Column {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 13
        anchors.rightMargin: 9
        anchors.topMargin: 11
        spacing: 1
        UI.Label {
            id: title
            width: parent.width
            text: tile.name
            size: 13.5
            font.weight: UI.Style.weightMedium
            elide: Text.ElideRight
            wrapMode: Text.Wrap
            maximumLineCount: tile.note.length > 0 ? 1 : 2
            horizontalAlignment: Text.AlignLeft
        }
        UI.Label {
            width: parent.width
            text: tile.volume ? Disks.size(tile.volume.size) : ""
            size: 12
            color: UI.Style.inkMuted
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignLeft
        }
        UI.Label {
            width: parent.width
            visible: text.length > 0
            text: tile.note
            size: 12
            color: UI.Style.accentText
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignLeft
        }
    }
    UI.Icon {
        visible: tile.volume?.encrypted ?? false
        x: LayoutMirroring.enabled ? parent.width - width - 13 : 13
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 15
        name: "lock"
        size: 14
        color: UI.Style.iconMuted
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: tile.clicked()
    }
    UI.Tooltip {
        visible: mouse.containsMouse && title.truncated
        text: tile.name
    }
}
