import QtQuick

import Mish
Item {
    id: root
    property int trackIndex: -1
    property int number: 0
    property string title: ""
    property string artist: ""
    property string album: ""
    property string durationText: "0:00"
    property string artId: ""
    property bool showNumber: true
    property bool showArt: true
    property bool showAlbum: true
    property bool current: false
    property bool playing: false
    signal clicked()

    height: 54
    implicitHeight: 54

    readonly property real numberBlock: showNumber ? 28 : 0
    readonly property real artBlock: showArt ? 50 : 0
    readonly property real durationWidth: 46
    readonly property real albumWidth: showAlbum ? 160 : 0
    readonly property real albumX: width - 14 - durationWidth - (showAlbum ? albumWidth + 18 : 0)
    readonly property real titleX: 8 + numberBlock + artBlock
    readonly property real titleWidth: Math.max(40, (showAlbum ? albumX : width - 14 - durationWidth) - titleX - 14)

    Rectangle {
        anchors.fill: parent
        radius: 9
        color: root.current ? Theme.accentSoft
                            : (mouse.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: 110 } }
    }

    Item {
        x: 8
        width: 28
        height: parent.height
        anchors.verticalCenter: parent.verticalCenter

        EqBars {
            anchors.centerIn: parent
            visible: root.current && root.playing
            playing: root.playing
            barHeight: 13
        }
        Text {
            visible: !(root.current && root.playing)
            anchors.centerIn: parent
            text: root.number > 0 ? String(root.number) : ""
            color: root.current ? Theme.accent : Theme.textFaint
            font.family: Theme.fontFamily
            font.pixelSize: 13
        }
    }

    Cover {
        visible: root.showArt
        x: 8 + root.numberBlock
        anchors.verticalCenter: parent.verticalCenter
        width: 38
        height: 38
        radius: 6
        artId: root.artId
        seed: root.album + root.artist
    }

    Column {
        x: root.titleX
        anchors.verticalCenter: parent.verticalCenter
        width: root.titleWidth
        spacing: 3

        Text {
            width: parent.width
            text: root.title
            elide: Text.ElideRight
            color: root.current ? Theme.accent : Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: 15
            font.weight: Font.Medium
        }
        Text {
            width: parent.width
            text: root.artist
            elide: Text.ElideRight
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pixelSize: 13
        }
    }

    Text {
        visible: root.showAlbum
        x: root.albumX
        anchors.verticalCenter: parent.verticalCenter
        width: root.albumWidth
        text: root.album
        elide: Text.ElideRight
        color: Theme.textDim
        font.family: Theme.fontFamily
        font.pixelSize: 13
    }

    Text {
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        width: root.durationWidth
        horizontalAlignment: Text.AlignRight
        text: root.durationText
        color: Theme.textFaint
        font.family: Theme.fontFamily
        font.pixelSize: 13
        font.features: { "tnum": 1 }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
