import QtQuick
import Vergos.Help
import Vergos.UI as UI

// One guide, all of it.
Page {
    id: page

    readonly property var guide: Guides.open(view.article)
    readonly property var showTopics: Launcher.sections(view.article)
    property alias prose: prose
    readonly property string backText: app.backText(guide.subject ?? "")

    function goTo(anchor: string): void {
        const top = prose.headingTop(anchor);
        if (top >= 0) {
            scrollTo(prose.mapToItem(contentItem, 0, top).y - 14);
        }
    }

    // The heading an address or a link named, or where the page was left.
    // The text is laid out by now, but not yet at its width.
    Component.onCompleted: Qt.callLater(() => Qt.callLater(place))
    property bool placed: false
    function place(): void {
        placed = true;
        if (view.scroll > 0) {
            scrollTo(view.scroll);
        } else if (view.anchor) {
            goTo(Guides.heading(view.article, view.anchor));
        }
    }

    BackLink {
        x: page.app.mirrored ? parent.width - width : 0
        text: page.backText
        onClicked: page.app.back(page.guide.subject)
    }
    PageHeading {
        text: page.guide.title ?? ""
        topPadding: 6
        bottomPadding: 12
    }
    Prose {
        id: prose
        x: page.app.mirrored ? parent.width - width : 0
        width: Math.min(parent.width, UI.Style.px(660))
        rightToLeft: page.guide.rightToLeft ?? false
        guide: page.guide.content
        focus: true
        shows: Object.keys(page.showTopics)
        onLinkOpened: (address, from) => page.app.follow(address, page.view.article, from)
        onShowWanted: (section, from) => Launcher.showTopic(page.showTopics[section], from)
        onFocusedAt: (top, tall) => page.reveal(prose, top, tall)
        onKeyPressed: event => event.accepted = page.scrollKey(event)
    }
}
