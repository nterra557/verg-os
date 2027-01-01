pragma Singleton

import QtQuick

QtObject {
    property bool any: false
    property int revision: 0
    property var services: []
    property bool ready: true
    property bool adding: false
    property var calls: []

    signal addProgress(string step, url url, string message, url folder)

    function add(kind) {
        calls.push(["add", kind]);
    }
    function addWithKey(id, secret) {
        calls.push(["addWithKey", id, secret]);
    }
    function rekey(udi, id, secret) {
        calls.push(["rekey", udi, id, secret]);
    }
    function cancelAdd() {
        calls.push(["cancelAdd"]);
    }

    function canAdd() {
        return ready;
    }
    function serviceName(kind) {
        return { onedrive: "OneDrive", drive: "Google Drive", dropbox: "Dropbox", nextcloud: "Nextcloud" }[kind] ?? "";
    }
    function logo(kind) {
        return "";
    }
}
