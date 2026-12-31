#include "appstate.h"

#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

namespace app {

namespace {

const char* kConfigFile = "mish_config.txt";

std::string clean(std::string s)
{
    for (char& c : s) {
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    }
    return s;
}

std::vector<std::string> split(const std::string& s, char sep)
{
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) { out.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    out.push_back(cur);
    return out;
}

std::string join(const std::vector<std::string>& parts, char sep)
{
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i) out.push_back(sep);
        out += parts[i];
    }
    return out;
}

bool toBool(const std::string& v) { return v == "1" || v == "true"; }
std::string fromBool(bool b) { return b ? "1" : "0"; }

float toFloat(const std::string& v, float fallback)
{
    try { return std::stof(v); } catch (...) { return fallback; }
}

int toInt(const std::string& v, int fallback)
{
    try { return std::stoi(v); } catch (...) { return fallback; }
}

std::string fromFloat(float v)
{
    std::ostringstream ss;
    ss.precision(6);
    ss << v;
    return ss.str();
}

std::string joinFloats(const float* v, int n, char sep = ',')
{
    std::string out;
    for (int i = 0; i < n; ++i) {
        if (i) out.push_back(sep);
        out += fromFloat(v[i]);
    }
    return out;
}

void parseFloats(const std::string& s, float* out, int n, char sep = ',')
{
    std::vector<std::string> p = split(s, sep);
    for (int i = 0; i < n && i < (int)p.size(); ++i) out[i] = toFloat(p[i], out[i]);
}

} // namespace

