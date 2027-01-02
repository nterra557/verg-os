import QtQuick
import QtQuick.Templates as T

// The middle of a taskbar drawer: as tall as what is in it, or scrolling
// when the screen has no room for that (the drawer gives it its height).
// `naturalHeight` is that height, told by the drawer, as pages that are not
// shown count in a children's rectangle too. `pad` is the drawer's padding,
// kept inside with `inset` above and below so focus rings and the scroll bar
// have somewhere to be: the drawer places this `inset` higher and makes it
// twice that taller. A control reached with the keyboard is brought into view.
Flickable {
    id: scroll

    property real pad: 20
    property real inset: 6
    required property real naturalHeight
    default property alias content: holder.data

    contentWidth: width
    contentHeight: naturalHeight + 2 * inset
    boundsBehavior: Flickable.StopAtBounds
    interactive: contentHeight > height + 0.5
    clip: interactive

    T.ScrollBar.vertical: ScrollBar {}

    Item {
        id: holder
        x: scroll.pad
        y: scroll.inset
        width: scroll.width - 2 * scroll.pad
        height: scroll.naturalHeight
    }

    // Moves up as far as needed to show what just opened under `item`, once
    // the new rows have their height.
    property Item opened: null
    function showBelow(item) {
        opened = item;
    }
    onContentHeightChanged: {
        if (opened) {
            const top = opened.mapToItem(contentItem, 0, 0).y;
            contentY = Math.max(0, Math.min(contentHeight - height, Math.max(contentY, top - 8)));
            settle.restart();
        }
    }
    Timer {
        id: settle
        interval: 200
        onTriggered: scroll.opened = null
    }

    readonly property Item focused: Window.activeFocusItem
    onFocusedChanged: {
        if (!interactive || !focused) {
            return;
        }
        let item = focused;
        while (item && item !== holder) {
            item = item.parent;
        }
        if (!item) {
            return;
        }
        const top = focused.mapToItem(contentItem, 0, 0).y;
        contentY = Math.max(0, Math.min(contentHeight - height,
            Math.min(top - 8, Math.max(contentY, top + focused.height + 8 - height))));
    }
}
