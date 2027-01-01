import QtQuick
import QtQuick.Layouts
import Vergos.Pictures
import Vergos.UI as UI

// What is on a phone, a camera or a card and not on this PC yet.
FocusScope {
    id: page

    property Importer importer
    property bool narrow: false

    signal folderRequested()
    signal closed()

    readonly property bool ready: importer && importer.stage === "ready"
    readonly property bool copying: importer && importer.stage === "copying"

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        PhotoPage {
            id: photos
            Layout.fillWidth: true
            Layout.fillHeight: true
            focus: true
            enabled: !page.copying
            opacity: page.copying ? 0.55 : 1
            source: page.importer
            choosing: true
            showHearts: false
            months: false
            rowHeight: 150
            maxHeight: 190
            sides: page.narrow ? 18 : 28
            onOpened: index => page.importer.toggle(index)

            RowLayout {
                width: parent.width
                spacing: 10

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    UI.Label {
                        Layout.fillWidth: true
                        text: page.importer ? page.importer.name : ""
                        size: 25
                        font.weight: UI.Style.weightMedium
                        elide: Text.ElideRight
                        horizontalAlignment: Text.AlignLeft
                        Accessible.role: Accessible.Heading
                    }
                    UI.Label {
                        visible: page.ready && page.importer.count > 0
                        Layout.fillWidth: true
                        size: 13
                        wrapMode: Text.Wrap
                        horizontalAlignment: Text.AlignLeft
                        color: UI.Style.inkMuted
                        text: {
                            if (!page.importer) {
                                return "";
                            }
                            const n = page.importer.count;
                            const fresh = page.importer.films ? (n === 1 ? qsTr("1 picture or video you haven't imported yet.") : qsTr("%n pictures and videos you haven't imported yet.", "", n))
                                : n === 1 ? qsTr("1 picture you haven't imported yet.") : qsTr("%n pictures you haven't imported yet.", "", n);
                            return page.importer.known > 0 ? qsTr("%1 %2", "two sentences").arg(fresh).arg(page.importer.known === 1 ? qsTr("The other one is already on this PC.") : qsTr("The other %n are already on this PC.", "", page.importer.known)) : fresh;
                        }
                    }
                }
                UI.Button {
                    Layout.alignment: Qt.AlignTop
                    visible: page.ready && page.importer.count > 0
                    text: page.importer && page.importer.selectedCount === page.importer.count ? qsTr("Select none") : qsTr("Select all")
                    onClicked: {
                        if (page.importer.selectedCount === page.importer.count) {
                            page.importer.clearSelection();
                        } else {
                            page.importer.selectAll();
                        }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: foot.implicitHeight + 28
            visible: page.importer && page.importer.count > 0 && (page.ready || page.copying)
            color: Look.sideShade

            Rectangle {
                width: parent.width
                height: 1
                color: UI.Style.divider
            }
            GridLayout {
                id: foot
                x: page.narrow ? 18 : 28
                y: 14
                width: parent.width - x * 2
                columns: page.narrow ? 1 : 2
                columnSpacing: 20
                rowSpacing: 12

                ColumnLayout {
                    visible: !page.copying
                    Layout.fillWidth: true
                    spacing: 7

                    Row {
                        spacing: 0
                        // One sentence with its place as a link, in the
                        // order each language puts them.
                        readonly property var parts: qsTr("Into %1").split("%1")
                        UI.Label {
                            anchors.verticalCenter: parent.verticalCenter
                            text: parent.parts[0] ?? ""
                            size: 13.5
                        }
                        UI.LinkButton {
                            anchors.verticalCenter: parent.verticalCenter
                            text: page.importer ? page.importer.folderText : ""
                            onClicked: page.folderRequested()
                        }
                        UI.Label {
                            anchors.verticalCenter: parent.verticalCenter
                            text: parent.parts[1] ?? ""
                            size: 13.5
                        }
                    }
                    UI.CheckBox {
                        id: afterwards
                        Layout.fillWidth: true
                        visible: page.importer && page.importer.canDelete
                        text: qsTr("Delete them from the camera once they are safely copied")
                    }
                }
                ColumnLayout {
                    visible: page.copying
                    Layout.fillWidth: true
                    spacing: 8
                    UI.Label {
                        Layout.fillWidth: true
                        text: page.importer ? qsTr("Copied %1 of %2. Leave it plugged in.").arg(Number(page.importer.done).toLocaleString(Qt.locale(), "f", 0)).arg(Number(page.importer.wanted).toLocaleString(Qt.locale(), "f", 0)) : ""
                        wrapMode: Text.Wrap
                        horizontalAlignment: Text.AlignLeft
                    }
                    UI.ProgressBar {
                        Layout.fillWidth: true
                        from: 0
                        to: page.importer ? Math.max(1, page.importer.wanted) : 1
                        value: page.importer ? page.importer.done : 0
                    }
                }
                UI.Button {
                    Layout.alignment: page.narrow ? Qt.AlignLeft : Qt.AlignRight | Qt.AlignVCenter
                    Layout.fillWidth: page.narrow
                    kind: page.copying ? "secondary" : "primary"
                    enabled: page.copying || (page.importer && page.importer.selectedCount > 0)
                    text: page.copying ? qsTr("Stop")
                        : page.importer && page.importer.films ? (page.importer.selectedCount === 1 ? qsTr("Import 1 item") : qsTr("Import %n items", "", page.importer.selectedCount))
                        : page.importer && page.importer.selectedCount === 1 ? qsTr("Import 1 picture") : qsTr("Import %n pictures", "", page.importer ? page.importer.selectedCount : 0)
                    onClicked: {
                        if (page.copying) {
                            page.importer.stop();
                        } else {
                            page.importer.start(afterwards.visible && afterwards.checked);
                        }
                    }
                }
            }
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(440, parent.width - 56)
        visible: page.importer && page.importer.count === 0
        spacing: 8

        UI.Spinner {
            visible: page.importer && page.importer.stage === "looking"
            Layout.alignment: Qt.AlignHCenter
            Layout.bottomMargin: 6
            size: 28
        }
        UI.Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            size: 16
            font.weight: UI.Style.weightMedium
            text: !page.importer ? "" : page.importer.stage === "looking" ? qsTr("Looking for new pictures")
                : page.importer.stage === "failed" ? qsTr("The pictures can't be read yet")
                : page.importer.known > 0 ? qsTr("Everything is already on this PC") : qsTr("No pictures on this device")
        }
        UI.Label {
            visible: text.length > 0
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: UI.Style.inkMuted
            text: page.importer ? page.importer.problem : ""
        }
        UI.Button {
            visible: page.importer && page.importer.stage === "failed"
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 6
            text: qsTr("Try again")
            onClicked: page.importer.look()
        }
    }
}
