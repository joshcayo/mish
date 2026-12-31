#pragma once
// Shared declarations for desktop mish (core in mishplay.cpp, UI in ui.cpp).

#include <SFML/Graphics.hpp>
#include <SFML/Audio.hpp>
#include "imgui.h"
#include "visualizer.h"
#include "appstate.h"
#include "audiofx.h"
#include "lyrics.h"
#include "downloader.h"
#include "video.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#ifndef __APPLE__
#include "nowplaying_popup.h"
#endif

struct Track {
    std::string filename;
    std::string fullPath;
    std::string title;
    std::string artist;
    std::string album;
    std::shared_ptr<sf::Texture> albumArt;
    std::filesystem::path path;
    int duration = 0; // seconds (0 = unknown)
};

struct Deck {
    sf::SoundBuffer rawBuf;
    sf::SoundBuffer fxBuf;
    bool usingFx = false;
    bool hasTrack = false;
    std::vector<std::int16_t> rawSamples;
    unsigned channels = 0;
    unsigned sampleRate = 0;
    float rawDuration = 0.f;
    float playDuration = 0.f;
    std::optional<sf::Sound> sound;
};

struct Pal {
    ImVec4 bgTop;
    ImVec4 bgBot;
    ImVec4 panel;
    ImVec4 panel2;
    ImVec4 border;
    ImVec4 text;
    ImVec4 dim;
    ImVec4 accent;
    ImVec4 danger;
    bool light = false;
};

// ---- core helpers (mishplay.cpp) ----
void extractMetadata(Track& track);
std::vector<Track> scanLibrary(const app::Config& cfg);
audiofx::Params fxParams(const app::Config& cfg);
void rebuildDeckFx(Deck& d, const app::Config& cfg);
bool loadDeck(Deck& d, const Track& t, const app::Config& cfg);
const sf::SoundBuffer& deckBuffer(const Deck& d);
float deckDuration(const Deck& d);
void startDeck(Deck& d, float offsetSeconds, float pitchMul, float volume01);
void setupUiFonts();

class App {
public:
    App();

    void init();
    void update();
    void frame(sf::RenderWindow& window);

    Track* currentTrack();
    const Track* currentTrack() const;

    // library
    void ensureLibraryLoaded();
    void rescanLibrary();
    void loadFirstPaused();
    void rebuildOrderAround(int idx);

    // playback
    void playLibraryIndex(int idx);
    void playAlbum(const std::string& album);
    void playPlaylist(int pi);
    void loadAndPlayOrderPos();
    void onTrackChanged();
    void togglePlayPause();
    void stopPlayback();
    void nextTrack();
    void prevTrack();
    void toggleRepeat();
    void toggleShuffle();
    void seekFraction(float frac);
    int nextOrderPos() const;
    void handleTrackEnded();
    void finalizeScrobble();
    void beginTransition(int nextPos);
    void updateTransition();
    void stopFade();
    void rebuildFxAndResume();

    // assets / theme
    void updateArtAssets();
    void updateSpectrum();
    std::shared_ptr<sf::Texture> loadTexCached(const std::string& path);
    Pal makePal() const;
    void applyStyle();
    void drawBackground(ImDrawList* dl, ImVec2 size);
    void drawArtistMode(ImDrawList* dl, ImVec2 size);
    void drawTextureCover(ImDrawList* dl, const sf::Texture& tex, ImVec2 size, float alpha, const ImVec4& tint);

    // special artist modes (mobile parity)
    int specialMode() const; // 0 none, 1 underscores, 2 Jane Remover, 4 Beauty Sleep video, 5 SMILE! :D plus+ wall
    bool doItVideoActive() const;
    bool beautySleepActive() const;
    const sf::Texture* displayArt(const Track* t) const;
    void ensureSpecialAssets();
    void updateSpecialMedia();
    std::string findAsset(const std::string& rel) const;

    // ui helpers
    bool accentButton(const char* label, bool active = false, ImVec2 size = ImVec2(0, 0));
    void centeredText(const std::string& s, float fontSize = 0.f, const ImVec4* colorOverride = nullptr);
    void section(const char* title);
    bool waveformBar(const char* id, float& frac, float height = 44.f);
    void drawTransport(float height = 36.f);
    float currentOffset() const;
    float displayOffset() const;
    float currentDuration() const;
    bool isPlayingNow() const;

