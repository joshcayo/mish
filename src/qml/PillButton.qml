import QtQuick

import Mish
Rectangle {
    id: root
    property string icon: ""
    property string label: ""
    property bool primary: true
    property bool enabled: true
    property real buttonHeight: 38
    signal clicked()

    implicitWidth: content.implicitWidth + 34
    implicitHeight: buttonHeight
    height: buttonHeight
    width: implicitWidth
    radius: height / 2
    opacity: enabled ? 1 : 0.4

    color: primary
           ? (mouse.containsMouse ? "#86e8ff" : Theme.accent)
           : (mouse.containsMouse ? Theme.buttonSoftHover : Theme.buttonSoft)
    border.width: primary ? 0 : 1
    border.color: Theme.hairlineStrong

    Row {
        id: content
        anchors.centerIn: parent
        spacing: 7

        Icon {
            visible: root.icon.length > 0
            anchors.verticalCenter: parent.verticalCenter
            name: root.icon
            size: 15
            stroke: 2.0
            color: root.primary ? Theme.accentInk : Theme.text
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.label
            color: root.primary ? Theme.accentInk : Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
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
