import QtQuick
import QtQuick.Templates as T

// A hairline between groups of menu rows, 8px in from each side with 4px
// above and below (MenusShell.dc).
T.MenuSeparator {
    id: control

    implicitWidth: 40
    // Whole pixels of the screen, so the rows below stay on them too.
    implicitHeight: Math.round(9 * pixels.ratio) / pixels.ratio
    padding: 0

    contentItem: Item {
        DeviceScale { id: pixels }

        Rectangle {
            x: 8
            width: parent.width - 16
            height: Math.floor(pixels.ratio) / pixels.ratio
            y: Math.round((control.height - height) / 2 * pixels.ratio) / pixels.ratio
            color: Style.tone(0.10)
        }
    }
}
