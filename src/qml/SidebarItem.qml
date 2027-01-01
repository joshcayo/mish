import QtQuick

import Mish
Item {
    id: root
    property string icon: "home"
    property string label: ""
    property bool active: false
    signal clicked()

    implicitHeight: 38
    height: 38

    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        radius: 9
        color: root.active ? Theme.accentSoft : (mouse.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: 120 } }
    }

    Icon {
        id: ic
        x: 24
        anchors.verticalCenter: parent.verticalCenter
        name: root.icon
        size: 18
        stroke: 1.9
        color: root.active ? Theme.accent : (mouse.containsMouse ? Theme.text : Theme.textDim)
        Behavior on color { ColorAnimation { duration: 120 } }
    }

    Text {
        anchors.left: ic.right
        anchors.leftMargin: 12
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        text: root.label
        elide: Text.ElideRight
        color: root.active ? Theme.text : Theme.textDim
        font.family: Theme.fontFamily
        font.pixelSize: 15
        font.weight: root.active ? Font.DemiBold : Font.Medium
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
