import QtQuick
import QtQuick.Layouts
import Vergos.Store
import Vergos.UI as UI

// VERGOS (board 13.11): the apps we make, from the curated file's "vergos"
// list. Four of them take turns in the banner, the everyday ones and the
// two for downtime have cards, and every one of them is in the list at the
// bottom. All of them lead to the app's page, to remove it or put it back.
PageFlick {
    id: page

    property var store
    property string arg
    property string kind

    readonly property var keys: Catalog.catalogRevision >= 0 ? Catalog.vergosApps().filter(k => !!Catalog.app(k)) : []
    readonly property int installed: Catalog.stateRevision >= 0 ? keys.filter(k => Catalog.app(k).installed).length : 0
    readonly property int across: width >= 960 ? 4 : width >= 700 ? 3 : 2

    // The keys given that this PC's catalogue has, in this order.
    function known(wanted) {
        return wanted.filter(k => keys.indexOf(k) >= 0);
    }

    readonly property var features: [
        {
            label: qsTr("Office"),
            keys: ["org.vergos.write", "org.vergos.tables", "org.vergos.slides"],
            colour: "#2b2754",
            title: qsTr("Your Office files, opened properly"),
            body: qsTr("Write, Tables and Slides open Word, Excel and PowerPoint files and save them back the way they came. No account and no subscription."),
            shot: "qrc:/qt/qml/Vergos/Store/data/showcase/write.webp"
        },
        {
            label: "",
            keys: ["org.vergos.remote"],
            colour: "#3a2914",
            title: qsTr("Every server and PC you look after"),
            body: qsTr("Remote Desktop and SSH in one window, with terminals, desktops, keys and file copies side by side."),
            shot: "qrc:/qt/qml/Vergos/Store/data/showcase/remote.webp"
        },
        {
            label: "",
            keys: ["org.vergos.cooler"],
            colour: "#0e2a3d",
            title: qsTr("Your Kraken, run from VERGOS"),
            body: qsTr("Pick a face for the cooler's screen, set the pump and fans, and keep an eye on temperatures. No vendor app needed."),
            shot: "qrc:/qt/qml/Vergos/Store/data/showcase/cooler.webp"
        },
        {
            label: "",
            keys: ["io.vergos.ganger"],
            colour: "#271d48",
            title: qsTr("Coding agents, kept on a short lead"),
            body: qsTr("Plan a goal, split it into jobs and let agents work through them in a sandbox that blocks every connection you haven't allowed. In beta."),
            shot: "qrc:/qt/qml/Vergos/Store/data/showcase/ganger.webp"
        }
    ].filter(f => known(f.keys).length > 0)

    spacing: 0

    component Heading: PageTitle {
        titleSize: 20
        titleWeight: UI.Style.weightSemiBold
        Layout.topMargin: 34
        Layout.bottomMargin: 14
    }

    PageTitle {
        Layout.bottomMargin: 20
        title: "VERGOS"
        subtitle: qsTr("The apps we make. Free, built in, and yours to remove or put back.")
        subtitleSize: 14.5
        subtitleColor: UI.Style.inkAlpha(0.66, 0.70)

        UI.Label {
            visible: page.keys.length > 0
            text: page.installed === page.keys.length ? qsTr("%1 apps, all installed").arg(page.keys.length)
                : qsTr("%1 of %2 installed").arg(page.installed).arg(page.keys.length)
            size: 13
            color: UI.Style.inkAlpha(0.55, 0.62)
        }
    }

    FeatureBanner {
        id: banner
        Layout.fillWidth: true
        visible: page.features.length > 0
        features: page.features
        onActivated: key => page.store.openApp(key)
    }

    Flow {
        id: tabs
        Layout.fillWidth: true
        Layout.topMargin: 12
        spacing: 8
        Accessible.role: Accessible.Grouping
        Accessible.name: qsTr("Featured")

        Repeater {
            model: page.features

            FeatureTab {
                required property var modelData
                required property int index
                readonly property var app: Catalog.app(modelData.keys[0])
                text: modelData.label.length > 0 ? modelData.label : app ? app.name : ""
                iconSource: app ? app.iconSource : ""
                selected: index === banner.current
                onClicked: banner.current = index
            }
        }
    }

    Heading {
        title: qsTr("Everyday")
    }

    GridLayout {
        Layout.fillWidth: true
        columns: page.across
        columnSpacing: 12
        rowSpacing: 12
        uniformCellWidths: true

        Repeater {
            model: page.known(["org.vergos.mail", "org.vergos.pdf", "org.vergos.screenshot", "org.vergos.notes",
                               "org.vergos.backup", "org.vergos.archive", "org.vergos.voice", "org.vergos.camera", "org.vergos.pictures", "org.vergos.disks"])

            OwnAppCard {
                required property string modelData
                Layout.fillWidth: true
                Layout.fillHeight: true
                appKey: modelData
                onActivated: key => page.store.openApp(key)
            }
        }
    }

    Heading {
        title: qsTr("For downtime")
    }

    GridLayout {
        Layout.fillWidth: true
        columns: page.width >= 860 ? 2 : 1
        columnSpacing: 12
        rowSpacing: 12
        uniformCellWidths: true

        Repeater {
            model: [
                { key: "org.vergos.games", colour: "#0f2d2b", body: qsTr("Every launcher's games in one library, so there's no hunting through Steam, Epic and the rest.") },
                { key: "org.vergos.music", colour: "#3a1630", body: qsTr("Plays your own music files, with no streaming account and no ads.") }
            ].filter(c => page.known([c.key]).length > 0)

            OwnAppWide {
                required property var modelData
                Layout.fillWidth: true
                Layout.fillHeight: true
                appKey: modelData.key
                body: modelData.body
                color: modelData.colour
                onActivated: key => page.store.openApp(key)
            }
        }
    }

    Heading {
        title: qsTr("All %1 apps").arg(page.keys.length)

        UI.Label {
            width: Math.min(implicitWidth, tabs.width)
            text: qsTr("Remove any of them from its page. Your files stay.")
            wrapMode: Text.Wrap
            elide: Text.ElideNone
            size: 13
            color: UI.Style.inkAlpha(0.50, 0.58)
        }
    }

    GridLayout {
        Layout.fillWidth: true
        Layout.bottomMargin: 8
        columns: page.across
        columnSpacing: 8
        rowSpacing: 2
        uniformCellWidths: true

        Repeater {
            model: page.keys

            OwnAppRow {
                required property string modelData
                Layout.fillWidth: true
                appKey: modelData
                onActivated: key => page.store.openApp(key)
            }
        }
    }
}
