pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Vergos.UI as UI

// The blocked USB devices when there are several, each a card of its own.
// One by itself is on the summary.
ColumnLayout {
    id: page

    required property var security

    signal back()

    function focusFirst(): void {
        heading.focusFirst();
    }

    spacing: Metrics.sectionGap

    PageHeading {
        id: heading
        Layout.fillWidth: true
        title: qsTr("Blocked USB devices")
        detail: qsTr("VERGOS holds back new USB devices until you say they're OK. Only allow devices you recognise.")
        onBack: page.back()
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 8

        Repeater {
            model: page.security.pendingDevices

            DeviceCard {
                required property var modelData
                security: page.security
                device: modelData
            }
        }
    }
}
