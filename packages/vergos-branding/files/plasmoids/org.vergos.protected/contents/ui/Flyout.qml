pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import org.kde.ksvg as KSvg
import org.vergos.shell as Vergos
import Vergos.UI as UI

// The security drawer, built like quick settings: Plasma's theme draws the
// glass, and sizes come from the design's outer edge with the theme's frame
// margins taken off. An answer at the top, a card for each thing to decide
// about, then one list of everything else.
FocusScope {
    id: flyout

    required property var security

    // "" is the summary; "usb" lists the blocked devices, "ignored" is a
    // warning the person ignored.
    property string page: ""
    property string ignoredId: ""
    readonly property var ignoredArea: security.areas.find(a => a.id === ignoredId && a.ignored) ?? null
    // The list of what is fine, folded away while something needs doing.
    property bool unfolded: false

    KSvg.FrameSvgItem {
        id: frame
        imagePath: "dialogs/background"
        visible: false
    }

    readonly property real edgeLeft: frame.margins.left
    readonly property real edgeRight: frame.margins.right
    readonly property real edgeTop: frame.margins.top
    readonly property real edgeBottom: frame.margins.bottom

    readonly property real chromeHeight: 2 * Metrics.glassBorder + Metrics.pad + Metrics.sectionGap + Metrics.footerHeight
    // The room between the taskbar and the far edge of the screen, 14 px off
    // the taskbar as every pop-up sits and 12 px in from the edge.
    readonly property Item barButton: security.compactRepresentationItem
    readonly property real barHeight: Vergos.TaskbarStyle.vertical || !barButton || !barButton.Window.window ? 0 : barButton.Window.window.height
    readonly property real bodyRoom: barButton && barButton.Screen.height > 0
        ? Math.max(120, barButton.Screen.height - barHeight - 14 - 12 - chromeHeight) : Number.POSITIVE_INFINITY
    readonly property real naturalHeight: page === "usb" ? usbPage.implicitHeight : page === "ignored" ? ignoredPage.implicitHeight : summary.implicitHeight
    readonly property real bodyHeight: Math.min(bodyRoom, naturalHeight)
    readonly property real glassHeight: chromeHeight + bodyHeight

    readonly property real contentWidth: Metrics.flyoutWidth - edgeLeft - edgeRight
    readonly property real contentHeight: glassHeight - edgeTop - edgeBottom

    Layout.minimumWidth: contentWidth
    Layout.preferredWidth: contentWidth
    Layout.maximumWidth: contentWidth
    Layout.minimumHeight: contentHeight
    Layout.preferredHeight: contentHeight
    Layout.maximumHeight: contentHeight
    UI.NoPopupResize {}

    focus: true

    readonly property bool attention: security.level === "attention"

    readonly property int pending: security.pendingDevices.length
    readonly property bool deciding: attention || pending > 0
    readonly property string deviceTitle: security.areas.find(a => a.id === "devices")?.title ?? ""
    readonly property int cardCount: security.warnings.length + (pending > 0 ? 1 : 0)
    // What is ignored or not known can't be called fine.
    readonly property bool restIsFine: security.settled.every(a => !a.ignored && a.tone !== "unsure")

    readonly property string title: {
        switch (security.level) {
        case "checking": return qsTr("Checking your protection");
        case "attention": return security.plural(cardCount, qsTr("1 thing needs your attention"), qsTr("%1 things need your attention"));
        }
        if (pending > 0) {
            return security.areas.find(a => a.tone === "note").status;
        }
        return security.level === "unchecked" ? security.uncheckedTitle : qsTr("Nothing needs your attention");
    }

    readonly property string detail: {
        if (security.level === "checking") {
            return qsTr("This only takes a moment.");
        }
        // "Checked just now" would read as an update check that never
        // happened.
        if (security.level === "unchecked" && pending === 0) {
            return qsTr("Check now to see whether any security updates are waiting.");
        }
        const checked = qsTr("%1.").arg(security.checkedText());
        const ignored = security.ignoredCount;
        return deciding || ignored === 0 ? checked
            : security.plural(ignored, qsTr("You chose to ignore 1 thing."), qsTr("You chose to ignore %1 things.")) + " " + checked;
    }

    function open(what: string): void {
        if (what === "page:usb") {
            showPage("usb");
        } else {
            security.act(what);
        }
    }

    function openArea(area: var): void {
        if (area.ignored) {
            ignoredId = area.id;
            showPage("ignored");
        } else {
            open(area.run);
        }
    }

    function showPage(name: string): void {
        page = name;
        scroll.contentY = 0;
        if (Nav.keyboard) {
            Qt.callLater(() => (name === "usb" ? usbPage : ignoredPage).focusFirst());
        }
    }

    function devicesIfAsked(): void {
        if (security.devicesNext) {
            security.devicesNext = false;
            showDevices();
        }
    }

    // One blocked device is on the summary; several have their page.
    function showDevices(): void {
        if (pending > 1) {
            showPage("usb");
        } else {
            showSummary();
        }
    }

    Component.onCompleted: devicesIfAsked()

    onIgnoredAreaChanged: if (page === "ignored" && !ignoredArea) showSummary()

    function showSummary(): void {
        page = "";
        scroll.contentY = 0;
        flyout.forceActiveFocus();
    }

    Connections {
        target: flyout.security
        function onExpandedChanged() {
            if (flyout.security.expanded) {
                flyout.showSummary();
                flyout.unfolded = false;
                Nav.keyboard = false;
                flyout.forceActiveFocus();
                flyout.devicesIfAsked();
            }
        }
        function onDevicesRequested() {
            flyout.showDevices();
        }
        // The last one is on the summary.
        function onPendingDevicesChanged() {
            if (flyout.page === "usb" && flyout.security.pendingDevices.length < 2) {
                flyout.showSummary();
            }
        }
    }

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape) {
            if (page !== "") {
                showSummary();
            } else {
                security.expanded = false;
            }
            event.accepted = true;
            return;
        }
        if ([Qt.Key_Tab, Qt.Key_Backtab, Qt.Key_Up, Qt.Key_Down].indexOf(event.key) >= 0) {
            Nav.keyboard = true;
        }
        event.accepted = false;
    }

    HoverHandler {
        onPointChanged: Nav.keyboard = false
    }

    component AreaList: UI.Card {
        id: areas

        property alias model: rows.model

        Layout.fillWidth: true
        radius: UI.Style.radiusLg

        Column {
            width: parent.width

            Repeater {
                id: rows

                UI.ListRow {
                    id: row

                    required property var modelData

                    minHeight: 46
                    iconName: modelData.icon
                    title: modelData.title
                    wrapTitle: true
                    // The title keeps to one line before the words beside it
                    // move, whatever its length.
                    wrapBelow: 1000
                    status: modelData.word
                    statusSize: 13
                    statusByChevron: true
                    chevron: true
                    Accessible.description: qsTr("%1.").arg(modelData.word) + " " + qsTr("%1.").arg(modelData.status)
                    onClicked: flyout.openArea(modelData)

                    // The whole sentence, which the row has no room for.
                    UI.LazyTooltip {
                        target: row
                        text: row.modelData.status
                        shown: row.hovered || row.visualFocus
                    }
                }
            }
        }
    }

    UI.DrawerScroll {
        id: scroll
        x: Metrics.glassBorder - flyout.edgeLeft
        y: Metrics.glassBorder + Metrics.pad - flyout.edgeTop - inset
        width: Metrics.flyoutWidth - 2 * Metrics.glassBorder
        height: flyout.bodyHeight + 2 * inset
        naturalHeight: flyout.naturalHeight
        pad: Metrics.pad

        ColumnLayout {
            id: summary
            visible: flyout.page === ""
            width: parent.width
            spacing: Metrics.sectionGap

            UI.DrawerHeading {
                Layout.fillWidth: true
                title: flyout.title
                detail: flyout.detail

                ShieldGlyph {
                    anchors.fill: parent
                    mark: flyout.attention ? "bang" : flyout.security.level === "protected" ? "tick" : ""
                    color: flyout.attention ? UI.Style.warning : UI.Style.accent
                    strokeWidth: 1.7
                }
            }

            UI.ButtonBar {
                visible: flyout.security.level === "unchecked" && !flyout.deciding
                Layout.fillWidth: true

                UI.Button {
                    text: qsTr("Check now")
                    kind: "primary"
                    onClicked: flyout.open("updates")
                }
            }

            ColumnLayout {
                visible: flyout.deciding
                Layout.fillWidth: true
                spacing: 8

                Repeater {
                    model: flyout.security.warnings

                    ProblemCard {
                        id: problem
                        required property var modelData
                        iconName: modelData.icon
                        title: modelData.status
                        detail: modelData.why

                        UI.Button {
                            visible: problem.modelData.ignorable
                            text: qsTr("Ignore")
                            onClicked: flyout.open("ignore:" + problem.modelData.id)
                        }

                        UI.Button {
                            text: problem.modelData.action
                            kind: "primary"
                            onClicked: flyout.open(problem.modelData.run)
                        }
                    }
                }

                Repeater {
                    model: flyout.pending === 1 ? flyout.security.pendingDevices : []

                    DeviceCard {
                        required property var modelData
                        security: flyout.security
                        device: modelData
                    }
                }

                ProblemCard {
                    visible: flyout.pending > 1
                    iconName: "usb"
                    // The heading says how many unless it counts other things too.
                    title: flyout.attention ? qsTr("%1 USB devices are blocked").arg(flyout.pending) : flyout.deviceTitle
                    detail: qsTr("Only allow devices you recognise.")

                    UI.Button {
                        text: qsTr("Review")
                        kind: "primary"
                        onClicked: flyout.open("page:usb")
                    }
                }
            }

            // Everything else, one row that opens in place while there is
            // something to decide.
            UI.Card {
                visible: flyout.security.checked && flyout.deciding
                Layout.fillWidth: true
                radius: UI.Style.radiusLg

                UI.ListRow {
                    id: restRow
                    width: parent.width
                    minHeight: 46
                    iconName: flyout.restIsFine ? "check" : "list"
                    title: flyout.restIsFine ? qsTr("Everything else looks fine") : qsTr("Everything else")
                    wrapTitle: true
                    wrapBelow: 0
                    interactive: true
                    Accessible.checkable: true
                    Accessible.checked: flyout.unfolded
                    onClicked: {
                        flyout.unfolded = !flyout.unfolded;
                        scroll.showBelow(flyout.unfolded ? restRow : null);
                    }

                    UI.Icon {
                        name: "chevron-down"
                        size: 14
                        strokeWidth: 2
                        color: UI.Style.iconMuted
                        rotation: flyout.unfolded ? 180 : 0
                    }
                }
            }

            AreaList {
                visible: flyout.security.checked && (!flyout.deciding || flyout.unfolded)
                model: flyout.security.settled
            }
        }

        UsbPage {
            id: usbPage
            visible: flyout.page === "usb"
            width: parent.width
            security: flyout.security
            onBack: flyout.showSummary()
        }

        IgnoredPage {
            id: ignoredPage
            visible: flyout.page === "ignored"
            width: parent.width
            area: flyout.ignoredArea
            onBack: flyout.showSummary()
            onOpened: what => flyout.open(what)
        }
    }

    // The darker band along the foot, edge to edge inside the glass border,
    // as on quick settings.
    Rectangle {
        anchors.left: parent.left
        anchors.leftMargin: Metrics.glassBorder - flyout.edgeLeft
        anchors.right: parent.right
        anchors.rightMargin: Metrics.glassBorder - flyout.edgeRight
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Metrics.glassBorder - flyout.edgeBottom
        height: Metrics.footerHeight
        color: UI.Style.surfaceBand
        bottomLeftRadius: Metrics.frameRadius - Metrics.glassBorder
        bottomRightRadius: Metrics.frameRadius - Metrics.glassBorder

        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 1
            color: UI.Style.tone(0.08)
        }

        UI.LinkButton {
            // The link's text lines up with the content edge above it.
            anchors.left: parent.left
            anchors.leftMargin: Metrics.pad - 4
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Open Privacy and security")
            onClicked: flyout.security.openPrivacy()
        }
    }
}
