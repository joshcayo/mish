import QtQuick

import Mish
Item {
    id: root
    property real value: 0
    property real maximum: 1
    property bool live: false
    property bool enabled: true
    signal seek(real seconds)

    property bool dragging: false
    property real dragRatio: 0

    readonly property real ratio: dragging ? dragRatio
                                           : (maximum > 0 ? Theme.clamp(value / maximum, 0, 1) : 0)

    implicitHeight: 20
    height: 20

    Rectangle {
        id: track
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: 4
        radius: 2
        color: Theme.track

        Rectangle {
            height: parent.height
            radius: 2
            width: parent.width * root.ratio
            color: (mouse.containsMouse || root.dragging) ? Theme.accent : Theme.text
            Behavior on color { ColorAnimation { duration: 140 } }
        }
    }

    Rectangle {
        visible: root.enabled && (mouse.containsMouse || root.dragging)
        width: 12
        height: 12
        radius: 6
        color: Theme.text
        anchors.verticalCenter: parent.verticalCenter
        x: Theme.clamp(track.width * root.ratio - width / 2, 0, track.width - width)
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        anchors.topMargin: -8
        anchors.bottomMargin: -8
        hoverEnabled: true
        enabled: root.enabled
        preventStealing: true
        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor

        function ratioAt(x) {
            return Theme.clamp(x / width, 0, 1)
        }

        onPressed: (m) => {
            root.dragging = true
            root.dragRatio = ratioAt(m.x)
            if (root.live)
                root.seek(root.dragRatio * root.maximum)
        }
        onPositionChanged: (m) => {
            if (!root.dragging)
                return
            root.dragRatio = ratioAt(m.x)
            if (root.live)
                root.seek(root.dragRatio * root.maximum)
        }
        onReleased: {
            if (!root.dragging)
                return
            const target = root.dragRatio * root.maximum
            root.dragging = false
            root.seek(target)
        }
        onCanceled: root.dragging = false
    }
}
