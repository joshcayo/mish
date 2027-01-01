import QtQuick

import Mish
Item {
    id: root
    property bool playing: false
    property color color: Theme.accent
    property real barHeight: 14

    implicitWidth: 14
    implicitHeight: barHeight
    width: 14
    height: barHeight

    Row {
        anchors.centerIn: parent
        spacing: 2

        Repeater {
            model: 3
            Item {
                width: 2.6
                height: root.barHeight
                Rectangle {
                    id: bar
                    width: parent.width
                    height: root.playing ? parent.height : parent.height * 0.28
                    radius: width / 2
                    color: root.color
                    y: parent.height - height
                    Behavior on height { enabled: !root.playing; NumberAnimation { duration: 150 } }

                    SequentialAnimation {
                        running: root.playing
                        loops: Animation.Infinite
                        PauseAnimation { duration: index * 90 }
                        NumberAnimation { target: bar; property: "height"; to: root.barHeight * 0.32; duration: 240 + index * 70; easing.type: Easing.InOutSine }
                        NumberAnimation { target: bar; property: "height"; to: root.barHeight; duration: 260 + index * 60; easing.type: Easing.InOutSine }
                    }
                }
            }
        }
    }
}
