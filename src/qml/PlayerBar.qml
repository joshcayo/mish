import QtQuick

import Mish
Rectangle {
    id: root
    height: Theme.playerHeight
    color: Theme.playerBar

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 1
        color: Theme.hairline
    }

    // Left: current track
    Item {
        id: nowPlayingInfo
        x: 22
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(300, parent.width * 0.28)
        height: 54

        Rectangle {
            id: artFrame
            width: 52
            height: 52
            radius: 8
            color: Theme.panel
            anchors.verticalCenter: parent.verticalCenter

            Cover {
                anchors.fill: parent
                radius: 8
                artId: player.artId
                seed: player.album + player.artist
                liveVideo: true
            }
            Rectangle {
                anchors.fill: parent
                radius: 8
                color: infoMouse.containsMouse ? "#38000000" : "transparent"
                visible: player.hasTrack
            }
            Icon {
                anchors.centerIn: parent
                visible: infoMouse.containsMouse && player.hasTrack
                name: "chevronDown"
                color: Theme.text
                size: 18
                rotation: 180
            }
        }

        MouseArea {
            id: infoMouse
            anchors.fill: artFrame
            hoverEnabled: true
            enabled: player.hasTrack
            cursorShape: player.hasTrack ? Qt.PointingHandCursor : Qt.ArrowCursor
            onClicked: App.openNowPlaying()
        }

        Column {
            anchors.left: artFrame.right
            anchors.leftMargin: 13
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 3

            Text {
                width: parent.width
                text: player.hasTrack ? player.title : "Nothing playing"
                elide: Text.ElideRight
                color: player.hasTrack ? Theme.text : Theme.textDim
                font.family: Theme.fontFamily
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Text {
                width: parent.width
                text: player.hasTrack ? player.artist : "Pick a song to start"
                elide: Text.ElideRight
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pixelSize: 13
            }
        }
    }

    // Center: transport + seek
    Item {
        id: transport
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 11
        width: Math.min(540, parent.width - 640)
        height: 66

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 4

            IconButton {
                anchors.verticalCenter: parent.verticalCenter
                icon: "shuffle"
                size: 32
                iconSize: 17
                active: player.shuffle
                enabled: player.hasTrack
                onClicked: player.toggleShuffle()
            }
            IconButton {
                anchors.verticalCenter: parent.verticalCenter
                icon: "prev"
                size: 34
                iconSize: 20
                enabled: player.hasTrack
                onClicked: player.previous()
            }
            PlayPauseButton {
                anchors.verticalCenter: parent.verticalCenter
                size: 38
                playing: player.playing
                enabled: player.hasTrack
                onClicked: player.togglePlay()
            }
            IconButton {
                anchors.verticalCenter: parent.verticalCenter
                icon: "next"
                size: 34
                iconSize: 20
                enabled: player.hasTrack
                onClicked: player.next()
            }
            IconButton {
                anchors.verticalCenter: parent.verticalCenter
                icon: player.repeatMode === 2 ? "repeat1" : "repeat"
                size: 32
                iconSize: 18
                active: player.repeatMode > 0
                enabled: player.hasTrack
                onClicked: player.cycleRepeat()
            }
        }

        Item {
            y: 45
            width: parent.width
            height: 20

            Text {
                id: elapsed
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                width: 42
                text: player.hasTrack ? player.positionText : "0:00"
                color: Theme.textFaint
                font.family: Theme.fontFamily
                font.pixelSize: 12
                font.features: { "tnum": 1 }
            }

            SeekBar {
                anchors.left: elapsed.right
                anchors.leftMargin: 10
                anchors.right: remaining.left
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                height: 20
                maximum: player.duration
                value: player.position
                enabled: player.hasTrack && player.duration > 0
                onSeek: (seconds) => player.seek(seconds)
            }

            Text {
                id: remaining
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: 46
                horizontalAlignment: Text.AlignRight
                text: player.hasTrack ? player.remainingText : "-0:00"
                color: Theme.textFaint
                font.family: Theme.fontFamily
                font.pixelSize: 12
                font.features: { "tnum": 1 }
            }
        }
    }

    // Right: extra controls
    Row {
        anchors.right: parent.right
        anchors.rightMargin: 20
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2

        IconButton {
            anchors.verticalCenter: parent.verticalCenter
            icon: "visualizer"
            size: 34
            iconSize: 19
            active: App.page === "visualizer" && App.detailType === ""
            onClicked: App.go("visualizer")
        }

        IconButton {
            anchors.verticalCenter: parent.verticalCenter
            icon: "queue"
            size: 34
            iconSize: 19
            active: App.queueOpen
            onClicked: App.queueOpen = !App.queueOpen
        }

        Item { width: 6; height: 1 }

        IconButton {
            anchors.verticalCenter: parent.verticalCenter
            icon: player.volume <= 0.001 ? "mute" : (player.volume < 0.5 ? "volumeLow" : "volume")
            size: 30
            iconSize: 18
            onClicked: player.volume = (player.volume > 0.001 ? 0.0 : 0.8)
        }

        VolumeSlider {
            anchors.verticalCenter: parent.verticalCenter
            width: 88
            value: player.volume
            onMoved: (v) => player.volume = v
        }
    }
}
