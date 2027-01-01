import QtQuick

import Mish
Item {
    id: root
    property string albumKey: ""
    property string name: ""
    property string artist: ""
    property string artId: ""
    property real coverSize: 158
    signal clicked()

    width: coverSize
    height: coverSize + 56

    Item {
        id: coverWrap
        width: root.coverSize
        height: root.coverSize
        scale: mouse.containsMouse ? 1.025 : 1.0
        Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

        Rectangle {
            anchors.centerIn: parent
            width: parent.width - 6
            height: parent.height - 6
            y: parent.y + 8
            radius: 16
            color: "#73000000"
        }

        Cover {
            anchors.fill: parent
            radius: 12
            artId: root.artId
            seed: root.name + root.artist
        }
    }

    Text {
        y: root.coverSize + 10
        width: parent.width
        text: root.name
        elide: Text.ElideRight
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: 15
        font.weight: Font.DemiBold
    }
    Text {
        y: root.coverSize + 29
        width: parent.width
        text: root.artist
        elide: Text.ElideRight
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pixelSize: 13
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
