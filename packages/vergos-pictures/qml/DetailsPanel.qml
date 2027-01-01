import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Vergos.Pictures
import Vergos.UI as UI

// What the file says about the picture.
Flickable {
    id: panel

    property string path
    property var details: null

    contentHeight: column.implicitHeight + 32
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    T.ScrollBar.vertical: UI.ScrollBar {}

    component Fact: ColumnLayout {
        id: fact
        property string iconName
        property string glyph
        property string text
        property string note
        property string link
        property bool first: false
        signal linkClicked()

        Layout.fillWidth: true
        spacing: 0

        Rectangle {
            visible: !fact.first
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: UI.Style.divider
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 10
            Layout.bottomMargin: 10
            spacing: 13

            Item {
                Layout.alignment: Qt.AlignTop
                Layout.topMargin: 1
                Layout.preferredWidth: 18
                Layout.preferredHeight: 18

                UI.Icon {
                    visible: fact.glyph.length === 0
                    name: fact.iconName
                    size: 18
                    color: UI.Style.iconMuted
                }
                UI.Glyph {
                    visible: fact.glyph.length > 0
                    width: 18
                    height: 18
                    path: fact.glyph
                    strokeWidth: 1.8
                    color: UI.Style.iconMuted
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 1

                UI.Label {
                    Layout.fillWidth: true
                    text: fact.text
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignLeft
                }
                UI.Label {
                    visible: fact.note.length > 0
                    Layout.fillWidth: true
                    text: fact.note
                    size: 12.5
                    wrapMode: Text.Wrap
                    horizontalAlignment: Text.AlignLeft
                    color: UI.Style.inkSubtle
                }
                UI.LinkButton {
                    visible: fact.link.length > 0
                    Layout.leftMargin: -4
                    text: fact.link
                    onClicked: fact.linkClicked()
                }
            }
        }
    }

    ColumnLayout {
        id: column
        x: 18
        y: 16
        width: panel.width - 36
        spacing: 0

        UI.Label {
            Layout.fillWidth: true
            Layout.bottomMargin: 6
            text: qsTr("Details")
            size: 15
            font.weight: UI.Style.weightMedium
            horizontalAlignment: Text.AlignLeft
            Accessible.role: Accessible.Heading
        }
        Fact {
            first: true
            iconName: "calendar"
            text: panel.details?.when ?? ""
            note: panel.details && !panel.details.taken ? qsTr("When the file was last changed") : ""
        }
        Fact {
            iconName: "pictures"
            text: panel.details?.size ?? panel.details?.facts ?? ""
            note: panel.details?.size ? panel.details.facts : ""
        }
        Fact {
            visible: (panel.details?.shot ?? "").length > 0 || (panel.details?.camera ?? "").length > 0
            glyph: PicturesIcons.camera
            text: panel.details?.shot.length > 0 ? panel.details.shot : panel.details?.camera ?? ""
            note: panel.details?.shot.length > 0 ? panel.details.camera : ""
        }
        Fact {
            iconName: "folder"
            text: panel.details?.folder ?? ""
            link: qsTr("Show in Files")
            onLinkClicked: PicturesApp.showInFiles(panel.path)
        }
        Fact {
            readonly property bool says: panel.details?.location === true
            visible: panel.details !== null
            iconName: "location"
            text: says ? qsTr("This picture says where it was taken") : qsTr("No location in this picture")
            note: says ? qsTr("Anyone you send it to can read that.") : ""
            link: says ? qsTr("Remove the location") : ""
            onLinkClicked: PicturesApp.removeLocation(panel.path)
        }
    }
}
