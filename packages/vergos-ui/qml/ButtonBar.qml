import QtQuick

// The buttons of a card or a drawer: a bar as wide as what holds it, each
// button the same width and height. When a label doesn't fit its column on
// one line, in a longer language or larger text, the whole bar becomes a
// stack with the main button on top, so no button is ever left alone on a
// lower row.
//
//     UI.ButtonBar {
//         UI.Button { text: qsTr("Ignore") }
//         UI.Button { text: qsTr("Turn on"); kind: "primary" }
//     }
//
// The choice comes from the labels' natural widths, which the buttons' own
// sizes don't change.
Item {
    id: bar

    property real spacing: 8
    readonly property var buttons: Array.from(children).filter(b => b.naturalWidth !== undefined && b.visible)
    readonly property real columnWidth: buttons.length > 0 ? (width - spacing * (buttons.length - 1)) / buttons.length : width
    readonly property bool stacked: buttons.length > 1 && width > 0 && buttons.some(b => Math.ceil(b.naturalWidth) > columnWidth)
    readonly property real buttonHeight: buttons.reduce((most, b) => Math.max(most, b.implicitHeight), 0)
    // As they stand: along the bar in the order written, and in a stack the
    // main ones first.
    readonly property var order: stacked ? buttons.filter(b => b.primary).concat(buttons.filter(b => !b.primary)) : buttons

    implicitWidth: buttons.reduce((most, b) => Math.max(most, Math.ceil(b.naturalWidth)), 0) * buttons.length
        + spacing * Math.max(0, buttons.length - 1)
    implicitHeight: stacked ? buttons.length * (buttonHeight + spacing) - spacing : buttonHeight

    function place(button: Item): void {
        button.wrapLabel = true;
        button.width = Qt.binding(() => bar.stacked ? bar.width : bar.columnWidth);
        button.height = Qt.binding(() => bar.buttonHeight);
        button.y = Qt.binding(() => bar.stacked ? bar.order.indexOf(button) * (bar.buttonHeight + bar.spacing) : 0);
        button.x = Qt.binding(() => {
            if (bar.stacked) {
                return 0;
            }
            const at = bar.order.indexOf(button);
            return (bar.LayoutMirroring.enabled ? bar.buttons.length - 1 - at : at) * (bar.columnWidth + bar.spacing);
        });
    }

    Component.onCompleted: {
        for (const button of Array.from(children)) {
            if (button.naturalWidth !== undefined) {
                place(button);
            }
        }
    }
}
