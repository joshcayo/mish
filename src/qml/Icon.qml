import QtQuick
import QtQuick.Shapes
import "Icons.js" as Icons

import Mish
Item {
    id: root
    property string name: "note"
    property color color: Theme.text
    property real size: 22
    property real stroke: 1.9

    implicitWidth: size
    implicitHeight: size
    width: size
    height: size

    Item {
        width: 24
        height: 24
        scale: root.size / 24.0
        transformOrigin: Item.TopLeft

        Repeater {
            model: Icons.get(root.name).paths
            Shape {
                width: 24
                height: 24
                antialiasing: true
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    fillColor: modelData.fill ? root.color : "transparent"
                    strokeColor: modelData.fill ? "transparent" : root.color
                    strokeWidth: modelData.fill ? 0 : root.stroke * (modelData.w || 1)
                    capStyle: ShapePath.RoundCap
                    joinStyle: ShapePath.RoundJoin
                    PathSvg { path: modelData.d }
                }
            }
        }
    }
}
