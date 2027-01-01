import QtQuick
import QtQuick.Shapes
import QtQuick.Window

// Points at one control in a window, for Show me in Start's search, Settings
// and Help: a ring round it, the rest a little dimmed, and a card that says
// what to do. It never presses or changes anything. Clicks go through it to
// the window, and it goes once the control is clicked, Escape is pressed, its
// card is closed or the control leaves the screen.
//
// Fill the window with one, name the controls Help's showme.json can ask for,
// and pass on the topic from --show:
//
//     UI.ShowMe {
//         id: showMe
//         anchors.fill: parent
//         targets: ({ "end-task": () => { window.showPage("processes"); return endButton; } })
//     }
//
// A target is a function that brings its control into being and returns it,
// or null while it is not there yet. One that never comes shows nothing.
Item {
    id: root

    property var targets: ({})
    readonly property bool active: item !== null
    readonly property alias card: card
    property Item item: null
    property string title
    property string text

    signal cleared()

    function start(topic: string): void {
        const entry = Help.entry(topic);
        const find = targets[entry.target];
        if (find) {
            seek(find, entry.say);
        }
    }

    // Looks for a control for up to six seconds, as pages fill in just after
    // they open and some measure the disk first. `find` returns it, or null.
    function seek(find: var, say: string): void {
        clear();
        seeker.find = find;
        seeker.say = say;
        seeker.tries = 0;
        seeker.restart();
    }

    function show(target: Item, heading: string, say: string): void {
        seeker.stop();
        bringIntoView(target);
        title = heading;
        text = say;
        item = target;
        follow();
        settling.restart();
        appear.restart();
        card.focusButton();
    }

    // Closed from the keyboard, the control it pointed at gets the keyboard,
    // so Enter or Space can use it next.
    function clear(byKey = false): void {
        seeker.stop();
        if (item) {
            const next = item.activeFocusOnTab ? item : item.nextItemInFocusChain();
            const hand = done.activeFocus && next;
            item = null;
            if (hand) {
                next.forceActiveFocus(byKey ? Qt.TabFocusReason : Qt.OtherFocusReason);
            }
            root.cleared();
        }
    }

    // Scrolls the page the item is on so that it can be seen.
    function bringIntoView(target: Item): void {
        const flick = pageOf(target);
        if (!flick) {
            return;
        }
        const top = target.mapToItem(flick.contentItem, 0, 0).y;
        const last = Math.max(flick.originY, flick.originY + flick.contentHeight - flick.height);
        const wanted = Math.max(flick.originY, Math.min(last, top - Math.max(24, (flick.height - target.height) / 3)));
        if (Math.abs(wanted - flick.contentY) > 1) {
            scroll.stop();
            scroll.target = flick;
            scroll.to = wanted;
            scroll.start();
        }
    }

    function pageOf(target: Item): Item {
        let flick = target.parent;
        while (flick && (flick.contentY === undefined || flick.contentItem === undefined || flick.flickableDirection === undefined)) {
            flick = flick.parent;
        }
        return flick;
    }

    // Where the control is now. Items don't say when something they sit in
    // moves, so it is looked at again while it is pointed at: every frame at
    // first, for the page still arriving and scrolling, then now and then.
    property rect spot: Qt.rect(0, 0, 0, 0)
    readonly property bool seen: spot.height > 0
    function follow(): void {
        if (!item) {
            return;
        }
        if (!item.visible || item.width <= 0 || item.height <= 0) {
            clear();
            return;
        }
        let box = item.mapToItem(root, 0, 0, item.width, item.height);
        const flick = pageOf(item);
        if (flick) {
            const page = flick.mapToItem(root, 0, 0, flick.width, flick.height);
            const top = Math.max(box.y, page.y);
            const bottom = Math.min(box.y + box.height, page.y + page.height);
            box = Qt.rect(box.x, top, box.width, bottom - top > 12 ? bottom - top : 0);
        }
        spot = box;
    }

    z: 1000
    visible: opacity > 0
    opacity: active ? 1 : 0
    Behavior on opacity {
        NumberAnimation { duration: Style.motionNormal; easing: Style.easeOut }
    }

    Timer {
        id: seeker
        property var find: null
        property string say
        property int tries: 0
        interval: 150
        onTriggered: {
            const found = find();
            if (found && found.visible && found.height > 0) {
                root.show(found, found.title || found.text || "", say.length > 0 ? qsTranslate("ShowMe", say) : "");
            } else if (++tries < 40) {
                restart();
            }
        }
    }

    Timer {
        id: settling
        interval: 1200
    }
    FrameAnimation {
        running: root.active && settling.running
        onTriggered: root.follow()
    }
    Timer {
        running: root.active && !settling.running
        interval: 120
        repeat: true
        onTriggered: root.follow()
    }

    NumberAnimation {
        id: scroll
        property: "contentY"
        duration: Style.motionSlow
        easing: Style.easeOut
    }

    // Sees the click without taking it, so it reaches the control as well.
    PointHandler {
        acceptedButtons: Qt.LeftButton
        property bool inside: false
        onActiveChanged: {
            if (active) {
                const p = point.position;
                inside = root.active && root.seen && p.x >= root.spot.x && p.x <= root.spot.x + root.spot.width
                    && p.y >= root.spot.y && p.y <= root.spot.y + root.spot.height;
            } else if (inside) {
                inside = false;
                root.clear();
            }
        }
    }

    Shortcut {
        sequence: "Escape"
        enabled: root.active
        onActivated: root.clear(true)
    }

    // The shade, in the shape of the window, cut out where the control is.
    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeWidth: -1
            fillColor: Style.scrim
            fillRule: ShapePath.OddEvenFill

            PathRectangle {
                width: root.width
                height: root.height
                radius: root.Window.window && root.Window.window.maximised === false ? Style.windowRadius : 0
            }
            PathRectangle {
                x: ring.x
                y: ring.y
                width: root.seen ? ring.width : 0
                height: root.seen ? ring.height : 0
                radius: ring.radius
            }
        }
    }

    Rectangle {
        id: ring
        // Closes in on the control from a little way out.
        property real out: 5
        NumberAnimation on out {
            id: appear
            running: false
            from: Style.reducedMotion ? 5 : 22
            to: 5
            duration: Style.motionSlow
            easing: Style.easeOut
        }
        visible: root.seen
        x: root.spot.x - out
        y: root.spot.y - out
        width: root.spot.width + 2 * out
        height: root.spot.height + 2 * out
        radius: Style.radiusPanel
        color: "transparent"
        border.width: 3
        border.color: Style.accent
    }

    BoxShadow {
        id: card

        function focusButton() {
            done.forceActiveFocus(Qt.PopupFocusReason);
        }

        readonly property bool mirrored: Qt.application.layoutDirection === Qt.RightToLeft
        readonly property real gap: 20
        // The bottom corner at the end of the line, unless the control is
        // there; then the first corner that leaves it clear.
        readonly property var corner: {
            const right = root.width - width - gap;
            const bottom = root.height - height - gap;
            const ends = mirrored ? [gap, right] : [right, gap];
            const places = [[ends[0], bottom], [ends[1], bottom], [ends[0], gap + Style.titleBarHeight], [ends[1], gap + Style.titleBarHeight]];
            const clear = places.find(p => p[0] > ring.x + ring.width + 8 || p[0] + width + 8 < ring.x
                || p[1] > ring.y + ring.height + 8 || p[1] + height + 8 < ring.y);
            return clear || places[0];
        }
        x: corner[0]
        y: corner[1]
        width: Math.min(330, root.width - 2 * gap)
        height: words.implicitHeight + 32
        radius: Style.radiusMd
        surfaceColor: Style.contrast ? "#000000" : Style.windowOpaque
        borderWidth: 1
        borderColor: Style.borderDialog
        color: Style.shadowMenu
        verticalOffset: 12
        blur: 1.0
        blurMax: 32

        Accessible.role: Accessible.AlertMessage
        Accessible.name: root.title
        Accessible.description: root.text

        // The card is not part of the page behind it.
        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
        }

        Column {
            id: words
            x: 18
            y: 16
            width: parent.width - 36
            spacing: 2

            Label {
                width: parent.width
                text: root.title
                size: 15
                font.weight: Style.weightSemiBold
                wrapMode: Text.Wrap
            }
            Label {
                width: parent.width
                visible: text.length > 0
                bottomPadding: 10
                text: root.text
                size: 13
                color: Style.inkMuted
                wrapMode: Text.Wrap
            }
            Button {
                id: done
                kind: "primary"
                text: qsTr("Got it")
                enabled: root.active
                onClicked: root.clear()
                Keys.onReturnPressed: root.clear(true)
                Keys.onEnterPressed: root.clear(true)
                Keys.onSpacePressed: root.clear(true)
            }
        }
    }
}
