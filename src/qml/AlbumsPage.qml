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
                text: "Albums"
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: 34
                font.weight: Font.Bold
                font.letterSpacing: -0.8
            }
            Item { height: 6; width: 1 }
            Text {
                text: library.albumCount + (library.albumCount === 1 ? " album" : " albums")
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
        anchors.topMargin: 18
        anchors.bottomMargin: 8
        clip: true
        cellWidth: 190
        cellHeight: 234
        boundsBehavior: Flickable.StopAtBounds
        model: albumModel

        delegate: Item {
            width: grid.cellWidth
            height: grid.cellHeight

            AlbumCard {
                x: 6
                y: 0
                coverSize: 170
                albumKey: model.albumKey
                name: model.name
                artist: model.artist
                artId: model.artId
                onClicked: App.openAlbum(model.albumKey)
            }
        }
    }
}
