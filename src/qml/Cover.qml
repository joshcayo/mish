import QtQuick

import Mish
Item {
    id: root
    property string artId: ""
    property string seed: ""
    property real radius: 10
    property bool liveVideo: false

    readonly property var colors: Theme.paletteFor(seed.length > 0 ? seed : artId)
    readonly property bool hasArt: artId.length > 0
    readonly property real frac: (width > 0 && height > 0) ? radius / Math.min(width, height) : 0.08
    readonly property bool imageReady: img.status === Image.Ready

    Rectangle {
        anchors.fill: parent
        radius: root.radius
        visible: !(root.hasArt && img.status === Image.Ready)

        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: root.colors[0] }
            GradientStop { position: 1.0; color: root.colors[1] }
        }

        Icon {
            anchors.centerIn: parent
            name: "note"
            size: Math.min(root.width, root.height) * 0.34
            color: "#57ffffff"
        }
    }

    Image {
        id: img
        anchors.fill: parent
        visible: root.hasArt && status === Image.Ready
        source: root.hasArt ? "image://art/cover:" + root.frac.toFixed(4) + ":" + root.artId : ""
        sourceSize: Qt.size(Math.max(1, Math.round(root.width)), Math.max(1, Math.round(root.height)))
        fillMode: Image.PreserveAspectCrop
        smooth: true
        cache: true
        asynchronous: false
        opacity: visible ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 160 } }
    }

    // Do It mode: the current song's artwork is replaced by its video, synced to playback.
    Image {
        id: videoImg
        anchors.fill: parent
        visible: root.liveVideo && special.doItActive && special.hasDoIt
        source: visible
                ? "image://special/doit-" + root.frac.toFixed(4) + "-" + special.frameSerial
                : ""
        sourceSize: Qt.size(Math.max(1, Math.round(root.width)), Math.max(1, Math.round(root.height)))
        fillMode: Image.PreserveAspectCrop
        smooth: true
        cache: false
        asynchronous: false
    }
}
