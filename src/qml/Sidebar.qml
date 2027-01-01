import QtQuick

import Mish
Rectangle {
    id: root
    width: Theme.sidebarWidth
    color: Theme.sidebar

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: Theme.hairline
    }

    // Subtle top glow so the sidebar does not look flat.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 180
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#0e4fdcff" }
            GradientStop { position: 1.0; color: "#004fdcff" }
        }
    }

    // Brand
    Item {
        id: brand
        x: 20
        y: 26
        width: parent.width - 40
        height: 36

        Rectangle {
            width: 34
            height: 34
            radius: 9
            color: "#000000"
            border.width: 1
            border.color: Theme.hairlineStrong

            Image {
                anchors.fill: parent
                anchors.margins: -3
                source: "qrc:/mishicon.png"
                sourceSize: Qt.size(80, 80)
                fillMode: Image.PreserveAspectFit
                smooth: true
            }
        }

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 46
            anchors.verticalCenter: parent.verticalCenter
            text: "mish"
            color: Theme.text
            font.family: Theme.fontFamily
            font.pixelSize: 21
            font.weight: Font.Bold
            font.letterSpacing: -0.5
        }
    }

    // Main navigation
    Column {
        id: mainNav
        x: 0
        y: 94
        width: parent.width
        spacing: 2

        SidebarItem {
            width: parent.width
            icon: "home"
            label: "Listen Now"
            active: App.detailType === "" && App.page === "home"
            onClicked: App.go("home")
        }
        SidebarItem {
            width: parent.width
            icon: "search"
            label: "Search"
            active: App.detailType === "" && App.page === "search"
            onClicked: App.go("search")
        }

        Item { width: 1; height: 18 }

        Text {
            x: 24
            bottomPadding: 4
            text: "LIBRARY"
            color: Theme.textFaint
            font.family: Theme.fontFamily
            font.pixelSize: 12
            font.weight: Font.DemiBold
            font.letterSpacing: 1.2
        }

        SidebarItem {
            width: parent.width
            icon: "songs"
            label: "Songs"
            active: App.detailType === "" && App.page === "songs"
            onClicked: App.go("songs")
        }
        SidebarItem {
            width: parent.width
            icon: "albums"
            label: "Albums"
            active: App.detailType === "" && App.page === "albums"
            onClicked: App.go("albums")
        }
        SidebarItem {
            width: parent.width
            icon: "artists"
            label: "Artists"
            active: App.detailType === "" && App.page === "artists"
            onClicked: App.go("artists")
        }

        Item { width: 1; height: 18 }

        Text {
            x: 24
            bottomPadding: 4
            text: "EXPERIENCE"
            color: Theme.textFaint
            font.family: Theme.fontFamily
            font.pixelSize: 12
            font.weight: Font.DemiBold
            font.letterSpacing: 1.2
        }

        SidebarItem {
            width: parent.width
            icon: "visualizer"
            label: "Visualizer"
            active: App.detailType === "" && App.page === "visualizer"
            onClicked: App.go("visualizer")
        }
    }

    // Footer
    Item {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 14
        height: 62

        Rectangle {
            x: 18
            y: 0
            width: parent.width - 36
            height: 1
            color: Theme.hairline
        }

        SidebarItem {
            anchors.top: parent.top
            anchors.topMargin: 10
            width: parent.width
            icon: "settings"
            label: "Settings"
            active: App.detailType === "" && App.page === "settings"
            onClicked: App.go("settings")
        }
    }
}