Config loadConfig()
{
    Config c;

    std::ifstream f(kConfigFile);
    if (!f.is_open()) return c;

    std::string firstLine;
    std::map<std::string, std::string> kv;

    bool legacy = false;
    bool first = true;
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (first) {
            first = false;
            firstLine = line;
            if (line.find('=') == std::string::npos) {
                legacy = true;
                if (!line.empty()) {
                    c.musicDir = line;
                    c.setupComplete = true;
                    c.introSeen = true;
                }
                continue;
            }
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        kv[line.substr(0, eq)] = line.substr(eq + 1);
    }
    (void)legacy;

    auto get = [&](const std::string& k, const std::string& def = "") -> std::string {
        auto it = kv.find(k);
        return it == kv.end() ? def : it->second;
    };

    if (!legacy) {
        c.musicDir = get("music_dir");
        c.setupComplete = toBool(get("setup_complete", c.musicDir.empty() ? "0" : "1"));
        c.introSeen = toBool(get("intro_seen", "0"));
    }
    c.mishName = get("mish_name");
    c.mishUser = get("mish_user");
    c.mishId = get("mish_id");
    c.layout = toInt(get("layout"), c.layout);
    c.theme = toInt(get("theme"), c.theme);
    c.accentFromArt = toBool(get("accent_from_art", "0"));
    // One-time migration to the iOS-style shell: existing installs start with
    // the Apple-red accent instead of the old art-derived lilac one.
    if (!toBool(get("apple_ui", "0"))) c.accentFromArt = false;
    c.blurredBg = toBool(get("blurred_bg", "1"));
    c.bgBlur = toFloat(get("bg_blur"), c.bgBlur);
    c.bgRadius = toFloat(get("bg_radius"), c.bgRadius);
    c.customTheme = toBool(get("custom_theme", "0"));
    parseFloats(get("custom_bg", joinFloats(c.customBg, 4)), c.customBg, 4);
    parseFloats(get("custom_accent", joinFloats(c.customAccent, 4)), c.customAccent, 4);
    parseFloats(get("custom_tint", joinFloats(c.customTint, 4)), c.customTint, 4);
    c.customBlur = toFloat(get("custom_blur"), c.customBlur);
    c.customBgImage = get("custom_bg_image");
    c.motion = toInt(get("motion"), c.motion);
    c.artistModesEnabled = toBool(get("artist_modes_enabled", "1"));
    c.artistMode = toInt(get("artist_mode"), c.artistMode);
    c.smileWall = toBool(get("smile_wall", "1"));
    c.eqEnabled = toBool(get("eq_enabled", "0"));
    parseFloats(get("eq_gains", "0,0,0,0,0,0,0,0,0"), c.eq, 9);
    c.eqPreset = toInt(get("eq_preset"), c.eqPreset);
    c.pitch = toFloat(get("pitch"), c.pitch);
    c.speed = toFloat(get("speed"), c.speed);
    c.automix = toBool(get("automix", "0"));
    c.automixStyle = toInt(get("automix_style"), c.automixStyle);
    c.automixSeconds = toFloat(get("automix_seconds"), c.automixSeconds);
    c.volume = toFloat(get("volume"), c.volume);
    c.lastfmKey = get("lastfm_key");
    c.lastfmSecret = get("lastfm_secret");
    c.lastfmSession = get("lastfm_session");
    c.lastfmUser = get("lastfm_user");
    c.lastfmStatus = get("lastfm_status");
    c.discordEnabled = toBool(get("discord_enabled", "1"));
    c.popupEnabled = toBool(get("popup_enabled", "1"));
    c.supportersUnlocked = toBool(get("supporters_unlocked", "0"));

    std::string extras = get("extra_folders");
    if (!extras.empty()) c.extraFolders = split(extras, '\x1f');
    extras = get("extra_files");
    if (!extras.empty()) c.extraFiles = split(extras, '\x1f');
    extras = get("removed_paths");
    if (!extras.empty()) c.removedPaths = split(extras, '\x1f');

    // Playlists: "playlist=<name>\t<cover>\t<path>..."
    for (const auto& item : kv) {
        if (item.first != "playlist") continue;
        std::vector<std::string> parts = split(item.second, '\t');
        if (parts.empty() || parts[0].empty()) continue;
        Playlist p;
        p.name = parts[0];
        if (parts.size() > 1) p.coverPath = parts[1];
        for (size_t i = 2; i < parts.size(); ++i) {
            if (!parts[i].empty()) p.paths.push_back(parts[i]);
        }
        c.playlists.push_back(std::move(p));
    }

    // Clamp ranges in case the file was edited by hand.
    if (c.theme < 0 || c.theme > 2) c.theme = 0;
    if (c.layout < 0 || c.layout > 2) c.layout = 0;
    if (c.motion < 0 || c.motion > 2) c.motion = 0;
    if (c.artistMode < 0 || c.artistMode > 5) c.artistMode = 0;
    if (c.volume < 0) c.volume = 0;
    if (c.volume > 100) c.volume = 100;
    if (c.speed < 0.5f) c.speed = 0.5f;
    if (c.speed > 2.0f) c.speed = 2.0f;
    if (c.pitch < -12.f) c.pitch = -12.f;
    if (c.pitch > 12.f) c.pitch = 12.f;

    return c;
}

