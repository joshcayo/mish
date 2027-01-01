import QtQuick

import Mish
// Rounded background made from the album art: a tiny cached palette drawn as
// slowly drifting, wavy blobs. Falls back to the seeded theme palette.
Item {
    id: root
    property string artId: ""
    property string seed: ""
    property real radius: 18
    property bool animated: true
    property real phase: 0

    readonly property var palette: {
        if (artId.length === 0)
            return []
        var p = library.artPalette(artId)
        return p ? p : []
    }
    readonly property var fallback: Theme.paletteFor(seed.length > 0 ? seed : artId)
    readonly property color c0: palette.length > 0 ? palette[0] : fallback[0]
    readonly property color c1: palette.length > 1 ? palette[1]
                               : (palette.length > 0 ? palette[0] : fallback[1])
    readonly property color c2: palette.length > 2 ? palette[2]
                               : (palette.length > 1 ? palette[1] : fallback[1])

    onC0Changed: canvas.requestPaint()
    onC1Changed: canvas.requestPaint()
    onC2Changed: canvas.requestPaint()
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()
    onVisibleChanged: if (visible) canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        antialiasing: true
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            var w = width
            var h = height
            if (w <= 0 || h <= 0)
                return
            var r = Math.min(root.radius, Math.min(w, h) / 2)
            ctx.beginPath()
            ctx.moveTo(r, 0)
            ctx.lineTo(w - r, 0)
            ctx.quadraticCurveTo(w, 0, w, r)
            ctx.lineTo(w, h - r)
            ctx.quadraticCurveTo(w, h, w - r, h)
            ctx.lineTo(r, h)
            ctx.quadraticCurveTo(0, h, 0, h - r)
            ctx.lineTo(0, r)
            ctx.quadraticCurveTo(0, 0, r, 0)
            ctx.closePath()
            ctx.clip()

            var base = ctx.createLinearGradient(0, 0, w, h)
            base.addColorStop(0, css(root.c0, 1))
            base.addColorStop(0.48, css(root.c1, 1))
            base.addColorStop(1, css(root.c2, 1))
            ctx.fillStyle = base
            ctx.fillRect(0, 0, w, h)

            var t = root.phase
            var span = Math.max(w, h)
            // Slow, stretched blobs drifting in and out like waves.
            blob(ctx, root.c2, w * (0.70 + 0.20 * Math.sin(t * 0.65)),
                 h * (0.30 + 0.28 * Math.cos(t * 0.45)), span * 0.58, 0.72,
                 0.35 + 0.25 * Math.sin(t * 0.3), 1.75, 0.62)
            blob(ctx, root.c0, w * (0.20 + 0.18 * Math.cos(t * 0.5 + 1.1)),
                 h * (0.70 + 0.25 * Math.sin(t * 0.55 + 0.4)), span * 0.52, 0.68,
                 -0.4 + 0.3 * Math.cos(t * 0.25), 1.6, 0.7)
            blob(ctx, root.c1, w * (0.50 + 0.26 * Math.sin(t * 0.35 + 2.0)),
                 h * (0.55 + 0.32 * Math.cos(t * 0.4 + 1.2)), span * 0.46, 0.5,
                 0.8 + 0.3 * Math.sin(t * 0.22 + 1.0), 1.9, 0.58)

            var shade = ctx.createLinearGradient(0, 0, w, 0)
            shade.addColorStop(0, "rgba(0,0,0,0.20)")
            shade.addColorStop(0.5, "rgba(0,0,0,0)")
            shade.addColorStop(1, "rgba(0,0,0,0.22)")
            ctx.fillStyle = shade
            ctx.fillRect(0, 0, w, h)
        }
    }

    Timer {
        interval: 40
        repeat: true
        running: root.animated && root.visible && App.page === "home"
        onTriggered: {
            root.phase += 0.03
            if (root.phase > 12566)
                root.phase = 0
            canvas.requestPaint()
        }
    }

    function css(c, alpha) {
        return "rgba(" + Math.round(c.r * 255) + "," + Math.round(c.g * 255)
                + "," + Math.round(c.b * 255) + "," + alpha + ")"
    }

    function blob(ctx, c, x, y, rad, alpha, rot, sx, sy) {
        ctx.save()
        ctx.translate(x, y)
        ctx.rotate(rot)
        ctx.scale(sx, sy)
        var g = ctx.createRadialGradient(0, 0, 0, 0, 0, rad)
        g.addColorStop(0, css(c, alpha))
        g.addColorStop(0.5, css(c, alpha * 0.45))
        g.addColorStop(1, css(c, 0))
        ctx.fillStyle = g
        ctx.beginPath()
        ctx.arc(0, 0, rad, 0, Math.PI * 2)
        ctx.fill()
        ctx.restore()
    }
}
