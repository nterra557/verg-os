import QtQuick
import QtQuick.Layouts
import Vergos.Disks
import Vergos.UI as UI

// A size chosen by hand, in steps a person would think in, with both ends
// exactly reachable.
RowLayout {
    id: control

    property real least: 0
    property real most: 0
    property real bytes: 0
    property alias accessibleName: slider.accessibleName
    property int textSize: 14

    readonly property real mib: 1048576
    // A gigabyte at a time where there is room for it.
    readonly property real stride: most - least > 40e9 ? 1e9 : most - least > 4e9 ? 1e8 : 1e7

    function settle(value) {
        if (value >= most - stride / 2) {
            return most;
        }
        if (value <= least + stride / 2) {
            return least;
        }
        return Math.max(least, Math.min(most, Math.round(Math.round(value / stride) * stride / mib) * mib));
    }

    spacing: 14

    UI.Slider {
        id: slider
        Layout.fillWidth: true
        from: control.least
        to: control.most
        value: control.bytes
        stepSize: control.stride
        enabled: control.most > control.least
        valueText: readout.text
        onMoved: control.bytes = control.settle(value)
    }
    UI.Label {
        id: readout
        Layout.minimumWidth: 66
        horizontalAlignment: Text.AlignRight
        text: Disks.size(control.bytes)
        size: control.textSize
    }
}
