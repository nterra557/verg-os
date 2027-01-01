import QtQuick
import QtQuick.Controls.Basic
import Vergos.UI as UI

// Who a new message goes to.
Item {
    id: pane

    property bool slim: false
    property int waiting: 0
    signal back()
    signal picked(string number, string name)
    signal personPicked(string service, string person, string name)

    function begin(): void {
        field.clear();
        Phone.refreshContacts();
        field.forceActiveFocus();
    }

    readonly property string words: field.text.trim()
    readonly property var shown: {
        const wanted = words.toLowerCase();
        const digits = words.replace(/[\s().-]/g, "");
        const all = [];
        for (const person of Phone.contacts) {
            if (person.service) {
                if (wanted.length === 0 || person.name.toLowerCase().includes(wanted)
                        || digits.length > 0 && Phone.looksLikeNumber(digits) && (person.number ?? "").includes(digits)) {
                    all.push(person);
                }
                continue;
            }
            for (const number of person.numbers) {
                if (wanted.length === 0 || person.name.toLowerCase().includes(wanted)
                        || digits.length > 0 && Phone.looksLikeNumber(digits) && number.replace(/[\s().-]/g, "").includes(digits)) {
                    all.push({ name: person.name, number: number });
                }
            }
        }
        if (!all.some(p => !p.service) && Phone.looksLikeNumber(words)) {
            all.push({ name: qsTr("Text %1").arg(words), number: words, adding: true });
        }
        return all.slice(0, 200);
    }
    function pick(person: var): void {
        if (person.service) {
            pane.personPicked(person.service, person.id, person.name);
            return;
        }
        pane.picked(person.number, person.adding ? "" : person.name);
    }

    PaneHead {
        id: head
        width: parent.width
        slim: pane.slim
        waiting: pane.waiting
        title: qsTr("New message")
        onBack: pane.back()
    }

    Item {
        id: to
        anchors.top: head.bottom
        width: parent.width
        height: field.height + 24
        UI.Label {
            id: label
            x: 16
            y: 14
            height: field.height
            text: qsTr("To")
        }
        UI.TextField {
            id: field
            anchors.left: label.right
            anchors.leftMargin: 10
            anchors.right: parent.right
            anchors.rightMargin: 16
            y: 14
            height: 34
            placeholderText: qsTr("Name or number")
            accessibleName: qsTr("To")
            onAccepted: if (pane.shown.length > 0) pane.pick(pane.shown[0])
            Keys.onDownPressed: list.forceActiveFocus()
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: UI.Style.divider
        }
    }

    ListView {
        id: list
        anchors.top: to.bottom
        anchors.bottom: parent.bottom
        x: 8
        width: parent.width - 16
        topMargin: 6
        bottomMargin: 6
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: true
        ScrollBar.vertical: UI.ScrollBar {}
        model: pane.shown
        delegate: ConversationRow {
            required property var modelData
            width: list.width
            name: modelData.name
            nameWords: modelData.adding ? "" : pane.words
            detail: modelData.adding ? "" : modelData.service ? Phone.services.find(s => s.id === modelData.service)?.title ?? "" : modelData.number
            service: modelData.service ?? ""
            photo: modelData.photo ?? ""
            adding: modelData.adding === true
            onClicked: pane.pick(modelData)
        }
        UI.Label {
            visible: list.count === 0
            x: 10
            y: 10
            width: parent.width - 20
            wrapMode: Text.Wrap
            size: 12.5
            color: Look.sub
            text: pane.words.length > 0 ? qsTr("No one by that name") : qsTr("Type a number. Names show here once VERGOS Link on your phone is allowed to read your contacts.")
        }
    }
}
