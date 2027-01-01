import QtQuick

import Mish
// Rounded background made from the album art: a tiny cached palette drawn as
// waves rolling across the card plus soft colour blobs. Falls back to a seeded
// theme palette when the track has no cover art.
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
    onPhaseChanged: canvas.requestPaint()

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

            var a = rgb(root.c0)
            var b = rgb(root.c1)
            var c = rgb(root.c2)
            var hi = mix(c, [255, 255, 255], 0.45)
            var lo = mix(a, [0, 0, 0], 0.5)

            var base = ctx.createLinearGradient(0, 0, w, h)
            base.addColorStop(0, css(lo, 1))
            base.addColorStop(0.5, css(b, 1))
            base.addColorStop(1, css(a, 1))
            ctx.fillStyle = base
            ctx.fillRect(0, 0, w, h)

            var t = root.phase

            // Soft colour blobs drifting across the card.
            blob(ctx, hi, w * (0.64 + 0.22 * Math.sin(t + 0.6)),
                 h * (0.28 + 0.26 * Math.cos(t + 0.3)), Math.max(w, h) * 0.42, 0.6)
            blob(ctx, a, w * (0.24 + 0.20 * Math.cos(t + 1.9)),
                 h * (0.72 + 0.24 * Math.sin(t + 0.8)), Math.max(w, h) * 0.40, 0.6)

            // Waves rolling across the card: the main moving layer.
            wave(ctx, w, h, hi, 0.30, 0.20, 1.6, 1, 0.4, 0.55, 0.05)
            wave(ctx, w, h, b, 0.52, 0.22, 1.15, -2, 1.7, 0.62, 0.10)
            wave(ctx, w, h, lo, 0.78, 0.24, 0.9, 1, 2.9, 0.72, 0.28)

            var shade = ctx.createLinearGradient(0, 0, w, 0)
            shade.addColorStop(0, "rgba(0,0,0,0.16)")
            shade.addColorStop(0.5, "rgba(0,0,0,0)")
            shade.addColorStop(1, "rgba(0,0,0,0.16)")
            ctx.fillStyle = shade
            ctx.fillRect(0, 0, w, h)
        }
    }

    Timer {
        interval: 33
        repeat: true
        running: root.animated && root.visible
        onTriggered: root.phase = (root.phase + 0.07) % (Math.PI * 2)
    }

    function rgb(c) {
        var s = String(c)
        if (s.charAt(0) === "#") {
            var hex = s.substring(1)
            if (hex.length === 8)
                return [parseInt(hex.substr(2, 2), 16), parseInt(hex.substr(4, 2), 16),
                        parseInt(hex.substr(6, 2), 16)]
            if (hex.length === 6)
                return [parseInt(hex.substr(0, 2), 16), parseInt(hex.substr(2, 2), 16),
                        parseInt(hex.substr(4, 2), 16)]
        }
        return [Math.round(c.r * 255), Math.round(c.g * 255), Math.round(c.b * 255)]
    }

    function mix(x, y, t) {
        return [Math.round(x[0] + (y[0] - x[0]) * t),
                Math.round(x[1] + (y[1] - x[1]) * t),
                Math.round(x[2] + (y[2] - x[2]) * t)]
    }

    function css(rgbv, alpha) {
        return "rgba(" + rgbv[0] + "," + rgbv[1] + "," + rgbv[2] + "," + alpha + ")"
    }

    function blob(ctx, rgbv, x, y, rad, alpha) {
        var g = ctx.createRadialGradient(x, y, 0, x, y, rad)
        g.addColorStop(0, css(rgbv, alpha))
        g.addColorStop(0.5, css(rgbv, alpha * 0.45))
        g.addColorStop(1, css(rgbv, 0))
        ctx.fillStyle = g
        ctx.beginPath()
        ctx.arc(x, y, rad, 0, Math.PI * 2)
        ctx.fill()
    }

    function wave(ctx, w, h, rgbv, baseY, amp, cycles, speed, off, topAlpha, bottomAlpha) {
        var steps = 80
        ctx.beginPath()
        for (var i = 0; i <= steps; ++i) {
            var u = i / steps
            var ang = u * cycles * Math.PI * 2 + speed * root.phase + off
            var y = (baseY + amp * Math.sin(ang) + amp * 0.45 * Math.sin(ang * 2.0 + 1.1)) * h
            if (i === 0)
                ctx.moveTo(0, y)
            else
                ctx.lineTo(u * w, y)
        }
        ctx.lineTo(w, h + 1)
        ctx.lineTo(0, h + 1)
        ctx.closePath()
        var g = ctx.createLinearGradient(0, (baseY - amp * 1.4) * h, 0, h)
        g.addColorStop(0, css(rgbv, topAlpha))
        g.addColorStop(0.45, css(rgbv, topAlpha * 0.38))
        g.addColorStop(1, css(rgbv, bottomAlpha))
        ctx.fillStyle = g
        ctx.fill()
    }
}
