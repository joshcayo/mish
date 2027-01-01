pragma Singleton
import QtQuick

QtObject {
    // The underscores mode is a black-on-white look; every other mode stays dark.
    readonly property bool light: App.underscoresMode
    readonly property bool specialBg: App.specialBackgroundActive

    // Base surfaces
    readonly property color bg: light ? "#f2f2ee" : "#0b0b0f"
    readonly property color bgDeep: light ? "#e9e9e4" : "#07070a"
    readonly property color sidebar: light ? "#d9f2f2ee" : (specialBg ? "#cc101015" : "#101015")
    readonly property color panel: light ? "#f7f7f3" : (specialBg ? "#e613131a" : "#15151c")
    readonly property color playerBar: light ? "#d9f2f2ee" : (specialBg ? "#cc111116" : "#111116")
    readonly property color card: light ? "#0d000000" : "#0bffffff"
    readonly property color cardHover: light ? "#14000000" : "#13ffffff"
    readonly property color inset: light ? "#08000000" : "#06ffffff"

    // Text
    readonly property color text: light ? "#111114" : "#f5f5f7"
    readonly property color textDim: light ? "#a6111114" : "#9eebebf5"
    readonly property color textFaint: light ? "#73111114" : "#5cebebf5"

    // mish green accent
    readonly property color accent: light ? "#1f7a3a" : "#a6e3a1"
    readonly property color accentSoft: light ? "#261f7a3a" : "#29a6e3a1"
    readonly property color accentInk: light ? "#ffffff" : "#102610"

    readonly property color hairline: light ? "#1a000000" : "#13ffffff"
    readonly property color hairlineStrong: light ? "#29000000" : "#21ffffff"

    // Shared control colours
    readonly property color hover: light ? "#14000000" : "#14ffffff"
    readonly property color track: light ? "#29000000" : "#29ffffff"
    readonly property color sliderFill: light ? "#cc111114" : "#d1ebebf5"
    readonly property color fieldBg: light ? "#0d000000" : "#11ffffff"
    readonly property color buttonSoft: light ? "#14000000" : "#12ffffff"
    readonly property color buttonSoftHover: light ? "#1f000000" : "#21ffffff"
    readonly property color toggleOff: light ? "#29000000" : "#29ffffff"
    readonly property color playIcon: light ? "#f5f5f7" : "#0c0c10"

    // Shade overlays over artwork / special backgrounds
    readonly property color heroLeft: light ? "#ccf2f2ee" : "#8c08080c"
    readonly property color heroMid: light ? "#80f2f2ee" : "#1a08080c"
    readonly property color heroRight: light ? "#b3f2f2ee" : "#4008080c"
    readonly property color headerShadeTop: light ? "#b3f2f2ee" : "#4c08080c"
    readonly property color headerShadeMid: light ? "#66f2f2ee" : "#990b0b0f"

    readonly property string fontFamily: "Inter"
    readonly property string brandFontFamily: "Dela Gothic One"
    readonly property int sidebarWidth: 226
    readonly property int playerHeight: 88
    readonly property real pagePadding: 34

    readonly property var palettes: [
        ["#243b7a", "#0b6c7d"],
        ["#4c2a85", "#8e2f6b"],
        ["#0f6461", "#155e75"],
        ["#7a3418", "#a15c12"],
        ["#1b3a8f", "#0c6f84"],
        ["#5b1e72", "#283593"],
        ["#7b1e4d", "#3f2a86"],
        ["#0c513f", "#0f5f72"],
        ["#3f2d7a", "#7a2e5c"],
        ["#123a68", "#0d6970"]
    ]

    function paletteFor(seed) {
        var s = String(seed || "mish")
        var h = 0
        for (var i = 0; i < s.length; ++i)
            h = (h * 31 + s.charCodeAt(i)) % 100000
        return palettes[h % palettes.length]
    }

    function clamp(v, lo, hi) {
        return Math.max(lo, Math.min(hi, v))
    }
}
