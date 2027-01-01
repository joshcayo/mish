import QtQuick

import Mish
Item {
    id: root

    readonly property var info: {
        const rev = library.trackCount
        return library.albumInfo(App.detailKey)
    }
    readonly property var tracks: {
        const rev = library.trackCount
        return library.albumTracks(App.detailKey)
    }
    readonly property string coverArt: info.artId || ""

    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: content.height + 50
        boundsBehavior: Flickable.StopAtBounds

        // Blurred header wash
        Item {
            width: flick.width
            height: 300
            Backdrop {
                anchors.fill: parent
                radius: 0
                artId: root.coverArt
                seed: (root.info.name || "") + (root.info.artist || "")
                strength: 0.62
            }
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Theme.headerShadeTop }
                    GradientStop { position: 0.55; color: Theme.headerShadeMid }
                    GradientStop { position: 1.0; color: Theme.bg }
                }
            }
        }

        Column {
            id: content
            x: Theme.pagePadding
            y: 20
            width: flick.width - Theme.pagePadding * 2
            spacing: 0

            Row {
                spacing: 4

                IconButton {
                    icon: "chevronLeft"
                    size: 34
                    iconSize: 20
                    color: Theme.textDim
                    onClicked: App.closeDetail()
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Albums"
                    color: Theme.textDim
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }
            }

            Item { height: 14; width: 1 }

            Row {
                spacing: 26

                Item {
                    width: 196
                    height: 196

                    Rectangle {
                        anchors.centerIn: parent
                        width: 188
                        height: 188
                        y: parent.y + 12
                        radius: 20
                        color: "#73000000"
                    }

                    Cover {
                        anchors.fill: parent
                        radius: 16
                        artId: root.coverArt
                        seed: (root.info.name || "") + (root.info.artist || "")
                    }
                }

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.parent.width - 196 - 26
                    spacing: 0

                    Text {
                        text: "ALBUM"
                        color: Theme.accent
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        font.letterSpacing: 1.5
                    }
                    Item { height: 8; width: 1 }
                    Text {
                        width: parent.width
                        text: root.info.name || ""
                        color: Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 30
                        font.weight: Font.Bold
                        font.letterSpacing: -0.6
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                    Item { height: 8; width: 1 }
                    Text {
                        width: parent.width
                        text: root.info.artist || ""
                        elide: Text.ElideRight
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pixelSize: 17
                        font.weight: Font.Medium
                    }
                    Item { height: 5; width: 1 }
                    Text {
                        text: (root.info.trackCount || 0) + (root.info.trackCount === 1 ? " song" : " songs") +
                              "  ·  " + (root.info.durationText || "0 min")
                        color: Theme.textFaint
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                    }
                    Item { height: 18; width: 1 }

                    Row {
                        spacing: 10

                        PillButton {
                            icon: "play"
                            label: "Play"
                            onClicked: {
                                const idx = library.albumIndexes(App.detailKey)
                                if (idx.length > 0) {
                                    player.setShuffle(false)
                                    player.playCollection(idx, idx[0])
                                }
                            }
                        }
                        PillButton {
                            primary: false
                            icon: "shuffle"
                            label: "Shuffle"
                            onClicked: {
                                const idx = library.albumIndexes(App.detailKey)
                                if (idx.length > 0) {
                                    player.setShuffle(true)
                                    player.playCollection(idx, idx[Math.floor(Math.random() * idx.length)])
                                }
                            }
                        }
                    }
                }
            }

            Item { height: 26; width: 1 }

            // Track list header
            Item {
                width: parent.width
                height: 26

                Text {
                    x: 8
                    width: 28
                    anchors.verticalCenter: parent.verticalCenter
                    horizontalAlignment: Text.AlignHCenter
                    text: "#"
                    color: Theme.textFaint
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }
                Text {
                    x: 40
                    anchors.verticalCenter: parent.verticalCenter
                    text: "TITLE"
                    color: Theme.textFaint
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.9
                }
                Text {
                    anchors.right: parent.right
                    anchors.rightMargin: 20
                    anchors.verticalCenter: parent.verticalCenter
                    text: "TIME"
                    color: Theme.textFaint
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.9
                }
                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: Theme.hairline
                }
            }

            Item { height: 6; width: 1 }

            Column {
                width: parent.width
                spacing: 1

                Repeater {
                    model: root.tracks

                    PlaylistRow {
                        required property var modelData
                        required property int index
                        width: content.width
                        trackIndex: modelData.index
                        number: index + 1
                        title: modelData.title
                        artist: modelData.artist
                        album: modelData.album
                        durationText: modelData.durationText
                        artId: modelData.artId
                        showArt: false
                        showAlbum: false
                        current: player.currentIndex === modelData.index
                        playing: player.playing
                        onClicked: {
                            const idx = library.albumIndexes(App.detailKey)
                            player.playCollection(idx, modelData.index)
                        }
                    }
                }
            }
        }
    }
}
