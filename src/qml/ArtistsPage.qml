import QtQuick

import Mish
Item {
    id: root

    Item {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: 28
        anchors.leftMargin: Theme.pagePadding
        anchors.rightMargin: Theme.pagePadding
        height: 64

        Column {
            anchors.left: parent.left
            anchors.top: parent.top
            spacing: 0

            Text {
                text: "Artists"
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: 34
                font.weight: Font.Bold
                font.letterSpacing: -0.8
            }
            Item { height: 6; width: 1 }
            Text {
                text: library.artistCount + (library.artistCount === 1 ? " artist" : " artists")
                color: Theme.textDim
                font.family: Theme.fontFamily
                font.pixelSize: 14
            }
        }
    }

    GridView {
        id: grid
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        anchors.leftMargin: Theme.pagePadding
        anchors.rightMargin: Theme.pagePadding
        anchors.topMargin: 20
        anchors.bottomMargin: 8
        clip: true
        cellWidth: 188
        cellHeight: 212
        boundsBehavior: Flickable.StopAtBounds
        model: artistModel

        delegate: ArtistCard {
            width: grid.cellWidth
            coverSize: 128
            name: model.name
            artId: model.artId
            trackCount: model.trackCount
            albumCount: model.albumCount
            onClicked: App.openArtist(model.name)
        }
    }
}
