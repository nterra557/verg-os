pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import Vergos.Pictures
import Vergos.UI as UI

// Cropping, light and drawing on one picture. What is shown and what is
// saved are made by the same code.
FocusScope {
    id: view

    property string path
    property string name
    property bool narrow: false

    signal closed()
    signal saved(string path, bool copy)
    signal failed(string message)

    property string mode: "crop"
    property string shape: "free"
    property string tool: "pen"
    property color ink: "#ff5a4f"

    readonly property var shapes: [
        { id: "free", text: qsTr("Free"), ratio: 0, w: 20, h: 15 },
        { id: "original", text: qsTr("Original"), ratio: -1, w: 21, h: 14 },
        { id: "square", text: qsTr("Square"), ratio: 1, w: 17, h: 17 },
        { id: "3:2", text: "3:2", ratio: 3 / 2, w: 22, h: 15 },
        { id: "4:3", text: "4:3", ratio: 4 / 3, w: 20, h: 15 },
        { id: "16:9", text: "16:9", ratio: 16 / 9, w: 24, h: 13.5 }
    ]
    readonly property var tools: [
        { id: "pen", text: qsTr("Pen"), icon: "pencil", glyph: "" },
        { id: "arrow", text: qsTr("Arrow"), icon: "", glyph: PicturesIcons.arrow },
        { id: "box", text: qsTr("Box"), icon: "", glyph: PicturesIcons.square },
        { id: "text", text: qsTr("Text"), icon: "", glyph: PicturesIcons.text },
        { id: "hide", text: qsTr("Hide"), icon: "eye-off", glyph: "" },
        { id: "eye", text: qsTr("Red eye"), icon: "eye", glyph: "" }
    ]
    readonly property var colours: [
        { value: "#ff5a4f", text: qsTr("Red") },
        { value: "#ffb63d", text: qsTr("Yellow") },
        { value: "#3fbf7f", text: qsTr("Green") },
        { value: "#4d8dff", text: qsTr("Blue") },
        { value: "#ffffff", text: qsTr("White") },
        { value: "#16181d", text: qsTr("Black") }
    ]
    // The chosen shape's width over height, 0 for any.
    readonly property real wanted: {
        const chosen = shapes.find(s => s.id === shape);
        return chosen.ratio < 0 ? editor.frameShape : chosen.ratio;
    }

    function leave() {
        if (editor.modified) {
            unsaved.open();
        } else {
            closed();
        }
    }
    function pickShape(id) {
        shape = id;
        if (id !== "free") {
            // A tall picture gets the tall version of the shape.
            const tall = editor.frameShape < 1 && wanted > 1 && id !== "original";
            editor.cropTo(tall ? 1 / wanted : wanted);
        }
    }

    onPathChanged: {
        mode = "crop";
        shape = "free";
        if (path.length > 0) {
            editor.open(path);
        }
    }
    onVisibleChanged: if (visible) forceActiveFocus()

    PictureEditor {
        id: editor
        cropping: view.mode === "crop"
        room: Qt.size(Math.max(200, stage.width * Screen.devicePixelRatio), Math.max(200, stage.height * Screen.devicePixelRatio))
        onSaved: (path, copy) => view.saved(path, copy)
        onFailed: message => {
            view.failed(message);
            if (!ready) {
                view.closed();
            }
        }
    }

    Keys.onPressed: event => {
        event.accepted = true;
        if (event.key === Qt.Key_Z && (event.modifiers & Qt.ControlModifier)) {
            editor.undo();
        } else if (event.key === Qt.Key_S && (event.modifiers & Qt.ControlModifier)) {
            if ((event.modifiers & Qt.ShiftModifier) || !editor.canSave) {
                editor.saveCopy();
            } else {
                editor.save();
            }
        } else if (event.key === Qt.Key_Escape) {
            leave();
        } else {
            event.accepted = false;
        }
    }

    Rectangle {
        anchors.fill: parent
        color: Look.ground
    }

    ColumnLayout {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: side.left
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 50
            Layout.leftMargin: 12
            Layout.rightMargin: 12
            spacing: 4

            OverButton {
                iconName: view.LayoutMirroring.enabled ? "forward" : "back"
                tip: qsTr("Back")
                onClicked: view.leave()
            }
            UI.Label {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                text: view.name
                font.weight: UI.Style.weightMedium
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignLeft
                color: Look.overInk
            }
            OverButton {
                iconName: "undo"
                tip: qsTr("Undo")
                enabled: editor.canUndo
                onClicked: editor.undo()
            }
        }

        Item {
            id: stage
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: view.narrow ? 24 : 60
            Layout.rightMargin: view.narrow ? 24 : 60
            Layout.topMargin: 15
            Layout.bottomMargin: 15

            EditorView {
                id: canvas
                anchors.fill: parent
                editor: editor
            }
            UI.Spinner {
                anchors.centerIn: parent
                visible: !editor.ready
                size: 28
                color: "#ffffff"
            }
            CropBox {
                visible: view.mode === "crop" && editor.ready
                area: canvas.picture
                crop: editor.crop
                // As parts of the frame, which is what the box is kept in.
                ratio: view.shape === "free" ? 0 : editor.crop.width / Math.max(0.001, editor.crop.height)
                onStarted: editor.begin()
                onChanged: crop => editor.crop = crop
            }
            MouseArea {
                id: pen
                visible: view.mode === "draw" && editor.ready
                x: canvas.picture.x
                y: canvas.picture.y
                width: canvas.picture.width
                height: canvas.picture.height
                cursorShape: Qt.CrossCursor
                function at(mouse) {
                    return Qt.point(mouse.x / width, mouse.y / height);
                }
                onPressed: mouse => {
                    view.forceActiveFocus();
                    if (view.tool === "text") {
                        words.place(mouse.x, mouse.y);
                    } else {
                        editor.startMark(view.tool, view.ink, at(mouse));
                    }
                }
                onPositionChanged: mouse => editor.dragMark(at(mouse))
                onReleased: editor.endMark()

                // Typed where it will stand, in the size it will have.
                TextInput {
                    id: words
                    property bool open: false
                    function place(px, py) {
                        if (open) {
                            finish();
                            return;
                        }
                        x = px;
                        y = py - height / 2;
                        text = "";
                        open = true;
                        forceActiveFocus();
                    }
                    function finish() {
                        if (!open) {
                            return;
                        }
                        open = false;
                        focus = false;
                        editor.addText(Qt.point(x / pen.width, y / pen.height), text, color);
                        view.forceActiveFocus();
                    }
                    visible: open
                    color: view.ink
                    font.pixelSize: Math.max(6, editor.textHeight() * pen.height)
                    font.weight: Font.DemiBold
                    width: Math.max(contentWidth + 4, 40)
                    Keys.onReturnPressed: finish()
                    Keys.onEnterPressed: finish()
                    Keys.onEscapePressed: {
                        open = false;
                        focus = false;
                        view.forceActiveFocus();
                    }
                    onActiveFocusChanged: if (!activeFocus) finish()

                    Rectangle {
                        anchors.fill: parent
                        anchors.margins: -4
                        color: "transparent"
                        radius: 4
                        border.width: 1
                        border.color: Qt.rgba(1, 1, 1, 0.7)
                    }
                }
            }
        }
    }

    component Heading: UI.Label {
        Layout.fillWidth: true
        Layout.topMargin: 18
        Layout.bottomMargin: 8
        size: 13
        font.weight: UI.Style.weightMedium
        color: UI.Style.inkMuted
        horizontalAlignment: Text.AlignLeft
        Accessible.role: Accessible.Heading
    }
    component Dial: ColumnLayout {
        id: dial
        property string text
        property real value: 0
        property real from: -100
        property real to: 100
        property real step: 1
        property string unit
        signal started()
        signal changed(real value)

        Layout.fillWidth: true
        Layout.bottomMargin: 6
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            UI.Label {
                Layout.fillWidth: true
                text: dial.text
                size: 13.5
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignLeft
            }
            UI.Label {
                text: (dial.value > 0 && dial.unit.length === 0 ? "+" : "") + Number(dial.value).toLocaleString(Qt.locale(), "f", dial.value % 1 === 0 ? 0 : 1) + dial.unit
                size: 13.5
                color: UI.Style.inkSubtle
            }
        }
        UI.Slider {
            Layout.fillWidth: true
            implicitHeight: 28
            accessibleName: dial.text
            from: dial.from
            to: dial.to
            stepSize: dial.step
            value: dial.value
            valueText: ""
            onPressedChanged: if (pressed) dial.started()
            onMoved: {
                if (!pressed) {
                    dial.started();
                }
                dial.changed(value);
            }
        }
    }
    // A choice in a grid of them: outlined in the accent when it is the one.
    component Choice: T.AbstractButton {
        id: choice
        property bool chosen: false
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.role: Accessible.RadioButton
        Accessible.name: text
        Accessible.checked: chosen
        background: Rectangle {
            radius: UI.Style.radiusSm
            color: choice.down ? UI.Style.surfaceControlPressed : choice.chosen ? UI.Style.surfaceSelected : choice.hovered ? UI.Style.surfaceHover : UI.Style.surfaceControl
            border.width: choice.chosen ? 1.5 : 0
            border.color: UI.Style.accent
            UI.FocusRing {
                visible: choice.visualFocus
                targetRadius: parent.radius
            }
        }
    }

    Rectangle {
        id: side
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        // Wider where the three words need it to stay on one line.
        width: Math.max(view.narrow ? 256 : 304, Math.min(modes.implicitWidth + 36, view.width / 2))
        color: Look.panel

        Rectangle {
            z: 1
            width: 1
            height: parent.height
            color: UI.Style.divider
        }

        Flickable {
            id: flick
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: foot.top
            contentHeight: column.implicitHeight + 32
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            T.ScrollBar.vertical: UI.ScrollBar {}

            ColumnLayout {
                id: column
                x: 18
                y: 16
                width: flick.width - 36
                spacing: 0

                UI.Segments {
                    id: modes
                    even: true
                    Layout.fillWidth: true
                    accessibleName: qsTr("What to change")
                    model: [
                        { value: "crop", text: qsTr("Crop") },
                        { value: "light", text: qsTr("Light") },
                        { value: "draw", text: qsTr("Draw") }
                    ]
                    current: view.mode
                    onPicked: value => view.mode = value
                }

                ColumnLayout {
                    visible: view.mode === "crop"
                    Layout.fillWidth: true
                    spacing: 0

                    Heading { text: qsTr("Shape") }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: 3
                        columnSpacing: 7
                        rowSpacing: 7
                        uniformCellWidths: true

                        Repeater {
                            model: view.shapes
                            delegate: Choice {
                                id: shapeChoice
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                implicitHeight: 40 + shapeName.implicitHeight
                                text: modelData.text
                                chosen: view.shape === modelData.id
                                onClicked: view.pickShape(modelData.id)
                                contentItem: Item {
                                    Rectangle {
                                        visible: shapeChoice.modelData.id !== "free"
                                        x: (parent.width - width) / 2
                                        y: 20 - height / 2
                                        width: shapeChoice.modelData.w
                                        height: shapeChoice.modelData.h
                                        radius: 2
                                        color: "transparent"
                                        border.width: 1.6
                                        border.color: UI.Style.iconInk
                                    }
                                    UI.Glyph {
                                        visible: shapeChoice.modelData.id === "free"
                                        x: (parent.width - width) / 2
                                        y: 8
                                        width: 24
                                        height: 24
                                        strokeWidth: 1.6
                                        dashedPath: "M2.8 5.3h18.4v13.4H2.8z"
                                    }
                                    UI.Label {
                                        id: shapeName
                                        y: 34
                                        width: parent.width
                                        text: shapeChoice.text
                                        size: 12.5
                                        horizontalAlignment: Text.AlignHCenter
                                        fontSizeMode: Text.HorizontalFit
                                        minimumPixelSize: 9
                                    }
                                }
                            }
                        }
                    }

                    Heading { text: qsTr("Straighten") }
                    Dial {
                        text: qsTr("Angle")
                        from: -15
                        to: 15
                        step: 0.5
                        unit: "°"
                        value: editor.angle
                        onStarted: editor.begin()
                        onChanged: value => editor.angle = value
                    }

                    Heading { text: qsTr("Turn") }
                    UI.ButtonBar {
                        Layout.fillWidth: true
                        TurnButton {
                            text: qsTr("Rotate")
                            path: PicturesIcons.turn
                            onClicked: editor.rotate()
                        }
                        TurnButton {
                            text: qsTr("Flip")
                            path: PicturesIcons.flip
                            onClicked: editor.flip()
                        }
                    }
                }

                ColumnLayout {
                    visible: view.mode === "light"
                    Layout.fillWidth: true
                    Layout.topMargin: 14
                    spacing: 4

                    Dial {
                        text: qsTr("Brightness")
                        value: editor.brightness
                        onStarted: editor.begin()
                        onChanged: value => editor.brightness = value
                    }
                    Dial {
                        text: qsTr("Contrast")
                        value: editor.contrast
                        onStarted: editor.begin()
                        onChanged: value => editor.contrast = value
                    }
                    Dial {
                        text: qsTr("Colour")
                        value: editor.colour
                        onStarted: editor.begin()
                        onChanged: value => editor.colour = value
                    }
                    Dial {
                        text: qsTr("Warmth")
                        value: editor.warmth
                        onStarted: editor.begin()
                        onChanged: value => editor.warmth = value
                    }
                    UI.LinkButton {
                        Layout.leftMargin: -4
                        text: qsTr("Reset all four")
                        onClicked: editor.resetLight()
                    }
                }

                ColumnLayout {
                    visible: view.mode === "draw"
                    Layout.fillWidth: true
                    Layout.topMargin: 14
                    spacing: 0

                    FontMetrics {
                        id: letters
                        font.family: UI.Style.fontFamily
                        font.pixelSize: UI.Style.px(13)
                    }
                    GridLayout {
                        id: toolGrid
                        // One under the other where a name would have to
                        // shrink too far to fit half the width.
                        readonly property real widest: view.tools.reduce((most, tool) => Math.max(most, letters.advanceWidth(tool.text)), 0)
                        Layout.fillWidth: true
                        columns: widest * 0.85 > (flick.width - 36 - columnSpacing) / 2 - 46 ? 1 : 2
                        columnSpacing: 7
                        rowSpacing: 7
                        uniformCellWidths: true

                        Repeater {
                            model: view.tools
                            delegate: Choice {
                                id: toolChoice
                                required property var modelData
                                Layout.fillWidth: true
                                Layout.preferredWidth: 1
                                implicitHeight: Math.max(40, toolName.implicitHeight + 16)
                                text: modelData.text
                                chosen: view.tool === modelData.id
                                onClicked: view.tool = modelData.id
                                contentItem: Item {
                                    UI.Icon {
                                        visible: toolChoice.modelData.icon.length > 0
                                        x: view.LayoutMirroring.enabled ? parent.width - width - 12 : 12
                                        anchors.verticalCenter: parent.verticalCenter
                                        name: toolChoice.modelData.icon
                                        size: 18
                                    }
                                    UI.Glyph {
                                        visible: toolChoice.modelData.glyph.length > 0
                                        x: view.LayoutMirroring.enabled ? parent.width - width - 12 : 12
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 18
                                        height: 18
                                        strokeWidth: 1.8
                                        path: toolChoice.modelData.glyph
                                    }
                                    UI.Label {
                                        id: toolName
                                        x: view.LayoutMirroring.enabled ? 6 : 40
                                        width: parent.width - 46
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: toolChoice.text
                                        size: 13
                                        horizontalAlignment: Text.AlignLeft
                                        fontSizeMode: Text.HorizontalFit
                                        minimumPixelSize: 9
                                    }
                                }
                            }
                        }
                    }

                    Heading {
                        visible: swatches.visible
                        text: qsTr("Colour")
                    }
                    Row {
                        id: swatches
                        visible: view.tool !== "hide" && view.tool !== "eye"
                        Layout.fillWidth: true
                        Layout.leftMargin: 3
                        spacing: view.narrow ? 6 : 9

                        Repeater {
                            model: view.colours
                            delegate: T.AbstractButton {
                                id: swatch
                                required property var modelData
                                readonly property bool chosen: Qt.colorEqual(view.ink, modelData.value)
                                width: 28
                                height: 28
                                focusPolicy: Qt.StrongFocus
                                Accessible.role: Accessible.RadioButton
                                Accessible.name: modelData.text
                                Accessible.checked: chosen
                                onClicked: view.ink = modelData.value
                                contentItem: null
                                background: Rectangle {
                                    radius: 8
                                    color: swatch.modelData.value
                                    border.width: 1
                                    border.color: UI.Style.borderControl
                                    Rectangle {
                                        visible: swatch.chosen || swatch.visualFocus
                                        anchors.fill: parent
                                        anchors.margins: -3
                                        radius: 10
                                        color: "transparent"
                                        border.width: 2
                                        border.color: UI.Style.ink
                                    }
                                }
                            }
                        }
                    }
                    UI.Label {
                        visible: text.length > 0
                        Layout.fillWidth: true
                        Layout.topMargin: 18
                        text: view.tool === "hide" ? qsTr("Drag over anything private. It is blocked out for good in the saved picture.")
                            : view.tool === "eye" ? qsTr("Click on each red eye.") : ""
                        size: 13
                        wrapMode: Text.Wrap
                        horizontalAlignment: Text.AlignLeft
                        color: UI.Style.inkMuted
                    }
                }
            }
        }

        Item {
            id: foot
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: bar.implicitHeight + 32 + (why.visible ? why.implicitHeight + 10 : 0)

            Rectangle {
                width: parent.width
                height: 1
                color: UI.Style.divider
            }
            UI.Label {
                id: why
                visible: editor.ready && !editor.canSave
                x: 18
                y: 14
                width: parent.width - 36
                text: qsTr("This kind of file can't be written over. Your changes go in a copy.")
                size: 12.5
                wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignLeft
                color: UI.Style.inkSubtle
            }
            UI.ButtonBar {
                id: bar
                x: 18
                y: parent.height - height - 18
                width: parent.width - 36

                UI.Button {
                    text: qsTr("Save")
                    visible: editor.canSave || !editor.ready
                    enabled: editor.ready && editor.modified && !editor.working
                    onClicked: editor.save()
                }
                UI.Button {
                    text: qsTr("Save a copy")
                    kind: "primary"
                    enabled: editor.ready && editor.modified
                    busy: editor.working
                    onClicked: editor.saveCopy()
                }
            }
        }
    }

    component TurnButton: UI.Button {
        id: turnButton
        property string path
        // Its icon is one of Pictures' own, so it is drawn beside the words
        // in the room the words leave for it.
        leftPadding: 40
        rightPadding: 16
        UI.Glyph {
            x: Math.round((turnButton.width - turnButton.naturalWidth) / 2) + 16
            anchors.verticalCenter: parent.verticalCenter
            width: 15
            height: 15
            path: turnButton.path
        }
    }

    UI.Dialog {
        id: unsaved
        title: qsTr("Save your changes?")
        text: qsTr("The picture has changes that aren't saved yet.")
        buttons: [
            UI.Button {
                text: qsTr("Save a copy")
                kind: "primary"
                onClicked: {
                    unsaved.close();
                    editor.saveCopy();
                }
            },
            UI.Button {
                text: qsTr("Don't save")
                onClicked: {
                    unsaved.close();
                    view.closed();
                }
            },
            UI.Button {
                text: qsTr("Cancel")
                onClicked: unsaved.close()
            }
        ]
    }
}
