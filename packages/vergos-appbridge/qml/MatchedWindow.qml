import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import QtQuick.Window
import Vergos.AppBridge
import Vergos.UI as UI

// In front of a file that matches known malware. Moving it to the trash is
// one press. Opening it takes three on purpose (show the way, tick, press),
// but it is always there: some people want such a file for good reasons, and
// it is their PC.
Window {
    id: root

    property string backdrop
    readonly property bool preview: backdrop.length > 0
    readonly property int margin: 100
    readonly property int dialogWidth: 520
    property bool overriding: false

    readonly property int wantedWidth: preview ? 1440 : dialogWidth + margin * 2
    readonly property int wantedHeight: preview ? 900 : dialog.height + margin * 2 + 40
    width: wantedWidth
    height: wantedHeight
    onWantedWidthChanged: holdSize()
    onWantedHeightChanged: holdSize()

    // As Main.qml: held to the size the card needs, the limit in the way
    // moving first.
    function holdSize(): void {
        if (wantedWidth >= maximumWidth) {
            maximumWidth = wantedWidth;
            width = wantedWidth;
            minimumWidth = wantedWidth;
        } else {
            minimumWidth = wantedWidth;
            width = wantedWidth;
            maximumWidth = wantedWidth;
        }
        if (wantedHeight >= maximumHeight) {
            maximumHeight = wantedHeight;
            height = wantedHeight;
            minimumHeight = wantedHeight;
        } else {
            minimumHeight = wantedHeight;
            height = wantedHeight;
            maximumHeight = wantedHeight;
        }
    }
    visible: true
    color: preview ? UI.Style.lakeNavy : "transparent"
    flags: Qt.Window | Qt.FramelessWindowHint
    title: heading.text

    function updateRegion() {
        if (!preview) {
            FileCheck.setDialogGeometry(root, Qt.rect(dialog.x, dialog.y, dialog.width, dialog.height), UI.Style.radiusDialog);
        }
    }

    Component.onCompleted: {
        holdSize();
        updateRegion();
    }

    Connections {
        target: FileCheck
        function onCleared() {
            root.close();
        }
    }

    Shortcut {
        sequence: "Escape"
        onActivated: FileCheck.close()
    }

    Item {
        id: desktop
        anchors.fill: parent
        visible: root.preview

        Image {
            readonly property real fit: implicitWidth > 0 ? Math.max(parent.width / implicitWidth, parent.height / implicitHeight) : 1
            width: implicitWidth * fit
            height: implicitHeight * fit
            x: (parent.width - width) / 2
            y: (parent.height - height) * 0.45
            source: root.backdrop
        }

        Rectangle {
            anchors.fill: parent
            color: UI.Style.scrim
        }
    }

    Item {
        id: dialogMask
        anchors.fill: parent
        visible: false
        layer.enabled: root.preview

        Rectangle {
            x: dialog.x
            y: dialog.y
            width: dialog.width
            height: dialog.height
            radius: UI.Style.radiusDialog
        }
    }

    MultiEffect {
        visible: root.preview
        anchors.fill: desktop
        source: desktop
        blurEnabled: true
        blur: 1.0
        blurMax: 64
        saturation: 0.4
        autoPaddingEnabled: false
        maskEnabled: true
        maskSource: dialogMask
    }

    UI.BoxShadow {
        x: dialog.x
        y: dialog.y
        width: dialog.width
        height: dialog.height
        radius: UI.Style.radiusDialog
        surfaceColor: UI.Style.shadowMenu
        cutOut: true
        color: UI.Style.shadowMenu
        blur: 1.0
        blurMax: 64
        verticalOffset: 40
    }

    UI.Glass {
        id: dialog

        level: "dialog"
        shadow: false
        x: root.preview ? (root.width - width) / 2 : root.margin
        y: root.preview ? 56 : root.margin - 20
        width: root.dialogWidth
        height: body.y + body.implicitHeight + 20
        border.color: UI.Style.borderDialog
        Accessible.role: Accessible.Dialog
        Accessible.name: root.title
        onHeightChanged: root.updateRegion()

        ColumnLayout {
            id: body
            x: 24
            y: 24
            width: parent.width - 48
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                DragHandler {
                    target: null
                    onActiveChanged: if (active && !root.preview) root.startSystemMove()
                }

                UI.Icon {
                    Layout.alignment: Qt.AlignTop
                    name: "alert"
                    size: 24
                    strokeWidth: 2
                    color: UI.Style.danger
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4

                    UI.Label {
                        id: heading
                        Layout.fillWidth: true
                        size: 18
                        font.weight: UI.Style.weightSemiBold
                        wrapMode: Text.WordWrap
                        text: qsTr("This file matches known malware")
                        Accessible.role: Accessible.Heading
                    }

                    UI.Label {
                        Layout.fillWidth: true
                        text: qsTr("It has not been opened.")
                        size: 13
                        wrapMode: Text.WordWrap
                        color: UI.Style.inkMuted
                    }
                }
            }

            UI.Card {
                Layout.fillWidth: true
                Layout.topMargin: 16

                contentItem: ColumnLayout {
                    spacing: 0

                    Repeater {
                        model: [
                            { label: qsTr("File"), value: FileCheck.fileName },
                            { label: qsTr("Folder"), value: FileCheck.folder },
                            { label: qsTr("Matches"), value: FileCheck.name },
                            { label: qsTr("Described by"), value: FileCheck.author }
                        ].filter(fact => fact.value.length > 0)

                        ColumnLayout {
                            id: fact
                            required property var modelData
                            required property int index
                            Layout.fillWidth: true
                            spacing: 1

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 1
                                visible: fact.index > 0
                                color: UI.Style.divider
                            }

                            UI.Label {
                                Layout.fillWidth: true
                                Layout.leftMargin: 16
                                Layout.rightMargin: 16
                                Layout.topMargin: 10
                                text: fact.modelData.label
                                size: 12
                                color: UI.Style.inkMuted
                            }

                            UI.Label {
                                Layout.fillWidth: true
                                Layout.leftMargin: 16
                                Layout.rightMargin: 16
                                Layout.bottomMargin: 10
                                text: fact.modelData.value
                                textFormat: Text.PlainText
                                wrapMode: Text.Wrap
                                maximumLineCount: 3
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 17
                visible: root.overriding
                spacing: 16

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 0

                    UI.CheckBox {
                        id: sure
                        Layout.fillWidth: true
                        text: qsTr("I know what this file is and I want to open it")
                        // The box's own words stay on one line.
                        Component.onCompleted: {
                            contentItem.wrapMode = Text.WordWrap;
                            contentItem.elide = Text.ElideNone;
                        }
                    }

                    UI.Label {
                        Layout.fillWidth: true
                        Layout.leftMargin: 30
                        text: qsTr("It is added to Files you allowed, so it will not ask again.")
                        size: 12
                        color: UI.Style.inkMuted
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                    }
                }

                UI.Button {
                    enabled: sure.checked
                    text: qsTr("Open anyway")
                    onClicked: FileCheck.openAnyway()
                }
            }

            UI.Label {
                Layout.fillWidth: true
                Layout.topMargin: 14
                visible: FileCheck.problem.length > 0
                text: FileCheck.problem
                size: 12
                color: UI.Style.danger
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }

            GridLayout {
                id: actions
                // In a language with long words the link goes under the
                // buttons, which would otherwise push past the card.
                readonly property bool stacked: anyway.visible && anyway.implicitWidth + trash.implicitWidth + shut.implicitWidth + 24 > body.width
                Layout.fillWidth: true
                Layout.topMargin: 20
                columns: 4
                columnSpacing: 8
                rowSpacing: 10

                UI.LinkButton {
                    id: anyway
                    Layout.row: actions.stacked ? 1 : 0
                    Layout.column: 0
                    Layout.columnSpan: actions.stacked ? 4 : 1
                    Layout.leftMargin: -4
                    visible: !root.overriding
                    text: qsTr("Open it anyway")
                    onClicked: {
                        root.overriding = true;
                        sure.forceActiveFocus(Qt.OtherFocusReason);
                    }
                }

                Item {
                    Layout.row: 0
                    Layout.column: actions.stacked ? 0 : 1
                    Layout.columnSpan: actions.stacked ? 2 : 1
                    Layout.fillWidth: true
                }

                UI.Button {
                    id: trash
                    Layout.row: 0
                    Layout.column: 2
                    kind: "primary"
                    text: qsTr("Move to Recycle Bin")
                    onClicked: FileCheck.moveToTrash()
                }

                UI.Button {
                    id: shut
                    Layout.row: 0
                    Layout.column: 3
                    text: qsTranslate("Main", "Close")
                    onClicked: FileCheck.close()
                }
            }
        }
    }
}
