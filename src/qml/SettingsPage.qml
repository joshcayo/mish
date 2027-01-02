import QtQuick

import Mish
Item {
    id: root

    Flickable {
        id: flick
        anchors.fill: parent
        clip: true
        contentWidth: width
        contentHeight: content.height + 50
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: content
            x: Theme.pagePadding
            y: 30
            width: flick.width - Theme.pagePadding * 2
            spacing: 0

            Text {
                text: "Settings"
                color: Theme.text
                font.family: Theme.fontFamily
                font.pixelSize: 34
                font.weight: Font.Bold
                font.letterSpacing: -0.8
            }

            Item { height: 28; width: 1 }

            Text {
                text: "MUSIC LIBRARY"
                color: Theme.textFaint
                font.family: Theme.fontFamily
                font.pixelSize: 12
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
            }

            Item { height: 10; width: 1 }

            Rectangle {
                width: parent.width
                height: libraryCardColumn.implicitHeight + 40
                radius: 16
                color: Theme.card
                border.width: 1
                border.color: Theme.hairline

                Column {
                    id: libraryCardColumn
                    x: 22
                    y: 20
                    width: parent.width - 44
                    spacing: 0

                    Row {
                        width: parent.width
                        spacing: 14

                        Rectangle {
                            width: 42
                            height: 42
                            radius: 11
                            color: Theme.accentSoft
                            Icon {
                                anchors.centerIn: parent
                                name: "folder"
                                size: 20
                                color: Theme.accent
                            }
                        }

                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - 42 - 14
                            spacing: 3

                            Text {
                                text: "Music folder"
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            Text {
                                width: parent.width
                                text: library.folder.length > 0 ? library.folder : "No folder selected"
                                elide: Text.ElideMiddle
                                color: Theme.textDim
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                            }
                        }
                    }

                    Item { height: 18; width: 1 }

                    Row {
                        spacing: 10

                        PillButton {
                            icon: "folder"
                            label: "Change Folder"
                            onClicked: App.chooseFolder()
                        }
                        PillButton {
                            primary: false
                            icon: "refresh"
                            label: library.scanning ? "Scanning…" : "Rescan"
                            enabled: !library.scanning
                            onClicked: library.rescan()
                        }
                    }

                    Item { height: 14; width: 1 }

                    Text {
                        width: parent.width
                        text: (library.trackCount + (library.trackCount === 1 ? " song" : " songs") +
                               "  ·  " + library.totalDurationText) +
                              (library.status.length > 0 ? "  ·  " + library.status : "")
                        color: Theme.textFaint
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                    }

                    Item { height: 5; width: 1 }

                    Text {
                        width: parent.width
                        text: "Auto-sync checks your folder for new files every 2 minutes."
                        color: Theme.textFaint
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                    }

                    Item { height: 12; width: 1; visible: library.error.length > 0 }

                    Rectangle {
                        visible: library.error.length > 0
                        width: parent.width
                        height: settingsError.implicitHeight + 22
                        radius: 10
                        color: "#1aff6e6e"
                        border.width: 1
                        border.color: "#40ff8282"

                        Text {
                            id: settingsError
                            x: 13
                            y: 11
                            width: parent.width - 26
                            text: library.error
                            color: "#ffb4b4"
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }

            Item { height: 26; width: 1 }

            Text {
                text: "PLAYBACK"
                color: Theme.textFaint
                font.family: Theme.fontFamily
                font.pixelSize: 12
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
            }

            Item { height: 10; width: 1 }

            Rectangle {
                width: parent.width
                height: 74
                radius: 16
                color: Theme.card
                border.width: 1
                border.color: Theme.hairline

                Column {
                    x: 22
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 230
                    spacing: 4

                    Text {
                        text: "Visualizer"
                        color: Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Text {
                        width: parent.width
                        text: "Portal is the chaotic reaction web. Calm is the breathing portal."
                        elide: Text.ElideRight
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                    }
                }

                Row {
                    anchors.right: parent.right
                    anchors.rightMargin: 20
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6

                    Rectangle {
                        width: 76
                        height: 32
                        radius: 16
                        color: !player.calmMode ? Theme.accent : Theme.buttonSoft
                        border.width: !player.calmMode ? 0 : 1
                        border.color: Theme.hairlineStrong
                        Text {
                            anchors.centerIn: parent
                            text: "Portal"
                            color: !player.calmMode ? Theme.accentInk : Theme.textDim
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: player.setCalmMode(false)
                        }
                    }
                    Rectangle {
                        width: 76
                        height: 32
                        radius: 16
                        color: player.calmMode ? Theme.accent : Theme.buttonSoft
                        border.width: player.calmMode ? 0 : 1
                        border.color: Theme.hairlineStrong
                        Text {
                            anchors.centerIn: parent
                            text: "Calm"
                            color: player.calmMode ? Theme.accentInk : Theme.textDim
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: player.setCalmMode(true)
                        }
                    }
                }
            }

            Item { height: 12; width: 1 }

            Rectangle {
                width: parent.width
                height: 74
                radius: 16
                color: Theme.card
                border.width: 1
                border.color: Theme.hairline

                Column {
                    x: 22
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 150
                    spacing: 4

                    Text {
                        text: "Discord Rich Presence"
                        color: Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Text {
                        width: parent.width
                        text: "Shows the song you are listening to on your Discord profile."
                        elide: Text.ElideRight
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                    }
                }

                Row {
                    anchors.right: parent.right
                    anchors.rightMargin: 22
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6

                    Rectangle {
                        width: 8
                        height: 8
                        radius: 4
                        color: Theme.accent
                    }
                    Text {
                        text: "On"
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        font.weight: Font.Medium
                    }
                }
            }

            Item { height: 26; width: 1 }

            Text {
                text: "EQUALIZER"
                color: Theme.textFaint
                font.family: Theme.fontFamily
                font.pixelSize: 12
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
            }

            Item { height: 10; width: 1 }

            Rectangle {
                width: parent.width
                height: eqColumn.implicitHeight + 40
                radius: 16
                color: Theme.card
                border.width: 1
                border.color: Theme.hairline

                Column {
                    id: eqColumn
                    x: 22
                    y: 20
                    width: parent.width - 44
                    spacing: 0

                    Row {
                        width: parent.width
                        spacing: 16

                        Column {
                            id: eqCol
                            width: parent.width - 52 - 16
                            spacing: 4

                            Text {
                                text: "5-band equalizer"
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            Text {
                                width: parent.width
                                text: "Boost or cut five frequency bands. Changes apply while the song plays."
                                wrapMode: Text.WordWrap
                                color: Theme.textDim
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                            }
                        }

                        Rectangle {
                            width: 52
                            height: 30
                            radius: 15
                            y: Math.max(0, (eqCol.height - height) / 2)
                            color: player.eqEnabled ? Theme.accent : Theme.toggleOff
                            Behavior on color { ColorAnimation { duration: 140 } }

                            Rectangle {
                                width: 24
                                height: 24
                                radius: 12
                                y: 3
                                x: player.eqEnabled ? 25 : 3
                                color: "#ffffff"
                                Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: player.setEqEnabled(!player.eqEnabled)
                            }
                        }
                    }

                    Item { height: 18; width: 1 }

                    Row {
                        width: parent.width
                        spacing: 0
                        opacity: player.eqEnabled ? 1 : 0.45

                        Repeater {
                            model: 5
                            delegate: EqSlider {
                                readonly property var bandLabels: ["60 Hz", "250 Hz", "1 kHz", "4 kHz", "12 kHz"]
                                width: parent.width / 5
                                label: bandLabels[index]
                                value: player.eqBands[index]
                                onMoved: (gainDb) => player.setEqBand(index, gainDb)
                            }
                        }
                    }

                    Item { height: 12; width: 1 }

                    Item {
                        width: parent.width
                        height: resetButton.height

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - resetButton.width - 12
                            text: player.eqEnabled
                                  ? "Drag a slider. Double-click one to reset it."
                                  : "Turn on the equalizer to use the bands."
                            elide: Text.ElideRight
                            color: Theme.textFaint
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                        }

                        PillButton {
                            id: resetButton
                            primary: false
                            label: "Reset"
                            buttonHeight: 30
                            anchors.right: parent.right
                            onClicked: player.resetEq()
                        }
                    }
                }
            }

            Item { height: 26; width: 1 }

            Text {
                text: "VISUAL EFFECTS"
                color: Theme.textFaint
                font.family: Theme.fontFamily
                font.pixelSize: 12
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
            }

            Item { height: 10; width: 1 }

            Rectangle {
                width: parent.width
                height: effectsColumn.implicitHeight + 40
                radius: 16
                color: Theme.card
                border.width: 1
                border.color: Theme.hairline

                Column {
                    id: effectsColumn
                    x: 22
                    y: 20
                    width: parent.width - 44
                    spacing: 0

                    Row {
                        width: parent.width
                        spacing: 16

                        Column {
                            id: artistCol
                            width: parent.width - 52 - 16
                            spacing: 4

                            Text {
                                text: "Artist-specific backgrounds"
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            Text {
                                width: parent.width
                                text: "Special Underscores and Jane Remover looks, plus the Do It and Beauty Sleep videos."
                                wrapMode: Text.WordWrap
                                color: Theme.textDim
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                            }
                        }

                        Rectangle {
                            width: 52
                            height: 30
                            radius: 15
                            y: Math.max(0, (artistCol.height - height) / 2)
                            color: special.artistModesEnabled ? Theme.accent : Theme.toggleOff
                            Behavior on color { ColorAnimation { duration: 140 } }

                            Rectangle {
                                width: 24
                                height: 24
                                radius: 12
                                y: 3
                                x: special.artistModesEnabled ? 25 : 3
                                color: "#ffffff"
                                Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: special.artistModesEnabled = !special.artistModesEnabled
                            }
                        }
                    }

                    Item { height: 18; width: 1 }

                    Row {
                        width: parent.width
                        spacing: 16

                        Column {
                            id: wallCol
                            width: parent.width - 52 - 16
                            spacing: 4

                            Text {
                                text: "Smile Plus album wall"
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }
                            Text {
                                width: parent.width
                                text: "Scrolling album art wall on SMILE! :D plus+. Turn off to use the normal album art background."
                                wrapMode: Text.WordWrap
                                color: Theme.textDim
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                            }
                        }

                        Rectangle {
                            width: 52
                            height: 30
                            radius: 15
                            y: Math.max(0, (wallCol.height - height) / 2)
                            color: special.smileWallEnabled ? Theme.accent : Theme.toggleOff
                            Behavior on color { ColorAnimation { duration: 140 } }

                            Rectangle {
                                width: 24
                                height: 24
                                radius: 12
                                y: 3
                                x: special.smileWallEnabled ? 25 : 3
                                color: "#ffffff"
                                Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: special.smileWallEnabled = !special.smileWallEnabled
                            }
                        }
                    }

                    Item { height: 14; width: 1 }

                    Text {
                        width: parent.width
                        text: "Play “Do It” by underscores or “Beauty Sleep” by Jane Remover to see the modes switch on."
                        wrapMode: Text.WordWrap
                        color: Theme.textFaint
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                    }
                }
            }

            Item { height: 26; width: 1 }

            Text {
                text: "ABOUT"
                color: Theme.textFaint
                font.family: Theme.fontFamily
                font.pixelSize: 12
                font.weight: Font.DemiBold
                font.letterSpacing: 1.4
            }

            Item { height: 10; width: 1 }

            Rectangle {
                width: parent.width
                height: aboutColumn.implicitHeight + 40
                radius: 16
                color: Theme.card
                border.width: 1
                border.color: Theme.hairline

                Column {
                    id: aboutColumn
                    x: 22
                    y: 20
                    width: parent.width - 44
                    spacing: 0

                    Row {
                        spacing: 14

                        Rectangle {
                            width: 48
                            height: 48
                            radius: 12
                            color: "#000000"
                            border.width: 1
                            border.color: Theme.hairlineStrong
                            Image {
                                anchors.fill: parent
                                anchors.margins: -4
                                source: "qrc:/mishicon.png"
                                sourceSize: Qt.size(112, 112)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                            }
                        }

                        Column {
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 3

                            Text {
                                text: "mish " + Qt.application.version
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 15
                                font.weight: Font.Bold
                            }
                            Text {
                                text: "A minimalist music player, designed as a love letter to the 2000s."
                                color: Theme.textDim
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                            }
                        }
                    }

                    Item { height: 16; width: 1 }

                    Text {
                        width: parent.width
                        text: "Built with Qt Quick, SFML Audio and TagLib.  mp3 · flac · wav · ogg"
                        color: Theme.textFaint
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }
    }
}
