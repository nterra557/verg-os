import QtQuick
import Vergos.UI as UI

// A row that opens a guide or an answer: the shared list row with rounded
// corners, reaching out past the words above it as the design draws it.
UI.ListRow {
    id: row

    property string name
    property string about

    // The mark makes an English guide's name line up with the others where
    // the window reads from the right.
    title: (mirrored ? "\u200f" : "") + name
    description: about.length > 0 && mirrored ? "\u200f" + about : about

    radius: UI.Style.radiusSm
    interactive: true
    wrapTitle: true
    minHeight: 50
    x: -18
    width: parent.width + 36

    UI.Icon {
        name: "chevron"
        size: 14
        strokeWidth: 2
        color: UI.Style.iconMuted
        rotation: row.mirrored ? 180 : 0
    }
}
