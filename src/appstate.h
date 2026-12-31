#pragma once
// Persistent desktop state: settings (key=value mish_config.txt), playlists and
// the offline scrobble queue. The old config (a single line with the music
// folder path) is still understood so existing installs keep working.

#include <string>
#include <vector>

namespace app {

struct Playlist {
    std::string name;
    std::string coverPath;          // custom cover image picked by the user (may be empty)
    std::vector<std::string> paths; // full paths of the songs in the playlist
};

struct Config {
    std::string musicDir;
    bool setupComplete = false;
    bool introSeen = false;
    std::string mishName; // profile first name (mishID)
    std::string mishUser; // mishID username (lowercase)
    std::string mishId;   // local profile id ("MISH-XXXXXX")

    // Layout: 0 Classic, 1 Vinyl, 2 Minimal
    int layout = 0;

    // Theme: 0 Smoked, 1 AMOLED, 2 Clear
    int theme = 0;
    bool accentFromArt = false;
    bool blurredBg = true;
    float bgBlur = 8.0f;     // blur strength 0..20
    float bgRadius = 16.0f;  // corner radius of artwork / cards 0..32

    // Custom theme editor
    bool customTheme = false;
    float customBg[4] = {0.04f, 0.04f, 0.05f, 1.0f};
    float customAccent[4] = {0.35f, 0.75f, 0.95f, 1.0f};
    float customTint[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    float customBlur = 8.0f;
    std::string customBgImage;
    // Motion: 0 Still, 1 Slow scrolling, 2 Tilt parallax
    int motion = 0;

    // Special artist modes (mobile parity): auto-detected from the playing
    // track when artistModesEnabled is on. artistMode forces one mode for
    // preview: 0 Auto, 1 underscores, 2 Jane Remover, 3 Do It, 4 Beauty Sleep,
    // 5 SMILE! :D plus+.
    bool artistModesEnabled = true;
    int artistMode = 0;
    bool smileWall = true; // SMILE! :D plus+ scrolling album wall

    // Audio FX
    bool eqEnabled = false;
    float eq[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    int eqPreset = 0;
    float pitch = 0.0f; // -12..12 semitones
    float speed = 1.0f; // 0.5..2.0

    // AutoMix
    bool automix = false;
    int automixStyle = 0; // 0 Auto, 1 Crossfade, 2 Filter sweep, 3 Echo freeze, 4 Tape stop
    float automixSeconds = 4.0f;

    // Playback
    float volume = 85.0f;

    // Last.fm
    std::string lastfmKey;
    std::string lastfmSecret;
    std::string lastfmSession;
    std::string lastfmUser;
    std::string lastfmStatus;

    // Extras
    bool discordEnabled = true;
    bool popupEnabled = true;
    bool supportersUnlocked = false;

    // Library
    std::vector<std::string> extraFolders;
    std::vector<std::string> extraFiles;
    std::vector<std::string> removedPaths; // hidden from library ("Remove" in Songs list)
    std::vector<Playlist> playlists;
};

Config loadConfig();
void saveConfig(const Config& c);

struct Scrobble {
    std::string artist;
    std::string title;
    std::string album;
    std::string timestamp;
};

std::vector<Scrobble> loadScrobbles(const std::string& file = "mish_scrobbles.txt");
void saveScrobbles(const std::vector<Scrobble>& list, const std::string& file = "mish_scrobbles.txt");

} // namespace app
