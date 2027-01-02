import QtQuick
import Vergos.UI as UI

// The main button of something that can't be taken back.
UI.Button {
    id: control

    kind: "primary"
    textColor: Look.overDanger
    opacity: enabled ? 1 : 0.45

    background: Rectangle {
        radius: UI.Style.radiusSm
        color: control.down ? Qt.darker(UI.Style.danger, 1.12) : control.lit ? Qt.lighter(UI.Style.danger, 1.08) : UI.Style.danger
        Behavior on color {
            ColorAnimation { duration: UI.Style.hoverDuration }
        }
        UI.FocusRing {
            visible: control.visualFocus
            targetRadius: parent.radius
        }
    }
}
