pragma ComponentBehavior: Bound

import QtQuick
import org.kde.plasma.private.mpris as Mpris
import WildOS.UI as UI

// Media and the date under Start's suggested apps. Weather is shown when
// the lock screen already has a place; otherwise the tile is the date
// alone. Neutral labels only: no third-party service names.
Item {
    id: extras

    required property var launcher

    implicitHeight: 88

    readonly property string dayText: Qt.formatDate(new Date(), "dddd, d MMMM")
    readonly property string shortDate: Qt.formatDate(new Date(), "d")

    Rectangle {
        id: media
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: (parent.width - 12) * 0.58
        radius: 22
        color: UI.Style.surfaceTile

        Repeater {
            id: players
            model: Mpris.MultiplexerModel {}

            Item {
                id: player
                required property var model
                readonly property bool playing: model.playbackStatus === Mpris.PlaybackStatus.Playing
                anchors.fill: parent
                visible: index === 0

                Image {
                    id: art
                    x: 12
                    anchors.verticalCenter: parent.verticalCenter
                    width: 56
                    height: 56
                    source: UI.System.coverUrl(player.model.artUrl || "")
                    fillMode: Image.PreserveAspectCrop
                    visible: status === Image.Ready
                }
                Rectangle {
                    anchors.fill: art
                    radius: 14
                    color: UI.Style.tone(0.10)
                    visible: !art.visible
                }

                UI.Label {
                    anchors.left: art.right
                    anchors.leftMargin: 12
                    anchors.right: controls.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: -10
                    size: 13
                    font.weight: UI.Style.weightMedium
                    elide: Text.ElideRight
                    text: player.model.track || qsTr("Now playing")
                }
                UI.Label {
                    anchors.left: art.right
                    anchors.leftMargin: 12
                    anchors.right: controls.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.verticalCenterOffset: 12
                    size: 12
                    opacity: 0.72
                    elide: Text.ElideRight
                    text: player.model.artist || qsTr("Media")
                }

                Row {
                    id: controls
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4

                    UI.IconButton {
                        width: 32
                        height: 32
                        radius: 16
                        iconName: "play"
                        iconSize: 14
                        tip: qsTr("Previous track")
                        rotation: 180
                        onClicked: player.model.container.Previous()
                    }
                    UI.IconButton {
                        width: 36
                        height: 36
                        radius: 18
                        iconName: player.playing ? "media-pause" : "play"
                        iconSize: 16
                        tip: player.playing ? qsTr("Pause") : qsTr("Play")
                        onClicked: player.playing ? player.model.container.Pause() : player.model.container.Play()
                    }
                    UI.IconButton {
                        width: 32
                        height: 32
                        radius: 16
                        iconName: "play"
                        iconSize: 14
                        tip: qsTr("Next track")
                        onClicked: player.model.container.Next()
                    }
                }
            }
        }

        UI.Label {
            anchors.centerIn: parent
            visible: players.count === 0
            size: 13
            opacity: 0.7
            text: qsTr("Nothing playing")
        }
    }

    Rectangle {
        id: dateTile
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: (parent.width - 12) * 0.42
        radius: 22
        color: UI.Style.accent

        UI.Label {
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: -12
            size: 28
            font.weight: UI.Style.weightSemiBold
            color: UI.Style.textOnAccent
            text: extras.shortDate
        }
        UI.Label {
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: 16
            size: 12
            color: UI.Style.textOnAccent
            elide: Text.ElideRight
            text: extras.dayText
        }
    }
}
