import QtQuick
import QtQuick.Templates as T
import Vergos.UI as UI

// One choice on the Ctrl+Alt+Del screen: a line icon over its name, the same
// box as on the power screen (PowerButton.qml in vergos-branding). It is
// solid, never glass, so no wallpaper can show through and hide it (#824).
T.AbstractButton {
    id: control

    property string iconName
    // False for a choice this PC cannot offer, which is then not there.
    property bool offered: true
    // Less room around the words, for a screen the full row does not fit on.
    property bool compact: false
    property bool previewHover: false
    // Whether the pointer has moved since the screen opened. One that merely
    // happens to rest where a box appears must not pick it: Enter would then
    // shut the PC down.
    property bool pointerInUse: true

    readonly property bool lit: activeFocus || previewHover
    readonly property real fullWidth: Math.max(120, Math.ceil(metrics.advanceWidth(text)) + 32)
    readonly property real compactWidth: {
        let longest = 0;
        for (const word of text.split(/\s+/)) {
            longest = Math.max(longest, metrics.advanceWidth(word));
        }
        return Math.max(88, Math.ceil(longest) + 20);
    }

    signal navigate(int dx, int dy)

    implicitWidth: compact ? compactWidth : fullWidth
    implicitHeight: Math.max(compact ? 108 : 120, label.y + label.implicitHeight + (compact ? 16 : 24))
    visible: offered
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.role: Accessible.Button
    Accessible.name: text

    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    Keys.onLeftPressed: navigate(-1, 0)
    Keys.onRightPressed: navigate(1, 0)
    Keys.onUpPressed: navigate(0, -1)
    Keys.onDownPressed: navigate(0, 1)

    // The pointer takes the keyboard's place, so only one box is ever lit
    // and Enter picks the one that looks picked.
    readonly property bool pointed: hovered && pointerInUse
    onPointedChanged: if (pointed) forceActiveFocus(Qt.MouseFocusReason)

    FontMetrics {
        id: metrics
        font: label.font
    }

    background: Rectangle {
        radius: UI.Style.radiusXl
        color: UI.Style.contrast ? UI.Style.ground : UI.Style.dark ? Qt.tint(UI.Style.ground, UI.Style.surfaceTrack) : "#ffffff"
        border.width: 1
        border.color: control.lit ? UI.Style.accent : UI.Style.dark ? UI.Style.borderOnWallpaperField : UI.Style.borderControl

        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            radius: parent.radius - 1
            color: control.down ? UI.Style.accentBorder : control.lit ? UI.Style.accentSelected : Qt.alpha(UI.Style.accentSelected, 0)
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
            y: control.compact ? 22 : 30
            name: control.iconName
            size: 30
            strokeWidth: 1.8
            color: UI.Style.iconInk
        }

        UI.Label {
            id: label
            anchors.horizontalCenter: parent.horizontalCenter
            y: icon.y + icon.height + (control.compact ? 10 : 14)
            width: control.width - (control.compact ? 12 : 16)
            text: control.text
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignTop
            wrapMode: Text.WordWrap
            font.weight: UI.Style.weightMedium
        }
    }
}
