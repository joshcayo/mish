import QtQuick

import Mish
Item {
    id: root

    readonly property var info: {
        const rev = library.trackCount
        return library.artistInfo(App.detailKey)
    }
    readonly property var tracks: {
        const rev = library.trackCount
        return library.artistTracks(App.detailKey)
    }
    readonly property var albums: {
        const rev = library.trackCount
        return library.artistAlbums(App.detailKey)
    }
    readonly property string coverArt: info.artId || ""

    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: content.height + 50
        boundsBehavior: Flickable.StopAtBounds

        Item {
            width: flick.width
            height: 290
            Backdrop {
                anchors.fill: parent
                radius: 0
                artId: root.coverArt
                seed: App.detailKey
                strength: 0.55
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
                    text: "Artists"
                    color: Theme.textDim
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }
            }

            Item { height: 12; width: 1 }

            Row {
                spacing: 26

                Cover {
                    width: 152
                    height: 152
                    radius: 76
                    artId: root.coverArt
                    seed: App.detailKey
                }

                Column {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.parent.width - 152 - 26
                    spacing: 0

                    Text {
                        text: "ARTIST"
                        color: Theme.accent
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        font.letterSpacing: 1.5
                    }
                    Item { height: 8; width: 1 }
                    Text {
                        width: parent.width
                        text: App.detailKey
                        color: Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 31
                        font.weight: Font.Bold
                        font.letterSpacing: -0.6
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                    Item { height: 8; width: 1 }
                    Text {
                        text: (root.info.trackCount || 0) + (root.info.trackCount === 1 ? " song" : " songs") +
                              "  ·  " + (root.info.albumCount || 0) + (root.info.albumCount === 1 ? " album" : " albums") +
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
                                const idx = library.artistIndexes(App.detailKey)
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
                                const idx = library.artistIndexes(App.detailKey)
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

            SectionHeader {
                visible: root.albums.length > 0
                width: parent.width
                title: "Albums"
            }

            Item { height: visible ? 10 : 0; width: 1; visible: root.albums.length > 0 }

            ListView {
                visible: root.albums.length > 0
                width: parent.width
                height: 218
                orientation: ListView.Horizontal
                spacing: 16
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.albums

                delegate: AlbumCard {
                    required property var modelData
                    coverSize: 158
                    albumKey: modelData.key
                    name: modelData.name
                    artist: modelData.artist
                    artId: modelData.artId
                    onClicked: App.openAlbum(modelData.key)
                }
            }

            Item { height: 22; width: 1; visible: root.albums.length > 0 }

            SectionHeader {
                width: parent.width
                title: "Songs"
            }

            Item { height: 10; width: 1 }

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
                    x: 86
                    anchors.verticalCenter: parent.verticalCenter
                    text: "TITLE"
                    color: Theme.textFaint
                    font.family: Theme.fontFamily
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.9
                }
                Text {
                    x: parent.width - 14 - 46 - 160 - 18
                    anchors.verticalCenter: parent.verticalCenter
                    text: "ALBUM"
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
                        current: player.currentIndex === modelData.index
                        playing: player.playing
                        onClicked: {
                            const idx = library.artistIndexes(App.detailKey)
                            player.playCollection(idx, modelData.index)
                        }
                    }
                }
            }
        }
    }
}
