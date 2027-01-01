import QtQuick
import Vergos.Help
import Vergos.UI as UI

// A guide's text. One TextEdit holds all of it, so a selection can run from
// a heading through a table to the end; the panels, key caps and lines that
// GuideText finds places for are drawn behind it.
TextEdit {
    id: edit

    property alias guide: guide.content
    property bool rightToLeft: false
    property alias shows: guide.shows
    // Which of guide.hits is the one being looked at.
    property int hit: -1
    readonly property alias hits: guide.hits
    readonly property alias headings: guide.headings
    readonly property alias places: guide

    signal linkOpened(string address, Item from)
    signal showWanted(string section, Item from)
    // Something in the text has the focus: scroll to it.
    signal focusedAt(real top, real tall)
    // Keys the page scrolls with.
    signal keyPressed(var event)

    readOnly: true
    selectByMouse: true
    selectByKeyboard: true
    persistentSelection: true
    activeFocusOnTab: true
    textFormat: TextEdit.RichText
    wrapMode: TextEdit.WrapAtWordBoundaryOrAnywhere
    color: UI.Style.ink
    selectionColor: UI.Style.textSelection
    selectedTextColor: UI.Style.ink
    font.family: UI.Style.fontFamily
    font.pixelSize: UI.Style.px(14)
    font.letterSpacing: UI.Style.tracking(UI.Style.px(14))
    cursorVisible: false
    Accessible.role: Accessible.StaticText
    Accessible.readOnly: true

    // Not the TextEdit's own: that copies the colours of the theme with it.
    function copy(): void {
        guide.copy(selectionStart, selectionEnd);
    }
    function find(words: string): void {
        guide.find(words);
    }
    function headingTop(anchor: string): real {
        const found = guide.headings.find(h => h.anchor === anchor);
        return found ? found.y : -1;
    }

    onLinkActivated: address => linkOpened(address, edit)

    Keys.priority: Keys.BeforeItem
    Keys.onPressed: event => {
        if (event.matches(StandardKey.Copy)) {
            copy();
            event.accepted = true;
        } else if (menu.isMenuKey(event)) {
            menu.openAtCaret();
            event.accepted = true;
        } else {
            keyPressed(event);
        }
    }

    HoverHandler {
        cursorShape: edit.hoveredLink.length > 0 ? Qt.PointingHandCursor : Qt.IBeamCursor
    }
    UI.TextMenu {
        id: menu
    }

    GuideText {
        id: guide
        document: edit.textDocument
        width: edit.width
        rightToLeft: edit.rightToLeft
        size: UI.Style.px(14)
        family: UI.Style.fontFamily
        strong: UI.Style.weightSemiBold
        ink: UI.Style.ink
        muted: UI.Style.inkMuted
        link: UI.Style.accentText
    }

    Item {
        z: -1
        LayoutMirroring.enabled: false
        LayoutMirroring.childrenInherit: true

        Repeater {
            model: guide.panels
            delegate: Rectangle {
                required property var modelData
                readonly property string kind: modelData.kind
                readonly property color tone: kind === "caution" ? UI.Style.warning : kind === "danger" ? UI.Style.danger : kind === "tip" ? UI.Style.success : UI.Style.accentText
                x: modelData.x
                y: modelData.y
                width: modelData.width
                height: modelData.height
                radius: UI.Style.radiusSm
                color: kind === "code" ? UI.Style.surfaceSunken : UI.Style.surfaceRaised
                border.width: 1
                border.color: kind === "code" ? UI.Style.borderField : UI.Style.borderSubtle

                UI.Icon {
                    visible: parent.kind !== "code"
                    x: edit.rightToLeft ? parent.width - width - UI.Style.px(14) : UI.Style.px(14)
                    y: UI.Style.px(14)
                    size: UI.Style.px(18)
                    name: parent.kind === "caution" || parent.kind === "danger" ? "alert" : parent.kind === "tip" ? "star" : "info"
                    color: parent.tone
                }
            }
        }
        Repeater {
            model: guide.rules
            delegate: Rectangle {
                required property var modelData
                x: modelData.x
                y: modelData.y
                width: modelData.width
                height: 1
                color: modelData.head ? UI.Style.tone(0.14) : UI.Style.divider
            }
        }
        Repeater {
            model: guide.chips
            delegate: Rectangle {
                id: chip
                required property var modelData
                x: modelData.x
                y: modelData.y
                width: modelData.width
                height: modelData.height
                radius: modelData.key ? 5 : 4
                color: UI.Style.surfaceControl
                border.width: modelData.key ? 1 : 0
                border.color: UI.Style.tone(0.20)

                Rectangle {
                    visible: chip.modelData.key
                    x: 3
                    y: parent.height - 2
                    width: parent.width - 6
                    height: 1
                    color: parent.border.color
                }
            }
        }
        Repeater {
            model: guide.hits
            delegate: Item {
                id: found
                required property var modelData
                required property int index

                Repeater {
                    model: found.modelData.places
                    delegate: Rectangle {
                        required property var modelData
                        x: modelData.x - 1
                        y: modelData.y
                        width: modelData.width + 2
                        height: modelData.height
                        radius: 3
                        color: found.index === edit.hit ? UI.Style.accentAlpha(0.55, 0.45) : UI.Style.accentAlpha(0.24, 0.18)
                    }
                }
            }
        }
    }

    // Nothing is drawn for a heading here; it is for screen readers, which
    // go through a page by its headings.
    Repeater {
        model: guide.headings
        delegate: Item {
            required property var modelData
            x: modelData.x
            y: modelData.y
            width: modelData.width
            height: modelData.height
            Accessible.role: Accessible.Heading
            Accessible.name: modelData.text
        }
    }
    Repeater {
        model: guide.links
        delegate: Item {
            id: link
            required property var modelData
            x: modelData.x
            y: modelData.y
            width: modelData.width
            height: modelData.height
            activeFocusOnTab: true
            Accessible.role: Accessible.Link
            Accessible.name: modelData.text
            Accessible.focusable: true
            Accessible.onPressAction: edit.linkOpened(modelData.href, link)
            Keys.onReturnPressed: edit.linkOpened(modelData.href, link)
            Keys.onEnterPressed: edit.linkOpened(modelData.href, link)
            onActiveFocusChanged: if (activeFocus) edit.focusedAt(y, height)

            UI.FocusRing {
                visible: link.activeFocus
                targetRadius: 4
            }
        }
    }
    Repeater {
        model: guide.buttons
        delegate: UI.Button {
            required property var modelData
            x: edit.rightToLeft ? edit.width - width : 0
            y: modelData.y
            text: qsTr("Show me")
            onClicked: edit.showWanted(modelData.section, this)
        }
    }
    Repeater {
        model: guide.panels
        delegate: UI.IconButton {
            id: copyButton
            required property var modelData
            property bool copied: false
            visible: modelData.kind === "code"
            x: modelData.x + modelData.width - width - 5
            y: modelData.y + 5
            width: 30
            height: 30
            radius: UI.Style.radiusXs
            iconName: copied ? "checkmark" : "copy"
            iconSize: 14
            tip: copied ? qsTr("Copied") : qsTr("Copy")
            onClicked: {
                const at = edit.positionAt(modelData.x + 14, modelData.y + 16);
                guide.copy(at, at + modelData.text.length);
                copied = true;
                back.restart();
            }

            Timer {
                id: back
                interval: 2000
                onTriggered: copyButton.copied = false
            }
        }
    }
}
