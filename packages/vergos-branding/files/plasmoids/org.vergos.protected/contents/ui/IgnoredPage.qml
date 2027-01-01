import QtQuick
import QtQuick.Layouts
import Vergos.UI as UI

// A warning the person chose to ignore: what it was, the way to have it
// shown again and the help for putting it right.
ColumnLayout {
    id: page

    // The area (see main.qml), or null when no page is open.
    required property var area

    signal back()
    signal opened(string what)

    function focusFirst(): void {
        heading.focusFirst();
    }

    spacing: Metrics.sectionGap

    PageHeading {
        id: heading
        Layout.fillWidth: true
        title: page.area ? page.area.title : ""
        detail: qsTr("You ignored this. It no longer counts as something to do.")
        onBack: page.back()
    }

    ProblemCard {
        iconName: page.area ? page.area.icon : ""
        title: page.area ? page.area.status : ""
        detail: page.area ? page.area.why : ""

        UI.Button {
            text: qsTr("Show again")
            onClicked: {
                page.opened("unignore:" + page.area.id);
                page.back();
            }
        }

        UI.Button {
            text: page.area ? page.area.action : ""
            kind: "primary"
            onClicked: page.opened(page.area.run)
        }
    }
}
