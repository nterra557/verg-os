import QtQuick
import Vergos.Disks
import Vergos.UI as UI

// The drive drawn to scale: each volume as wide as its share, but never too
// narrow to read or to click. When even that doesn't fit they stand on more
// than one line.
Item {
    id: map

    property var volumes: []
    property int current: 0
    signal picked(int index)

    readonly property real gap: 4
    // Wide enough for the longest word in a name of ours, in any language.
    readonly property real least: volumes.filter(v => v.free || v.type.length > 0 || v.why === "startup")
        .map(v => Words.volumeName(v)).join(" ").split(/[\s-]+/)
        .reduce((wide, word) => Math.max(wide, Math.min(170, Math.ceil(letters.advanceWidth(word)) + 25)), 86)
    readonly property var places: {
        const list = volumes, out = [];
        if (list.length === 0 || width <= 0) {
            return out;
        }
        const perLine = Math.max(1, width < 560 ? Math.min(3, Math.floor((width + gap) / (least + gap))) : Math.floor((width + gap) / (least + gap)));
        const lines = Math.ceil(list.length / perLine);
        for (let line = 0; line < lines; ++line) {
            const some = list.slice(line * perLine, (line + 1) * perLine);
            const total = some.reduce((sum, v) => sum + v.size, 0);
            const room = width - gap * (some.length - 1);
            // Small ones get the least, and the rest share what is left.
            const share = some.map(v => Math.max(v.size, total * 0.09));
            const small = some.map(() => false);
            for (let round = 0; round < some.length; ++round) {
                const left = room - small.filter(s => s).length * least;
                const sum = share.reduce((all, s, i) => all + (small[i] ? 0 : s), 0);
                const next = share.findIndex((s, i) => !small[i] && s / sum * left < least);
                if (next < 0) {
                    break;
                }
                small[next] = true;
            }
            const left = room - small.filter(s => s).length * least;
            const sum = share.reduce((all, s, i) => all + (small[i] ? 0 : s), 0);
            let x = 0;
            some.forEach((v, i) => {
                const w = small[i] ? least : share[i] / sum * left;
                out.push({ x: Math.round(x), y: line * (tall + gap), width: Math.round(x + w) - Math.round(x) });
                x += w + gap;
            });
        }
        return out;
    }
    readonly property real tall: 112 * Math.max(1, UI.Style.textScale)

    implicitHeight: places.length > 0 ? places[places.length - 1].y + tall : tall
    Accessible.role: Accessible.List
    FontMetrics {
        id: letters
        font: sample.font
    }
    UI.Label {
        id: sample
        visible: false
        size: 13.5
        font.weight: UI.Style.weightMedium
    }
    Accessible.name: qsTr("What is on this drive")

    Repeater {
        id: tiles
        model: map.volumes.length

        VolumeTile {
            required property int index
            readonly property var place: map.places[index] ?? ({ x: 0, y: 0, width: 0 })

            volume: map.volumes[index] ?? null
            x: LayoutMirroring.enabled ? map.width - place.x - width : place.x
            y: place.y
            width: place.width
            height: map.tall
            current: index === map.current
            Behavior on x { NumberAnimation { duration: UI.Style.reducedMotion ? 0 : 200; easing.type: Easing.OutCubic } }
            Behavior on width { NumberAnimation { duration: UI.Style.reducedMotion ? 0 : 200; easing.type: Easing.OutCubic } }
            onClicked: map.picked(index)
            Keys.onLeftPressed: map.step(LayoutMirroring.enabled ? 1 : -1)
            Keys.onRightPressed: map.step(LayoutMirroring.enabled ? -1 : 1)
        }
    }
    function step(by) {
        const next = Math.max(0, Math.min(volumes.length - 1, current + by));
        picked(next);
        tiles.itemAt(next)?.forceActiveFocus(Qt.TabFocusReason);
    }
}
