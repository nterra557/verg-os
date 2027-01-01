pragma ComponentBehavior: Bound

import QtQuick

// Numbers that change while they are looked at, such as a clock's: every
// digit gets the same width, so nothing beside them moves when a 1 follows
// a 0. The usual way, `font.features: { "tnum": 1 }`, asks the font for
// digits of one width, and Albert Sans has none, so it changes nothing.
Row {
    id: digits

    property string text
    property real size: 14
    property int weight: Style.weightRegular
    property color color: Style.ink

    // Each digit apart and everything between them whole. Right-to-left
    // letters stay in one piece with their digits: cut up, they would come
    // out in the wrong order.
    readonly property list<string> parts: /[\u0590-\u08ff]/.test(text) ? [text] : (text.match(/[0-9]|[^0-9]+/g) ?? [])
    readonly property int cell: {
        // A binding does not follow what a method call depends on, so the
        // font's size is used here for the width to be worked out again when
        // the font changes. Only reading it is not enough: compiled QML
        // leaves a line without effect out.
        if (metrics.font.pixelSize <= 0) {
            return 0;
        }
        let widest = 0;
        for (let i = 0; i < 10; i++) {
            widest = Math.max(widest, metrics.advanceWidth(String(i)));
        }
        return Math.round(widest);
    }

    // Only for its font and its baseline, so it is never on the screen.
    readonly property Label probe: Label {
        text: "0"
        size: digits.size
        font.weight: digits.weight
        tipWhenTruncated: false
    }

    LayoutMirroring.enabled: false
    LayoutMirroring.childrenInherit: true
    baselineOffset: probe.baselineOffset
    Accessible.role: Accessible.StaticText
    Accessible.name: text

    FontMetrics {
        id: metrics
        font: probe.font
    }

    Repeater {
        model: digits.parts.length

        Item {
            id: part
            required property int index
            readonly property string text: digits.parts[index] ?? ""
            readonly property bool digit: text.length === 1 && text >= "0" && text <= "9"

            width: digit ? digits.cell : Math.ceil(label.implicitWidth)
            height: label.implicitHeight

            Label {
                id: label
                x: part.digit ? Math.round((part.width - implicitWidth) / 2) : 0
                text: part.text
                size: digits.size
                font.weight: digits.weight
                color: digits.color
                tipWhenTruncated: false
                Accessible.ignored: true
            }
        }
    }
}
