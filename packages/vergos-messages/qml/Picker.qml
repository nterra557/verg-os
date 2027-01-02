import QtQuick
import QtQuick.Controls.Basic
import Vergos.UI as UI

// Over the field: every emoji, and in a Telegram chat GIFs and the stickers
// of the account.
Rectangle {
    id: picker

    property string service
    property string page: "emoji"
    readonly property bool more: service === "telegram"
    // The person's language calls them by name, so they can be searched for.
    property var kinds: []
    property int kind: 0
    property var recent: []
    property var gifs: []
    property var sets: []
    property int set: 0
    property bool looking: false
    property bool away: false
    property int asked: 0

    signal emojiPicked(string emoji)
    signal gifPicked(var gif)
    signal stickerPicked(var sticker)
    signal closeWanted()

    function begin(): void {
        if (kinds.length === 0) {
            kinds = Phone.emoji();
        }
        recent = Phone.recentEmoji();
        kind = Math.min(1, kinds.length);
        words.clear();
        visible = true;
        turn(more ? page : "emoji");
        words.forceActiveFocus();
    }
    function turn(name: string): void {
        page = name;
        words.clear();
        load();
    }
    function load(): void {
        const now = ++asked;
        away = false;
        looking = page !== "emoji";
        if (page === "gifs") {
            Phone.gifs(words.text, found => {
                if (now === picker.asked) {
                    picker.gifs = found.gifs ?? [];
                    picker.away = found.gifs === undefined;
                    picker.looking = false;
                }
            });
        } else if (page === "stickers") {
            Phone.stickers(found => {
                if (now === picker.asked) {
                    picker.sets = found.sets ?? [];
                    picker.away = found.sets === undefined;
                    picker.set = 0;
                    picker.looking = false;
                }
            });
        }
    }
    onServiceChanged: {
        gifs = [];
        sets = [];
    }

    visible: false
    height: 348
    radius: 12
    color: Look.panel
    border.width: 1
    border.color: UI.Style.borderMenu
    UI.BoxShadow {
        z: -1
        anchors.fill: parent
        radius: picker.radius
        surfaceColor: picker.color
        cutOut: true
        color: UI.Style.shadowPopup
        verticalOffset: UI.Style.shadowPopupOffset
        blurMax: UI.Style.shadowPopupBlur
        ambientColor: UI.Style.shadowAmbient
    }
    // Clicks between the emoji are not for the chat behind.
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onWheel: wheel => wheel.accepted = true
    }
    Timer {
        id: soon
        interval: 350
        onTriggered: picker.load()
    }

    component Cell: Rectangle {
        id: cell
        property bool on: false
        property string name
        readonly property alias hovered: area.containsMouse
        signal picked()
        radius: 8
        color: on ? UI.Style.surfaceSelected : area.containsMouse ? UI.Style.surfaceSubtleHover : UI.Style.surfaceSubtleHoverClear
        Accessible.role: Accessible.Button
        Accessible.name: name
        Accessible.onPressAction: picked()
        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            onClicked: cell.picked()
        }
    }

    UI.Segments {
        id: pages
        visible: picker.more
        x: 10
        y: 10
        width: parent.width - 20
        accessibleName: qsTr("What to add")
        model: [{ value: "emoji", text: qsTr("Emoji") }, { value: "gifs", text: qsTr("GIFs") }, { value: "stickers", text: qsTr("Stickers") }]
        current: picker.page
        onPicked: value => picker.turn(value)
    }
    UI.SearchField {
        id: words
        x: 10
        anchors.top: pages.visible ? pages.bottom : parent.top
        anchors.topMargin: 10
        width: parent.width - 20
        height: visible ? implicitHeight : 0
        visible: picker.page !== "stickers"
        iconLeading: true
        placeholderText: picker.page === "gifs" ? qsTr("Search GIFs") : qsTr("Search emoji")
        accessibleName: placeholderText
        onTextChanged: if (picker.page === "gifs" && picker.visible) soon.restart()
        onEscapePressed: picker.closeWanted()
        Keys.onReturnPressed: {
            if (picker.page === "emoji" && text.length > 0 && faces.count > 0) {
                picker.emojiPicked(faces.model[0]);
            }
        }
    }

    Item {
        id: room
        anchors.top: words.visible ? words.bottom : pages.bottom
        anchors.topMargin: 8
        anchors.bottom: tabs.visible ? tabs.top : parent.bottom
        anchors.bottomMargin: 6
        x: 8
        width: parent.width - 16
        clip: true

        GridView {
            id: faces
            anchors.fill: parent
            visible: picker.page === "emoji"
            cellWidth: Math.floor(width / Math.floor(width / 36))
            cellHeight: 36
            boundsBehavior: Flickable.StopAtBounds
            model: !visible ? [] : words.text.trim().length > 0 ? Phone.findEmoji(words.text) : picker.kind === 0 ? picker.recent : picker.kinds[picker.kind - 1]?.emoji ?? []
            ScrollBar.vertical: UI.ScrollBar {}
            delegate: Cell {
                required property string modelData
                width: 36
                height: 36
                name: modelData
                onPicked: picker.emojiPicked(modelData)
                Text {
                    anchors.centerIn: parent
                    text: parent.modelData
                    font.family: "Noto Color Emoji"
                    font.pixelSize: 21
                }
            }
        }
        GridView {
            anchors.fill: parent
            visible: picker.page === "gifs"
            cellWidth: Math.floor(width / 2)
            cellHeight: 104
            boundsBehavior: Flickable.StopAtBounds
            model: visible ? picker.gifs : []
            ScrollBar.vertical: UI.ScrollBar {}
            delegate: Item {
                id: gif
                required property var modelData
                width: GridView.view.cellWidth
                height: 104
                Film {
                    anchors.fill: parent
                    anchors.margins: 2
                    radius: 7
                    part: gif.modelData.part
                    conversation: Phone.open
                    message: ""
                    gif: true
                    onScreen: over.hovered
                    onTapped: picker.gifPicked(gif.modelData)
                    HoverHandler {
                        id: over
                    }
                }
            }
        }
        GridView {
            anchors.fill: parent
            visible: picker.page === "stickers"
            cellWidth: Math.floor(width / 4)
            cellHeight: cellWidth
            boundsBehavior: Flickable.StopAtBounds
            model: visible ? picker.sets[picker.set]?.stickers ?? [] : []
            ScrollBar.vertical: UI.ScrollBar {}
            delegate: Cell {
                id: sticker
                required property var modelData
                width: GridView.view.cellWidth
                height: width
                name: qsTr("%1 Sticker", "an emoji, then the word").arg(modelData.emoji ?? "")
                onPicked: picker.stickerPicked(modelData)
                Picture {
                    anchors.fill: parent
                    anchors.margins: 6
                    fillMode: Image.PreserveAspectFit
                    sourceSize: Qt.size(160, 160)
                    from: Phone.open
                    part: sticker.modelData.show
                }
            }
        }
        UI.Label {
            anchors.centerIn: parent
            width: parent.width - 40
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            size: 13
            color: Look.sub
            text: picker.looking ? "" : picker.away ? qsTr("Could not get it. Check your internet connection")
                : picker.page === "emoji" ? (faces.count === 0 ? qsTr("Nothing found") : "")
                : picker.page === "gifs" ? (picker.gifs.length === 0 ? qsTr("Nothing found") : "")
                : picker.sets.length === 0 ? qsTr("Sticker packs you add in Telegram show up here") : ""
        }
        UI.Spinner {
            anchors.centerIn: parent
            visible: picker.looking && picker.visible && (picker.page === "gifs" ? picker.gifs.length : picker.sets.length) === 0
            running: visible
        }
    }

    ListView {
        id: tabs
        visible: (picker.page === "emoji" && words.text.trim().length === 0) || (picker.page === "stickers" && picker.sets.length > 1)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 6
        x: 8
        width: parent.width - 16
        height: 34
        orientation: ListView.Horizontal
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        spacing: Math.max(0, (width - count * 32) / Math.max(1, count - 1))
        readonly property bool stickers: picker.page === "stickers"
        model: stickers ? picker.sets : [{ icon: "" }].concat(picker.kinds)
        delegate: Cell {
            id: tab
            required property var modelData
            required property int index
            width: 32
            height: 32
            on: index === (tabs.stickers ? picker.set : picker.kind)
            name: tabs.stickers ? modelData.title || qsTr("Recently used") : modelData.icon || qsTr("Recently used")
            onPicked: {
                if (tabs.stickers) {
                    picker.set = index;
                } else {
                    picker.kind = index;
                }
            }
            UI.Icon {
                visible: !tabs.stickers && tab.index === 0 || tabs.stickers && !tab.modelData.title
                anchors.centerIn: parent
                name: "clock"
                size: 17
                color: UI.Style.inkMuted
            }
            Text {
                visible: !tabs.stickers && tab.index > 0
                anchors.centerIn: parent
                text: tab.modelData.icon ?? ""
                font.family: "Noto Color Emoji"
                font.pixelSize: 17
            }
            Picture {
                visible: tabs.stickers && (tab.modelData.title ?? "").length > 0
                anchors.fill: parent
                anchors.margins: 4
                fillMode: Image.PreserveAspectFit
                sourceSize: Qt.size(64, 64)
                from: visible ? Phone.open : ""
                part: tab.modelData.stickers?.[0]?.show ?? ""
            }
        }
    }
}
