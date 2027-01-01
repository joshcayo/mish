import QtQuick

import Mish
Item {
    id: root

    readonly property string query: App.searchQuery
    readonly property var results: {
        const q = App.searchQuery
        const rev = library.trackCount
        return library.search(q)
    }
    readonly property var browseAlbums: {
        const rev = library.trackCount
        return library.albumCards()
    }
    readonly property int songResults: results.songs ? results.songs.length : 0
    readonly property int albumResults: results.albums ? results.albums.length : 0
    readonly property int artistResults: results.artists ? results.artists.length : 0
    readonly property bool hasResults: songResults + albumResults + artistResults > 0

    Item {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: 28
        anchors.leftMargin: Theme.pagePadding
        anchors.rightMargin: Theme.pagePadding
        height: 112

        Text {
            anchors.left: parent.left
            anchors.top: parent.top
            text: "Search"
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: 34
            font.weight: Font.Bold
            font.letterSpacing: -0.8
        }

        Rectangle {
            id: field
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 46
            radius: 13
            color: Theme.fieldBg
            border.width: 1
            border.color: input.activeFocus ? "#8ca6e3a1" : Theme.hairlineStrong
            Behavior on border.color { ColorAnimation { duration: 120 } }

            Icon {
                x: 14
                anchors.verticalCenter: parent.verticalCenter
                name: "search"
                size: 18
                color: input.activeFocus ? Theme.accent : Theme.textDim
            }

            Text {
                x: 44
                anchors.verticalCenter: parent.verticalCenter
                visible: input.text.length === 0
                text: "Songs, albums, artists"
                color: Theme.textFaint
                font.family: Theme.fontFamily
                font.pixelSize: 15
            }

            TextInput {
                id: input
                x: 44
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 44 - 46
                height: 30
                color: Theme.text
                selectionColor: "#73a6e3a1"
                selectedTextColor: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: 15
                verticalAlignment: TextInput.AlignVCenter
                clip: true
                selectByMouse: true
                text: App.searchQuery
                onTextEdited: App.searchQuery = text

                Timer {
                    interval: 60
                    running: true
                    onTriggered: input.forceActiveFocus()
                }
            }

            IconButton {
                anchors.right: parent.right
                anchors.rightMargin: 7
                anchors.verticalCenter: parent.verticalCenter
                visible: input.text.length > 0
                icon: "close"
                size: 30
                iconSize: 13
                onClicked: {
                    input.text = ""
                    App.searchQuery = ""
                    input.forceActiveFocus()
                }
            }
        }
    }

    Flickable {
        id: flick
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        anchors.leftMargin: Theme.pagePadding
        anchors.rightMargin: Theme.pagePadding
        anchors.topMargin: 18
        anchors.bottomMargin: 8
        clip: true
        contentWidth: width
        contentHeight: body.height + 30
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: body
            width: flick.width
            spacing: 0

            // Empty query: browse albums
            Column {
                visible: root.query.trim().length === 0
                width: parent.width
                spacing: 14

                SectionHeader {
                    width: parent.width
                    title: "Browse your library"
                }

                Flow {
                    width: parent.width
                    spacing: 16

                    Repeater {
                        model: root.browseAlbums

                        AlbumCard {
                            required property var modelData
                            coverSize: 150
                            albumKey: modelData.key
                            name: modelData.name
                            artist: modelData.artist
                            artId: modelData.artId
                            onClicked: App.openAlbum(modelData.key)
                        }
                    }
                }
            }

            // No results
            Column {
                visible: root.query.trim().length > 0 && !root.hasResults
                width: parent.width
                topPadding: 60
                spacing: 10

                Icon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    name: "search"
                    size: 36
                    color: Theme.textFaint
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "No results for “" + root.query + "”"
                    color: Theme.textDim
                    font.family: Theme.fontFamily
                    font.pixelSize: 16
                    font.weight: Font.Medium
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "Try a song, artist or album name."
                    color: Theme.textFaint
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                }
            }

            // Results
            Column {
                visible: root.query.trim().length > 0 && root.hasResults
                width: parent.width
                spacing: 16

                Column {
                    visible: root.songResults > 0
                    width: parent.width
                    spacing: 10

                    SectionHeader { width: parent.width; title: "Songs" }

                    Column {
                        width: parent.width
                        spacing: 1

                        Repeater {
                            model: root.results.songs || []

                            PlaylistRow {
                                required property var modelData
                                required property int index
                                width: body.width
                                trackIndex: modelData.index
                                number: index + 1
                                title: modelData.title
                                artist: modelData.artist
                                album: modelData.album
                                durationText: modelData.durationText
                                artId: modelData.artId
                                current: player.currentIndex === modelData.index
                                playing: player.playing
                                onClicked: player.playIndex(trackIndex)
                            }
                        }
                    }
                }

                Column {
                    visible: root.albumResults > 0
                    width: parent.width
                    spacing: 10

                    SectionHeader { width: parent.width; title: "Albums" }

                    Flow {
                        width: parent.width
                        spacing: 16

                        Repeater {
                            model: root.results.albums || []

                            AlbumCard {
                                required property var modelData
                                coverSize: 144
                                albumKey: modelData.key
                                name: modelData.name
                                artist: modelData.artist
                                artId: modelData.artId
                                onClicked: App.openAlbum(modelData.key)
                            }
                        }
                    }
                }

                Column {
                    visible: root.artistResults > 0
                    width: parent.width
                    spacing: 10

                    SectionHeader { width: parent.width; title: "Artists" }

                    Flow {
                        width: parent.width
                        spacing: 14

                        Repeater {
                            model: root.results.artists || []

                            ArtistCard {
                                required property var modelData
                                width: 152
                                coverSize: 104
                                name: modelData.name
                                artId: modelData.artId
                                trackCount: modelData.trackCount
                                albumCount: modelData.albumCount
                                onClicked: App.openArtist(modelData.name)
                            }
                        }
                    }
                }
            }
        }
    }
}
