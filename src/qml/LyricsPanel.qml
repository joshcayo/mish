import QtQuick

import Mish
// Lyric lines for the playing track. Synced lines highlight the current line
// and scroll it to the middle. Plain (unsynced) lines stay still.
Item {
    id: root

    ListView {
        id: list
        anchors.fill: parent
        clip: true
        interactive: false
        boundsBehavior: Flickable.StopAtBounds
        model: lyrics.lines
        cacheBuffer: 600

        delegate: Item {
            id: row
            required property var modelData
            required property int index
            readonly property bool active: lyrics.synced && index === lyrics.activeLine
            width: list.width
            height: textItem.implicitHeight + 26

            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 3
                height: parent.height - 14
                radius: 1.5
                color: Theme.accent
                opacity: row.active ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: 240 } }
            }

            Text {
                id: textItem
                x: 16
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 16
                text: row.modelData.text
                color: (row.active || !lyrics.synced)
                       ? "#f5f5f7"
                       : (Math.abs(row.index - lyrics.activeLine) <= 1 ? "#b3ebebf5" : "#66ebebf5")
                font.family: Theme.fontFamily
                font.pixelSize: 18
                font.weight: row.active ? Font.DemiBold : Font.Medium
                wrapMode: Text.WordWrap
                lineHeight: 1.16
                Behavior on color { ColorAnimation { duration: 260 } }
            }
        }
    }

    NumberAnimation {
        id: slide
        target: list
        property: "contentY"
        duration: 420
        easing.type: Easing.OutCubic
    }

    function scrollToActive() {
        if (!lyrics.synced || lyrics.activeLine < 0)
            return
        var item = list.itemAtIndex(lyrics.activeLine)
        if (!item) {
            list.positionViewAtIndex(lyrics.activeLine, ListView.Center)
            return
        }
        var maxY = Math.max(0, list.contentHeight - list.height)
        var target = item.y + item.height / 2 - list.height / 2
        slide.to = Math.max(0, Math.min(maxY, target))
        slide.restart()
    }

    Connections {
        target: lyrics
        function onActiveLineChanged() { root.scrollToActive() }
        function onLinesChanged() {
            list.contentY = 0
            Qt.callLater(root.scrollToActive)
        }
    }

    Component.onCompleted: Qt.callLater(root.scrollToActive)
    onHeightChanged: Qt.callLater(root.scrollToActive)
}
