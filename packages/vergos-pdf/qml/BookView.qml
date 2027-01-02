import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Vergos.PDF
import Vergos.UI as UI

// A book, its text flowing to fit: one page or two on the paper chosen, the
// contents and bookmarks beside them, and the place in the book underneath.
FocusScope {
    id: view

    property bool maximised: false
    readonly property bool narrow: width < 900
    property bool contentsShown: false
    // Wanted beside the page in a wide window; over it in a narrow one.
    property bool contentsOver: false
    readonly property bool pane: narrow ? contentsOver : contentsShown
    onNarrowChanged: contentsOver = false

    signal closeRequested()
    signal moreRequested(Item button, var entries)
    signal said(string message)

    // FindBar works on a window with these.
    readonly property QtObject finder: QtObject {
        property string findText
        readonly property bool finding: false
        readonly property var hits: ({ length: Book.hitCount })
        readonly property int hitIndex: Book.hit
        function find(text) {
            findText = text;
            Book.find(text);
        }
        function clearFind() {
            findText = "";
            Book.find("");
        }
        function stepHit(step) {
            Book.stepHit(step);
        }
        function focusPages() {
            area.forceActiveFocus();
        }
    }

    function focusPages() {
        area.forceActiveFocus();
    }
    function startFind() {
        findBar.start();
    }
    function toggleReadAloud() {
        if (ReadAloud.active) {
            ReadAloud.close();
            return;
        }
        const from = Book.readingStart();
        ReadAloud.readBook(from.section, from.from, from.to);
    }
    function toggleContents() {
        if (narrow) {
            contentsOver = !contentsOver;
        } else {
            contentsShown = !contentsShown;
        }
    }
    // The buttons with no room of their own on the bar.
    function more() {
        return [
            { text: qsTr("Bigger text"), shortcut: "Ctrl++", enabled: Book.textSize < Book.largestText, run: () => Book.textSize += 1 },
            { text: qsTr("Smaller text"), shortcut: "Ctrl+-", enabled: Book.textSize > Book.smallestText, run: () => Book.textSize -= 1 },
            { separator: true },
            { text: qsTr("Copy"), icon: "copy", shortcut: "Ctrl+C", enabled: Book.selectedText.length > 0, run: () => Book.copy() }
        ];
    }

    Shortcut { enabled: view.visible; sequences: [StandardKey.Find]; onActivated: findBar.start() }
    Shortcut { enabled: view.visible; sequences: [StandardKey.ZoomIn, "Ctrl+="]; onActivated: Book.textSize += 1 }
    Shortcut { enabled: view.visible; sequences: [StandardKey.ZoomOut, "Ctrl+-"]; onActivated: Book.textSize -= 1 }
    Shortcut { enabled: view.visible; sequence: "Ctrl+0"; onActivated: Book.textSize = 19 }
    Shortcut { enabled: view.visible; sequence: "Ctrl+D"; onActivated: Book.toggleBookmark() }
    Shortcut { enabled: view.visible; sequence: "Ctrl+Shift+U"; onActivated: view.toggleReadAloud() }
    Shortcut { enabled: view.visible && Book.selectedText.length > 0; sequences: [StandardKey.Copy]; onActivated: Book.copy() }
    Shortcut {
        enabled: view.visible && !look.opened
        sequence: "Escape"
        onActivated: {
            if (Book.selectedText.length > 0) {
                Book.clearSelection();
            } else if (findBar.visible) {
                findBar.stop();
            } else if (view.contentsOver) {
                view.contentsOver = false;
            }
        }
    }

    Connections {
        target: ReadAloud
        enabled: view.visible
        function onPieceChanged() {
            Book.showReading(ReadAloud.page, ReadAloud.from, ReadAloud.to);
        }
        function onNothingToRead() {
            view.said(qsTr("There's nothing left to read aloud from here."));
        }
        function onCannotSpeak() {
            view.said(qsTr("Read aloud couldn't start speech on this PC."));
        }
    }

    ViewBar {
        id: bar
        width: parent.width
        title: Book.title
        leading: [
            ToolButton {
                iconName: view.LayoutMirroring.enabled ? "forward" : "back"
                iconSize: 17
                tip: qsTr("Back to Reader")
                onClicked: view.closeRequested()
            },
            ToolButton {
                iconName: "list"
                iconSize: 17
                tip: view.pane ? qsTr("Hide the contents") : qsTr("Contents")
                active: view.pane
                onClicked: view.toggleContents()
            }
        ]
        trailing: [
            ToolButton {
                iconName: "search"
                iconSize: 17
                tip: qsTr("Find")
                active: findBar.visible
                onClicked: findBar.visible ? findBar.stop() : findBar.start()
            },
            ToolButton {
                iconName: "headphones"
                iconSize: 17
                tip: ReadAloud.active ? qsTr("Stop reading") : qsTr("Read aloud")
                active: ReadAloud.active
                onClicked: view.toggleReadAloud()
            },
            ToolButton {
                id: lookButton
                iconName: "font"
                iconSize: 17
                tip: qsTr("Text and page")
                active: look.opened
                // The press that closes the panel is not one to open it.
                property bool wasOpen: false
                onPressed: wasOpen = look.opened
                onClicked: wasOpen ? look.close() : look.open()
            },
            ToolButton {
                iconName: Book.bookmarked ? "bookmark-on" : "bookmark"
                iconSize: 17
                tip: Book.bookmarked ? qsTr("Remove the bookmark") : qsTr("Bookmark this page")
                active: Book.bookmarked
                onClicked: Book.toggleBookmark()
            },
            ToolButton {
                id: moreButton
                iconName: "more"
                iconSize: 17
                tip: qsTr("More")
                onClicked: view.moreRequested(moreButton, view.more())
            }
        ]
    }

    Item {
        anchors.top: bar.bottom
        anchors.bottom: parent.bottom
        width: parent.width

        BookContents {
            id: contents
            z: 3
            visible: view.pane
            width: 250
            height: parent.height
            x: view.LayoutMirroring.enabled ? parent.width - width : 0
            maximised: view.maximised
            over: view.narrow
            onChosen: (section, at) => {
                Book.goTo(section, at);
                view.contentsOver = false;
                area.forceActiveFocus();
            }
        }
        MouseArea {
            visible: view.contentsOver
            anchors.fill: parent
            z: 2
            onClicked: view.contentsOver = false
        }

        Rectangle {
            id: sheet
            readonly property real aside: view.pane && !view.narrow ? contents.width : 0
            readonly property real corner: view.maximised ? 0 : UI.Style.windowRadius - 1
            readonly property color faint: Qt.alpha(Book.inkColour, 0.6)

            x: view.LayoutMirroring.enabled ? 0 : aside
            width: parent.width - aside
            height: parent.height
            color: Book.paperColour
            bottomLeftRadius: aside > 0 && !view.LayoutMirroring.enabled ? 0 : corner
            bottomRightRadius: aside > 0 && view.LayoutMirroring.enabled ? 0 : corner

            FocusScope {
                id: area
                anchors.fill: parent
                focus: true
                activeFocusOnTab: true
                Accessible.role: Accessible.Document
                Accessible.name: Book.title

                readonly property int side: width < 520 ? 26 : 84
                readonly property int gap: 88
                readonly property bool two: Book.columns === 2 && width - side * 2 >= 620
                readonly property int showing: two ? 2 : 1
                readonly property int pageWidth: Math.floor(two ? (width - side * 2 - gap) / 2 : Math.min(700, width - side * 2))
                readonly property int pageHeight: Math.floor(height - 34 - 54)
                readonly property real start: (width - (two ? pageWidth * 2 + gap : pageWidth)) / 2

                function room() {
                    if (pageWidth > 0 && pageHeight > 0) {
                        Book.setRoom(pageWidth, pageHeight, showing);
                    }
                }
                // Dragging the edge of the window lays the book out a few
                // times a second, not at every step.
                Timer {
                    id: resized
                    interval: 60
                    onTriggered: area.room()
                }
                onPageWidthChanged: resized.start()
                onPageHeightChanged: resized.start()
                onShowingChanged: resized.start()
                Component.onCompleted: room()

                Keys.onPressed: event => {
                    const right = event.key === Qt.Key_Right;
                    if (right || event.key === Qt.Key_Left) {
                        right !== Book.rightToLeft ? Book.next() : Book.previous();
                    } else if (event.key === Qt.Key_PageDown || event.key === Qt.Key_Down || (event.key === Qt.Key_Space && !(event.modifiers & Qt.ShiftModifier))) {
                        Book.next();
                    } else if (event.key === Qt.Key_PageUp || event.key === Qt.Key_Up || event.key === Qt.Key_Space) {
                        Book.previous();
                    } else if (event.key === Qt.Key_Home) {
                        Book.toStart();
                    } else if (event.key === Qt.Key_End) {
                        Book.toEnd();
                    } else {
                        return;
                    }
                    event.accepted = true;
                }

                Repeater {
                    model: area.showing
                    delegate: BookPage {
                        required property int index
                        // A book read from the right has its first page there.
                        readonly property int spot: Book.rightToLeft ? area.showing - 1 - index : index
                        column: index
                        x: Math.round(area.start + spot * (area.pageWidth + area.gap)) - 40
                        y: 34
                        width: area.pageWidth + 80
                        height: area.pageHeight
                    }
                }

                MouseArea {
                    id: words
                    property int from: -1
                    property bool moved: false
                    property point pressedAt

                    function column(x: real): int {
                        const spot = area.two && x > area.width / 2 ? 1 : 0;
                        return Book.rightToLeft ? area.showing - 1 - spot : spot;
                    }
                    function on(x: real, y: real): point {
                        const c = column(x);
                        const spot = Book.rightToLeft ? area.showing - 1 - c : c;
                        return Qt.point(x - area.start - spot * (area.pageWidth + area.gap), y - 34);
                    }
                    function spotOf(x: real, y: real): int {
                        return Book.placeAt(column(x), on(x, y));
                    }

                    anchors.fill: parent
                    anchors.bottomMargin: 54
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    cursorShape: overLink ? Qt.PointingHandCursor : Qt.IBeamCursor
                    property bool overLink: false

                    onPressed: event => {
                        area.forceActiveFocus();
                        if (event.button === Qt.LeftButton) {
                            from = spotOf(event.x, event.y);
                            pressedAt = Qt.point(event.x, event.y);
                            moved = false;
                        }
                    }
                    onPositionChanged: event => {
                        if (pressedButtons & Qt.LeftButton) {
                            moved = moved || Math.abs(event.x - pressedAt.x) + Math.abs(event.y - pressedAt.y) > 6;
                            if (moved && from >= 0) {
                                Book.select(from, spotOf(event.x, event.y));
                            }
                        } else {
                            overLink = Book.linkAt(column(event.x), on(event.x, event.y)).length > 0;
                        }
                    }
                    onClicked: event => {
                        if (event.button === Qt.RightButton) {
                            const at = spotOf(event.x, event.y);
                            wordsMenu.at = at;
                            wordsMenu.popup(words, event.x, event.y);
                            return;
                        }
                        if (moved) {
                            return;
                        }
                        const link = Book.linkAt(column(event.x), on(event.x, event.y));
                        Book.clearSelection();
                        if (link.length > 0) {
                            const outside = Book.follow(link);
                            if (outside.length > 0) {
                                Qt.openUrlExternally(outside);
                            }
                        }
                    }
                    onDoubleClicked: event => {
                        if (event.button === Qt.LeftButton) {
                            moved = true;
                            Book.selectWord(spotOf(event.x, event.y));
                        }
                    }
                }
                UI.Menu {
                    id: wordsMenu
                    property int at: -1
                    entries: [
                        { text: qsTr("Copy"), icon: "copy", shortcut: "Ctrl+C", enabled: Book.selectedText.length > 0, run: () => Book.copy() },
                        { text: Book.selectedText.length > 0 ? qsTr("Read this aloud") : qsTr("Read aloud from here"), icon: "headphones", run: () => {
                            if (Book.selectedText.length > 0) {
                                const chosen = Book.readingStart();
                                ReadAloud.readBook(chosen.section, chosen.from, chosen.to);
                            } else if (wordsMenu.at >= 0) {
                                ReadAloud.readBook(Book.section, wordsMenu.at);
                            }
                        } },
                        { separator: true },
                        { text: Book.bookmarked ? qsTr("Remove the bookmark") : qsTr("Bookmark this page"), shortcut: "Ctrl+D", run: () => Book.toggleBookmark() }
                    ]
                }

                // A page a notch, or for each good push on a touchpad. With
                // Ctrl the text grows and shrinks.
                WheelHandler {
                    property real pushed: 0
                    target: null
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    onActiveChanged: pushed = 0
                    onWheel: event => {
                        const by = event.angleDelta.y !== 0 ? event.angleDelta.y : event.angleDelta.x;
                        // Turning back before the last turn is finished.
                        pushed = Math.sign(by) === Math.sign(pushed) ? pushed + by : by;
                        if (Math.abs(pushed) < 120) {
                            return;
                        }
                        const forward = pushed < 0;
                        pushed = 0;
                        if (event.modifiers & Qt.ControlModifier) {
                            Book.textSize += forward ? -1 : 1;
                        } else {
                            forward ? Book.next() : Book.previous();
                        }
                    }
                }

                TurnButton {
                    onLeft: true
                    visible: area.width >= 520 && !(Book.rightToLeft ? Book.atEnd : Book.atStart)
                    ink: Book.inkColour
                    tip: Book.rightToLeft ? qsTr("Next page") : qsTr("Previous page")
                    onClicked: Book.rightToLeft ? Book.next() : Book.previous()
                }
                TurnButton {
                    visible: area.width >= 520 && !(Book.rightToLeft ? Book.atStart : Book.atEnd)
                    ink: Book.inkColour
                    tip: Book.rightToLeft ? qsTr("Previous page") : qsTr("Next page")
                    onClicked: Book.rightToLeft ? Book.previous() : Book.next()
                }

                RowLayout {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.leftMargin: 26
                    anchors.rightMargin: 26
                    anchors.bottomMargin: 8
                    height: 28
                    spacing: 16
                    LayoutMirroring.enabled: Book.rightToLeft
                    LayoutMirroring.childrenInherit: true

                    UI.Label {
                        Layout.maximumWidth: area.width * 0.28
                        visible: text.length > 0 && area.width >= 560
                        text: Book.titleAt(Book.fraction)
                        size: 12.5
                        color: sheet.faint
                    }
                    PlaceSlider {
                        id: place
                        Layout.fillWidth: true
                        ink: Book.inkColour
                        accessibleName: qsTr("Place in the book")
                        tipText: Book.titleAt(value)
                        stepSize: 0.01
                        snapMode: T.Slider.NoSnap
                        value: Book.fraction
                        // The page turns where it is let go, or at each step
                        // of the arrow keys.
                        onMoved: {
                            if (!pressed) {
                                Book.goToFraction(value);
                            }
                        }
                        onPressedChanged: {
                            if (!pressed) {
                                Book.goToFraction(value);
                                value = Qt.binding(() => Book.fraction);
                            }
                        }
                    }
                    UI.Label {
                        readonly property int minutes: Book.minutesLeft
                        visible: minutes >= 0
                        text: Book.atEnd ? qsTr("The end") : minutes <= 1 ? qsTr("1 minute left in this chapter") : qsTr("%n minutes left in this chapter", "", minutes)
                        size: 12.5
                        color: sheet.faint
                    }
                }

                // After a note or a link in the text.
                UI.Button {
                    visible: Book.canReturn
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 50
                    iconName: view.LayoutMirroring.enabled ? "forward" : "back"
                    text: qsTr("Back to where you were")
                    onClicked: Book.goBack()
                    background: Rectangle {
                        radius: UI.Style.radiusSm
                        color: UI.Style.windowOpaque
                        border.width: 1
                        border.color: UI.Style.borderMenu
                    }
                }
            }

            FindBar {
                id: findBar
                app: view.finder
                placeholder: qsTr("Find in this book")
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 12
                z: 5
            }
            ReadBar {
                maximumWidth: parent.width - 24
                showPage: false
                // Over the place in the book, never the words.
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 4
                visible: ReadAloud.active
                z: 5
            }
        }

        BookLook {
            id: look
            x: view.LayoutMirroring.enabled ? 12 : parent.width - width - 12
            y: 8
            onePageOnly: sheet.width - 168 < 620
            onClosed: area.forceActiveFocus()
        }
    }

    onVisibleChanged: {
        if (!visible) {
            look.close();
            findBar.visible && findBar.stop();
        }
    }
}
