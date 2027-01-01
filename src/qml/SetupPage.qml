import QtQuick

import Mish
Item {
    id: root

    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0.0; color: "#101017" }
            GradientStop { position: 0.55; color: "#0c0c12" }
            GradientStop { position: 1.0; color: "#07070a" }
        }
    }

    Column {
        anchors.centerIn: parent
        width: Math.min(parent.width - 80, 500)
        spacing: 0

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 78
            height: 78
            radius: 21
            color: "#000000"
            border.width: 1
            border.color: Theme.hairlineStrong

            Image {
                anchors.centerIn: parent
                source: "qrc:/mishicon.png"
                sourceSize: Qt.size(128, 128)
                width: 66
                height: 66
                fillMode: Image.PreserveAspectFit
                smooth: true
            }
        }

        Item { height: 20; width: 1 }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "mish"
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: 42
            font.weight: Font.Bold
            font.letterSpacing: -1.2
        }

        Item { height: 6; width: 1 }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: "A minimalist music player, designed as a love letter to the 2000s."
            color: Theme.textDim
            font.family: Theme.fontFamily
            font.pixelSize: 15
            wrapMode: Text.WordWrap
        }

        Item { height: 32; width: 1 }

        Rectangle {
            width: parent.width
            height: cardContent.implicitHeight + 60
            radius: 20
            color: "#0bffffff"
            border.width: 1
            border.color: Theme.hairlineStrong

            Column {
                id: cardContent
                x: 30
                y: 30
                width: parent.width - 60
                spacing: 0

                Row {
                    visible: library.scanning
                    width: parent.width
                    spacing: 12

                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: "visualizer"
                        size: 24
                        color: Theme.accent
                    }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 4
                        Text {
                            text: "Scanning your library…"
                            color: Theme.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: "Reading tags and cover art. This can take a moment."
                            color: Theme.textDim
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                        }
                    }
                }

                Column {
                    visible: !library.scanning
                    width: parent.width
                    spacing: 0

                    Text {
                        text: "Choose your music folder"
                        color: Theme.text
                        font.family: Theme.fontFamily
                        font.pixelSize: 18
                        font.weight: Font.Bold
                    }

                    Item { height: 8; width: 1 }

                    Text {
                        width: parent.width
                        text: "mish scans .mp3, .flac, .wav and .ogg files. Your music stays on this computer."
                        color: Theme.textDim
                        font.family: Theme.fontFamily
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                        lineHeight: 1.25
                    }

                    Item { height: 20; width: 1 }

                    PillButton {
                        icon: "folder"
                        label: "Choose Folder"
                        buttonHeight: 44
                        onClicked: App.chooseFolder()
                    }

                    Item { height: 16; width: 1 }

                    Rectangle {
                        visible: library.error.length > 0
                        width: parent.width
                        height: errorText.implicitHeight + 24
                        radius: 10
                        color: "#1aff6e6e"
                        border.width: 1
                        border.color: "#40ff8282"

                        Text {
                            id: errorText
                            x: 14
                            y: 12
                            width: parent.width - 28
                            text: library.error
                            color: "#ffb4b4"
                            font.family: Theme.fontFamily
                            font.pixelSize: 13
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }

        Item { height: 26; width: 1 }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "mish " + Qt.application.version + "  ·  mp3 · flac · wav · ogg"
            color: Theme.textFaint
            font.family: Theme.fontFamily
            font.pixelSize: 12
        }
    }
}
