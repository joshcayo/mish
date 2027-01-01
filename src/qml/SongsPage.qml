import QtQuick

import Mish
Item {
    id: root

    // Header
    Item {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: 28
        anchors.leftMargin: Theme.pagePadding
        anchors.rightMargin: Theme.pagePadding
        height: 88

        Column {
            anchors.left: parent.left
            anchors.top: parent.top
            spacing: 0

            Text {
                text: "Songs"
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: 34
                font.weight: Font.Bold
                font.letterSpacing: -0.8
            }
            Item { height: 6; width: 1 }
            Text {
                text: library.trackCount + (library.trackCount === 1 ? " song" : " songs") +
                      "  ·  " + library.totalDurationText
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pixelSize: 14
            }
        }

        Row {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 6
            spacing: 10

            PillButton {
                icon: "play"
                label: "Play"
                enabled: library.trackCount > 0
                onClicked: {
                    if (library.trackCount > 0) {
                        player.setShuffle(false)
                        player.playCollection(library.allIndexes(), 0)
                    }
                }
            }
            PillButton {
                primary: false
                icon: "shuffle"
                label: "Shuffle"
                enabled: library.trackCount > 0
                onClicked: {
                    if (library.trackCount > 0) {
                        player.setShuffle(true)
                        const all = library.allIndexes()
                        player.playCollection(all, all[Math.floor(Math.random() * all.length)])
                    }
                }
            }
        }
    }

    // Column headers
    Item {
        id: columnHeader
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.topMargin: 14
        anchors.leftMargin: Theme.pagePadding
        anchors.rightMargin: Theme.pagePadding
        height: 28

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

    ListView {
        id: list
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: columnHeader.bottom
        anchors.bottom: parent.bottom
        anchors.leftMargin: Theme.pagePadding
        anchors.rightMargin: Theme.pagePadding
        anchors.topMargin: 6
        anchors.bottomMargin: 8
        clip: true
        spacing: 1
        model: trackModel
        boundsBehavior: Flickable.StopAtBounds

        delegate: PlaylistRow {
            width: list.width
            trackIndex: index
            number: index + 1
            title: model.title
            artist: model.artist
            album: model.album
            durationText: model.durationText
            artId: model.artId
            current: player.currentIndex === index
            playing: player.playing
            onClicked: player.playIndex(trackIndex)
        }
    }
}
