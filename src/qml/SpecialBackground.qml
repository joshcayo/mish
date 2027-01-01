import QtQuick

import Mish
// Full-window backgrounds for the mobile "special artist modes":
// underscores, Jane Remover, Beauty Sleep video and the SMILE! :D plus+ wall.
Item {
    id: root
    property bool live: true
    visible: special.backgroundActive

    // ---- underscores: white image wash, paired with the light text palette ----
    Rectangle {
        anchors.fill: parent
        visible: special.mode === 1
        color: "#f7f7f4"
    }
    Image {
        anchors.fill: parent
        visible: special.mode === 1
        source: "qrc:/backgrounds/IMG_0451.jpg"
        fillMode: Image.PreserveAspectCrop
        smooth: true
        sourceSize: Qt.size(Math.max(1, Math.round(width)), Math.max(1, Math.round(height)))
        cache: true
    }
    Rectangle {
        anchors.fill: parent
        visible: special.mode === 1
        color: "#80ffffff"
    }

    // ---- Jane Remover: dark photo backdrop ----
    Rectangle {
        anchors.fill: parent
        visible: special.mode === 2
        color: "#101014"
    }
    Image {
        anchors.fill: parent
        visible: special.mode === 2
        source: "qrc:/backgrounds/IMG_0465.jpg"
        fillMode: Image.PreserveAspectCrop
        smooth: true
        sourceSize: Qt.size(Math.max(1, Math.round(width)), Math.max(1, Math.round(height)))
        cache: true
    }
    Rectangle {
        anchors.fill: parent
        visible: special.mode === 2
        color: "#4f000000"
    }

    // ---- Beauty Sleep: looping muted video background ----
    Rectangle {
        anchors.fill: parent
        visible: special.mode === 4
        color: "#000000"
    }
    Image {
        anchors.fill: parent
        visible: special.mode === 4 && special.hasBeautySleep
        source: visible ? "image://special/beauty-" + special.frameSerial : ""
        cache: false
        asynchronous: false
        fillMode: Image.PreserveAspectCrop
        smooth: true
        sourceSize: Qt.size(Math.max(1, Math.round(width)), Math.max(1, Math.round(height)))
    }
    Rectangle {
        anchors.fill: parent
        visible: special.mode === 4
        color: "#33000000"
    }

    // ---- SMILE! :D plus+: scrolling, tilted wall of the current album art ----
    Item {
        id: wall
        anchors.fill: parent
        visible: special.mode === 5
        clip: true

        readonly property real tile: 150
        readonly property real spacing: 8
        readonly property real step: tile + spacing
        readonly property real speed: 12 + (Math.max(60, Math.min(180, special.bpm > 0 ? special.bpm : 100)) - 60) / 120 * 55
        property real scroll: 0

        Rectangle {
            anchors.fill: parent
            color: "#000000"
        }

        Image {
            id: wallArt
            visible: false
            source: (special.mode === 5 && player.artId.length > 0)
                    ? "image://art/cover:0.03:" + player.artId
                    : ""
            sourceSize: Qt.size(300, 300)
            fillMode: Image.PreserveAspectCrop
            smooth: true
            cache: true
            asynchronous: false
            onStatusChanged: if (status === Image.Ready) canvas.requestPaint()
        }

        Canvas {
            id: canvas
            anchors.fill: parent
            onPaint: {
                var ctx = getContext("2d")
                var w = width
                var h = height
                ctx.reset()
                ctx.fillStyle = "#000000"
                ctx.fillRect(0, 0, w, h)
                if (wallArt.status !== Image.Ready)
                    return

                ctx.save()
                ctx.translate(w / 2, h / 2)
                ctx.rotate(-15 * Math.PI / 180)
                var step = wall.step
                var tile = wall.tile
                var reach = Math.ceil((Math.sqrt(w * w + h * h) / 2) / step) + 2
                for (var r = -reach; r <= reach; ++r) {
                    var dir = (Math.abs(r) % 2 === 0) ? 1 : -1
                    var off = wall.scroll * dir
                    for (var c = -reach; c <= reach; ++c) {
                        var x = c * step + off - tile / 2
                        var y = r * step - tile / 2
                        ctx.drawImage(wallArt, x, y, tile, tile)
                    }
                }
                ctx.restore()
            }
        }

        Rectangle {
            anchors.fill: parent
            color: "#66000000"
        }

        Timer {
            interval: 33
            repeat: true
            running: wall.visible && root.live && player.playing
            onTriggered: wall.scroll = (wall.scroll + (wall.speed + special.beatPulse * 5) * 0.033) % wall.step
        }

        onScrollChanged: canvas.requestPaint()
        Connections {
            target: special
            function onBeatChanged() {
                if (wall.visible && root.live)
                    canvas.requestPaint()
            }
        }
        onVisibleChanged: if (visible) canvas.requestPaint()
    }
}
