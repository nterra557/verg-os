import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import QtQuick.Window
import Vergos.PDF
import Vergos.UI as UI

// A comic on black: one page or two, read from either side, with every page
// at once a click away. Full screen leaves only the pages; the arrows and
// the place come back when the pointer moves.
FocusScope {
    id: view

    property bool maximised: false
    property bool fullScreen: false
    property bool allPages: false
    readonly property bool bare: fullScreen && !awake.running && !barHover.hovered

    signal closeRequested()
    signal fullScreenRequested()
    signal moreRequested(Item button, var entries)

    readonly property string pagesText: Comic.twoPages ? qsTr("One page") : qsTr("Two pages")
    readonly property string wayText: Comic.rightToLeft ? qsTr("Left to right") : qsTr("Right to left")
    // The two choices are words on the bar while they fit there, with the
    // title; otherwise they wait in More.
    readonly property bool wordy: width - pagesMeasure.implicitWidth - wayMeasure.implicitWidth > 420

    function more() {
        const out = [];
        if (!wordy) {
            out.push({ text: pagesText, run: () => Comic.twoPages = !Comic.twoPages });
            out.push({ text: wayText, run: () => Comic.rightToLeft = !Comic.rightToLeft });
            out.push({ separator: true });
        }
        out.push({ text: qsTr("All pages"), icon: "grid", shortcut: "Ctrl+G", checked: allPages, run: () => allPages = !allPages });
        out.push({ text: fullScreen ? qsTr("Leave full screen") : qsTr("Full screen"), icon: "fullscreen", shortcut: "F11", run: () => fullScreenRequested() });
        out.push({ text: qsTr("Fit the page"), shortcut: "Ctrl+0", enabled: pages.zoom > 1, run: () => pages.setZoom(1, pages.width / 2, pages.height / 2) });
        return out;
    }

    Shortcut { enabled: view.visible; sequence: "Ctrl+G"; onActivated: view.allPages = !view.allPages }
    Shortcut { enabled: view.visible; sequences: [StandardKey.ZoomIn, "Ctrl+="]; onActivated: pages.setZoom(pages.zoom * 1.25, pages.width / 2, pages.height / 2) }
    Shortcut { enabled: view.visible; sequences: [StandardKey.ZoomOut, "Ctrl+-"]; onActivated: pages.setZoom(pages.zoom / 1.25, pages.width / 2, pages.height / 2) }
    Shortcut { enabled: view.visible; sequence: "Ctrl+0"; onActivated: pages.setZoom(1, pages.width / 2, pages.height / 2) }
    Shortcut {
        enabled: view.visible && (view.allPages || view.fullScreen)
        sequence: "Escape"
        onActivated: view.allPages ? view.allPages = false : view.fullScreenRequested()
    }

    onVisibleChanged: {
        if (!visible) {
            allPages = false;
        }
    }
    function focusPages() {
        (allPages ? grid : pages).forceActiveFocus();
    }
    onAllPagesChanged: focusPages()

    UI.Button { id: pagesMeasure; visible: false; size: "small"; text: view.pagesText }
    UI.Button { id: wayMeasure; visible: false; size: "small"; text: view.wayText }

    Rectangle {
        readonly property real corner: view.maximised || view.fullScreen ? 0 : UI.Style.windowRadius - 1
        anchors.fill: parent
        color: view.fullScreen ? "#000000" : "#0b0c0f"
        bottomLeftRadius: corner
        bottomRightRadius: corner
    }

    ViewBar {
        id: bar
        z: 4
        width: parent.width
        y: view.bare ? -height : 0
        Behavior on y {
            enabled: !UI.Style.reducedMotion
            NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
        }
        title: Comic.title
        HoverHandler {
            id: barHover
        }
        Rectangle {
            anchors.fill: parent
            z: -1
            // Over the black, the light scheme's buttons can't be read.
            visible: view.fullScreen || !UI.Style.dark
            color: UI.Style.windowOpaque
        }
        leading: [
            ToolButton {
                iconName: view.LayoutMirroring.enabled ? "forward" : "back"
                iconSize: 17
                tip: qsTr("Back to Reader")
                onClicked: view.closeRequested()
            },
            ToolButton {
                iconName: "grid"
                iconSize: 17
                tip: qsTr("All pages")
                active: view.allPages
                onClicked: view.allPages = !view.allPages
            }
        ]
        trailing: [
            UI.Button {
                visible: view.wordy
                size: "small"
                text: view.pagesText
                onClicked: Comic.twoPages = !Comic.twoPages
            },
            UI.Button {
                visible: view.wordy
                size: "small"
                text: view.wayText
                onClicked: Comic.rightToLeft = !Comic.rightToLeft
            },
            ToolButton {
                iconName: "fullscreen"
                iconSize: 17
                tip: view.fullScreen ? qsTr("Leave full screen") : qsTr("Full screen")
                active: view.fullScreen
                onClicked: view.fullScreenRequested()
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

    Timer {
        id: awake
        interval: 2500
    }
    HoverHandler {
        property point last
        onPointChanged: {
            const now = point.scenePosition;
            if (Math.abs(now.x - last.x) + Math.abs(now.y - last.y) > 3) {
                last = Qt.point(now.x, now.y);
                awake.restart();
            }
        }
        cursorShape: view.bare ? Qt.BlankCursor : Qt.ArrowCursor
    }

    Flickable {
        id: pages

        property real zoom: 1
        // The size pages are drawn at, settled a moment after the window or
        // the zoom has, in steps so a zoom doesn't draw them again and again.
        property size drawn: Qt.size(0, 0)
        readonly property var order: Comic.beside < 0 ? [Comic.page] : Comic.rightToLeft ? [Comic.beside, Comic.page] : [Comic.page, Comic.beside]

        function setZoom(to: real, x: real, y: real) {
            const next = Math.max(1, Math.min(6, to));
            const atX = (contentX + x) / contentWidth;
            const atY = (contentY + y) / contentHeight;
            zoom = next;
            contentX = Math.max(0, Math.min(contentWidth - width, atX * contentWidth - x));
            contentY = Math.max(0, Math.min(contentHeight - height, atY * contentHeight - y));
        }
        function settle() {
            const step = Math.ceil(zoom);
            drawn = Qt.size(Math.ceil(width * Screen.devicePixelRatio * step), Math.ceil(height * Screen.devicePixelRatio * step));
        }

        visible: !view.allPages
        activeFocusOnTab: true
        focus: true
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.topMargin: view.fullScreen ? 0 : bar.height + 16
        anchors.bottomMargin: view.fullScreen ? 0 : 52
        anchors.leftMargin: view.fullScreen || view.width < 492 ? 0 : 16
        anchors.rightMargin: anchors.leftMargin
        contentWidth: width * zoom
        contentHeight: height * zoom
        interactive: zoom > 1
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        Accessible.role: Accessible.Document
        Accessible.name: Comic.title

        onWidthChanged: drawTimer.restart()
        onHeightChanged: drawTimer.restart()
        onZoomChanged: drawTimer.restart()
        Component.onCompleted: settle()
        Timer {
            id: drawTimer
            interval: pages.drawn.width > 0 ? 150 : 0
            onTriggered: pages.settle()
        }
        Connections {
            target: Comic
            function onPageChanged() {
                pages.zoom = 1;
                pages.contentX = 0;
                pages.contentY = 0;
            }
        }

        Keys.onPressed: event => {
            const right = event.key === Qt.Key_Right;
            if (right || event.key === Qt.Key_Left) {
                right !== Comic.rightToLeft ? Comic.next() : Comic.previous();
            } else if (event.key === Qt.Key_PageDown || event.key === Qt.Key_Down || (event.key === Qt.Key_Space && !(event.modifiers & Qt.ShiftModifier))) {
                Comic.next();
            } else if (event.key === Qt.Key_PageUp || event.key === Qt.Key_Up || event.key === Qt.Key_Space) {
                Comic.previous();
            } else if (event.key === Qt.Key_Home) {
                Comic.goToPage(0);
            } else if (event.key === Qt.Key_End) {
                Comic.goToPage(Comic.pageCount - 1);
            } else {
                return;
            }
            event.accepted = true;
        }

        Item {
            id: spread
            readonly property int gap: 4
            // Both pages as tall as each other, and as tall as fits.
            readonly property real tall: {
                let across = 0;
                for (let i = 0; i < sheets.count; ++i) {
                    across += sheets.itemAt(i)?.shape ?? 0.66;
                }
                return Math.min(pages.contentHeight, (pages.contentWidth - gap * (sheets.count - 1)) / Math.max(0.1, across));
            }
            readonly property real across: row.width
            width: pages.contentWidth
            height: pages.contentHeight

            Row {
                id: row
                anchors.centerIn: parent
                spacing: spread.gap
                layoutDirection: Qt.LeftToRight
                LayoutMirroring.enabled: false

                Repeater {
                    id: sheets
                    model: pages.order
                    delegate: Item {
                        id: sheet
                        required property int modelData
                        readonly property real shape: picture.implicitHeight > 0 ? picture.implicitWidth / picture.implicitHeight : 0.66
                        width: Math.round(spread.tall * shape)
                        height: Math.round(spread.tall)

                        Image {
                            id: picture
                            anchors.fill: parent
                            source: pages.drawn.width > 0 && Comic.loaded ? "image://comic/" + Comic.generation + "/" + sheet.modelData : ""
                            sourceSize: pages.drawn
                            asynchronous: true
                            retainWhileLoading: true
                            Accessible.role: Accessible.Graphic
                            Accessible.name: qsTr("Page %1").arg(sheet.modelData + 1)
                            onStatusChanged: {
                                if (status === Image.Ready) {
                                    Comic.learnt(sheet.modelData, implicitWidth > implicitHeight);
                                }
                            }
                        }
                        UI.Spinner {
                            anchors.centerIn: parent
                            visible: picture.status === Image.Loading && picture.implicitHeight === 0
                            large: true
                            color: "#ffffff"
                        }
                        UI.Label {
                            anchors.centerIn: parent
                            width: parent.width - 24
                            visible: picture.status === Image.Error || (picture.status === Image.Ready && picture.implicitHeight <= 1)
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.Wrap
                            color: Qt.rgba(1, 1, 1, 0.75)
                            text: qsTr("This page is damaged.")
                        }
                    }
                }
            }

            // The pages either side of these, read while these are looked at.
            Repeater {
                model: Comic.loaded && pages.drawn.width > 0 ? [Math.max(Comic.page, Comic.beside) + 1, Math.max(Comic.page, Comic.beside) + 2, Comic.page - 1, Comic.page - 2].filter(p => p >= 0 && p < Comic.pageCount) : []
                delegate: Image {
                    required property int modelData
                    visible: false
                    asynchronous: true
                    source: "image://comic/" + Comic.generation + "/" + modelData
                    sourceSize: pages.drawn
                    onStatusChanged: {
                        if (status === Image.Ready) {
                            Comic.learnt(modelData, implicitWidth > implicitHeight);
                        }
                    }
                }
            }
        }

        // Pages turn with a notch of the wheel. Ctrl and the wheel, or a
        // pinch, zoom about the pointer; zoomed in, the wheel moves the page.
        WheelHandler {
            property real pushed: 0
            target: null
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            onActiveChanged: pushed = 0
            onWheel: event => {
                if (event.modifiers & Qt.ControlModifier) {
                    pages.setZoom(pages.zoom * Math.pow(1.15, event.pixelDelta.y / 40 || event.angleDelta.y / 120), point.position.x, point.position.y);
                    return;
                }
                if (pages.zoom > 1) {
                    pages.contentY = Math.max(0, Math.min(pages.contentHeight - pages.height, pages.contentY - (event.pixelDelta.y || event.angleDelta.y * 0.7)));
                    pages.contentX = Math.max(0, Math.min(pages.contentWidth - pages.width, pages.contentX - (event.pixelDelta.x || event.angleDelta.x * 0.7)));
                    return;
                }
                const by = event.angleDelta.y;
                pushed = Math.sign(by) === Math.sign(pushed) ? pushed + by : by;
                if (Math.abs(pushed) >= 120) {
                    pushed < 0 ? Comic.next() : Comic.previous();
                    pushed = 0;
                }
            }
        }
        PinchHandler {
            property real from: 1
            target: null
            onActiveChanged: from = pages.zoom
            onActiveScaleChanged: {
                if (active) {
                    pages.setZoom(from * activeScale, centroid.position.x, centroid.position.y);
                }
            }
        }
        TapHandler {
            onDoubleTapped: point => pages.setZoom(pages.zoom > 1 ? 1 : 2.2, point.position.x - pages.contentX, point.position.y - pages.contentY)
        }
    }

    TurnButton {
        onLeft: true
        inset: 12
        backed: spread.across > view.width - 110
        visible: !view.allPages && !view.bare && pages.zoom === 1 && !(Comic.rightToLeft ? Comic.atEnd : Comic.atStart)
        tip: Comic.rightToLeft ? qsTr("Next page") : qsTr("Previous page")
        onClicked: Comic.rightToLeft ? Comic.next() : Comic.previous()
    }
    TurnButton {
        inset: 12
        backed: spread.across > view.width - 110
        visible: !view.allPages && !view.bare && pages.zoom === 1 && !(Comic.rightToLeft ? Comic.atStart : Comic.atEnd)
        tip: Comic.rightToLeft ? qsTr("Previous page") : qsTr("Next page")
        onClicked: Comic.rightToLeft ? Comic.previous() : Comic.next()
    }

    Rectangle {
        visible: !view.allPages && !view.bare
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 44
        color: view.fullScreen ? Qt.rgba(0, 0, 0, 0.7) : "transparent"

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 26
            anchors.rightMargin: 26
            spacing: 16
            LayoutMirroring.enabled: Comic.rightToLeft
            LayoutMirroring.childrenInherit: true

            UI.Label {
                text: Comic.beside >= 0 ? qsTr("Pages %1 and %2 of %3").arg(Comic.page + 1).arg(Comic.beside + 1).arg(Comic.pageCount)
                    : qsTr("Page %1 of %2").arg(Comic.page + 1).arg(Comic.pageCount)
                size: 12.5
                color: Qt.rgba(1, 1, 1, 0.75)
            }
            PlaceSlider {
                Layout.fillWidth: true
                ink: "#ffffff"
                accessibleName: qsTr("Place in the comic")
                from: 0
                to: Math.max(1, Comic.pageCount - 1)
                stepSize: 1
                snapMode: T.Slider.SnapAlways
                value: Comic.page
                tipText: qsTr("Page %1").arg(Math.round(value) + 1)
                onMoved: {
                    if (!pressed) {
                        Comic.goToPage(Math.round(value));
                    }
                }
                onPressedChanged: {
                    if (!pressed) {
                        Comic.goToPage(Math.round(value));
                        value = Qt.binding(() => Comic.page);
                    }
                }
            }
        }
    }

    GridView {
        id: grid
        readonly property int side: 24
        visible: view.allPages
        anchors.fill: parent
        anchors.topMargin: view.fullScreen && view.bare ? 0 : bar.height
        anchors.leftMargin: side
        anchors.rightMargin: side
        topMargin: 20
        bottomMargin: 20
        cellWidth: Math.floor(width / Math.max(2, Math.floor(width / 160)))
        cellHeight: Math.round((cellWidth - 20) * 1.5) + 40
        layoutDirection: Comic.rightToLeft ? Qt.RightToLeft : Qt.LeftToRight
        LayoutMirroring.enabled: false
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        activeFocusOnTab: true
        model: view.allPages ? Comic.pageCount : 0
        onVisibleChanged: {
            if (visible) {
                currentIndex = Comic.page;
                positionViewAtIndex(Comic.page, GridView.Center);
            }
        }
        Keys.onReturnPressed: pick(currentIndex)
        Keys.onEnterPressed: pick(currentIndex)
        Keys.onSpacePressed: pick(currentIndex)
        function pick(page: int) {
            Comic.goToPage(page);
            view.allPages = false;
        }

        delegate: Item {
            id: cell
            required property int index
            readonly property bool here: index === Comic.page || index === Comic.beside
            width: grid.cellWidth
            height: grid.cellHeight
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Page %1").arg(index + 1)
            Accessible.onPressAction: grid.pick(index)

            Image {
                id: small
                anchors.horizontalCenter: parent.horizontalCenter
                width: grid.cellWidth - 20
                height: Math.round(width * 1.5)
                source: "image://comic/" + Comic.generation + "/" + cell.index
                sourceSize: Qt.size(360, 540)
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                mipmap: true
                Rectangle {
                    anchors.centerIn: parent
                    width: small.paintedWidth + 8
                    height: small.paintedHeight + 8
                    visible: small.status === Image.Ready && (cell.here || hover.hovered || (grid.activeFocus && cell.GridView.isCurrentItem))
                    color: "transparent"
                    radius: 4
                    border.width: 2
                    border.color: cell.here || (grid.activeFocus && cell.GridView.isCurrentItem) ? UI.Style.accent : Qt.rgba(1, 1, 1, 0.35)
                }
            }
            UI.Label {
                anchors.top: small.bottom
                anchors.topMargin: 6
                anchors.horizontalCenter: parent.horizontalCenter
                text: cell.index + 1
                size: 12.5
                color: cell.here ? "#ffffff" : Qt.rgba(1, 1, 1, 0.7)
            }
            HoverHandler {
                id: hover
                cursorShape: Qt.PointingHandCursor
            }
            TapHandler {
                onTapped: grid.pick(cell.index)
            }
        }
        T.ScrollBar.vertical: UI.ScrollBar {}
    }
}
