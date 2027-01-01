import QtQuick
import QtQuick.Layouts
import Vergos.Settings
import Vergos.UI as UI

// Apps > Android apps: optional Waydroid. Off until turned on. The first
// enable downloads a LineageOS vanilla image (no Google apps).
PageScroll {
    id: page

    Connections {
        target: AndroidApps
        function onFailed(message) {
            notice.show(qsTr("Android apps"), message, true);
        }
    }

    Notice {
        id: notice
    }

    UI.Label {
        Layout.fillWidth: true
        Layout.maximumWidth: 720
        text: qsTr("Android apps run in Waydroid, a separate Android system. Nothing Android runs until you turn this on. Google Play is not included.")
        size: 14
        lineHeightMode: Text.FixedHeight
        lineHeight: 22 * UI.Style.textScale
        color: UI.Style.inkStatus
        wrapMode: Text.Wrap
        elide: Text.ElideNone
    }

    UI.Card {
        Layout.fillWidth: true

        Column {
            width: parent.width

            UI.SettingRow {
                width: parent.width
                iconName: "phone"
                minHeight: 64
                title: qsTr("Android apps")
                description: AndroidApps.busy
                    ? (AndroidApps.enabled ? qsTr("Turning off…") : qsTr("Turning on. The first time, this downloads an Android system and can take several minutes."))
                    : AndroidApps.detail
                status: AndroidApps.enabled ? qsTr("On") : qsTr("Off")

                UI.Toggle {
                    anchors.verticalCenter: parent.verticalCenter
                    checked: AndroidApps.enabled
                    enabled: AndroidApps.installed && !AndroidApps.busy
                    Accessible.name: qsTr("Android apps")
                    onToggled: AndroidApps.setEnabled(checked)
                }
            }
        }
    }

    UI.Card {
        Layout.fillWidth: true
        visible: AndroidApps.nvidia

        UI.SettingRow {
            width: parent.width
            iconName: "chip"
            title: qsTr("NVIDIA graphics")
            description: qsTr("Android apps use software rendering on NVIDIA graphics, including a GeForce GT 730. Games and other 3D apps will be slow.")
        }
    }

    UI.Card {
        Layout.fillWidth: true

        Column {
            width: parent.width

            UI.SettingRow {
                width: parent.width
                title: qsTr("Installing an APK")
                description: qsTr("Double-click an .apk file. If Android apps are off, you are asked to turn them on. Installed apps appear in Start.")
            }

            UI.SettingRow {
                width: parent.width
                title: qsTr("ARM-only apps")
                description: qsTr("This PC runs the x86_64 Android image. Apps that only ship ARM code will not run. An ARM translator is not included, because the usual ones are not freely redistributable.")
            }

            UI.SettingRow {
                width: parent.width
                title: qsTr("Google Play")
                description: qsTr("Google Play is not included. You can add it yourself later; that is unsupported, and you must follow Google's terms. See the Android apps notes in /usr/share/doc/vergos-android.")
            }
        }
    }
}
