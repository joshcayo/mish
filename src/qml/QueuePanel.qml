import QtQuick

import Mish
Item {
    id: root
    visible: App.queueOpen
    z: 60

    ListModel { id: queueModel }

    function refresh() {
        queueModel.clear()
        if (!player.hasTrack)
            return
        const items = player.upNext()
        for (let i = 0; i < items.length; ++i)
            queueModel.append(items[i])
    }

    Component.onCompleted: refresh()
    Connections {
        target: player
        function onCurrentChanged() { root.refresh() }
        function onQueueChanged() { root.refresh() }
        function onPlayingChanged() { root.refresh() }
    }
    onVisibleChanged: if (visible) refresh()

    Rectangle {
        anchors.fill: parent
        color: "#61000000"
        MouseArea {
            anchors.fill: parent
            onClicked: App.closeQueue()
        }
    }

    Rectangle {
        id: panel
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: Math.min(356, parent.width * 0.42)
        color: Theme.panel
        x: App.queueOpen ? 0 : width
        Behavior on x { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }

        Rectangle {
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: 1
            color: Theme.hairline
        }

        Item {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: 20
            anchors.leftMargin: 22
            anchors.rightMargin: 14
            height: 34

            Text {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                text: "Up Next"
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: 20
                font.weight: Font.Bold
                font.letterSpacing: -0.2
            }
            Text {
                anchors.left: parent.left
                anchors.leftMargin: 78
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: 2
                text: player.hasTrack ? (queueModel.count + " in queue") : ""
                color: Theme.textFaint
                font.family: Theme.fontFamily
                font.pixelSize: 13
            }
            IconButton {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                icon: "close"
                size: 32
                iconSize: 16
                onClicked: App.closeQueue()
            }
        }

        ListView {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: 66
            anchors.bottom: parent.bottom
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            anchors.bottomMargin: 10
            clip: true
            spacing: 2
            model: queueModel
            visible: queueModel.count > 0

            delegate: Item {
                width: ListView.view.width
                height: 62

                Rectangle {
                    anchors.fill: parent
                    radius: 9
                    color: model.current ? Theme.accentSoft
                                         : (rowMouse.containsMouse ? Theme.hover : "transparent")
                    Behavior on color { ColorAnimation { duration: 110 } }
                }

                Cover {
                    x: 10
                    anchors.verticalCenter: parent.verticalCenter
                    width: 42
                    height: 42
                    radius: 7
                    artId: model.artId
                    seed: model.album + model.artist
                    liveVideo: model.current
                }

                Item {
                    anchors.left: parent.left
                    anchors.leftMargin: 63
                    anchors.right: durationText.left
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    height: 38

                    Text {
                        width: parent.width
                        text: model.title
                        elide: Text.ElideRight
                        color: model.current ? Theme.accent : Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.Medium
                    }
                    Text {
                        anchors.top: parent.top
                        anchors.topMargin: 20
                        width: parent.width
                        text: model.artist
                        elide: Text.ElideRight
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                    }
                }

                Text {
                    id: durationText
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    width: 38
                    horizontalAlignment: Text.AlignRight
                    text: model.durationText
                    color: Theme.textFaint
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                }

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: player.jumpToQueue(model.queuePos)
                }
            }
        }

        Column {
            anchors.centerIn: parent
            spacing: 8
            visible: queueModel.count === 0
            Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "queue"; size: 30; color: Theme.textFaint }
            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "Nothing queued"; color: Theme.textFaint; font.family: Theme.fontFamily; font.pixelSize: 14 }
        }
    }
}
