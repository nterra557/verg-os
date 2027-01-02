import QtQuick
import QtQuick.Templates as T
import Vergos.PDF
import Vergos.UI as UI

// The chapters down the side, and the bookmarks once there are any.
Rectangle {
    id: pane

    property bool maximised: false
    // Laid over the page rather than beside it.
    property bool over: false
    property bool marks: false
    readonly property var bookmarks: Book.bookmarks
    readonly property bool showsMarks: marks && bookmarks.length > 0

    signal chosen(int section, int at)

    color: over ? "transparent" : UI.Style.shade(0.25, 0.05)
    bottomLeftRadius: maximised || pane.LayoutMirroring.enabled ? 0 : UI.Style.windowRadius - 1
    bottomRightRadius: maximised || !pane.LayoutMirroring.enabled ? 0 : UI.Style.windowRadius - 1

    NavSheet {
        visible: pane.over
        anchors.fill: parent
        onRight: pane.LayoutMirroring.enabled
        maximised: pane.maximised
    }
    // Clicks between the lines don't reach the page underneath.
    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
    }
    Rectangle {
        visible: !pane.over
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: UI.Style.divider
    }

    UI.Label {
        id: heading
        visible: pane.bookmarks.length === 0
        x: 20
        y: 14
        width: parent.width - 40
        text: qsTr("Contents")
        size: 13
        font.weight: UI.Style.weightSemiBold
        horizontalAlignment: Text.AlignLeft
    }
    Flow {
        id: tabs
        visible: pane.bookmarks.length > 0
        x: 10
        y: 8
        width: parent.width - 20
        spacing: 4
        UI.SegmentButton {
            checkable: false
            text: qsTr("Contents")
            checked: !pane.showsMarks
            onClicked: pane.marks = false
        }
        UI.SegmentButton {
            checkable: false
            text: qsTr("Bookmarks")
            checked: pane.showsMarks
            onClicked: pane.marks = true
        }
    }

    ListView {
        id: list
        anchors.fill: parent
        anchors.topMargin: (tabs.visible ? tabs.y + tabs.height : heading.y + heading.height) + 6
        anchors.rightMargin: 1
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        activeFocusOnTab: true
        bottomMargin: 12
        spacing: 1
        currentIndex: -1
        model: pane.showsMarks ? pane.bookmarks : Book.contents
        Accessible.role: Accessible.List
        Accessible.name: pane.showsMarks ? qsTr("Bookmarks") : qsTr("Contents")
        Keys.onReturnPressed: currentItem?.go()
        Keys.onEnterPressed: currentItem?.go()
        Keys.onSpacePressed: currentItem?.go()

        function toCurrent() {
            if (!pane.showsMarks && Book.entry >= 0) {
                positionViewAtIndex(Book.entry, ListView.Contain);
            }
        }
        onVisibleChanged: Qt.callLater(toCurrent)

        delegate: Item {
            id: line
            required property int index
            required property var modelData
            readonly property bool here: !pane.showsMarks && index === Book.entry

            function go() {
                pane.chosen(modelData.section, modelData.at);
            }

            width: list.width
            height: words.implicitHeight + 16
            Accessible.role: Accessible.ListItem
            Accessible.name: modelData.title
            Accessible.selected: here
            Accessible.onPressAction: go()

            Rectangle {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                radius: UI.Style.radiusXs
                color: line.here ? UI.Style.surfaceSelected : hover.hovered ? UI.Style.surfaceHover : UI.Style.surfaceHoverClear
                Rectangle {
                    visible: list.activeFocus && list.currentIndex === line.index
                    anchors.fill: parent
                    radius: parent.radius
                    color: "transparent"
                    border.width: 2
                    border.color: UI.Style.accent
                }
            }
            HoverHandler {
                id: hover
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    list.currentIndex = line.index;
                    line.go();
                }
            }
            Column {
                id: words
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 20 + (pane.showsMarks ? 0 : Math.min(line.modelData.level, 4) * 12)
                anchors.rightMargin: pane.showsMarks ? 44 : 20
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2
                UI.Label {
                    width: parent.width
                    text: line.modelData.title.length > 0 ? line.modelData.title : qsTr("Bookmark")
                    size: 13
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    horizontalAlignment: Text.AlignLeft
                }
                UI.Label {
                    width: parent.width
                    // A page that starts with its chapter's title says it once.
                    visible: pane.showsMarks && text.length > 0 && !text.startsWith(line.modelData.title)
                    text: line.modelData.text ?? ""
                    size: 12
                    color: UI.Style.inkSubtle
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    horizontalAlignment: Text.AlignLeft
                }
            }
            ToolButton {
                visible: pane.showsMarks
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                implicitWidth: 28
                implicitHeight: 28
                iconName: "x"
                iconSize: 13
                tip: qsTr("Remove the bookmark")
                opacity: hover.hovered || activeFocus ? 1 : 0
                onClicked: Book.removeBookmark(line.index)
            }
        }
        T.ScrollBar.vertical: UI.ScrollBar {}
    }
}
