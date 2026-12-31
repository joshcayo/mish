#pragma once
// Last.fm desktop client: own API key/secret, browser authorization, scrobbling
// with an offline queue ("mish_scrobbles.txt").
//
// Transport: the `curl` command line tool (ships with Windows 10+, macOS and
// Linux), so no extra library is needed. Network work runs on a background
// worker thread, so the UI never blocks (except auth button actions).

#include <string>
#include <vector>

namespace lastfm {

struct Snapshot {
    std::string status;
    std::string session;
    std::string user;
    bool busy = false;
    int offlineCount = 0;
    std::vector<std::string> offlineLabels; // "artist - title"
};

void configure(const std::string& key, const std::string& secret,
               const std::string& session, const std::string& user);

// auth.getToken (blocking, about a second). Returns "" and fills error on failure.
std::string requestToken(const std::string& key, const std::string& secret, std::string& error);

// Builds the browser URL the user opens to authorize the token.
std::string authUrl(const std::string& key, const std::string& token);

// auth.getSession (blocking). On success fills sessionOut/userOut and connects.
bool finishAuth(const std::string& key, const std::string& secret, const std::string& token,
                std::string& sessionOut, std::string& userOut, std::string& error);

void disconnect();

void nowPlaying(const std::string& artist, const std::string& title,
                const std::string& album, float durationSeconds);

void scrobble(const std::string& artist, const std::string& title,
              const std::string& album, long long timestamp);

void flushOffline();

Snapshot snapshot();

// Exposed for tests / other modules.
std::string md5(const std::string& input);

} // namespace lastfm
