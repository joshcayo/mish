<div align="center">

```
           _     _     
 _ __ ___ (_)___| |__  
| '_ ` _ \| / __| '_ \
| | | | | | \__ \ | | |
|_| |_| |_|_|___/_| |_|
```

# mish 🎵

<img src="assets/mishicon.png" width="150">

**mish (C) 2026 by josh**

![GitHub release](https://img.shields.io/github/v/release/joshcayo/mish?style=for-the-badge)
![GitHub stars](https://img.shields.io/github/stars/joshcayo/mish?style=for-the-badge)
![GitHub license](https://img.shields.io/github/license/joshcayo/mish?style=for-the-badge)
![Status](https://img.shields.io/badge/status-early%20beta-orange?style=for-the-badge)

</div>

---

> a minimalist music player, designed as a love letter to the 2000s.

mish is a light music player focused on simplicity, nostalgia, and aesthetic. The interface is built with Qt Quick (QML), with SFML Audio for playback and TagLib for metadata and album art.

mish is currently in early ALPHA. If you find any bugs, don't hesitate to report!

---

## ✨ Features

- modern desktop interface with a sidebar, album and artist pages, search, queue and a full Now Playing screen
- two visualizer modes: Portal and Calm
- special artist modes: Do It video artwork, Beauty Sleep video background, Smile Plus album wall and the Underscores / Jane Remover looks (toggle them in Settings)
- automatic album art detection
- automatic music folder scanning (use "Scan now" in Settings to refresh; auto-scan is every 2 minutes)
- MP3 / WAV / OGG support (ID3 tags)
- FLAC support
- shuffle, repeat (off / all / one), seek and volume
- Discord Rich Presence
- remembers your settings
- first-run setup screen to pick your music folder

---

## 🚀 Getting Started

### First launch

When you open mish for the first time, it asks you to choose your music folder.
mish then scans that folder for music and saves the path to `mish_config.txt` in the
folder you launched it from. Playback settings (volume, shuffle, repeat, visualizer
mode) are saved with Qt Settings.

### Build from source

You need CMake 3.21+, a C++17 compiler, Qt 6.5+ (Core, Gui, Quick, Qml, Concurrent),
SFML 3 (Audio, System) and TagLib. On Linux you also need libcurl and OpenSSL.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

If Qt or SFML is installed in a custom prefix, pass it with
`-DCMAKE_PREFIX_PATH="/path/to/qt;/path/to/sfml"`.

Run the app from the folder that holds your music, or create `mish_config.txt`
there with the music folder path on its single line.

---

## 📁 Important Files

```
mish_config.txt
```

This file stores the path to your music folder. Do not delete it if you want mish
to keep your library.

---

## 🛠️ Roadmap

things planned for future versions:

- [ ] better playlist management
- [✓] more visual effects (visualizer / calm mode)
- [✓] improved album art handling
- [✓] equalizer
- [ ] customizable themes
- [ ] more audio formats
- [✓] Linux support

---

## 🐛 Known Issues

because mish is still alpha, there may be issues. Fortunately, they are currently unknown, but don't hesitate to report!

---

## 💙 Credits

made by **josh**

mish is a personal project built out of love for winamp.

thanks for trying it :)

---

## 📜 License
mish is licensed under the GNU General Public License v3.
see [LICENSE.TXT](LICENSE.txt) for details :P
