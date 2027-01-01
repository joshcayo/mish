import QtQuick

import Mish
Item {
    id: root
    property string title: ""
    property string actionText: ""
    signal action()

    implicitHeight: 30
    height: 30

    Text {
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        text: root.title
        color: Theme.text
        font.family: Theme.fontFamily
        font.pixelSize: 20
        font.weight: Font.Bold
        font.letterSpacing: -0.2
    }

    Text {
        visible: root.actionText.length > 0
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        text: root.actionText
        color: actionMouse.containsMouse ? Theme.accent : Theme.textDim
        font.family: Theme.fontFamily
        font.pixelSize: 13
        font.weight: Font.Medium

        MouseArea {
            id: actionMouse
            anchors.fill: parent
            anchors.margins: -6
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.action()
        }
    }
}
