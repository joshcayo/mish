import QtQuick

import Mish
// Vertical slider for one equalizer band. Value is in dB, -12..+12.
Item {
    id: root
    property string label: ""
    property real value: 0
    property real maxGain: 12
    property bool dragging: false
    property real dragValue: 0
    signal moved(real gainDb)

    readonly property real shownValue: dragging ? dragValue : value
    readonly property real ratio: Theme.clamp(shownValue / (maxGain * 2) + 0.5, 0, 1)
    readonly property bool active: Math.abs(shownValue) > 0.05

    implicitWidth: 54
    implicitHeight: 140
    width: 54
    height: 140

    function formatGain(v) {
        var g = Math.round(v * 10) / 10
        if (Math.abs(g) < 0.05)
            return "0 dB"
        return (g > 0 ? "+" : "") + g.toFixed(1) + " dB"
    }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 0
        text: root.formatGain(root.shownValue)
        color: root.active ? Theme.accent : Theme.textDim
        font.family: Theme.fontFamily
        font.pixelSize: 11
        font.weight: Font.DemiBold
    }

    Item {
        id: slider
        anchors.horizontalCenter: parent.horizontalCenter
        y: 26
        width: 34
        height: 88

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 4
            height: parent.height
            radius: 2
            color: Theme.track
        }

        // 0 dB mark
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height / 2 - 1
            width: 12
            height: 2
            radius: 1
            color: Theme.hairlineStrong
        }

        // Fill between 0 dB and the thumb
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 4
            radius: 2
            color: Theme.accent
            readonly property real centerY: slider.height / 2
            readonly property real thumbCenterY: thumb.y + thumb.height / 2
            y: Math.min(centerY, thumbCenterY)
            height: Math.abs(thumbCenterY - centerY)
        }

        Rectangle {
            id: thumb
            anchors.horizontalCenter: parent.horizontalCenter
            width: 14
            height: 14
            radius: 7
            color: mouse.containsMouse || root.dragging ? Theme.accent : Theme.text
            y: (slider.height - height) * (1 - root.ratio)
        }

        MouseArea {
            id: mouse
            anchors.fill: parent
            anchors.leftMargin: -10
            anchors.rightMargin: -10
            hoverEnabled: true
            preventStealing: true
            cursorShape: Qt.PointingHandCursor

            function applyY(y) {
                var r = Theme.clamp(1 - y / slider.height, 0, 1)
                var g = (r - 0.5) * root.maxGain * 2
                g = Math.round(g * 2) / 2
                root.dragValue = Theme.clamp(g, -root.maxGain, root.maxGain)
                root.moved(root.dragValue)
            }

            onPressed: (m) => {
                root.dragging = true
                applyY(m.y)
            }
            onPositionChanged: (m) => {
                if (root.dragging)
                    applyY(m.y)
            }
            onReleased: root.dragging = false
            onCanceled: root.dragging = false
            onDoubleClicked: root.moved(0)
        }
    }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 120
        text: root.label
        color: Theme.textFaint
        font.family: Theme.fontFamily
        font.pixelSize: 11
    }
}
