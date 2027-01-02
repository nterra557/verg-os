import QtQuick
import Vergos.UI as UI

// A VERGOS button on a solid plate, for words straight over a wallpaper.
UI.Button {
    id: control

    signal navigate(int dx, int dy)

    Keys.onReturnPressed: clicked()
    Keys.onEnterPressed: clicked()
    Keys.onLeftPressed: navigate(-1, 0)
    Keys.onRightPressed: navigate(1, 0)
    Keys.onUpPressed: navigate(0, -1)
    Keys.onDownPressed: navigate(0, 1)

    Rectangle {
        z: -2
        anchors.fill: parent
        radius: UI.Style.radiusSm
        color: UI.Style.contrast ? UI.Style.ground : UI.Style.dark ? Qt.tint(UI.Style.ground, UI.Style.surfaceTrack) : "#ffffff"
        border.width: 1
        border.color: UI.Style.dark ? UI.Style.borderOnWallpaperField : UI.Style.borderControl
    }
}
