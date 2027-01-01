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

    // Animated album-art gradient, the same one the Listen Now hero uses.
    ArtGradient {
        anchors.fill: parent
        visible: !special.backgroundActive
        radius: 0
        artId: player.artId
        seed: player.album + player.artist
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

    // Keep the top bar readable, melt the top into the gradient, fade the bottom.
    Rectangle {
        anchors.fill: parent
        visible: !special.backgroundActive
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#5908080c" }
            GradientStop { position: 0.16; color: "#1a08080c" }
            GradientStop { position: 0.55; color: "#2608080c" }
            GradientStop { position: 0.85; color: "#9908080c" }
            GradientStop { position: 1.0; color: "#e608080c" }
        }
    }

    // Gentle side vignette so the center glows.
    Rectangle {
        anchors.fill: parent
        visible: !special.backgroundActive
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#6608080c" }
            GradientStop { position: 0.16; color: "#0008080c" }
            GradientStop { position: 0.84; color: "#0008080c" }
            GradientStop { position: 1.0; color: "#6608080c" }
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

    // Left: cover, title, seek, controls, volume. Right: lyrics.
    Row {
        id: body
        anchors.centerIn: parent
        anchors.verticalCenterOffset: 22
        spacing: 48

        readonly property real leftWidth: Math.min(440, root.width * 0.40)
        readonly property real lyricsWidth: Math.min(540, root.width - leftWidth - spacing - 72)

        Column {
            anchors.verticalCenter: parent.verticalCenter
            width: body.leftWidth
            spacing: 0

            Item {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 288
                height: 288

                Rectangle {
                    anchors.centerIn: parent
                    width: 272
                    height: 272
                    radius: 24
                    color: "#73000000"
                    scale: 1.035
                }

                Cover {
                    anchors.fill: parent
                    radius: 20
                    artId: player.artId
                    seed: player.album + player.artist
                    liveVideo: true
                }
            }

            Item { height: 20; width: 1 }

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

            Item { height: 20; width: 1 }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(parent.width, 420)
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

            Item { height: 18; width: 1 }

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

            Item { height: 22; width: 1 }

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

        // Lyrics card
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: body.lyricsWidth
            height: Math.min(root.height - 150, 560)
            radius: 24
            color: "#2b08080c"
            border.width: 1
            border.color: Theme.hairlineStrong

            Item {
                anchors.fill: parent
                anchors.margins: 24

                Row {
                    id: lyricsHeader
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 18
                    spacing: 8

                    Text {
                        text: "LYRICS"
                        color: Theme.accent
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        font.letterSpacing: 1.5
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 70
                        horizontalAlignment: Text.AlignRight
                        text: lyrics.status === "loading" ? "Looking for lyrics…"
                              : lyrics.status === "none" ? "No lyrics found"
                              : lyrics.status === "plain" ? "Not synced"
                              : lyrics.status === "synced" ? "Synced" : ""
                        color: Theme.textFaint
                        elide: Text.ElideRight
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                    }
                }

                LyricsPanel {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: lyricsHeader.bottom
                    anchors.topMargin: 8
                    anchors.bottom: parent.bottom
                    visible: lyrics.lines.length > 0
                }

                Text {
                    anchors.centerIn: parent
                    visible: lyrics.lines.length === 0
                    width: parent.width - 40
                    horizontalAlignment: Text.AlignHCenter
                    text: lyrics.status === "loading" ? "Looking for lyrics…"
                          : lyrics.status === "idle" ? "" : "No lyrics for this song."
                    color: Theme.textDim
                    wrapMode: Text.WordWrap
                    font.family: Theme.fontFamily
                    font.pixelSize: 15
                }
            }
        }
    }
}
