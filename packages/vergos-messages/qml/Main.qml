import QtQuick
import QtQuick.Window
import Vergos.UI as UI

// Messages has two shapes: a panel that slides out at the side of the
// screen, and a window. The panel lives in a clear surface over the whole
// work area, so it can grow into the window's place and size there; when it
// has, the real window takes over underneath and the surface goes. The way
// back is the same in reverse.
QtObject {
    id: app

    // "slide" or "window".
    property string mode: "slide"
    property bool open: false
    property bool pinned: false
    property bool held: false
    // The window has the view, not the panel.
    property bool handed: false
    property bool changing: false
    property double closedAt: 0
    property rect place: Qt.rect(0, 0, 1120, 748)
    property var kept: null

    readonly property real gap: 12
    readonly property real slimWidth: 400

    function slot(): rect {
        return mode === "slide" ? Qt.rect(panel.width - slimWidth - gap, gap, slimWidth, panel.height - 2 * gap) : place;
    }
    function goTo(motion: var): void {
        const to = slot();
        for (const [spring, value] of [[gx, to.x], [gy, to.y], [gw, to.width], [gh, to.height]]) {
            spring.motion = motion;
            spring.to = value;
        }
    }
    function jumpTo(to: rect): void {
        gx.jump(to.x);
        gy.jump(to.y);
        gw.jump(to.width);
        gh.jump(to.height);
    }
    readonly property bool still: !gx.running && !gy.running && !gw.running && !gh.running
    onStillChanged: settleDown()

    // At the size and place of the window it was turning into.
    function settleDown(): void {
        if (still && open && mode === "window" && !handed && !held && !changing) {
            handOver();
        } else {
            reach();
        }
    }

    // Clicks beside the panel go to what is behind it.
    function reach(): void {
        if (!panel.visible) {
            return;
        }
        const whole = view.menuOpen || held || !still;
        Shell.setReach(panel, handed || !open ? Qt.rect(-9, -9, 1, 1) : whole ? Qt.rect(0, 0, panel.width, panel.height)
            : Qt.rect(gx.to, gy.to, gw.to, gh.to));
    }

    // Shows what a grabbed picture of the view shows, while the view itself
    // moves from one surface to the other.
    function freeze(then: var): void {
        const taken = view.grabToImage(result => {
            kept = result;
            picture.source = result.url;
            then();
        });
        if (!taken) {
            then();
        }
    }
    function thaw(): void {
        picture.source = "";
        kept = null;
    }

    function handOver(): void {
        changing = true;
        freeze(() => Shell.takePlace(gx.to, gy.to, () => {
            window.width = gw.to;
            window.height = gh.to;
            room.opacity = 1;
            window.frame.shadow = !UI.Style.contrast;
            view.parent = room;
            handed = true;
            window.show();
            Shell.activate(window);
            reach();
            cover.restart();
        }));
    }
    property Timer coverTimer: Timer {
        id: cover
        // The window has drawn itself by then.
        interval: 120
        onTriggered: {
            app.changing = false;
            panel.visible = false;
            app.thaw();
            show_.jump(0);
        }
    }

    function openPanel(conversation: string): void {
        mode = "slide";
        Shell.last = "slide";
        view.parent = holder;
        handed = false;
        open = true;
        view.reset(conversation);
        jumpTo(slot());
        panel.visible = true;
        show_.motion = UI.Style.springSheet;
        show_.to = 1;
        reach();
        Shell.activate(panel);
    }
    function openWindow(): void {
        mode = "window";
        Shell.last = "window";
        open = true;
        handed = true;
        view.parent = room;
        room.opacity = 1;
        view.reset("");
        window.show();
        Shell.activate(window);
        view.fillWide();
    }
    function hide(): void {
        view.leave();
        open = false;
        held = false;
        if (handed) {
            window.hide();
            handed = false;
        } else {
            show_.motion = UI.Style.springSwipeAway;
            show_.to = 0;
            reach();
        }
    }

    // The window's own size, for as long as it is maximised too.
    property size normal: Qt.size(1120, 748)
    function measure(): void {
        if (!window.maximised && !changing) {
            normal = Qt.size(window.width, window.height);
        }
    }
    property Timer measureTimer: Timer {
        id: measured
        interval: 200
        onTriggered: app.measure()
    }
    Component.onCompleted: measure()

    function toWindow(): void {
        const width = Math.min(normal.width, panel.width - 2 * gap);
        const height = Math.min(normal.height, panel.height - 2 * gap);
        place = Qt.rect(Math.round((panel.width - width) / 2), Math.round((panel.height - height) / 2), width, height);
        mode = "window";
        Shell.last = "window";
        goTo(UI.Style.springMorph);
        reach();
        settleDown();
    }
    function toSide(): void {
        if (!handed) {
            mode = "slide";
            Shell.last = "slide";
            view.inside = view.pane !== "chat" || Phone.open.length > 0;
            goTo(UI.Style.springMorph);
            return;
        }
        if (changing) {
            return;
        }
        changing = true;
        Shell.givePlace((from, area) => {
            const chat = view.pane === "chat" ? Phone.open : "";
            if (from.width <= 0) {
                changing = false;
                window.hide();
                openPanel(chat);
                return;
            }
            freeze(() => {
                jumpTo(from);
                show_.jump(1);
                panel.visible = true;
                lift.restart();
            });
        });
    }
    // The picture of the window is over the window by now, which can go.
    property Timer liftTimer: Timer {
        id: lift
        interval: 60
        onTriggered: {
            room.opacity = 0;
            window.frame.shadow = false;
            view.parent = holder;
            app.handed = false;
            app.mode = "slide";
            Shell.last = "slide";
            view.details = false;
            view.inside = view.pane !== "chat" || Phone.open.length > 0;
            app.thaw();
            app.goTo(UI.Style.springMorph);
            Shell.activate(panel);
            gone.restart();
        }
    }
    property Timer goneTimer: Timer {
        id: gone
        interval: 60
        onTriggered: {
            window.hide();
            app.changing = false;
            app.settleDown();
        }
    }

    property Connections asks: Connections {
        target: Shell
        function onToggled() {
            if (app.open && app.handed) {
                window.show();
                Shell.activate(window);
            } else if (app.open) {
                app.hide();
            } else if (Date.now() - app.closedAt > 500) {
                // Otherwise this click on the taskbar is what took the
                // keyboard from the panel, and it has closed by that.
                const how = Phone.opens === "last" ? Shell.last : Phone.opens;
                if (how === "window") {
                    app.openWindow();
                } else {
                    app.openPanel(app.onlyUnread());
                }
            }
        }
        function onConversationWanted(conversation) {
            if (!app.open) {
                app.openPanel(conversation);
                return;
            }
            view.openChat(conversation);
            if (app.handed) {
                window.show();
                Shell.activate(window);
            } else {
                Shell.activate(panel);
            }
        }
    }
    property Connections pageAsks: Connections {
        target: WhatsApp
        function onPopUpClicked() {
            if (!app.open) {
                app.openPanel("");
            } else if (app.handed) {
                window.show();
                Shell.activate(window);
            } else {
                Shell.activate(panel);
            }
            view.openWeb();
        }
    }
    property Binding stays: Binding {
        target: Shell
        property: "stay"
        // It would not hear how an install ended if it left before that.
        value: WhatsApp.keep || Phone.installing.length > 0
    }
    // The one conversation with something new, if it is only one.
    function onlyUnread(): string {
        let found = "";
        for (let i = 0; i < Phone.conversations.count; ++i) {
            const c = Phone.conversations.at(i);
            if (c.unread > 0 && !c.muted) {
                if (found.length > 0) {
                    return "";
                }
                found = c.id;
            }
        }
        return found;
    }

    // The panel is over everything, so what it shows is seen; a window
    // counts while it is the one being used.
    property Binding seen: Binding {
        target: Phone
        property: "looking"
        value: app.open && view.readingChat && (!app.handed || window.active)
    }
    property Binding alive: Binding {
        target: Shell
        property: "shown"
        value: app.open || show_.value > 0.001
    }

    property UI.Spring springX: UI.Spring { id: gx; epsilon: 0.3 }
    property UI.Spring springY: UI.Spring { id: gy; epsilon: 0.3 }
    property UI.Spring springW: UI.Spring { id: gw; epsilon: 0.3 }
    property UI.Spring springH: UI.Spring { id: gh; epsilon: 0.3 }
    property UI.Spring springShow: UI.Spring {
        id: show_
        onRunningChanged: {
            if (!running && value < 0.01 && !app.open) {
                panel.visible = false;
            }
        }
    }

    property Window panelWindow: Window {
        id: panel
        width: Screen.desktopAvailableWidth
        height: Screen.desktopAvailableHeight
        flags: Qt.Window | Qt.FramelessWindowHint
        color: "transparent"
        title: qsTr("Messages")
        Component.onCompleted: Shell.prepare(panel)
        // The compositor says how large the work area is.
        onWidthChanged: app.fit()
        onHeightChanged: app.fit()
        onClosing: close => {
            close.accepted = false;
            app.hide();
        }
        onActiveChanged: if (!active) away.restart()

        Item {
            id: card
            readonly property real off: (1 - show_.value) * (gw.value + 50)
            x: Math.round((gx.value + off) * Screen.devicePixelRatio) / Screen.devicePixelRatio
            y: Math.round(gy.value * Screen.devicePixelRatio) / Screen.devicePixelRatio
            width: Math.round(gw.value)
            height: Math.round(gh.value)

            UI.BoxShadow {
                anchors.fill: parent
                radius: UI.Style.windowRadius
                surfaceColor: UI.Style.windowOpaque
                color: UI.Style.shadowWindow
                verticalOffset: 16
                blurMax: 48
                ambientColor: UI.Style.shadowAmbient
            }
            Rectangle {
                anchors.fill: parent
                radius: UI.Style.windowRadius
                color: UI.Style.windowOpaque
                border.width: 1
                border.color: UI.Style.windowEdge
            }
            Item {
                id: holder
                anchors.fill: parent
                anchors.margins: 1
            }
            Image {
                id: picture
                anchors.fill: parent
                anchors.margins: 1
                visible: status === Image.Ready
                cache: false
            }
        }
    }
    function fit(): void {
        if (panel.visible && !handed && !held && mode === "slide" && !changing) {
            jumpTo(slot());
            reach();
        }
    }
    property Timer awayTimer: Timer {
        id: away
        interval: 40
        onTriggered: {
            if (!panel.active && app.open && !app.handed && app.mode === "slide" && !app.changing && !app.pinned && !app.held && !view.holding && app.still) {
                app.closedAt = Date.now();
                app.hide();
            }
        }
    }

    property UI.AppWindow appWindow: UI.AppWindow {
        id: window
        width: 1120
        height: 748
        minimumWidth: 380
        minimumHeight: 420
        transparency: false
        title: qsTr("Messages")
        visible: false
        // Out of the panel it comes up at the size the panel has grown to.
        rememberSize: !app.changing || app.mode === "slide"
        onWidthChanged: measured.restart()
        onHeightChanged: measured.restart()
        onClosing: close => {
            close.accepted = false;
            app.hide();
        }

        Item {
            id: room
            anchors.fill: parent
            anchors.margins: window.maximised ? 0 : 1
        }
    }

    property MessagesView messagesView: MessagesView {
        id: view
        parent: holder
        anchors.fill: parent
        focus: true
        windowed: app.mode === "window"
        pinned: app.pinned
        targetWidth: app.handed ? window.width : app.mode === "window" ? app.place.width : app.slimWidth
        corner: app.handed && window.maximised ? 0 : UI.Style.windowRadius - 1
        onMenuOpenChanged: app.reach()
        onHoldingChanged: if (!holding && !app.handed && app.open) Shell.activate(panel)
        onCloseWanted: app.hide()

        property point from
        property point grip
        Connections {
            target: view.strip
            function onPinClicked() {
                app.pinned = !app.pinned;
            }
            function onWindowClicked() {
                app.toWindow();
            }
            function onSideClicked() {
                app.toSide();
            }
            function onCloseClicked() {
                app.hide();
            }
            function onGrabbed(at) {
                app.held = true;
                view.from = at;
                app.reach();
            }
            function onDragged(at) {
                const slot = app.slot();
                if (app.mode === "slide") {
                    const dx = Math.min(0, at.x - view.from.x);
                    if (dx >= -46) {
                        gx.drag(slot.x + dx * 0.6);
                        return;
                    }
                    app.toWindow();
                    view.grip = Qt.point(Math.max(60, Math.min(app.place.width - 220, (view.from.x - slot.x) / app.slimWidth * app.place.width)), 22);
                }
                app.place = Qt.rect(Math.round(at.x - view.grip.x), Math.round(Math.max(0, Math.min(panel.height - 48, at.y - view.grip.y))), app.place.width, app.place.height);
                gx.motion = UI.Style.springFollow;
                gy.motion = UI.Style.springFollow;
                gx.to = app.place.x;
                gy.to = app.place.y;
            }
            function onDropped() {
                app.held = false;
                gx.letGo();
                if (app.mode === "slide") {
                    app.goTo(UI.Style.springDialog);
                }
                app.settleDown();
            }
        }
    }
}
