import QtQuick
import QtQuick.Effects
import Vergos.UI as UI

// The front of a book, comic or document, in its own shape. A book without a
// picture gets a plain cover with its title and writer; a file whose pages
// can't be shown yet, a sheet of paper.
Item {
    id: cover

    property string source
    property string title
    property string author
    property string kind: "book"

    readonly property bool pictured: picture.status === Image.Ready
    // Its height for a width of one. Anything taller than a book is cut.
    readonly property real shape: pictured && picture.implicitWidth > 0 ? Math.min(1.5, picture.implicitHeight / picture.implicitWidth) : kind === "document" ? 1.41 : 1.5
    readonly property var cloth: [["#1f4b43", "#f4e9cf"], ["#7a2a1f", "#f6e3cf"], ["#e6dac6", "#4a2b3a"], ["#17466b", "#f3ead6"], ["#4a3a6b", "#efe6f7"], ["#5b4a1e", "#f7edd2"]]
    readonly property var colours: {
        let sum = 0;
        for (let i = 0; i < title.length; ++i) {
            sum = (sum * 31 + title.charCodeAt(i)) % 9973;
        }
        return cloth[sum % cloth.length];
    }

    UI.BoxShadow {
        anchors.fill: parent
        radius: 5
        blurMax: 18
        verticalOffset: 6
        color: Qt.rgba(0, 0, 0, 0.3)
        surfaceColor: "#000000"
        cutOut: true
    }

    Rectangle {
        anchors.fill: parent
        visible: !cover.pictured
        radius: 5
        color: cover.kind === "document" ? "#f6f6f4" : cover.kind === "comic" ? "#2a2d36" : cover.colours[0]

        Text {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Math.round(parent.width * 0.09)
            anchors.topMargin: Math.round(parent.height * 0.11)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            elide: Text.ElideRight
            maximumLineCount: 6
            text: cover.title
            textFormat: Text.PlainText
            font.family: "Literata"
            font.pixelSize: Math.max(8, Math.round(parent.width * 0.1))
            color: cover.kind === "document" ? "#3a3d44" : cover.kind === "comic" ? "#ffffff" : cover.colours[1]
        }
        Text {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Math.round(parent.width * 0.09)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            elide: Text.ElideRight
            maximumLineCount: 2
            text: cover.author
            textFormat: Text.PlainText
            font.family: UI.Style.fontFamily
            font.pixelSize: Math.max(7, Math.round(parent.width * 0.06))
            color: cover.colours[1]
        }
    }

    Rectangle {
        id: corners
        anchors.fill: parent
        radius: 5
        visible: false
        layer.enabled: true
    }
    Image {
        id: picture
        anchors.fill: parent
        source: cover.source
        asynchronous: true
        fillMode: Image.PreserveAspectCrop
        verticalAlignment: Image.AlignTop
        mipmap: true
        visible: false
    }
    MultiEffect {
        anchors.fill: parent
        visible: cover.pictured
        source: picture
        maskEnabled: true
        maskSource: corners
        maskThresholdMin: 0.5
        maskSpreadAtMin: 1
    }
}
