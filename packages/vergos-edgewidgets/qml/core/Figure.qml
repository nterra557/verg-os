import QtQuick
import Vergos.UI as UI
import org.vergos.edgewidgets

// A reading in large light numbers.
UI.Label {
    size: 25
    color: EdgeInk.ink
    font.weight: UI.Style.weightLight
    font.features: { "tnum": 1 }
}
