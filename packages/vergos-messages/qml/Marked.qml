import QtQuick
import Vergos.UI as UI

// A line of text with the words a search looked for picked out. Where they
// are far in, the line starts just before them.
Item {
    id: marked

    property string text
    property string words
    property alias label: label
    readonly property int hit: words.length > 0 ? text.toLowerCase().indexOf(words.toLowerCase()) : -1
    readonly property int from: hit > 24 ? hit - 16 : 0
    readonly property int at: hit < 0 ? -1 : hit - from + (from > 0 ? 1 : 0)

    implicitHeight: label.implicitHeight

    TextMetrics {
        id: before
        font: label.font
        text: marked.at > 0 ? label.text.slice(0, marked.at) : ""
    }
    TextMetrics {
        id: found
        font: label.font
        text: marked.at < 0 ? "" : label.text.substr(marked.at, marked.words.length)
    }
    Rectangle {
        visible: marked.at >= 0 && width > 0
        x: before.advanceWidth - 1
        width: Math.min(found.advanceWidth + 2, marked.width - x)
        height: parent.height
        radius: 3
        color: Look.found
    }
    UI.Label {
        id: label
        width: parent.width
        text: (marked.from > 0 ? "…" : "") + marked.text.slice(marked.from).replace(/\n/g, " ")
        textFormat: Text.PlainText
        tipWhenTruncated: marked.words.length === 0
    }
}
