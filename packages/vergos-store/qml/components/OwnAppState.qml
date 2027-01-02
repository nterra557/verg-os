import QtQml
import Vergos.Store

// How one of VERGOS's own apps stands, for the parts of the VERGOS page
// that show it.
QtObject {
    property string appKey
    readonly property var app: Catalog.catalogRevision >= 0 ? Catalog.app(appKey) : null
    readonly property bool installed: Catalog.stateRevision >= 0 && !!app && app.installed
    readonly property bool working: Catalog.stateRevision >= 0 && !!app && (app.busy || app.queued)
    // One that does not come with VERGOS was never removed, so it is
    // offered with Install.
    readonly property bool optional: Catalog.catalogRevision >= 0 && Catalog.isOptional(appKey)
    readonly property string getLabel: optional ? qsTr("Install") : qsTr("Reinstall")
    readonly property real bytes: Catalog.stateRevision >= 0 && app ? Catalog.appSize(appKey) : -1
    readonly property string sizeText: Catalog.sizeText(bytes)
    // The size, or whatever matters more just now.
    readonly property string line: !app ? ""
        : app.statusLine.length > 0 ? app.statusLine
        : working ? (app.action === "remove" ? qsTr("Uninstalling") : installed ? qsTr("Updating") : optional ? qsTr("Installing") : qsTr("Reinstalling"))
        : sizeText
    readonly property string listLine: app && !installed && !working && app.statusLine.length === 0 ? (optional ? qsTr("Not installed") : qsTr("Removed")) : line
}
