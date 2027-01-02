pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Templates as T
import Vergos.Pictures
import Vergos.UI as UI

// Pictures in rows that fill the width, under whatever is put on top. The
// page is its full length from the start, and a fixed set of tiles moves
// along with what is on screen, so 20,000 pictures scroll as twenty do.
FocusScope {
    id: page

    property PhotoSource source
    property alias rowHeight: grid.rowHeight
    property alias maxHeight: grid.maxHeight
    property alias months: grid.months
    // Every tile shows its box, and a click ticks it.
    property bool choosing: false
    property bool showHearts: true
    property int current: -1
    property real sides: 28
    property real below: 32
    // Under the page's heading; a month's heading brings its own room.
    readonly property real gap: grid.months ? 16 : 26
    default property alias headerItems: header.data

    signal opened(int index)
    signal menuRequested(int index, Item item, real x, real y)
    signal binRequested()

    function reveal(index) {
        const box = grid.tile(index);
        const y = box.y + header.height + gap;
        if (y < flick.contentY + 8) {
            flick.contentY = Math.max(0, y - 40);
        } else if (y + box.height > flick.contentY + flick.height - 8) {
            flick.contentY = Math.min(Math.max(0, flick.contentHeight - flick.height), y + box.height - flick.height + 24);
        }
    }
    function goTo(index) {
        if (index >= 0 && index < source.count) {
            current = index;
            reveal(index);
        }
    }
    function toTop() {
        flick.contentY = 0;
    }

    Keys.onPressed: event => {
        const ahead = page.LayoutMirroring.enabled ? -1 : 1;
        const from = Math.max(0, current);
        event.accepted = true;
        if (event.key === Qt.Key_Right) {
            goTo(current < 0 ? 0 : current + ahead);
        } else if (event.key === Qt.Key_Left) {
            goTo(current < 0 ? 0 : current - ahead);
        } else if (event.key === Qt.Key_Down) {
            goTo(current < 0 ? 0 : grid.beside(from, 1));
        } else if (event.key === Qt.Key_Up) {
            goTo(current < 0 ? 0 : grid.beside(from, -1));
        } else if (event.key === Qt.Key_PageDown) {
            goTo(grid.beside(from, Math.max(1, Math.floor(flick.height / grid.rowHeight))));
        } else if (event.key === Qt.Key_PageUp) {
            goTo(grid.beside(from, -Math.max(1, Math.floor(flick.height / grid.rowHeight))));
        } else if (event.key === Qt.Key_Home) {
            goTo(0);
            toTop();
        } else if (event.key === Qt.Key_End) {
            goTo(source.count - 1);
        } else if (event.key === Qt.Key_Space && current >= 0) {
            source.toggle(current);
        } else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && current >= 0) {
            if (choosing && !showHearts) {
                source.toggle(current);
            } else {
                opened(current);
            }
        } else if (event.key === Qt.Key_A && (event.modifiers & Qt.ControlModifier)) {
            source.selectAll();
        } else if (event.key === Qt.Key_Delete) {
            binRequested();
        } else if (event.key === Qt.Key_Escape && source.selectedCount > 0 && showHearts) {
            source.clearSelection();
        } else {
            event.accepted = false;
        }
    }

    PhotoGrid {
        id: grid
        source: page.source
        width: Math.max(0, flick.width - page.sides * 2)
        headingHeight: Math.ceil(26 + 20 * UI.Style.textScale)
    }
    Connections {
        target: page.source
        function onChanged() {
            if (page.current >= page.source.count) {
                page.current = page.source.count - 1;
            }
        }
    }

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: header.height + page.gap + grid.height + page.below
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        T.ScrollBar.vertical: UI.ScrollBar {}
        TapHandler {
            // A click beside the pictures takes the keys here.
            onTapped: page.forceActiveFocus()
        }

        Column {
            id: header
            x: page.sides
            y: 16
            width: grid.width
        }

        Item {
            id: rows
            x: page.sides
            y: header.height + page.gap
            width: grid.width
            height: grid.height

            readonly property real from: flick.contentY - y
            readonly property int first: grid.revision >= 0 ? grid.firstAt(from - 500) : 0
            readonly property int last: grid.revision >= 0 ? grid.lastAt(from + flick.height + 500) : -1
            readonly property int needed: Math.max(0, last - first + 1)
            // Only ever grows, in steps, so scrolling builds nothing.
            property int pool: 0
            onNeededChanged: {
                if (needed > pool) {
                    pool = Math.ceil(needed / 24) * 24;
                }
            }

            Repeater {
                model: rows.pool
                delegate: Tile {
                    id: tile
                    required property int index
                    readonly property int wanted: {
                        const n = rows.pool;
                        const i = rows.first + ((index - rows.first) % n + n) % n;
                        return i <= rows.last ? i : -1;
                    }
                    readonly property rect box: grid.revision >= 0 && wanted >= 0 ? grid.tile(wanted) : Qt.rect(0, 0, 0, 0)

                    at: wanted
                    x: page.LayoutMirroring.enabled ? rows.width - box.x - box.width : box.x
                    y: box.y
                    width: box.width
                    height: box.height
                    shown: page.source && page.source.revision >= 0 ? page.source.at(wanted) : undefined
                    ticked: page.source && page.source.selectionRevision >= 0 && page.source.isSelected(wanted)
                    choosing: page.choosing || (page.source && page.source.selectedCount > 0)
                    showHeart: page.showHearts
                    current: page.activeFocus && page.current === wanted && wanted >= 0
                    onOpened: {
                        page.current = wanted;
                        page.opened(wanted);
                    }
                    onToggled: range => {
                        page.forceActiveFocus();
                        page.current = wanted;
                        if (range) {
                            page.source.selectTo(wanted);
                        } else {
                            page.source.toggle(wanted);
                        }
                    }
                    onMenuRequested: (x, y) => {
                        page.current = wanted;
                        page.menuRequested(wanted, tile, x, y);
                    }
                }
            }

            Repeater {
                id: headings
                readonly property int first: grid.revision >= 0 ? grid.firstHeadingAt(rows.from) : 0
                model: Math.min(grid.headingCount, 24)
                delegate: UI.Label {
                    required property int index
                    readonly property int heading: headings.first + index
                    visible: heading < grid.headingCount
                    width: rows.width
                    y: grid.revision >= 0 ? grid.headingY(heading) : 0
                    height: grid.headingHeight - 8
                    verticalAlignment: Text.AlignBottom
                    horizontalAlignment: Text.AlignLeft
                    text: grid.revision >= 0 ? grid.headingText(heading) : ""
                    size: 14.5
                    font.weight: UI.Style.weightMedium
                    Accessible.role: Accessible.Heading
                }
            }
        }
    }
}
