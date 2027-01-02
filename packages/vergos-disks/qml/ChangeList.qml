import QtQuick
import QtQuick.Layouts
import Vergos.Disks
import Vergos.UI as UI

// The changes in order, before they are made or with how each one went.
UI.Card {
    id: card

    property var changes: []
    // Empty until they run.
    property var steps: []
    readonly property bool ran: steps.length > 0

    contentItem: Flickable {
        implicitHeight: Math.min(column.implicitHeight, 340)
        contentHeight: column.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: column
            width: parent.width
            spacing: 0
            Repeater {
                model: card.changes.length
                Item {
                    id: line
                    required property int index
                    readonly property var change: card.changes[index]
                    readonly property var step: card.steps[index] ?? ({ state: "" })
                    readonly property bool alarming: card.ran ? step.state === "failed" || step.note === "bad" : change.erases
                    Layout.fillWidth: true
                    implicitHeight: Math.max(icon.height, words.implicitHeight) + 22
                    Accessible.role: Accessible.ListItem
                    Accessible.name: title.text + ". " + detail.text

                    Rectangle {
                        visible: line.index > 0
                        width: parent.width
                        height: 1
                        color: UI.Style.borderSubtle
                    }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 16
                        spacing: 14
                        Item {
                            id: icon
                            Layout.preferredWidth: 18
                            Layout.preferredHeight: 18
                            Layout.alignment: Qt.AlignTop
                            Layout.topMargin: 12
                            UI.Icon {
                                visible: !card.ran || line.step.state === "done" || line.step.state === "failed"
                                anchors.centerIn: parent
                                name: card.ran && line.step.state === "done" && !line.alarming ? "check" : line.alarming ? "alert" : "drive"
                                size: 17
                                color: line.alarming ? UI.Style.danger : UI.Style.iconInk
                            }
                            UI.UpdateOrbit {
                                visible: line.step.state === "start"
                                anchors.centerIn: parent
                                width: 20
                                height: 20
                                running: visible
                                color: UI.Style.accent
                            }
                        }
                        ColumnLayout {
                            id: words
                            Layout.fillWidth: true
                            spacing: 2
                            UI.Label {
                                id: title
                                Layout.fillWidth: true
                                text: Words.changeTitle(line.change)
                                size: 14
                                wrapMode: Text.Wrap
                                horizontalAlignment: Text.AlignLeft
                            }
                            UI.Label {
                                id: detail
                                Layout.fillWidth: true
                                text: card.ran ? Words.stepWord(line.step, line.change) : Words.changeDetail(line.change)
                                size: 12.5
                                color: line.alarming ? UI.Style.danger : UI.Style.inkMuted
                                wrapMode: Text.Wrap
                                horizontalAlignment: Text.AlignLeft
                            }
                        }
                    }
                }
            }
        }
    }
}
