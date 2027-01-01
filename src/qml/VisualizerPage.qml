import QtQuick
import MishCore 1.0

import Mish
Item {
    id: root
    clip: true

    Rectangle {
        anchors.fill: parent
        color: "#03050f"
    }

    Visualizer {
        id: viz
        anchors.fill: parent
        audioPlayer: player
        active: library.trackCount > 0
        mode: player.calmMode ? 1 : 0
    }

    // Top overlay
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 110
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#9e000000" }
            GradientStop { position: 1.0; color: "#00000000" }
        }

        Row {
            x: 26
            y: 22
            spacing: 10

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "visualizer"
                size: 20
                color: "#4fdcff"
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "Visualizer"
                color: "#f5f5f7"
                font.family: Theme.fontFamily
                font.pixelSize: 21
                font.weight: Font.Bold
                font.letterSpacing: -0.3
            }
        }

        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: 26
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: -14
            width: modeRow.implicitWidth + 8
            height: 38
            radius: 19
            color: "#14ffffff"
            border.width: 1
            border.color: Theme.hairlineStrong

            Row {
                id: modeRow
                anchors.centerIn: parent
                spacing: 2

                Rectangle {
                    width: 78
                    height: 30
                    radius: 15
                    color: !player.calmMode ? Theme.accent : "transparent"
                    Behavior on color { ColorAnimation { duration: 150 } }
                    Text {
                        anchors.centerIn: parent
                        text: "Portal"
                        color: !player.calmMode ? "#04252e" : "#9eebebf5"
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
                    width: 78
                    height: 30
                    radius: 15
                    color: player.calmMode ? Theme.accent : "transparent"
                    Behavior on color { ColorAnimation { duration: 150 } }
                    Text {
                        anchors.centerIn: parent
                        text: "Calm"
                        color: player.calmMode ? "#04252e" : "#9eebebf5"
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
    }

    // Bottom overlay with current track
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 140
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#00000000" }
            GradientStop { position: 1.0; color: "#c7000000" }
        }

        Column {
            x: 30
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 24
            width: parent.width - 60
            spacing: 4

            Text {
                width: parent.width
                text: player.hasTrack ? player.title : "Nothing playing"
                elide: Text.ElideRight
                color: "#f5f5f7"
                font.family: Theme.fontFamily
                font.pixelSize: 20
                font.weight: Font.Bold
                font.letterSpacing: -0.3
            }
            Text {
                width: parent.width
                text: player.hasTrack ? player.artist + "  ·  " + player.album
                                      : "Pick a song and press play to wake the visualizer"
                elide: Text.ElideRight
                color: "#9eebebf5"
                font.family: Theme.fontFamily
                font.pixelSize: 14
            }
        }
    }
}
