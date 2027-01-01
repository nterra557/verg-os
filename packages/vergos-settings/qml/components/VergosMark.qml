import QtQuick
import QtQuick.Shapes

// The VERGOS mark: a tide bar over a V, at any size. About's top card.
Item {
    id: mark

    property real size: 44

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
            strokeWidth: -1
            fillGradient: LinearGradient {
                x1: 20; y1: 18; x2: 130; y2: 132
                GradientStop { position: 0; color: "#5ee0ea" }
                GradientStop { position: 0.55; color: "#2a9bb8" }
                GradientStop { position: 1; color: "#e89ab0" }
            }
            PathSvg {
                path: "M28 28c18 8 28 8 47 0 18-8 29-8 47 0v18c-18-8-29-8-47 0-19 8-29 8-47 0z M38 62 L75 128 L112 62 L96 62 L75 104 L54 62 Z"
            }
        }
    }
}
