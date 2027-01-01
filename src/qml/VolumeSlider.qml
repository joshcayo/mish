import QtQuick

import Mish
Item {
    id: root
    property real value: 0.8
    signal moved(real value)
    property bool dragging: false
    property real dragRatio: 0
    readonly property real ratio: dragging ? dragRatio : Theme.clamp(value, 0, 1)

    implicitWidth: 96
    implicitHeight: 20
    width: 96
    height: 20

    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: 4
        radius: 2
        color: Theme.track

        Rectangle {
            height: parent.height
            radius: 2
            width: parent.width * root.ratio
            color: (mouse.containsMouse || root.dragging) ? Theme.accent : Theme.sliderFill
            Behavior on color { ColorAnimation { duration: 120 } }
        }
    }

    Rectangle {
        visible: mouse.containsMouse || root.dragging
        width: 10
        height: 10
        radius: 5
        color: Theme.text
        anchors.verticalCenter: parent.verticalCenter
        x: Theme.clamp(root.width * root.ratio - width / 2, 0, root.width - width)
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        anchors.topMargin: -8
        anchors.bottomMargin: -8
        hoverEnabled: true
        preventStealing: true
        cursorShape: Qt.PointingHandCursor

        onPressed: (m) => {
            root.dragging = true
            root.dragRatio = Theme.clamp(m.x / width, 0, 1)
            root.moved(root.dragRatio)
        }
        onPositionChanged: (m) => {
            if (!root.dragging)
                return
            root.dragRatio = Theme.clamp(m.x / width, 0, 1)
            root.moved(root.dragRatio)
        }
        onReleased: {
            if (root.dragging)
                root.moved(root.dragRatio * 1.0)
            root.dragging = false
        }
        onCanceled: root.dragging = false
    }
}