void saveConfig(const Config& c)
{
    std::ofstream f(kConfigFile);
    if (!f.is_open()) return;
    const char sep = '\x1f'; // unit separator: keeps lists on one config line

    f << "music_dir=" << clean(c.musicDir) << "\n";
    f << "setup_complete=" << fromBool(c.setupComplete) << "\n";
    f << "intro_seen=" << fromBool(c.introSeen) << "\n";
    f << "mish_name=" << clean(c.mishName) << "\n";
    f << "mish_user=" << clean(c.mishUser) << "\n";
    f << "mish_id=" << clean(c.mishId) << "\n";
    f << "layout=" << c.layout << "\n";
    f << "theme=" << c.theme << "\n";
    f << "accent_from_art=" << fromBool(c.accentFromArt) << "\n";
    f << "apple_ui=1\n";
    f << "blurred_bg=" << fromBool(c.blurredBg) << "\n";
    f << "bg_blur=" << fromFloat(c.bgBlur) << "\n";
    f << "bg_radius=" << fromFloat(c.bgRadius) << "\n";
    f << "custom_theme=" << fromBool(c.customTheme) << "\n";
    f << "custom_bg=" << joinFloats(c.customBg, 4) << "\n";
    f << "custom_accent=" << joinFloats(c.customAccent, 4) << "\n";
    f << "custom_tint=" << joinFloats(c.customTint, 4) << "\n";
    f << "custom_blur=" << fromFloat(c.customBlur) << "\n";
    f << "custom_bg_image=" << clean(c.customBgImage) << "\n";
    f << "motion=" << c.motion << "\n";
    f << "artist_modes_enabled=" << fromBool(c.artistModesEnabled) << "\n";
    f << "artist_mode=" << c.artistMode << "\n";
    f << "smile_wall=" << fromBool(c.smileWall) << "\n";
    f << "eq_enabled=" << fromBool(c.eqEnabled) << "\n";
    f << "eq_gains=" << joinFloats(c.eq, 9) << "\n";
    f << "eq_preset=" << c.eqPreset << "\n";
    f << "pitch=" << fromFloat(c.pitch) << "\n";
    f << "speed=" << fromFloat(c.speed) << "\n";
    f << "automix=" << fromBool(c.automix) << "\n";
    f << "automix_style=" << c.automixStyle << "\n";
    f << "automix_seconds=" << fromFloat(c.automixSeconds) << "\n";
    f << "volume=" << fromFloat(c.volume) << "\n";
    f << "lastfm_key=" << clean(c.lastfmKey) << "\n";
    f << "lastfm_secret=" << clean(c.lastfmSecret) << "\n";
    f << "lastfm_session=" << clean(c.lastfmSession) << "\n";
    f << "lastfm_user=" << clean(c.lastfmUser) << "\n";
    f << "lastfm_status=" << clean(c.lastfmStatus) << "\n";
    f << "discord_enabled=" << fromBool(c.discordEnabled) << "\n";
    f << "popup_enabled=" << fromBool(c.popupEnabled) << "\n";
    f << "supporters_unlocked=" << fromBool(c.supportersUnlocked) << "\n";

    std::string extras;
    for (size_t i = 0; i < c.extraFolders.size(); ++i) {
        if (i) extras.push_back(sep);
        extras += clean(c.extraFolders[i]);
    }
    f << "extra_folders=" << extras << "\n";

    extras.clear();
    for (size_t i = 0; i < c.extraFiles.size(); ++i) {
        if (i) extras.push_back(sep);
        extras += clean(c.extraFiles[i]);
    }
    f << "extra_files=" << extras << "\n";

    extras.clear();
    for (size_t i = 0; i < c.removedPaths.size(); ++i) {
        if (i) extras.push_back(sep);
        extras += clean(c.removedPaths[i]);
    }
    f << "removed_paths=" << extras << "\n";

    for (const Playlist& p : c.playlists) {
        std::vector<std::string> parts;
        parts.push_back(clean(p.name));
        parts.push_back(clean(p.coverPath));
        for (const std::string& path : p.paths) parts.push_back(clean(path));
        f << "playlist=" << join(parts, '\t') << "\n";
    }
}

std::vector<Scrobble> loadScrobbles(const std::string& file)
{
    std::vector<Scrobble> out;
    std::ifstream f(file);
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::vector<std::string> p = split(line, '\t');
        if (p.size() < 4) continue;
        out.push_back({p[0], p[1], p[2], p[3]});
    }
    return out;
}

void saveScrobbles(const std::vector<Scrobble>& list, const std::string& file)
{
    std::ofstream f(file);
    for (const Scrobble& s : list) {
        f << clean(s.artist) << '\t' << clean(s.title) << '\t' << clean(s.album)
          << '\t' << clean(s.timestamp) << "\n";
    }
}

} // namespace app
