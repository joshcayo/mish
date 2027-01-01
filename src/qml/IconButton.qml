import QtQuick

import Mish
Item {
    id: root
    property string icon: "play"
    property real size: 36
    property real iconSize: 20
    property color color: Theme.textDim
    property color hoverColor: Theme.text
    property bool active: false
    property bool enabled: true
    property real stroke: 1.9
    signal clicked()

    width: size
    height: size
    opacity: enabled ? 1 : 0.38

    Rectangle {
        anchors.fill: parent
        radius: width / 2
        color: root.active ? Theme.accentSoft : (mouse.containsMouse && root.enabled ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: 120 } }
    }

    Icon {
        anchors.centerIn: parent
        name: root.icon
        size: root.iconSize
        stroke: root.stroke
        color: !root.enabled ? Theme.textFaint
                             : root.active ? Theme.accent
                                           : (mouse.containsMouse ? root.hoverColor : root.color)
        Behavior on color { ColorAnimation { duration: 120 } }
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
