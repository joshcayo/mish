#include "lyrics.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include <taglib/fileref.h>
#include <taglib/tag.h>
#include <taglib/mpegfile.h>
#include <taglib/id3v2tag.h>
#include <taglib/unsynchronizedlyricsframe.h>
#include <taglib/flacfile.h>
#include <taglib/xiphcomment.h>

namespace lyrics {

namespace {

std::string lowerAscii(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string trim(std::string s)
{
    size_t a = 0;
    while (a < s.size() && std::isspace((unsigned char)s[a])) ++a;
    size_t b = s.size();
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}

// Parses one LRC timestamp "[mm:ss.xx]" / "[mm:ss]" starting at s[pos] == '['.
// Returns true when a valid timestamp was found.
bool parseTime(const std::string& s, size_t pos, size_t& endPos, float& seconds)
{
    if (pos >= s.size() || s[pos] != '[') return false;
    size_t close = s.find(']', pos + 1);
    if (close == std::string::npos) return false;
    std::string tag = s.substr(pos + 1, close - pos - 1);
    size_t colon = tag.find(':');
    if (colon == std::string::npos) return false;
    for (size_t i = 0; i < colon; ++i) {
        if (!std::isdigit((unsigned char)tag[i])) return false;
    }
    std::string rest = tag.substr(colon + 1);
    if (rest.empty()) return false;
    // minutes must be numeric, seconds may have fraction
    bool dot = false;
    for (char c : rest) {
        if (c == '.' || c == ':') { dot = true; continue; }
        if (!std::isdigit((unsigned char)c)) return false;
    }
    (void)dot;
    try {
        int minutes = std::stoi(tag.substr(0, colon));
        size_t sep = rest.find_first_of(".:");
        double secs = 0.0;
        if (sep == std::string::npos) {
            secs = std::stod(rest);
        } else {
            secs = std::stod(rest.substr(0, sep) + "." + rest.substr(sep + 1));
        }
        seconds = (float)(minutes * 60 + secs);
        endPos = close + 1;
        return true;
    } catch (...) {
        return false;
    }
}

Lyrics parseText(const std::string& text, const std::string& source)
{
    Lyrics out;
    out.source = source;

    std::istringstream ss(text);
    std::string raw;
    bool anyTimestamp = false;

    while (std::getline(ss, raw)) {
        if (!raw.empty() && raw.back() == '\r') raw.pop_back();
        std::string line = raw;
        if (line.size() >= 3 && (unsigned char)line[0] == 0xEF &&
            (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF) {
            line = line.substr(3);
        }
        if (trim(line).empty()) continue;

        std::vector<float> times;
        size_t pos = 0;
        while (pos < line.size() && line[pos] == '[') {
            size_t end = 0;
            float t = 0;
            if (!parseTime(line, pos, end, t)) break;
            times.push_back(t);
            pos = end;
        }

        if (!times.empty()) {
            anyTimestamp = true;
            std::string body = trim(line.substr(pos));
            for (float t : times) {
                if (body.empty()) continue; // pure metadata timestamp, skip
                Line l;
                l.time = t;
                l.text = body;
                out.lines.push_back(l);
            }
        } else if (line.size() >= 2 && line[0] == '[') {
            // Metadata tag like [ar:artist], [ti:title] - ignore.
            continue;
        } else {
            std::string body = trim(line);
            if (!body.empty()) {
                Line l;
                l.time = -1.0f;
                l.text = body;
                out.lines.push_back(l);
            }
        }
    }

    if (anyTimestamp) {
        // Synced lines only (drop anything we couldn't timestamp).
        out.lines.erase(
            std::remove_if(out.lines.begin(), out.lines.end(),
                           [](const Line& l) { return l.time < 0; }),
            out.lines.end());
        std::stable_sort(out.lines.begin(), out.lines.end(),
                         [](const Line& a, const Line& b) { return a.time < b.time; });
        out.synced = !out.lines.empty();
    }

    if (out.lines.empty()) out.source.clear();
    return out;
}

std::string readFile(const std::filesystem::path& p)
{
    std::ifstream f(p, std::ios::binary);
    if (!f.is_open()) return "";
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

std::string embeddedLyrics(const std::filesystem::path& audioPath)
{
    TagLib::FileRef ref(audioPath.c_str());
    if (ref.isNull() || !ref.file()) return "";

    TagLib::File* file = ref.file();

    if (auto* mpeg = dynamic_cast<TagLib::MPEG::File*>(file)) {
        if (auto* id3 = mpeg->ID3v2Tag()) {
            auto frames = id3->frameList("USLT");
            for (auto* frame : frames) {
                if (auto* uslt = dynamic_cast<TagLib::ID3v2::UnsynchronizedLyricsFrame*>(frame)) {
                    std::string text = uslt->text().to8Bit(true);
                    if (!trim(text).empty()) return text;
                }
            }
        }
        return "";
    }

    if (auto* flac = dynamic_cast<TagLib::FLAC::File*>(file)) {
        if (auto* xiph = flac->xiphComment()) {
            const auto& map = xiph->fieldListMap();
            auto itLyrics = map.find("LYRICS");
            if (itLyrics != map.end() && !itLyrics->second.isEmpty()) {
                return itLyrics->second.front().to8Bit(true);
            }
            auto itUns = map.find("UNSYNCEDLYRICS");
            if (itUns != map.end() && !itUns->second.isEmpty()) {
                return itUns->second.front().to8Bit(true);
            }
        }
        return "";
    }

    if (auto* xiph = dynamic_cast<TagLib::Ogg::XiphComment*>(file->tag())) {
        const auto& map = xiph->fieldListMap();
        auto it = map.find("LYRICS");
        if (it != map.end() && !it->second.isEmpty()) {
            return it->second.front().to8Bit(true);
        }
    }

    return "";
}

} // namespace

Lyrics load(const std::filesystem::path& audioPath)
{
    std::filesystem::path lrcPath = audioPath;
    lrcPath.replace_extension(".lrc");
    std::error_code ec;
    if (std::filesystem::exists(lrcPath, ec)) {
        std::string text = readFile(lrcPath);
        Lyrics l = parseText(text, "lrc");
        if (!l.lines.empty()) return l;
    }

    std::filesystem::path upper = lrcPath;
    upper.replace_extension(".LRC");
    if (std::filesystem::exists(upper, ec)) {
        std::string text = readFile(upper);
        Lyrics l = parseText(text, "lrc");
        if (!l.lines.empty()) return l;
    }

    std::string embedded = embeddedLyrics(audioPath);
    if (!trim(embedded).empty()) {
        return parseText(embedded, "embedded");
    }

    return Lyrics{};
}

Lyrics parse(const std::string& text, const std::string& source)
{
    return parseText(text, source);
}

namespace {
std::string urlEncode(const std::string& s)
{
    static const char* hex = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : s) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') out.push_back((char)c);
        else if (c == ' ') out.push_back('+');
        else { out.push_back('%'); out.push_back(hex[c >> 4]); out.push_back(hex[c & 15]); }
    }
    return out;
}

// Pulls a string field out of the flat lrclib JSON response (handles null).
bool jsonString(const std::string& json, const std::string& key, std::string& out)
{
    std::string pat = "\"" + key + "\"";
    size_t p = json.find(pat);
    if (p == std::string::npos) return false;
    p = json.find(':', p + pat.size());
    if (p == std::string::npos) return false;
    ++p;
    while (p < json.size() && std::isspace((unsigned char)json[p])) ++p;
    if (p >= json.size() || json[p] != '"') return false;
    ++p;
    std::string res;
    while (p < json.size()) {
        char c = json[p++];
        if (c == '"') break;
        if (c == '\\' && p < json.size()) {
            char e = json[p++];
            switch (e) {
                case 'n': res.push_back('\n'); break;
                case 'r': res.push_back('\r'); break;
                case 't': res.push_back('\t'); break;
                case 'u': {
                    // \uXXXX (rare in lyrics) - decode BMP as UTF-8
                    if (p + 4 <= json.size()) {
                        unsigned cp = 0;
                        for (int k = 0; k < 4; ++k) {
                            char h = json[p + k];
                            cp <<= 4;
                            if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
                            else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
                        }
                        p += 4;
                        if (cp < 0x80) res.push_back((char)cp);
                        else if (cp < 0x800) { res.push_back((char)(0xC0 | (cp >> 6))); res.push_back((char)(0x80 | (cp & 63))); }
                        else { res.push_back((char)(0xE0 | (cp >> 12))); res.push_back((char)(0x80 | ((cp >> 6) & 63))); res.push_back((char)(0x80 | (cp & 63))); }
                    }
                    break;
                }
                default: res.push_back(e); break;
            }
        } else {
            res.push_back(c);
        }
    }
    out = res;
    return true;
}
} // namespace

Lyrics fetchOnline(const std::string& artist, const std::string& title, std::string& error)
{
    error.clear();
    Lyrics none;
    if (trim(artist).empty() || trim(title).empty() ||
        lowerAscii(artist) == "unknown artist" || lowerAscii(title) == "unknown title") {
        error = "Track information is missing.";
        return none;
    }
    const std::string tmp = "mish_lrclib_tmp.json";
    std::string url = "https://lrclib.net/api/get?artist_name=" + urlEncode(artist) + "&track_name=" + urlEncode(title);
    std::string cmd = "curl -s -m 12 -L -A \"Mish Desktop Music Player\" -o \"" + tmp + "\" -w \"%{http_code}\" \"" + url + "\" 2>/dev/null";
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) { error = "Couldn't load lyrics. Check your connection."; return none; }
    char codeBuf[32] = {0};
    if (!fgets(codeBuf, sizeof(codeBuf), pipe)) codeBuf[0] = 0;
    pclose(pipe);
    std::string code(codeBuf);
    while (!code.empty() && !std::isdigit((unsigned char)code.back())) code.pop_back();
    if (code.empty() || code[0] == '0') { error = "Couldn't load lyrics. Check your connection."; return none; }
    if (code != "200") { error = "Lyrics weren't found for this song."; return none; }
    std::string json = readFile(tmp);
    std::remove(tmp.c_str());

    std::string synced, plain;
    jsonString(json, "syncedLyrics", synced);
    jsonString(json, "plainLyrics", plain);
    if (!trim(synced).empty()) {
        Lyrics l = parseText(synced, "lrclib");
        if (!l.lines.empty()) return l;
    }
    if (!trim(plain).empty()) {
        Lyrics l = parseText(plain, "lrclib");
        if (!l.lines.empty()) { l.synced = false; return l; }
    }
    error = "No lyrics available for this song.";
    return none;
}

int currentLine(const Lyrics& l, float t)
{
    if (!l.synced || l.lines.empty()) return -1;
    int active = -1;
    for (int i = 0; i < (int)l.lines.size(); ++i) {
        if (l.lines[i].time <= t + 0.05f) active = i;
        else break;
    }
    return active;
}

} // namespace lyrics
