import QtQuick

import Mish
Item {
    id: root
    property string name: ""
    property string artId: ""
    property int trackCount: 0
    property int albumCount: 0
    property real coverSize: 126
    signal clicked()

    width: coverSize + 24
    height: coverSize + 62

    Item {
        anchors.horizontalCenter: parent.horizontalCenter
        width: root.coverSize
        height: root.coverSize
        scale: mouse.containsMouse ? 1.03 : 1.0
        Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }

        Cover {
            anchors.fill: parent
            radius: root.coverSize / 2
            artId: root.artId
            seed: root.name
        }
    }

    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.coverSize + 12
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        text: root.name
        elide: Text.ElideRight
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: 15
        font.weight: Font.DemiBold
    }
    Text {
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.coverSize + 31
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        text: root.trackCount + (root.trackCount === 1 ? " song" : " songs") +
              (root.albumCount > 0 ? " · " + root.albumCount + (root.albumCount === 1 ? " album" : " albums") : "")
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
