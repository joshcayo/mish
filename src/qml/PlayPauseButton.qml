import QtQuick

import Mish
Item {
    id: root
    property bool playing: false
    property bool enabled: true
    property real size: 38
    signal clicked()

    width: size
    height: size
    opacity: enabled ? 1 : 0.38

    Rectangle {
        id: circle
        anchors.fill: parent
        radius: width / 2
        color: Theme.text
        scale: mouse.pressed ? 0.94 : (mouse.containsMouse && root.enabled ? 1.06 : 1.0)
        Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
    }

    Icon {
        anchors.centerIn: parent
        name: root.playing ? "pause" : "play"
        size: root.size * 0.48
        color: Theme.playIcon
        stroke: 2.4
        x: root.playing ? 0 : root.size * 0.03
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: root.enabled
        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: root.clicked()
    }
}
