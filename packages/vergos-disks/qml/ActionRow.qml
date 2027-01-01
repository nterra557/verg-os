import QtQuick

// Buttons side by side at their own widths, one line and one height. When
// they don't all fit, all of them stack, so none is left alone on a second
// row.
Item {
    id: row

    property real spacing: 8
    readonly property var shown: Array.from(children).filter(b => b.naturalWidth !== undefined && b.visible)
    readonly property real natural: shown.reduce((sum, b) => sum + Math.ceil(b.naturalWidth), 0) + spacing * Math.max(0, shown.length - 1)
    readonly property bool stacked: width > 0 && natural > width
    readonly property real tallest: shown.reduce((most, b) => Math.max(most, b.implicitHeight), 0)

    implicitWidth: natural
    implicitHeight: stacked ? shown.length * (tallest + spacing) - spacing : tallest

    function before(button) {
        return shown.slice(0, shown.indexOf(button)).reduce((sum, b) => sum + Math.ceil(b.naturalWidth) + spacing, 0);
    }
    Component.onCompleted: {
        for (const button of Array.from(children)) {
            if (button.naturalWidth === undefined) {
                continue;
            }
            button.width = Qt.binding(() => row.stacked ? row.width : Math.ceil(button.naturalWidth));
            button.height = Qt.binding(() => row.tallest);
            button.y = Qt.binding(() => row.stacked ? row.shown.indexOf(button) * (row.tallest + row.spacing) : 0);
            button.x = Qt.binding(() => row.stacked ? 0 : row.LayoutMirroring.enabled ? row.width - row.before(button) - button.width : row.before(button));
        }
    }
}
