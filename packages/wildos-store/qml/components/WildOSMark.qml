import QtQuick
import QtQuick.Shapes
import WildOS.UI as UI

// The VERGOS mark, filled, as the system section's sidebar item and its
// summary bar draw it.
Item {
    id: mark

    property real size: 17
    property color color: UI.Style.inkAlpha(0.86, 0.86)

    implicitWidth: size
    implicitHeight: size

    Shape {
        width: 150
        height: 150
        preferredRendererType: Shape.CurveRenderer
        transform: [
            Scale { xScale: mark.size / 150; yScale: mark.size / 150 }
        ]

        ShapePath {
            strokeColor: "transparent"
            fillColor: mark.color
            PathSvg {
                path: "M28 28c18 8 28 8 47 0 18-8 29-8 47 0v18c-18-8-29-8-47 0-19 8-29 8-47 0z"
            }
        }

        ShapePath {
            strokeColor: "transparent"
            fillColor: mark.color
            PathSvg {
                path: "M38 62 L75 128 L112 62 L96 62 L75 104 L54 62 Z"
            }
        }
    }
}
