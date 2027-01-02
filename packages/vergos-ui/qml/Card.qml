import QtQuick
import QtQuick.Templates as T

// A raised group inside a window: radius 12, surface-raised 0.05 with a
// 0.07 edge (Settings.dc, Store.dc tiles, WinApp status). From
// vergos-settings Card and RowGroup. Rows inside are masked to the rounded
// shape, so the first and last row's hover no longer paints square corners
// over the edge (RowGroup clipped to a rectangle). `padding` defaults to 0
// for lists of rows; use 16 or 18 for content. `tinted` is the accent
// banner (protected, status cards). The rows in it move their controls under
// their words together (see ListRow).
T.Pane {
    id: control

    property real radius: Style.radiusMd
    property bool tinted: false
    property bool clipContent: true
    property bool rowGroup: true
    property int tightRows: 0

    padding: 0
    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: implicitContentHeight + topPadding + bottomPadding

    background: Rectangle {
        radius: control.radius
        color: control.tinted ? Style.accentSoft : Style.surfaceRaised
        border.width: 1
        border.color: control.tinted ? Style.accentBorder : Style.borderSubtle

        // The card's picture is a whole number of the screen's pixels, so
        // the words in it stay as sharp as those outside at any scale.
        DeviceScale {
            id: pixels
            readonly property real wide: Math.ceil(control.width * ratio - 0.01) / ratio
            readonly property real high: Math.ceil(control.height * ratio - 0.01) / ratio
        }
    }

    layer.enabled: clipContent && width > 0 && height > 0
    layer.sourceRect: Qt.rect(0, 0, pixels.wide, pixels.high)
    layer.textureSize: Qt.size(Math.round(pixels.wide * pixels.ratio), Math.round(pixels.high * pixels.ratio))
    // Only felt while a dialog grows or shrinks with a card in it.
    layer.smooth: true
    layer.effect: ShaderEffect {
        readonly property real ratio: pixels.ratio
        readonly property real radius: Math.min(control.radius, control.width / 2, control.height / 2)
        readonly property size itemSize: Qt.size(width, height)
        readonly property size pictureSize: Qt.size(pixels.wide, pixels.high)
        readonly property size windowSize: Window.window ? Qt.size(Window.width, Window.height) : Qt.size(1, 1)

        vertexShader: "shaders/roundclip.vert.qsb"
        fragmentShader: "shaders/roundclip.frag.qsb"
    }
}
