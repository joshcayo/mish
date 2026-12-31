#include "lastfm.h"
#include "appstate.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>

namespace lastfm {

std::string md5(const std::string& input);

namespace {

// ---------------------------------------------------------------------------
// MD5 (RFC 1321)
// ---------------------------------------------------------------------------
std::string md5Hex(const std::string& input)
{
    static const std::uint32_t kShift[64] = {
        7,12,17,22, 7,12,17,22, 7,12,17,22, 7,12,17,22,
        5, 9,14,20, 5, 9,14,20, 5, 9,14,20, 5, 9,14,20,
        4,11,16,23, 4,11,16,23, 4,11,16,23, 4,11,16,23,
        6,10,15,21, 6,10,15,21, 6,10,15,21, 6,10,15,21
    };
    static const std::uint32_t kTable[64] = {
        0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,
        0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
        0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,
        0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
        0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,
        0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
        0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,
        0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391
    };

    std::vector<std::uint8_t> msg(input.begin(), input.end());
    const std::uint64_t bitLen = (std::uint64_t)msg.size() * 8;
    msg.push_back(0x80);
    while (msg.size() % 64 != 56) msg.push_back(0);
    for (int i = 0; i < 8; ++i) {
        msg.push_back((std::uint8_t)((bitLen >> (8 * i)) & 0xFF));
    }

    std::uint32_t a0 = 0x67452301, b0 = 0xefcdab89, c0 = 0x98badcfe, d0 = 0x10325476;

    for (size_t chunk = 0; chunk < msg.size(); chunk += 64) {
        std::uint32_t M[16];
        for (int i = 0; i < 16; ++i) {
            M[i] = (std::uint32_t)msg[chunk + i * 4] |
                   ((std::uint32_t)msg[chunk + i * 4 + 1] << 8) |
                   ((std::uint32_t)msg[chunk + i * 4 + 2] << 16) |
                   ((std::uint32_t)msg[chunk + i * 4 + 3] << 24);
        }

        std::uint32_t A = a0, B = b0, C = c0, D = d0;
        for (int i = 0; i < 64; ++i) {
            std::uint32_t F, g;
            if (i < 16)      { F = (B & C) | (~B & D);        g = (std::uint32_t)i; }
            else if (i < 32) { F = (D & B) | (~D & C);        g = (std::uint32_t)((5 * i + 1) % 16); }
            else if (i < 48) { F = B ^ C ^ D;                 g = (std::uint32_t)((3 * i + 5) % 16); }
            else             { F = C ^ (B | ~D);              g = (std::uint32_t)((7 * i) % 16); }
            F = F + A + kTable[i] + M[g];
            A = D;
            D = C;
            C = B;
            B = B + ((F << kShift[i]) | (F >> (32 - kShift[i])));
        }
        a0 += A; b0 += B; c0 += C; d0 += D;
    }

    std::uint32_t digest[4] = {a0, b0, c0, d0};
    std::string out;
    for (int i = 0; i < 4; ++i) {
        for (int b = 0; b < 4; ++b) {
            char hex[3];
            std::snprintf(hex, sizeof(hex), "%02x", (digest[i] >> (8 * b)) & 0xFF);
            out += hex;
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
constexpr const char* kApiUrl = "https://ws.audioscrobbler.com/2.0/";
constexpr const char* kCfgFile = "mish_lastfm.cfg";
constexpr const char* kOutFile = "mish_lastfm_tmp.txt";

struct State {
    std::mutex mutex;
    std::string key, secret, session, user;
    std::string status = "Not connected";
    bool busy = false;
    std::vector<app::Scrobble> offline;
    bool offlineLoaded = false;

    std::mutex httpMutex;

    std::mutex queueMutex;
    std::condition_variable queueCv;
    std::deque<std::string> tasks; // "nowplaying:<artist>\t<title>\t<album>\t<dur>" / "scrobble:..."
    bool workerStarted = false;
};

State& state()
{
    static State s;
    return s;
}

void setStatus(const std::string& s)
{
    State& st = state();
    std::lock_guard<std::mutex> lk(st.mutex);
    st.status = s;
}

std::string escapeCfg(const std::string& s)
{
    std::string out;
    for (char c : s) {
        if (c == '\\' || c == '"') out.push_back('\\');
        if (c == '\n' || c == '\r' || c == '\t') { out.push_back(' '); continue; }
        out.push_back(c);
    }
    return out;
}

std::string readAll(const std::string& file)
{
    std::ifstream f(file, std::ios::binary);
    if (!f.is_open()) return "";
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// Sends a signed POST to the Last.fm API. Returns false when curl failed or
// the response contains an error.
bool apiCall(const std::string& method,
             std::vector<std::pair<std::string, std::string>> params,
             std::string& response,
             std::string& error)
{
    State& st = state();
    std::string key, secret;
    {
        std::lock_guard<std::mutex> lk(st.mutex);
        key = st.key;
        secret = st.secret;
    }
    if (key.empty() || secret.empty()) {
        error = "missing API key/secret";
        return false;
    }

    params.emplace_back("method", method);
    params.emplace_back("api_key", key);

    // api_sig = md5(sorted concatenation of name+value pairs + secret)
    std::map<std::string, std::string> sorted;
    for (const auto& kv : params) sorted[kv.first] = kv.second;
    std::string sig;
    for (const auto& kv : sorted) sig += kv.first + kv.second;
    sig += secret;

    params.emplace_back("api_sig", md5Hex(sig));
    params.emplace_back("format", "json");

    std::string cfg = "url = \"" + std::string(kApiUrl) + "\"\n";
    cfg += "silent\nshow-error\nmax-time = 20\n";
    cfg += "output = \"" + std::string(kOutFile) + "\"\n";
    for (const auto& kv : params) {
        cfg += "data-urlencode = \"" + escapeCfg(kv.first + "=" + kv.second) + "\"\n";
    }

    {
        std::lock_guard<std::mutex> lk(st.httpMutex);
        {
            std::ofstream f(kCfgFile, std::ios::binary);
            f << cfg;
        }
        std::remove(kOutFile);
        int rc = std::system((std::string("curl -s -K ") + kCfgFile).c_str());
        response = readAll(kOutFile);
        std::remove(kOutFile);
        if (rc != 0 || response.empty()) {
            error = "network request failed (is curl installed?)";
            return false;
        }
    }

    // Last.fm errors look like: {"error":9,"message":"Invalid session key"}
    if (response.find("\"error\"") != std::string::npos) {
        std::string message;
        size_t p = response.find("\"message\"");
        if (p != std::string::npos) {
            p = response.find(':', p);
            if (p != std::string::npos) {
                p = response.find('"', p);
                if (p != std::string::npos) {
                    size_t e = response.find('"', p + 1);
                    if (e != std::string::npos) message = response.substr(p + 1, e - p - 1);
                }
            }
        }
        error = message.empty() ? "Last.fm returned an error" : message;
        return false;
    }
    return true;
}

// Finds a JSON string value for "key" (first occurrence).
std::string jsonString(const std::string& json, const std::string& key)
{
    const std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) return "";
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) return "";
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) return "";
    std::string out;
    for (size_t i = pos + 1; i < json.size(); ++i) {
        char c = json[i];
        if (c == '"') break;
        if (c == '\\' && i + 1 < json.size()) {
            ++i;
            char n = json[i];
            if (n == 'n') out.push_back('\n');
            else if (n == 't') out.push_back('\t');
            else out.push_back(n);
        } else {
            out.push_back(c);
        }
    }
    return out;
}

void saveOfflineLocked(State& st)
{
    (void)st;
    app::saveScrobbles(state().offline);
}

void ensureOffline(State& st)
{
    if (st.offlineLoaded) return;
    st.offline = app::loadScrobbles();
    st.offlineLoaded = true;
}

bool sendScrobble(const app::Scrobble& s)
{
    State& st = state();
    std::string session;
    {
        std::lock_guard<std::mutex> lk(st.mutex);
        session = st.session;
    }
    if (session.empty()) return false;

    std::vector<std::pair<std::string, std::string>> params = {
        {"sk", session},
        {"artist", s.artist},
        {"track", s.title},
        {"timestamp", s.timestamp},
    };
    if (!s.album.empty()) params.emplace_back("album", s.album);

    std::string response, error;
    if (!apiCall("track.scrobble", params, response, error)) {
        setStatus("Scrobble failed: " + error);
        return false;
    }
    return true;
}

// Sends queued offline scrobbles one by one. Must NOT be called with st.mutex
// held (network calls and setStatus both take the lock).
void flushOfflineRun()
{
    State& st = state();
    for (;;) {
        app::Scrobble s;
        {
            std::lock_guard<std::mutex> lk(st.mutex);
            ensureOffline(st);
            if (st.offline.empty()) return;
            s = st.offline.front();
        }
        if (!sendScrobble(s)) {
            int remaining = 0;
            {
                std::lock_guard<std::mutex> lk(st.mutex);
                ensureOffline(st);
                remaining = (int)st.offline.size();
            }
            setStatus("Offline scrobbles waiting: " + std::to_string(remaining) + " (will retry)");
            return;
        }
        {
            std::lock_guard<std::mutex> lk(st.mutex);
            ensureOffline(st);
            if (!st.offline.empty()) {
                st.offline.erase(st.offline.begin());
                saveOfflineLocked(st);
            }
        }
        setStatus("Scrobbled (offline): " + s.artist + " - " + s.title);
    }
}

void workerMain()
{
    State& st = state();
    for (;;) {
        std::string task;
        {
            std::unique_lock<std::mutex> lk(st.queueMutex);
            st.queueCv.wait(lk, [&] { return !st.tasks.empty(); });
            task = st.tasks.front();
            st.tasks.pop_front();
        }

        {
            std::lock_guard<std::mutex> lk(st.mutex);
            st.busy = true;
        }

        if (task.rfind("nowplaying:", 0) == 0) {
            std::string body = task.substr(11);
            std::vector<std::string> p;
            {
                std::string cur;
                std::istringstream ss(body);
                while (std::getline(ss, cur, '\t')) p.push_back(cur);
            }
            if (p.size() >= 3) {
                std::string session;
                {
                    std::lock_guard<std::mutex> lk(st.mutex);
                    session = st.session;
                }
                if (!session.empty()) {
                    std::vector<std::pair<std::string, std::string>> params = {
                        {"sk", session}, {"artist", p[0]}, {"track", p[1]}
                    };
                    if (!p[2].empty()) params.emplace_back("album", p[2]);
                    if (p.size() >= 4 && p[3] != "0") params.emplace_back("duration", p[3]);
                    std::string response, error;
                    if (apiCall("track.updateNowPlaying", params, response, error)) {
                        setStatus("Now playing: " + p[0] + " - " + p[1]);
                    } else {
                        setStatus("Now playing failed: " + error);
                    }
                }
            }
        } else if (task.rfind("scrobble:", 0) == 0) {
            std::string body = task.substr(9);
            std::vector<std::string> p;
            {
                std::string cur;
                std::istringstream ss(body);
                while (std::getline(ss, cur, '\t')) p.push_back(cur);
            }
            if (p.size() >= 4) {
                app::Scrobble s{p[0], p[1], p[2], p[3]};
                bool sent = sendScrobble(s);
                if (sent) {
                    setStatus("Scrobbled: " + s.artist + " - " + s.title);
                } else {
                    {
                        std::lock_guard<std::mutex> lk(st.mutex);
                        ensureOffline(st);
                        st.offline.push_back(s);
                        saveOfflineLocked(st);
                    }
                    setStatus("Saved offline scrobble: " + s.artist + " - " + s.title);
                }
            }
        } else if (task == "flush") {
            flushOfflineRun();
        }

        {
            std::lock_guard<std::mutex> lk(st.mutex);
            st.busy = false;
        }
    }
}

void ensureWorker()
{
    State& st = state();
    std::lock_guard<std::mutex> lk(st.queueMutex);
    if (st.workerStarted) return;
    st.workerStarted = true;
    std::thread(workerMain).detach();
}

void pushTask(const std::string& task)
{
    State& st = state();
    ensureWorker();
    {
        std::lock_guard<std::mutex> lk(st.queueMutex);
        st.tasks.push_back(task);
    }
    st.queueCv.notify_one();
}

} // namespace

std::string md5(const std::string& input) { return md5Hex(input); }

void configure(const std::string& key, const std::string& secret,
               const std::string& session, const std::string& user)
{
    State& st = state();
    std::lock_guard<std::mutex> lk(st.mutex);
    st.key = key;
    st.secret = secret;
    st.session = session;
    st.user = user;
    ensureOffline(st);
    if (st.status.empty() || st.status == "Not connected") {
        st.status = session.empty() ? "Not connected" : ("Connected as " + user);
    }
}

std::string requestToken(const std::string& key, const std::string& secret, std::string& error)
{
    State& st = state();
    {
        std::lock_guard<std::mutex> lk(st.mutex);
        st.key = key;
        st.secret = secret;
    }
    std::string response;
    if (!apiCall("auth.getToken", {}, response, error)) return "";
    std::string token = jsonString(response, "token");
    if (token.empty()) {
        error = "no token in response";
        return "";
    }
    return token;
}

std::string authUrl(const std::string& key, const std::string& token)
{
    return "https://www.last.fm/api/auth/?api_key=" + key + "&token=" + token;
}

bool finishAuth(const std::string& key, const std::string& secret, const std::string& token,
                std::string& sessionOut, std::string& userOut, std::string& error)
{
    State& st = state();
    {
        std::lock_guard<std::mutex> lk(st.mutex);
        st.key = key;
        st.secret = secret;
    }
    std::string response;
    if (!apiCall("auth.getSession", {{"token", token}}, response, error)) return false;

    std::string sessionKey = jsonString(response, "key");
    std::string name = jsonString(response, "name");
    if (sessionKey.empty()) {
        error = "token was not authorized yet (or response had no session)";
        return false;
    }

    sessionOut = sessionKey;
    userOut = name;
    {
        std::lock_guard<std::mutex> lk(st.mutex);
        st.session = sessionKey;
        st.user = name;
        st.status = "Connected as " + name;
    }
    flushOffline();
    return true;
}

void disconnect()
{
    State& st = state();
    {
        std::lock_guard<std::mutex> lk(st.mutex);
        st.session.clear();
        st.user.clear();
        st.status = "Disconnected";
    }
}

void nowPlaying(const std::string& artist, const std::string& title,
                const std::string& album, float durationSeconds)
{
    State& st = state();
    {
        std::lock_guard<std::mutex> lk(st.mutex);
        if (st.session.empty()) return;
    }
    int dur = (int)(durationSeconds + 0.5f);
    pushTask("nowplaying:" + artist + "\t" + title + "\t" + album + "\t" + std::to_string(dur));
}

void scrobble(const std::string& artist, const std::string& title,
              const std::string& album, long long timestamp)
{
    ensureWorker();
    State& st = state();
    {
        std::lock_guard<std::mutex> lk(st.mutex);
        if (st.session.empty()) {
            ensureOffline(st);
            st.offline.push_back({artist, title, album, std::to_string(timestamp)});
            saveOfflineLocked(st);
            st.status = "Saved offline scrobble: " + artist + " - " + title;
            return;
        }
    }
    pushTask("scrobble:" + artist + "\t" + title + "\t" + album + "\t" + std::to_string(timestamp));
}

void flushOffline()
{
    State& st = state();
    {
        std::lock_guard<std::mutex> lk(st.mutex);
        if (st.session.empty()) return;
    }
    pushTask("flush");
}

Snapshot snapshot()
{
    State& st = state();
    Snapshot snap;
    std::lock_guard<std::mutex> lk(st.mutex);
    if (!st.offlineLoaded) {
        st.offline = app::loadScrobbles();
        st.offlineLoaded = true;
    }
    snap.status = st.status;
    snap.session = st.session;
    snap.user = st.user;
    snap.busy = st.busy;
    snap.offlineCount = (int)st.offline.size();
    for (const auto& s : st.offline) snap.offlineLabels.push_back(s.artist + " - " + s.title);
    return snap;
}

} // namespace lastfm
