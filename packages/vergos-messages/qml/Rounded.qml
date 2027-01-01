import QtQuick
import QtQuick.Effects

// Rounds the corners of what it is the layer effect of.
MultiEffect {
    id: effect

    property real radius: 7

    maskEnabled: true
    maskThresholdMin: 0.5
    maskSpreadAtMin: 1
    maskSource: ShaderEffectSource {
        width: effect.width
        height: effect.height
        visible: false
        sourceItem: Rectangle {
            width: effect.width
            height: effect.height
            radius: effect.radius
        }
    }
}
