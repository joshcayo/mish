import QtQuick
import QtQuick.Dialogs
import QtQuick.Window

import Mish
Window {
    id: window
    width: 1280
    height: 820
    minimumWidth: 1080
    minimumHeight: 700
    visible: true
    title: "mish"
    color: Theme.bg

    FolderDialog {
        id: folderDialog
        title: "Choose your music folder"
        onAccepted: library.setFolder(selectedFolder.toString())
    }

    Connections {
        target: App
        function onChooseFolderRequested() {
            folderDialog.open()
        }
    }

    Item {
        id: rootItem
        anchors.fill: parent

        // Special artist backgrounds sit behind the whole app shell.
        SpecialBackground {
            anchors.fill: parent
            live: !App.nowPlayingOpen
        }

        // ---- Splash while the first library scan runs ----
        Rectangle {
            anchors.fill: parent
            visible: !library.initialized
            color: Theme.bgDeep

            Column {
                anchors.centerIn: parent
                spacing: 18

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 84
                    height: 84
                    radius: 22
                    color: "#000000"
                    border.width: 1
                    border.color: Theme.hairlineStrong

                    Image {
                        anchors.centerIn: parent
                        source: "qrc:/mishicon.png"
                        sourceSize: Qt.size(128, 128)
                        width: 70
                        height: 70
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                    }
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "mish"
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 34
                    font.weight: Font.Bold
                    font.letterSpacing: -0.9
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "Waking up your library…"
                    color: Theme.textDim
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                }
            }
        }

        // ---- First-run setup ----
        Loader {
            anchors.fill: parent
            visible: library.initialized && library.trackCount === 0
            sourceComponent: setupComp
        }

        // ---- Main shell ----
        Item {
            anchors.fill: parent
            visible: library.initialized && library.trackCount > 0

            Sidebar {
                id: sidebar
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: playerBar.top
            }

            Rectangle {
                id: contentArea
                anchors.left: sidebar.right
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: playerBar.top
                clip: true
                color: special.backgroundActive ? "transparent" : Theme.bg

                Rectangle {
                    anchors.fill: parent
                    visible: !special.backgroundActive
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: "#121218" }
                        GradientStop { position: 0.55; color: "#0d0d12" }
                        GradientStop { position: 1.0; color: "#09090d" }
                    }
                }

                // Soft scrim over the Smile Plus wall so page text stays readable.
                Rectangle {
                    anchors.fill: parent
                    visible: special.mode === 5
                    color: "#52000000"
                }

                Loader {
                    id: pageLoader
                    anchors.fill: parent

                    readonly property string key: App.detailType === "album" ? "album"
                                                  : App.detailType === "artist" ? "artist"
                                                  : App.page

                    sourceComponent: key === "home" ? homeComp
                                     : key === "songs" ? songsComp
                                     : key === "albums" ? albumsComp
                                     : key === "artists" ? artistsComp
                                     : key === "search" ? searchComp
                                     : key === "visualizer" ? visualizerComp
                                     : key === "settings" ? settingsComp
                                     : key === "album" ? albumDetailComp
                                     : key === "artist" ? artistDetailComp
                                     : homeComp

                    onLoaded: {
                        item.opacity = 0
                        fadeIn.target = item
                        fadeIn.restart()
                    }
                }

                QueuePanel {
                    anchors.fill: parent
                }
            }

            PlayerBar {
                id: playerBar
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: Theme.playerHeight
            }
        }

        NowPlayingOverlay {
            anchors.fill: parent
        }
    }

    NumberAnimation {
        id: fadeIn
        property: "opacity"
        to: 1.0
        duration: 170
        easing.type: Easing.OutCubic
    }

    Component { id: setupComp; SetupPage {} }
    Component { id: homeComp; HomePage {} }
    Component { id: songsComp; SongsPage {} }
    Component { id: albumsComp; AlbumsPage {} }
    Component { id: artistsComp; ArtistsPage {} }
    Component { id: searchComp; SearchPage {} }
    Component { id: visualizerComp; VisualizerPage {} }
    Component { id: settingsComp; SettingsPage {} }
    Component { id: albumDetailComp; AlbumDetailPage {} }
    Component { id: artistDetailComp; ArtistDetailPage {} }

    // Used by the MISH_TEST_VIEW test hook (main.cpp) and handy for scripting.
    function showView(name, key) {
        if (name === "album") {
            var k = key || ""
            if (k.length > 0 && !library.albumInfo(k).key) {
                var cards = library.albumCards()
                for (var i = 0; i < cards.length; ++i) {
                    if (cards[i].name === k) {
                        k = cards[i].key
                        break
                    }
                }
            }
            App.openAlbum(k)
        } else if (name === "artist") {
            App.openArtist(key || "")
        } else if (name === "nowplaying") {
            App.nowPlayingOpen = true
        } else if (name === "queue") {
            App.queueOpen = true
        } else if (name === "search") {
            App.go("search")
            if (key)
                App.searchQuery = key
        } else if (name === "calm") {
            player.setCalmMode(true)
            App.go("visualizer")
        } else if (name === "portal") {
            player.setCalmMode(false)
            App.go("visualizer")
        } else if (name === "visualizer") {
            // Keep the saved calm/portal choice.
            App.go("visualizer")
        } else {
            App.go(name)
        }
    }
}
