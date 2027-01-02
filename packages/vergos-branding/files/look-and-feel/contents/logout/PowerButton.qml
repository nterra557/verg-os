import QtQuick
import QtQuick.Templates as T
import Vergos.UI as UI

import "timer.js" as AutoTriggerTimer

// A large choice on the power screen: line icon over a label. It is
// solid, not glass, so it stands out from any wallpaper (#824). ChoiceBox.qml
// in vergos-system-dialogs draws the same box for Ctrl+Alt+Del.
// The action the screen was opened for is the primary one and carries the
// accent, the way a chosen card does everywhere else in VERGOS.
T.AbstractButton {
    id: control

    property string iconName
    property bool primary: false
    // Less room around the words, for a screen the full row does not fit on.
    property bool compact: false
    readonly property real fullWidth: Math.max(120, Math.ceil(metrics.advanceWidth(text)) + 32)
    readonly property real compactWidth: {
        let longest = 0;
        for (const word of text.split(/\s+/)) {
            longest = Math.max(longest, metrics.advanceWidth(word));
        }
        return Math.max(88, Math.ceil(longest) + 20);
    }

    // Asks the row to move focus to the previous (-1) or next (1) choice.
    signal navigate(int step)

    implicitWidth: compact ? compactWidth : fullWidth
    implicitHeight: Math.max(120, label.y + label.implicitHeight + 24)
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus

    Accessible.role: Accessible.Button
    Accessible.name: text

    Keys.onPressed: event => {
        AutoTriggerTimer.cancelAutoTrigger();
        if (event.key === Qt.Key_Left || event.key === Qt.Key_Backtab) {
            control.navigate(-1);
            event.accepted = true;
        } else if (event.key === Qt.Key_Right || event.key === Qt.Key_Tab) {
            control.navigate(1);
            event.accepted = true;
        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            control.clicked();
            event.accepted = true;
        }
    }

    FontMetrics {
        id: metrics
        font: label.font
    }

    background: Item {
        Rectangle {
            id: plate
            anchors.fill: parent
            radius: UI.Style.radiusXl
            color: UI.Style.contrast ? UI.Style.ground : UI.Style.dark ? Qt.tint(UI.Style.ground, UI.Style.surfaceTrack) : "#ffffff"
            border.width: 1
            border.color: control.primary ? UI.Style.accent : UI.Style.dark ? UI.Style.borderOnWallpaperField : UI.Style.borderControl
        }

        // Hover, press and the accent of the primary choice lie over the
        // plate rather than replacing it, so the card never turns see-through.
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: plate.radius - 1
            color: control.down ? (control.primary ? UI.Style.accentChip : UI.Style.surfacePressed)
                 : control.primary && control.hovered ? UI.Style.accentBorder
                 : control.primary ? UI.Style.accentSelected
                 : control.hovered ? UI.Style.surfaceSubtleHover
                 : UI.Style.surfaceSubtleHoverClear

            Behavior on color {
                ColorAnimation { duration: UI.Style.hoverDuration }
            }
        }

        UI.FocusRing {
            visible: control.visualFocus
            targetRadius: UI.Style.radiusXl
        }
    }

    contentItem: Item {
        UI.Icon {
            id: icon
            anchors.horizontalCenter: parent.horizontalCenter
            y: 30
            name: control.iconName
            size: 30
            strokeWidth: 1.8
            color: UI.Style.iconInk
        }

        UI.Label {
            id: label
            anchors.horizontalCenter: parent.horizontalCenter
            y: icon.y + icon.height + 14
            width: control.width - (control.compact ? 12 : 16)
            text: control.text
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignTop
            wrapMode: Text.WordWrap
            font.weight: UI.Style.weightMedium
        }
    }
}
