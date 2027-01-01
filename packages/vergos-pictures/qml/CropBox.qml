import QtQuick
import Vergos.Pictures

// The part of the picture that is kept: dragged by its corners, its sides or
// whole, with thirds drawn in it and the rest dimmed.
Item {
    id: box

    // Where the picture is, and the part of it that is kept, 0 to 1.
    property rect area
    property rect crop
    // Width over height as parts of the picture, 0 for any.
    property real ratio: 0

    signal started()
    signal changed(rect crop)

    anchors.fill: parent
    activeFocusOnTab: true
    Accessible.role: Accessible.Pane
    Accessible.name: qsTr("The part to keep. Arrow keys move it, with Shift they change its size.")

    readonly property rect kept: Qt.rect(area.x + crop.x * area.width, area.y + crop.y * area.height, crop.width * area.width, crop.height * area.height)

    function moveTo(x, y) {
        changed(Qt.rect(Math.max(0, Math.min(1 - crop.width, x)), Math.max(0, Math.min(1 - crop.height, y)), crop.width, crop.height));
    }
    // `sx` and `sy` say which sides follow the pointer: -1 the near one, 1
    // the far one, 0 neither.
    function sized(from, sx, sy, dx, dy) {
        const least = 0.03;
        let l = from.x, t = from.y, r = from.x + from.width, b = from.y + from.height;
        if (sx < 0) l = Math.max(0, Math.min(r - least, l + dx));
        if (sx > 0) r = Math.min(1, Math.max(l + least, r + dx));
        if (sy < 0) t = Math.max(0, Math.min(b - least, t + dy));
        if (sy > 0) b = Math.min(1, Math.max(t + least, b + dy));
        if (ratio > 0) {
            // The side that moved further leads; the other follows, and both
            // stop where the picture does.
            let w = r - l, h = b - t;
            if (sy === 0 || (sx !== 0 && w / ratio > h)) {
                h = w / ratio;
            } else {
                w = h * ratio;
            }
            const roomX = sx < 0 ? r : sx > 0 ? 1 - l : 2 * Math.min((l + r) / 2, 1 - (l + r) / 2);
            const roomY = sy < 0 ? b : sy > 0 ? 1 - t : 2 * Math.min((t + b) / 2, 1 - (t + b) / 2);
            const scale = Math.min(1, roomX / w, roomY / h);
            w *= scale;
            h *= scale;
            if (sx < 0) l = r - w;
            else if (sx > 0) r = l + w;
            else { const c = (l + r) / 2; l = c - w / 2; r = c + w / 2; }
            if (sy < 0) t = b - h;
            else if (sy > 0) b = t + h;
            else { const c = (t + b) / 2; t = c - h / 2; b = c + h / 2; }
        }
        return Qt.rect(l, t, r - l, b - t);
    }

    Keys.onPressed: event => {
        const step = 0.01;
        const dx = event.key === Qt.Key_Left ? -step : event.key === Qt.Key_Right ? step : 0;
        const dy = event.key === Qt.Key_Up ? -step : event.key === Qt.Key_Down ? step : 0;
        if (dx === 0 && dy === 0) {
            return;
        }
        event.accepted = true;
        if (!event.isAutoRepeat) {
            started();
        }
        if (event.modifiers & Qt.ShiftModifier) {
            changed(sized(crop, dx !== 0 ? 1 : 0, dy !== 0 ? 1 : 0, dx, dy));
        } else {
            moveTo(crop.x + dx, crop.y + dy);
        }
    }

    component Dim: Rectangle {
        color: Qt.rgba(8 / 255, 9 / 255, 12 / 255, 0.62)
    }
    Dim { x: box.area.x; y: box.area.y; width: box.area.width; height: box.kept.y - box.area.y }
    Dim { x: box.area.x; y: box.kept.y + box.kept.height; width: box.area.width; height: box.area.y + box.area.height - y }
    Dim { x: box.area.x; y: box.kept.y; width: box.kept.x - box.area.x; height: box.kept.height }
    Dim { x: box.kept.x + box.kept.width; y: box.kept.y; width: box.area.x + box.area.width - x; height: box.kept.height }

    Rectangle {
        x: box.kept.x - 1.5
        y: box.kept.y - 1.5
        width: box.kept.width + 3
        height: box.kept.height + 3
        color: "transparent"
        border.width: box.activeFocus ? 2.5 : 1.5
        border.color: "#ffffff"

        Repeater {
            model: 2
            Rectangle {
                required property int index
                x: parent.width * (index + 1) / 3
                width: 1
                height: parent.height
                color: Qt.rgba(1, 1, 1, 0.4)
            }
        }
        Repeater {
            model: 2
            Rectangle {
                required property int index
                y: parent.height * (index + 1) / 3
                width: parent.width
                height: 1
                color: Qt.rgba(1, 1, 1, 0.4)
            }
        }
        Repeater {
            model: 4
            Item {
                id: corner
                required property int index
                readonly property bool far: index % 2 === 1
                readonly property bool low: index > 1
                x: far ? parent.width - width + 2 : -2
                y: low ? parent.height - height + 2 : -2
                width: 20
                height: 20
                Rectangle { width: 20; height: 3.5; y: corner.low ? 16.5 : 0 }
                Rectangle { width: 3.5; height: 20; x: corner.far ? 16.5 : 0 }
            }
        }
    }

    MouseArea {
        id: hand
        property int sx: 0
        property int sy: 0
        property bool whole: false
        property point from
        property rect before
        function side(at, near, length) {
            const reach = Math.min(18, length / 3);
            return Math.abs(at - near) < reach ? -1 : Math.abs(at - near - length) < reach ? 1 : 0;
        }
        function aim(mouse) {
            const k = box.kept;
            const inside = mouse.x > k.x - 18 && mouse.x < k.x + k.width + 18 && mouse.y > k.y - 18 && mouse.y < k.y + k.height + 18;
            sx = inside ? side(mouse.x, k.x, k.width) : 0;
            sy = inside ? side(mouse.y, k.y, k.height) : 0;
            whole = inside && sx === 0 && sy === 0;
        }
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: sx * sy > 0 ? Qt.SizeFDiagCursor : sx * sy < 0 ? Qt.SizeBDiagCursor : sx !== 0 ? Qt.SizeHorCursor : sy !== 0 ? Qt.SizeVerCursor : whole ? Qt.SizeAllCursor : Qt.ArrowCursor
        onPressed: mouse => {
            aim(mouse);
            box.forceActiveFocus();
            if (!whole && sx === 0 && sy === 0) {
                mouse.accepted = false;
                return;
            }
            from = Qt.point(mouse.x, mouse.y);
            before = box.crop;
            box.started();
        }
        onPositionChanged: mouse => {
            if (!pressed) {
                aim(mouse);
                return;
            }
            const dx = (mouse.x - from.x) / Math.max(1, box.area.width);
            const dy = (mouse.y - from.y) / Math.max(1, box.area.height);
            if (whole) {
                box.moveTo(before.x + dx, before.y + dy);
            } else {
                box.changed(box.sized(before, sx, sy, dx, dy));
            }
        }
    }
}
