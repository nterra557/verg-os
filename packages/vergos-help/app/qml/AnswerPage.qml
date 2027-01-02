import QtQuick
import Vergos.Help
import Vergos.UI as UI

// What a question found: the answer itself when it is sure, with what else
// it could have meant; a few guides that might help when it isn't; or that
// there is no answer. Also a single answer picked from those.
Page {
    id: page

    readonly property var answer: view.answer ?? null
    readonly property string level: answer ? answer.level : "sure"
    readonly property var results: answer ? answer.results ?? [] : []
    readonly property var result: view.result ?? (level === "sure" ? results[0] ?? null : null)
    readonly property var others: level === "sure" ? results.slice(1, 4) : results.slice(0, 3)

    readonly property bool unsure: answer !== null && result === null

    // Only the English answers know a page's title, so others name Settings.
    function openName(r: var): string {
        if (r.page) {
            return r.kind === "page" ? r.title : r.pageTitle || Launcher.appName("org.vergos.settings");
        }
        return Launcher.appName(r.app);
    }
    function whereOf(r: var): string {
        return (r.where !== r.title && r.where) || (r.article ? HelpStyle.subjectName(r.article.split("/")[0]) : "");
    }

    PageHeading {
        text: page.result ? page.result.title : page.others.length > 0 ? qsTr("These might help") : qsTr("I don't have an answer for that")
        bottomPadding: page.result || page.others.length === 0 ? 4 : 8
    }
    UI.Label {
        width: parent.width
        visible: text.length > 0
        text: page.result ? page.whereOf(page.result) : page.others.length === 0 ? qsTr("Try saying it another way, or in fewer words.") : ""
        color: UI.Style.inkMuted
        horizontalAlignment: Text.AlignLeft
        wrapMode: Text.Wrap
        bottomPadding: 14
    }

    Prose {
        x: page.app.mirrored ? parent.width - width : 0
        visible: page.result !== null && (page.result.steps ?? "").length > 0
        width: Math.min(parent.width, UI.Style.px(660))
        rightToLeft: Guides.rightToLeft()
        guide: visible ? Guides.content(page.result.steps) : undefined
        onLinkOpened: (address, from) => page.app.follow(address, page.result.article ?? "", from)
        onFocusedAt: (top, tall) => page.reveal(this, top, tall)
        onKeyPressed: event => event.accepted = page.scrollKey(event)
    }
    Flow {
        width: parent.width
        topPadding: 14
        spacing: 8
        visible: page.result !== null && (showButton.wanted || openButton.wanted)

        UI.Button {
            id: showButton
            readonly property bool wanted: page.result !== null && page.result.show === true && Launcher.canOpen(page.result.page ?? "", page.result.app ?? "")
            visible: wanted
            kind: "primary"
            text: qsTr("Show me")
            onClicked: Launcher.show(page.result.id, page.result.page ?? "", page.result.app ?? "", this)
        }
        UI.Button {
            id: openButton
            readonly property string name: page.result ? page.openName(page.result) : ""
            readonly property bool wanted: name.length > 0 && Launcher.canOpen(page.result.page ?? "", page.result.app ?? "")
            visible: wanted
            kind: showButton.wanted ? "secondary" : "primary"
            accessKeys: false
            text: qsTr("Open %1").arg(name)
            onClicked: page.result.page ? Launcher.openPage(page.result.page, this) : Launcher.openApp(page.result.app, this)
        }
    }
    Item {
        width: 1
        height: 10
        visible: fullGuide.visible
    }
    UI.LinkButton {
        id: fullGuide
        // In line with the text above, whatever the button keeps round itself.
        x: page.app.mirrored ? parent.width - width + 4 : -4
        visible: page.result !== null && (page.result.article ?? "").length > 0 && Guides.exists(page.result.article)
        size: 14
        text: visible ? qsTr("The full guide, %1").arg(Guides.title(page.result.article)) : ""
        onClicked: page.app.openGuide(page.result.article + (page.result.anchor ? "#" + page.result.anchor : ""))
        Keys.onReturnPressed: click()
        Keys.onEnterPressed: click()
    }

    PageHeading {
        section: true
        visible: page.result !== null && page.others.length > 0
        text: qsTr("Or did you mean")
    }
    Repeater {
        model: page.others
        delegate: GuideRow {
            required property var modelData
            name: modelData.title
            about: page.whereOf(modelData)
            onClicked: page.app.openResult(modelData)
        }
    }

    // Where to go when no guide has it. What was asked isn't passed on: that
    // is for the person to write.
    PageHeading {
        section: true
        visible: page.unsure
        text: qsTr("Not what you were looking for?")
    }
    GuideRow {
        visible: page.unsure && Launcher.canOpen("", "org.vergos.report")
        name: qsTr("Something isn't working")
        about: qsTr("Report a problem, and choose what to send")
        onClicked: Launcher.openApp("org.vergos.report", this)
    }
    GuideRow {
        visible: page.unsure
        name: qsTr("Ask a question or suggest a feature")
        about: qsTr("Discussions on GitHub, where you can also see what others have asked for")
        onClicked: Launcher.openLink("https://github.com/vergos/vergos/discussions", this)
    }
}