    // pages
    void drawIntro();
    void drawSetupWizard();
    void drawMainUI(sf::RenderWindow& window);
    void drawSidebar(ImVec2 size);
    void drawMiniPlayer(ImVec2 size);
    void drawPlaying(ImVec2 avail);
    void drawClassic(ImVec2 avail);
    void drawVinyl(ImVec2 avail);
    void drawMinimal(ImVec2 avail);
    void drawLibrary(ImVec2 avail);
    void drawSongsTab(ImVec2 avail);
    void drawAlbumsTab(ImVec2 avail);
    void drawPlaylistsTab(ImVec2 avail);
    void drawLyricsTab(ImVec2 avail);
    void drawQueueTab(ImVec2 avail);
    void drawFxTab(ImVec2 avail);
    void drawDownloadTab(ImVec2 avail);
    void drawLastfmTab(ImVec2 avail);
    void drawAboutTab(ImVec2 avail);
    void drawSettingsTab(ImVec2 avail);

    // ---- state ----
    app::Config cfg;
    bool dirty = false;
    std::vector<Track> tracks;

    std::vector<int> order;
    int orderPos = -1;
    int currentTrackIndex = -1;

    Deck decks[2];
    int activeDeck = 0;
    int fadeDeck = -1;
    bool transitioning = false;
    int transitionStyle = 0;
    float transT = 0.f;
    float transDur = 1.f;
    int repeatMode = 0; // 0 off, 1 one, 2 all
    bool shuffleOn = false;
    bool userStopped = true;

    sf::Clock frameClock;
    sf::Clock autoScanClock;
    sf::Clock introClock;
    float dt = 0.f;
    float animTime = 0.f;
    float saveTimer = 0.f;

    lyrics::Lyrics lyr;
    int lyricTrack = -1;
    int lastScrolledLyric = -1;

    ImVec4 accent = {0.42f, 0.82f, 0.98f, 1.f};
    bool accentFromArtNow = false;
    bool blurDirty = true;
    bool fxPending = false;
    std::shared_ptr<sf::Texture> blurredTex;
    std::string blurredFor;
    std::shared_ptr<sf::Texture> customBgTex;
    std::string customBgLoadedFrom;
    std::map<std::string, std::shared_ptr<sf::Texture>> texCache;
    // live FFT spectrum for the seek bar (512 log bands, mobile analyzer port)
    std::vector<float> spectrumBands;
    std::vector<float> frozenSpectrum;
    bool scrubbing = false;
    float scrubFraction = 0.f;
    // real background assets / videos
    std::unique_ptr<MishVideo> doItVideo;
    std::unique_ptr<MishVideo> beautySleepVideo;
    bool doItTried = false;
    bool beautyTried = false;
    std::shared_ptr<sf::Texture> underscoresBg;
    std::shared_ptr<sf::Texture> janeBg;
    bool underscoreBgTried = false;
    bool janeBgTried = false;
    float vinylAngle = 0.f;

    bool playTimerOn = false;
    bool scrobbledThisTrack = false;
    std::chrono::steady_clock::time_point playStartedAt;

    dl::Downloader downloader;
    int dlDoneSeen = 0;

    std::unique_ptr<Visualizer> visualizer;

#ifndef __APPLE__
    NowPlayingPopup popup;
    bool popupAvailable = false;
    std::string lastNotifiedPath;
    std::string lastDiscordKey;
#endif

    Pal pal;
    int tab = 0;        // 0 Playing, 1 Library, 2 Lyrics, 3 Queue, 4 Audio FX, 5 Download, 6 Last.fm, 7 About, 8 Settings
    int libTab = 0;     // 0 Songs, 1 Albums, 2 Playlists
    int selectedPlaylist = -1;
    int addTrackForPopup = -1;
    bool openAddPopup = false;
    int setupStep = 0;
    std::string setupPath;
    std::string setupError;
    std::string searchText;
    std::string urlText;
    std::string lfToken;
    std::string newPlaylistName;
    std::string customBgInput;
    int tapCount = 0;
    float lastTapTime = -100.f;
};
