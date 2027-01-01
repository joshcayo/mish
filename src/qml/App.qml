pragma Singleton
import QtQuick

QtObject {
    id: app

    property string page: "home"
    property string detailType: ""
    property string detailKey: ""
    property bool nowPlayingOpen: false
    property bool queueOpen: false
    property string searchQuery: ""

    // Special artist modes (mobile parity)
    readonly property bool underscoresMode: special.mode === 1
    readonly property bool specialBackgroundActive: special.backgroundActive

    signal chooseFolderRequested()

    function go(pageName) {
        detailType = ""
        detailKey = ""
        nowPlayingOpen = false
        if (pageName !== "search")
            searchQuery = ""
        page = pageName
    }

    function openAlbum(key) {
        if (!key)
            return
        page = "albums"
        detailType = "album"
        detailKey = key
        nowPlayingOpen = false
    }

    function openArtist(name) {
        if (!name)
            return
        page = "artists"
        detailType = "artist"
        detailKey = name
        nowPlayingOpen = false
    }

    function closeDetail() {
        detailType = ""
        detailKey = ""
    }

    function openNowPlaying() {
        if (player.hasTrack)
            nowPlayingOpen = true
        queueOpen = false
    }

    function closeNowPlaying() {
        nowPlayingOpen = false
    }

    function openQueue() {
        queueOpen = true
    }

    function closeQueue() {
        queueOpen = false
    }

    function chooseFolder() {
        chooseFolderRequested()
    }

    function fmt(sec) {
        if (!(sec > 0) || !isFinite(sec))
            return "0:00"
        var t = Math.floor(sec)
        var s = t % 60
        return Math.floor(t / 60) + ":" + (s < 10 ? "0" + s : s)
    }

    function escelide(str, max) {
        if (!str)
            return ""
        return str.length > max ? str.slice(0, max - 1) + "…" : str
    }
}
