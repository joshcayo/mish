#pragma once
// Synced lyrics for desktop mish.
// Looks for a sidecar .lrc next to the audio file first, then for embedded
// lyrics (ID3 USLT / Vorbis LYRICS tag). Plain (unsynced) lyrics are shown as
// a scrolling text list; LRC timestamps drive the highlighted line.

#include <filesystem>
#include <string>
#include <vector>

namespace lyrics {

struct Line {
    float time = -1.0f; // seconds; -1 = unsynced line
    std::string text;
};

struct Lyrics {
    bool synced = false;
    std::vector<Line> lines;
    std::string source; // "lrc", "embedded" or "" when empty
};

Lyrics load(const std::filesystem::path& audioPath);

// Parses LRC / plain lyric text (also used by the online lrclib fetch).
Lyrics parse(const std::string& text, const std::string& source);

// Mobile parity: lrclib.net lookup by artist + track name. Blocks while
// downloading, so call it from a worker thread. Sets error on failure.
Lyrics fetchOnline(const std::string& artist, const std::string& title, std::string& error);

// Returns the index of the active synced line for time t, or -1.
int currentLine(const Lyrics& l, float t);

} // namespace lyrics
