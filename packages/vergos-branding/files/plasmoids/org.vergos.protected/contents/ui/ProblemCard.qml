import QtQuick
import QtQuick.Layouts
import Vergos.UI as UI

// One thing to decide about: what it is, why it matters and the buttons,
// always in a bar of their own under the words.
Rectangle {
    id: card

    property string iconName
    property string title
    property string detail
    property string error
    default property alias buttons: bar.data

    Layout.fillWidth: true
    implicitHeight: column.implicitHeight + 28
    radius: UI.Style.radiusLg
    color: UI.Style.surfaceControl

    ColumnLayout {
        id: column
        x: 14
        y: 14
        width: parent.width - 28
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 4
            Layout.rightMargin: 4
            spacing: 14

            UI.Icon {
                Layout.alignment: Qt.AlignTop
                name: card.iconName
                size: 20
                color: UI.Style.warning
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2

                UI.Label {
                    Layout.fillWidth: true
                    text: card.title
                    font.weight: UI.Style.weightSemiBold
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }

                UI.Label {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: card.detail
                    size: 12.5
                    color: UI.Style.inkStatus
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                }
            }
        }

        UI.ButtonBar {
            id: bar
            Layout.fillWidth: true
        }

        UI.Label {
            Layout.fillWidth: true
            visible: text.length > 0
            text: card.error
            color: UI.Style.warning
            size: 12
            wrapMode: Text.Wrap
            elide: Text.ElideNone
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
    }
}
