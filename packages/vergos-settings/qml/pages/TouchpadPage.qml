import QtQuick
import QtQuick.Layouts
import Vergos.Settings
import Vergos.UI as UI

// Touchpad, after Windows 11: on or off, speed, taps, scrolling and a
// link to gestures. KWin applies each change straight away and keeps it
// for the touchpad.
PageScroll {
    id: page

    readonly property var pad: InputDevices.touchpads.length > 0 ? InputDevices.touchpads[0] : null

    function has(key) {
        return pad !== null && pad[key] === true;
    }

    StatusCard {
        visible: page.pad === null
        iconName: "touchpad"
        warning: true
        title: qsTr("No touchpad found")
        description: qsTr("This computer has no touchpad, or it is switched off in the computer's own settings.")
    }

    UI.Card {
        Layout.fillWidth: true
        visible: page.pad !== null

        Column {
            width: parent.width

            UI.SettingRow {
                visible: page.has("supportsDisableEvents")
                iconName: "touchpad"
                title: qsTr("Touchpad")
                status: (page.pad !== null && page.pad.enabled !== false) ? qsTr("On") : qsTr("Off")

                UI.Toggle {
                    anchors.verticalCenter: parent.verticalCenter
                    checked: page.pad !== null && page.pad.enabled !== false
                    Accessible.name: qsTr("Touchpad")
                    onToggled: InputDevices.set("touchpad", "enabled", checked)
                }
            }

            UI.SettingRow {
                visible: page.has("supportsDisableEventsOnExternalMouse")
                title: qsTr("Leave touchpad on when a mouse is connected")
                status: (page.pad !== null && page.pad.disableEventsOnExternalMouse !== true) ? qsTr("On") : qsTr("Off")

                UI.Toggle {
                    anchors.verticalCenter: parent.verticalCenter
                    checked: page.pad !== null && page.pad.disableEventsOnExternalMouse !== true
                    Accessible.name: qsTr("Leave touchpad on when a mouse is connected")
                    onToggled: InputDevices.set("touchpad", "disableEventsOnExternalMouse", !checked)
                }
            }

            UI.SettingRow {
                id: speedRow
                visible: page.has("supportsPointerAcceleration")
                title: qsTr("Cursor speed")
                readonly property real acceleration: page.pad ? (page.pad.pointerAcceleration || 0) : 0

                UI.Slider {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 240
                    accessibleName: qsTr("Cursor speed")
                    from: -1
                    to: 1
                    stepSize: 0.1
                    value: speedRow.acceleration
                    onMoved: InputDevices.set("touchpad", "pointerAcceleration", Math.round(value * 10) / 10)
                }
            }
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: page.pad !== null
        spacing: 10

        SectionTitle {
            text: qsTr("Taps and scrolling")
        }

        UI.Card {
            Layout.fillWidth: true

            Column {
                width: parent.width

                UI.SettingRow {
                    visible: page.pad !== null && page.pad.tapFingerCount > 0
                    title: qsTr("Tap with a single finger to single-click")
                    status: (page.pad !== null && page.pad.tapToClick === true) ? qsTr("On") : qsTr("Off")

                    UI.Toggle {
                        anchors.verticalCenter: parent.verticalCenter
                        checked: page.pad !== null && page.pad.tapToClick === true
                        Accessible.name: qsTr("Tap with a single finger to single-click")
                        onToggled: InputDevices.set("touchpad", "tapToClick", checked)
                    }
                }

                // libinput's click methods: a corner that is the right button
                // ("areas"), or the number of fingers on the pad while it is
                // pressed ("clickfinger"). A tap with two fingers is separate
                // and right-clicks either way.
                UI.SettingRow {
                    id: rightClickRow
                    visible: page.has("supportsClickMethodAreas") && page.has("supportsClickMethodClickfinger")
                    title: qsTr("Press to right-click")
                    readonly property bool fingers: page.has("clickMethodClickfinger")
                    description: page.has("tapToClick") ? qsTr("Tapping with two fingers right-clicks with either choice") : ""

                    UI.ComboBox {
                        anchors.verticalCenter: parent.verticalCenter
                        Accessible.name: qsTr("Press to right-click")
                        model: [
                            { value: "clickMethodAreas", text: qsTr("Bottom right corner") },
                            { value: "clickMethodClickfinger", text: qsTr("Anywhere with two fingers") }
                        ]
                        currentIndex: rightClickRow.fingers ? 1 : 0
                        onActivated: index => InputDevices.set("touchpad", model[index].value, true)
                    }
                }

                UI.SettingRow {
                    visible: page.has("supportsDisableWhileTyping")
                    title: qsTr("Ignore the touchpad while typing")
                    status: (page.pad !== null && page.pad.disableWhileTyping === true) ? qsTr("On") : qsTr("Off")

                    UI.Toggle {
                        anchors.verticalCenter: parent.verticalCenter
                        checked: page.pad !== null && page.pad.disableWhileTyping === true
                        Accessible.name: qsTr("Ignore the touchpad while typing")
                        onToggled: InputDevices.set("touchpad", "disableWhileTyping", checked)
                    }
                }

                // KWin multiplies each two-finger scroll by this; 1 is
                // libinput's own speed, which many touchpads find too fast.
                UI.SettingRow {
                    id: scrollSpeedRow
                    title: qsTr("Scrolling speed")
                    readonly property real factor: page.pad ? (page.pad.scrollFactor || 1) : 1

                    UI.Slider {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 240
                        accessibleName: qsTr("Scrolling speed")
                        from: 1
                        to: 20
                        stepSize: 1
                        value: Math.round(scrollSpeedRow.factor * 10)
                        onMoved: InputDevices.set("touchpad", "scrollFactor", value / 10)
                    }
                }

                // Apps turn the same movement of the fingers into very
                // different distances. vergos-shell's scrollmatch evens them out.
                UI.SettingRow {
                    id: matchRow
                    title: qsTr("Same scrolling speed in every app")
                    property bool on: String(System.config("kwinrc", "Vergos-ScrollMatch", "Enabled", true)) !== "false"
                    status: on ? qsTr("On") : qsTr("Off")

                    UI.Toggle {
                        anchors.verticalCenter: parent.verticalCenter
                        checked: matchRow.on
                        Accessible.name: qsTr("Same scrolling speed in every app")
                        onToggled: {
                            matchRow.on = checked;
                            System.setConfig("kwinrc", "Vergos-ScrollMatch", "Enabled", checked);
                        }
                    }
                }

                UI.SettingRow {
                    visible: page.has("supportsNaturalScroll")
                    title: qsTr("Reverse scrolling direction")
                    description: qsTr("Drag two fingers up to scroll down, as on a phone")
                    status: (page.pad !== null && page.pad.naturalScroll === true) ? qsTr("On") : qsTr("Off")

                    UI.Toggle {
                        anchors.verticalCenter: parent.verticalCenter
                        checked: page.pad !== null && page.pad.naturalScroll === true
                        Accessible.name: qsTr("Reverse scrolling direction")
                        onToggled: InputDevices.set("touchpad", "naturalScroll", checked)
                    }
                }
            }
        }
    }

    UI.Card {
        Layout.fillWidth: true
        visible: page.pad !== null

        Column {
            width: parent.width

            UI.SettingRow {
                iconName: "touchpad"
                title: qsTr("Gestures")
                description: qsTr("Swipes with two, three or four fingers")
                chevron: true
                onClicked: Navigator.open("touchpadgestures")
            }
        }
    }
}
