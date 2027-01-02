pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import org.kde.ksvg as KSvg
import org.vergos.shell as Vergos
import Vergos.UI as UI

// The updates drawer, built as the security drawer is: Plasma's theme draws
// the glass, and sizes come from the design's outer edge with the theme's
// frame margins taken off. What is happening at the top, one main button for
// it, then the list.
FocusScope {
    id: flyout

    required property var updates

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
    readonly property Item barButton: updates.compactRepresentationItem
    readonly property real barHeight: Vergos.TaskbarStyle.vertical || !barButton || !barButton.Window.window ? 0 : barButton.Window.window.height
    readonly property real bodyRoom: barButton && barButton.Screen.height > 0
        ? Math.max(120, barButton.Screen.height - barHeight - 14 - 12 - chromeHeight) : Number.POSITIVE_INFINITY
    readonly property real naturalHeight: summary.implicitHeight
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

    // Sand for what needs doing: a failed check, or updates waiting.
    readonly property bool attention: (updates.failed || updates.ready) && !updates.showPaused
    readonly property bool restart: updates.restartShown && !updates.showPaused
    readonly property bool warned: updates.failed && !updates.showPaused
    readonly property bool done: updates.phase === "current" && !updates.restartNeeded && !updates.showPaused
    // The Orbit ring while checking, downloading and installing, closing
    // into a tick at the end; up to date, the closed ring and tick, as on
    // Settings > Updates.
    readonly property bool moving: updates.busy || updates.finishing
    readonly property color iconColor: attention && !moving ? UI.Style.warning : UI.Style.accent

    readonly property string detail: {
        const u = updates;
        if (u.showPaused || u.phase === "error" || u.phase === "checking" || u.phase === "na" || !u.loaded) {
            return u.detail;
        }
        if (u.installing) {
            return u.byAuto || u.byBackground ? u.detail : qsTr("You can keep working.");
        }
        if (u.ready) {
            if (u.count === 1) {
                return u.detail;
            }
            const fixes = u.securityCount > 0 ? u.plural(u.securityCount, qsTr("1 is a security fix."), qsTr("%1 are security fixes.")) + " " : "";
            return fixes + qsTr("You can keep working while they install.");
        }
        if (restart) {
            return qsTr("Open apps are asked to save first.");
        }
        if (u.phase === "unchecked") {
            return u.detail;
        }
        return qsTr("%1.").arg(u.checkedText);
    }

    Connections {
        target: flyout.updates
        function onExpandedChanged() {
            if (flyout.updates.expanded) {
                flyout.forceActiveFocus();
            }
        }
    }

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape) {
            updates.expanded = false;
            event.accepted = true;
        }
    }

    UI.DrawerScroll {
        x: Metrics.glassBorder - flyout.edgeLeft
        y: Metrics.glassBorder + Metrics.pad - flyout.edgeTop - inset
        width: Metrics.flyoutWidth - 2 * Metrics.glassBorder
        height: flyout.bodyHeight + 2 * inset
        naturalHeight: flyout.naturalHeight
        pad: Metrics.pad

        ColumnLayout {
            id: summary
            width: parent.width
            spacing: Metrics.sectionGap

            // Opened by itself after a fresh install (main.qml, offered).
            UI.Label {
                visible: flyout.updates.offered
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: qsTr("Welcome to VERGOS. Updates came out after this copy was made, so it's worth installing them now. You can also do it later from this icon.")
                size: 13
            }

            UI.DrawerHeading {
                Layout.fillWidth: true
                title: flyout.updates.ready && !flyout.updates.showPaused ? flyout.updates.summary : flyout.updates.title
                detail: flyout.detail

                UI.Icon {
                    visible: !flyout.moving && !flyout.done && flyout.warned
                    anchors.centerIn: parent
                    name: "alert"
                    size: 34
                    strokeWidth: 1.7
                    color: flyout.iconColor
                }

                // The two arrows, as on the taskbar.
                UI.Glyph {
                    visible: !flyout.moving && !flyout.done && !flyout.warned
                    anchors.fill: parent
                    path: UpdateArrows.path
                    color: flyout.iconColor
                    strokeWidth: 1.7
                }

                UI.UpdateOrbit {
                    visible: flyout.moving || flyout.done
                    anchors.fill: parent
                    color: flyout.iconColor
                    stage: flyout.updates.installing ? flyout.updates.stage
                        : flyout.updates.phase === "checking" ? "checking"
                        : "done"
                    stageProgress: flyout.updates.installing ? flyout.updates.stageProgress : -1
                    running: flyout.updates.phase !== "installing" || flyout.updates.working
                    settled: !flyout.updates.ranHere
                }
            }

            // One main button for what is happening, none while it is busy.
            UI.ButtonBar {
                visible: flyout.updates.canCheck
                Layout.fillWidth: true

                UI.Button {
                    visible: flyout.restart
                    text: qsTr("Later")
                    onClicked: flyout.updates.expanded = false
                }

                UI.Button {
                    visible: flyout.restart
                    text: qsTr("Restart now")
                    kind: "primary"
                    onClicked: flyout.updates.restartNow()
                }

                UI.Button {
                    visible: !flyout.restart
                    text: flyout.updates.failed ? qsTr("Try again") : qsTr("Check now")
                    kind: flyout.updates.failed || flyout.updates.phase === "unchecked" ? "primary" : "secondary"
                    onClicked: flyout.updates.checkNow()
                }

                UI.Button {
                    visible: flyout.updates.ready
                    text: qsTr("Install")
                    kind: "primary"
                    onClicked: flyout.updates.install()
                }
            }

            UI.Card {
                Layout.fillWidth: true
                radius: UI.Style.radiusLg

                Column {
                    width: parent.width

                    UI.ListRow {
                        id: auto
                        readonly property bool on: flyout.updates.status.auto === "on"
                        visible: flyout.updates.status.auto !== undefined && flyout.updates.phase !== "na"
                        minHeight: 46
                        iconName: "shield"
                        title: qsTr("Automatic security updates")
                        wrapTitle: true
                        wrapBelow: 1000
                        status: on ? qsTr("On", "a protection") : qsTr("Off", "a protection")
                        statusSize: 13
                        statusByChevron: true
                        chevron: true
                        Accessible.description: qsTr("%1.").arg(status) + " " + qsTr("%1.").arg(tip.text)
                        onClicked: flyout.updates.openUpdates()

                        UI.LazyTooltip {
                            id: tip
                            target: auto
                            text: auto.on ? qsTr("Security fixes install by themselves") : qsTr("Off, security fixes wait for you")
                            shown: auto.hovered || auto.visualFocus
                        }
                    }

                    // What the builds installed here changed, with links to
                    // any new settings (Settings > Updates > What's new).
                    UI.ListRow {
                        minHeight: 46
                        iconName: "star"
                        title: qsTr("What's new")
                        chevron: true
                        onClicked: flyout.updates.openSettings("whatsnew")
                    }
                }
            }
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
            text: qsTr("Open Updates settings")
            onClicked: flyout.updates.openUpdates()
        }
    }
}
