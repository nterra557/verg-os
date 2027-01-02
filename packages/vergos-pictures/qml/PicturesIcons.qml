pragma Singleton

import QtQuick

// The line icons the board gives Pictures that Vergos.UI does not have, on
// the same 24px grid.
QtObject {
    readonly property string heart: "M20.8 4.6a5.5 5.5 0 0 0 -7.8 0L12 5.7l-1 -1.1a5.5 5.5 0 0 0 -7.8 7.8l1 1L12 21l7.8 -7.6l1 -1a5.5 5.5 0 0 0 0 -7.8z"
    readonly property string turn: "M21 12a9 9 0 1 1 -2.6 -6.4L21 8M21 3v5h-5"
    readonly property string flip: "M12 3v18M9 7L3 17h6zM15 7l6 10h-6z"
    readonly property string camera: "M14.5 4h-5L7 7H4a2 2 0 0 0 -2 2v9a2 2 0 0 0 2 2h16a2 2 0 0 0 2 -2V9a2 2 0 0 0 -2 -2h-3zM15.5 13a3.5 3.5 0 1 1 -7 0a3.5 3.5 0 0 1 7 0z"
    readonly property string play: "M8 5.5v13l10.5 -6.5z"
    readonly property string pause: "M8 5v14M16 5v14"
    readonly property string square: "M5 5h14v14H5z"
    readonly property string text: "M4 7V4h16v3M9 20h6M12 4v16"
    readonly property string arrow: "M5 12h14M13 6l6 6l-6 6"
}
