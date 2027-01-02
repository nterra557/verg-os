import QtQuick
import Vergos.UI as UI

// Find in the open guide, as Notes has it: how many matches there are and
// the arrows to step through them. Enter goes to the next, Shift+Enter the
// one before; closing it leaves the match selected.
Rectangle {
    id: bar

    property Prose prose: null
    property Page page: null
    readonly property var hits: prose ? prose.hits : []

    function start(): void {
        visible = true;
        const chosen = prose.selectedText;
        if (chosen.length > 0 && chosen.length < 60 && !/[\u2028\u2029]/.test(chosen)) {
            field.text = chosen;
        }
        field.forceActiveFocus();
        field.selectAll();
        look();
    }
    function stop(): void {
        const hit = prose ? hits[prose.hit] : undefined;
        visible = false;
        if (prose) {
            prose.find("");
            prose.hit = -1;
            if (hit !== undefined) {
                prose.select(hit.start, hit.start + hit.length);
            }
            prose.forceActiveFocus();
        }
    }
    function look(): void {
        if (!prose) {
            return;
        }
        prose.find(field.text);
        // From what is in view on.
        const top = page.contentY;
        const first = hits.findIndex(h => h.places.length > 0 && prose.mapToItem(page.contentItem, 0, h.places[0].y).y >= top);
        prose.hit = hits.length === 0 ? -1 : Math.max(0, first);
        show();
    }
    function step(by: int): void {
        if (hits.length > 0) {
            prose.hit = (prose.hit + by + hits.length) % hits.length;
            show();
        }
    }
    function show(): void {
        const hit = hits[prose.hit];
        if (hit === undefined || hit.places.length === 0) {
            return;
        }
        const y = prose.mapToItem(page.contentItem, 0, hit.places[0].y).y;
        // Clear of this bar at the top, and of the bottom edge.
        if (y < page.contentY + 72 || y > page.contentY + page.height - 48) {
            page.scrollTo(y - page.height / 3);
        }
    }

    visible: false
    width: row.implicitWidth + 16
    height: 48
    radius: UI.Style.radiusMd
    color: UI.Style.glassMenu
    border.width: 1
    border.color: UI.Style.borderMenu

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 4

        UI.SearchField {
            id: field
            width: Math.min(240, bar.parent.width - 220)
            height: 32
            placeholderText: qsTr("Find in this guide")
            onTextChanged: if (bar.visible) bar.look()
            escapeClearsFirst: false
            onEscapePressed: bar.stop()
            Keys.onReturnPressed: event => bar.step((event.modifiers & Qt.ShiftModifier) ? -1 : 1)
            Keys.onEnterPressed: event => bar.step((event.modifiers & Qt.ShiftModifier) ? -1 : 1)
        }
        UI.Label {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(72, implicitWidth)
            leftPadding: 6
            rightPadding: 4
            size: 12
            color: UI.Style.inkMuted
            text: field.text.length === 0 || !bar.prose ? "" : bar.hits.length === 0 ? qsTr("No matches") : qsTr("%1 of %2").arg(bar.prose.hit + 1).arg(bar.hits.length)
        }
        UI.IconButton {
            anchors.verticalCenter: parent.verticalCenter
            width: 32
            height: 32
            iconName: "chevron-up"
            iconSize: 14
            tip: qsTr("Previous match")
            enabled: bar.hits.length > 0
            onClicked: bar.step(-1)
        }
        UI.IconButton {
            anchors.verticalCenter: parent.verticalCenter
            width: 32
            height: 32
            iconName: "chevron-down"
            iconSize: 14
            tip: qsTr("Next match")
            enabled: bar.hits.length > 0
            onClicked: bar.step(1)
        }
        UI.IconButton {
            anchors.verticalCenter: parent.verticalCenter
            width: 32
            height: 32
            iconName: "close"
            iconSize: 13
            tip: qsTr("Close")
            onClicked: bar.stop()
        }
    }
}
