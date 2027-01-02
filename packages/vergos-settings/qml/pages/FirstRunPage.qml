import QtQuick
import QtQuick.Layouts
import Vergos.Settings
import Vergos.UI as UI

// Apps > First-run setup: opens the same wizard that runs at first sign-in.
PageScroll {
    id: page

    UI.Label {
        Layout.fillWidth: true
        Layout.maximumWidth: 720
        text: qsTr("The first-run wizard checks this PC's drivers and can install LibreOffice, multimedia apps, Chrome or Opera. You can run it again at any time.")
        size: 14
        lineHeightMode: Text.FixedHeight
        lineHeight: 22 * UI.Style.textScale
        color: UI.Style.inkStatus
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }

    UI.Button {
        text: qsTr("Open the first-run wizard")
        kind: "primary"
        onClicked: System.launch("vergos-welcome", ["--apps", "--windowed"])
    }
}
