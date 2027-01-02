import QtQuick
import Vergos.Help

// One subject: its guides, in the website's order.
Page {
    id: page

    PageHeading {
        text: HelpStyle.subjectName(page.view.subject)
        bottomPadding: 8
    }
    Repeater {
        model: Guides.articles(page.view.subject)
        delegate: GuideRow {
            required property var modelData
            name: modelData.title
            about: modelData.summary
            onClicked: page.app.openGuide(modelData.article)
        }
    }
}
