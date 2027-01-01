import QtQuick

import Mish
// Rounded, softly blurred album-art backdrop with a gradient fallback.
Item {
    id: root
    property string artId: ""
    property string seed: ""
    property real radius: 18
    property real strength: 0.65

    readonly property var colors: Theme.paletteFor(seed.length > 0 ? seed : artId)
    readonly property real frac: (width > 0 && height > 0) ? radius / Math.min(width, height) : 0.05

    Rectangle {
        anchors.fill: parent
        radius: root.radius
        visible: !(root.artId.length > 0 && img.status === Image.Ready)
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: root.colors[0] }
            GradientStop { position: 1.0; color: root.colors[1] }
        }
    }

    Image {
        id: img
        anchors.fill: parent
        visible: root.artId.length > 0 && status === Image.Ready
        source: root.artId.length > 0
                ? "image://art/blurcover:" + root.frac.toFixed(4) + ":" + root.artId
                : ""
        sourceSize: Qt.size(Math.max(1, Math.round(root.width)), Math.max(1, Math.round(root.height)))
        fillMode: Image.PreserveAspectCrop
        smooth: true
        cache: true
        opacity: visible ? root.strength : 0
    }
}
