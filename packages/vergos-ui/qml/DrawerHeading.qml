import QtQuick
import QtQuick.Layouts

// The top of a taskbar drawer: an icon straight on the glass, the answer as
// a title and one line under it. The icon is whatever is put inside, drawn
// 34 by 34.
//
//     UI.DrawerHeading {
//         title: qsTr("You're up to date")
//         detail: qsTr("Last checked 12 minutes ago.")
//         UI.UpdateOrbit { anchors.fill: parent }
//     }
RowLayout {
    id: heading

    property string title
    property string detail
    property int iconWidth: 34
    default property alias icon: iconBox.data

    spacing: 16

    Item {
        id: iconBox
        Layout.alignment: Qt.AlignTop
        Layout.leftMargin: 2
        Layout.topMargin: 1
        Layout.preferredWidth: heading.iconWidth
        Layout.preferredHeight: heading.iconWidth
    }

    ColumnLayout {
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignTop
        Layout.rightMargin: 2
        spacing: 4

        Label {
            Layout.fillWidth: true
            text: heading.title
            size: 19
            font.weight: Style.weightSemiBold
            wrapMode: Text.Wrap
            elide: Text.ElideNone
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }

        Label {
            Layout.fillWidth: true
            visible: text.length > 0
            text: heading.detail
            size: 13
            color: Style.inkStatus
            lineHeight: 1.2
            wrapMode: Text.Wrap
            elide: Text.ElideNone
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
    }
}
