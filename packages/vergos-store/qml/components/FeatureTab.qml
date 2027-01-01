import QtQuick
import QtQuick.Templates as T
import Vergos.UI as UI

// One of the four under the VERGOS page's banner that choose what it shows.
T.AbstractButton {
    id: tab

    property bool selected: false
    property string iconSource

    implicitWidth: Math.ceil(content.implicitWidth) + 28
    implicitHeight: Math.max(44, Math.ceil(label.implicitHeight) + 16)
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    scale: pressed && !UI.Style.reducedMotion ? 0.97 : 1
    Behavior on scale {
        NumberAnimation { duration: UI.Style.motionFaster }
    }
    Accessible.role: Accessible.RadioButton
    Keys.onReturnPressed: tab.click()
    Keys.onEnterPressed: tab.click()
    Accessible.name: text
    Accessible.checkable: true
    Accessible.checked: selected

    background: Rectangle {
        radius: 10
        color: UI.Style.tone(tab.selected ? 0.12 : tab.hovered ? 0.07 : 0.04)
        Behavior on color {
            ColorAnimation { duration: UI.Style.hoverDuration }
        }

        UI.FocusRing {
            visible: tab.visualFocus
            targetRadius: 10
        }
    }

    contentItem: Item {
        Row {
            id: content
            x: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 10
            opacity: tab.selected ? 1 : 0.75

            AppIcon {
                anchors.verticalCenter: parent.verticalCenter
                size: 22
                source: tab.iconSource
            }

            UI.Label {
                id: label
                anchors.verticalCenter: parent.verticalCenter
                text: tab.text
                size: 14
                font.weight: tab.selected ? UI.Style.weightSemiBold : UI.Style.weightMedium
            }
        }
    }
}
