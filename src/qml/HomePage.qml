import QtQuick

import Mish
Item {
    id: root

    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: content.height + 56
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: content
            x: Theme.pagePadding
            y: 30
            width: flick.width - Theme.pagePadding * 2
            spacing: 0

            Text {
                text: "Listen Now"
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: 34
                font.weight: Font.Bold
                font.letterSpacing: -0.8
            }

            Item { height: 6; width: 1 }

            Text {
				id: randomSayingText
				text: ""
				color: Theme.textDim
				font.family: Theme.fontFamily
				font.pixelSize: 14

				Component.onCompleted: {
					var xhr = new XMLHttpRequest();
					xhr.open("GET", "qrc:/homepagesayings.txt");
					xhr.onreadystatechange = function() {
						if (xhr.readyState === XMLHttpRequest.DONE) {
							if (xhr.status === 200 || xhr.status === 0) {
								var lines = xhr.responseText.split(/\r?\n/)
									.map(function(line) {
										return line.trim().replace(/^"|"$/g, "");
									})
									.filter(function(line) {
										return line.length > 0;
									});

								if (lines.length > 0) {
									var randomIndex = Math.floor(Math.random() * lines.length);
									randomSayingText.text = lines[randomIndex];
								}
							}
						}
					};
					xhr.send();
				}
			}


            Item { height: 24; width: 1 }

            // Hero card for the current track
            Item {
                width: parent.width
                height: 256

                ArtGradient {
                    anchors.fill: parent
                    radius: 20
                    artId: player.artId
                    seed: player.album + player.artist
                }

                Rectangle {
                    anchors.fill: parent
                    radius: 20
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: Theme.heroLeft }
                        GradientStop { position: 0.55; color: Theme.heroMid }
                        GradientStop { position: 1.0; color: Theme.heroRight }
                    }
                }

                Rectangle {
                    anchors.fill: parent
                    radius: 20
                    color: "transparent"
                    border.width: 1
                    border.color: Theme.hairlineStrong
                }

                Row {
                    anchors.left: parent.left
                    anchors.leftMargin: 24
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 24

                    Item {
                        width: 190
                        height: 190

                        Cover {
                            anchors.fill: parent
                            radius: 16
                            artId: player.artId
                            seed: player.album + player.artist
                            liveVideo: true
                        }

                        MouseArea {
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: App.openNowPlaying()
                        }
                    }

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.parent.width - 190 - 24 - 48 - 24
                        spacing: 0

                        Row {
                            spacing: 7
                            Icon {
                                anchors.verticalCenter: parent.verticalCenter
                                name: "sparkle"
                                size: 14
                                color: Theme.accent
                            }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: player.playing ? "NOW PLAYING" : "PICK UP WHERE YOU LEFT OFF"
                                color: Theme.accent
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                font.letterSpacing: 1.5
                            }
                        }

                        Item { height: 12; width: 1 }

                        Text {
                            width: parent.width
                            text: player.title
                            color: Theme.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 29
                            font.weight: Font.Bold
                            font.letterSpacing: -0.6
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            elide: Text.ElideRight
                        }

                        Item { height: 10; width: 1 }

                        Text {
                            width: parent.width
                            text: player.artist
                            elide: Text.ElideRight
                            color: Theme.textDim
                            font.family: Theme.fontFamily
                            font.pixelSize: 17
                            font.weight: Font.Medium
                        }

                        Item { height: 4; width: 1 }

                        Text {
                            width: parent.width
                            text: player.album
                            elide: Text.ElideRight
                            color: Theme.textFaint
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                        }

                        Item { height: 22; width: 1 }

                        Row {
                            spacing: 10

                            PillButton {
                                icon: player.playing ? "pause" : "play"
                                label: player.playing ? "Pause" : (player.position > 0.5 ? "Resume" : "Play")
                                onClicked: player.togglePlay()
                            }
                            PillButton {
                                primary: false
                                icon: "shuffle"
                                label: "Shuffle"
                                onClicked: {
                                    if (library.trackCount > 0) {
                                        player.setShuffle(true)
                                        player.playIndex(Math.floor(Math.random() * library.trackCount))
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Item { height: 30; width: 1 }

            SectionHeader {
                width: parent.width
                title: "Albums"
                actionText: "See all"
                onAction: App.go("albums")
            }

            Item { height: 12; width: 1 }

            ListView {
                id: albumShelf
                width: parent.width
                height: 206
                orientation: ListView.Horizontal
                spacing: 16
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: albumModel

                delegate: AlbumCard {
                    coverSize: 150
                    albumKey: model.albumKey
                    name: model.name
                    artist: model.artist
                    artId: model.artId
                    onClicked: App.openAlbum(model.albumKey)
                }
            }

            Item { height: 22; width: 1 }

            SectionHeader {
                width: parent.width
                title: "Songs"
                actionText: "See all"
                onAction: App.go("songs")
            }

            Item { height: 10; width: 1 }

            ListView {
                width: parent.width
                height: Math.min(4, library.trackCount) * 54
                interactive: false
                clip: true
                model: trackModel

                delegate: PlaylistRow {
                    width: albumShelf.width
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
    }

    Rectangle {
        visible: flick.contentHeight > flick.height
        anchors.right: parent.right
        anchors.rightMargin: 4
        anchors.top: parent.top
        anchors.topMargin: 8
        width: 4
        height: Math.max(30, parent.height * parent.height / flick.contentHeight)
        radius: 2
        color: Theme.track
        y: Math.max(8, -flick.contentY * (parent.height - height) / Math.max(1, flick.contentHeight - parent.height))
    }
}
