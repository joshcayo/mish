import QtQuick

import Mish
Item {
    id: root
    visible: App.nowPlayingOpen || closingOpacity > 0.001
    opacity: App.nowPlayingOpen ? 1.0 : 0.0
    property real closingOpacity: 0.0
    Behavior on opacity { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
    z: 100

    onVisibleChanged: if (!visible) closingOpacity = 0

    Rectangle {
        anchors.fill: parent
        visible: !special.backgroundActive
        color: "#08080c"
    }

    // Album art bleed: the cover fills the whole screen as a soft color wash.
    // A fallback gradient in the album's colors shows before the art is ready.
    Rectangle {
        anchors.fill: parent
        visible: !special.backgroundActive && bleed.status !== Image.Ready
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: Theme.paletteFor(player.album + player.artist)[0] }
            GradientStop { position: 0.6; color: Theme.paletteFor(player.album + player.artist)[1] }
            GradientStop { position: 1.0; color: "#08080c" }
        }
    }

    Image {
        id: bleed
        anchors.fill: parent
        source: (player.artId.length > 0 && player.hasTrack) ? "image://art/blur|" + player.artId : ""
        fillMode: Image.PreserveAspectCrop
        smooth: true
        opacity: 0.95
        visible: !special.backgroundActive && status === Image.Ready
        cache: false
    }

    // Special artist modes take over the whole screen background here too.
    SpecialBackground {
        anchors.fill: parent
        visible: special.backgroundActive
        live: App.nowPlayingOpen
    }

    // Slight extra dim over the busy Smile Plus wall so controls stay readable.
    Rectangle {
        anchors.fill: parent
        visible: special.mode === 5
        color: "#4d000000"
    }

    // Keep the top bar readable and let the color melt into dark at the bottom.
    Rectangle {
        anchors.fill: parent
        visible: !special.backgroundActive
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#5908080c" }
            GradientStop { position: 0.22; color: "#1f08080c" }
            GradientStop { position: 0.52; color: "#4d08080c" }
            GradientStop { position: 0.8; color: "#c708080c" }
            GradientStop { position: 1.0; color: "#fa08080c" }
        }
    }

    // Gentle side vignette so the center glows.
    Rectangle {
        anchors.fill: parent
        visible: !special.backgroundActive
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#4d08080c" }
            GradientStop { position: 0.22; color: "#0008080c" }
            GradientStop { position: 0.78; color: "#0008080c" }
            GradientStop { position: 1.0; color: "#4d08080c" }
        }
    }

    // Top bar
    Item {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: 18
        height: 44

        IconButton {
            x: 22
            anchors.verticalCenter: parent.verticalCenter
            icon: "chevronDown"
            size: 40
            iconSize: 22
            color: Theme.textDim
            onClicked: App.closeNowPlaying()
        }

        Text {
            anchors.centerIn: parent
            text: "NOW PLAYING"
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pixelSize: 12
            font.weight: Font.DemiBold
            font.letterSpacing: 1.8
        }
    }

    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: 16
        width: Math.min(parent.width - 100, 660)
        spacing: 0

        Item {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 320
            height: 320

            Rectangle {
                anchors.centerIn: parent
                width: 304
                height: 304
                radius: 26
                color: "#73000000"
                scale: 1.035
            }

            Cover {
                anchors.fill: parent
                radius: 22
                artId: player.artId
                seed: player.album + player.artist
                liveVideo: true
            }
        }

        Item { height: 24; width: 1 }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: player.title
            elide: Text.ElideRight
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: 26
            font.weight: Font.Bold
            font.letterSpacing: -0.4
        }
        Item { height: 6; width: 1 }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: player.artist
            elide: Text.ElideRight
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pixelSize: 17
            font.weight: Font.Medium
        }
        Item { height: 4; width: 1 }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: player.album
            elide: Text.ElideRight
            color: Theme.textFaint
            font.family: Theme.fontFamily
            font.pixelSize: 13
        }

        Item { height: 22; width: 1 }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(parent.width, 540)
            spacing: 12

            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: 44
                text: player.positionText
                color: Theme.textFaint
                font.family: Theme.fontFamily
                font.pixelSize: 12
                font.features: { "tnum": 1 }
            }
            SeekBar {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 116
                maximum: player.duration
                value: player.position
                enabled: player.hasTrack && player.duration > 0
                onSeek: (seconds) => player.seek(seconds)
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: 44
                horizontalAlignment: Text.AlignRight
                text: player.remainingText
                color: Theme.textFaint
                font.family: Theme.fontFamily
                font.pixelSize: 12
                font.features: { "tnum": 1 }
            }
        }

        Item { height: 20; width: 1 }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 26

            IconButton {
                anchors.verticalCenter: parent.verticalCenter
                icon: "shuffle"
                size: 38
                iconSize: 20
                active: player.shuffle
                onClicked: player.toggleShuffle()
            }
            IconButton {
                anchors.verticalCenter: parent.verticalCenter
                icon: "prev"
                size: 48
                iconSize: 26
                onClicked: player.previous()
            }
            PlayPauseButton {
                anchors.verticalCenter: parent.verticalCenter
                size: 62
                playing: player.playing
                onClicked: player.togglePlay()
            }
            IconButton {
                anchors.verticalCenter: parent.verticalCenter
                icon: "next"
                size: 48
                iconSize: 26
                onClicked: player.next()
            }
            IconButton {
                anchors.verticalCenter: parent.verticalCenter
                icon: player.repeatMode === 2 ? "repeat1" : "repeat"
                size: 38
                iconSize: 21
                active: player.repeatMode > 0
                onClicked: player.cycleRepeat()
            }
        }

        Item { height: 24; width: 1 }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 10

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: player.volume <= 0.001 ? "mute" : (player.volume < 0.5 ? "volumeLow" : "volume")
                size: 18
                color: Theme.textDim
            }
            VolumeSlider {
                anchors.verticalCenter: parent.verticalCenter
                width: 150
                value: player.volume
                onMoved: (v) => player.volume = v
            }
        }
    }
}
