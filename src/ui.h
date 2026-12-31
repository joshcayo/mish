#pragma once
// Shared declarations for desktop mish (core in mishplay.cpp, UI in ui.cpp).
// The shell mirrors the iOS app (MishLaunchFlow + ContentView): splash intro,
// 4-step setup wizard, mishID signup, then 5 tabs (Library, Playing, Queue,
// Lyrics, About) with the full-bleed Apple Music style Playing tab.

#include <SFML/Graphics.hpp>
#include <SFML/Audio.hpp>
#include "imgui.h"
#include "visualizer.h"
#include "appstate.h"
#include "audiofx.h"
#include "lyrics.h"
#include "downloader.h"
#include "video.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#ifndef __APPLE__
#include "nowplaying_popup.h"
#endif

extern ImFont* gUiBoldFont;
extern ImFont* gUiLogoFont;

enum UiIcon {
    IC_Play = 0, IC_Pause, IC_Prev, IC_Next, IC_Shuffle, IC_Repeat, IC_RepeatOne,
    IC_Volume, IC_PlayCircle, IC_Library, IC_Lyrics, IC_Queue, IC_FX,
    IC_Download, IC_Lastfm, IC_Settings, IC_About, IC_Search, IC_Plus,
    IC_More, IC_ChevronUp, IC_Check,
    // mobile shell icons
    IC_Menu, IC_Brush, IC_Sliders, IC_Heart, IC_HeartFill, IC_Grid, IC_List,
    IC_Camera, IC_Person, IC_Back, IC_Trash, IC_Up, IC_Down, IC_Music, IC_X
};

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
    bool whiteText = false; // Apple Music playing tab always uses white on-art text
};

// Custom theme created in the Theme Studio (mobile MishTheme).
struct ThemeDef {
    std::string name;
    float accent[4] = {0.65f, 0.89f, 0.63f, 1.f};
    float main[4]   = {1.f, 1.f, 1.f, 1.f};
    float bg[4]     = {0.063f, 0.063f, 0.078f, 1.f};
    float overlay = 0.48f;
    bool blurEnabled = true;
    float blurRadius = 55.f;
    bool overridesBlur = false;
    std::string bgImage;
    int motion = 0; // 0 Still, 1 Slow scrolling, 2 Tilt parallax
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
    void addMusicFolder(const std::string& dir);
    void addMusicFiles(const std::vector<std::string>& files);
    void appendMusicFiles();
    void removeFromLibrary(const std::string& fullPath);
    void removeFromQueue(const std::string& fullPath);

    // playback
    void playLibraryIndex(int idx);
    void playAlbum(const std::string& album);
    void playAlbumKey(const std::string& artist, const std::string& album, const std::string& startPath, bool doShuffle);
    void playPlaylist(int pi);
    void playPlaylistFrom(int pi, const std::string& startPath, bool doShuffle);
    void playOrderPos(int posPos);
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
    std::vector<int> upNextTracks(int maxCount) const;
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

    // custom themes (Theme Studio)
    void loadThemes();
    void saveThemes();
    int activeThemeIndex() const; // -1 = built-in base theme
    void applyThemeDeletion(int index);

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
    bool uiToggle(const char* id, bool& v);
    bool uiRowToggle(const char* label, bool& v);
    bool uiSelect(const char* id, int& v, const char* const* items, int count, float width = 0.f);
    bool uiRowCombo(const char* label, int& v, const char* const* items, int count);
    bool uiRowSlider(const char* label, float& v, float mn, float mx, const char* fmt);
    bool uiRowColor(const char* label, float col[4]);
    bool uiInput(const char* id, std::string& value, size_t maxLen, const char* hint = nullptr,
                 bool password = false, float width = 0.f);
    bool uiRowInput(const char* label, std::string& value, size_t maxLen, const char* hint = nullptr);
    bool uiVSlider(const char* id, float& v, float mn, float mx, float trackH,
                   const char* label, const char* fmt);
    void drawProgressBar(ImVec2 size, float frac, const char* overlay);
    void centeredText(const std::string& s, float fontSize = 0.f, const ImVec4* colorOverride = nullptr);
    void section(const char* title);
    void pushBold(float size);
    void popBold();
    void pageTitle(const char* title, const char* subtitle = nullptr);
    void drawIcon(ImDrawList* dl, int icon, ImVec2 center, float size, ImU32 color);
    bool iconButton(const char* id, int icon, float size, bool active = false, bool primary = false);
    void drawArtRounded(ImDrawList* dl, const sf::Texture& tex, ImVec2 a0, ImVec2 a1,
                        float radius, float alpha = 1.f);
    void drawArtBox(ImDrawList* dl, const Track* tr, ImVec2 a0, ImVec2 a1, float radius);
    bool waveformBar(const char* id, float& frac, float height = 44.f);
    void drawAppleSeek(const char* id, float frac, float height = 26.f);
    void drawVolumeSlider(float width);
    void drawTransport(float height = 36.f);
    void drawNowPlayingInfo(const Track* tr);
    void drawNowPlayingControls(float dur);
    float currentOffset() const;
    float displayOffset() const;
    float currentDuration() const;
    bool isPlayingNow() const;

    // mobile shell
    void drawIntro();
    void drawSetupWizard();
    void drawMishIdSignup(bool editing);
    void drawMainUI(sf::RenderWindow& window);
    void drawTopBar(ImDrawList* dl, float x0, float w, float y);
    void drawBottomNav(ImDrawList* dl, float x0, float w, float y);
    void drawAppearanceSheet();
    void drawBackgroundSheet();
    void drawThemeStudio();
    void drawThemeEditor();
    void drawFxSheet();
    void drawAutoMixSheet();
    void drawLastfmSheet();
    void drawDownloadSheet();
    void drawPlaylistEditorSheet();
    void drawAddSongsSheet();
    void drawTrackMenuPopup();

    // pages (mobile tabs)
    void drawLibrary(ImVec2 avail);
    void drawLibraryAlbums(ImVec2 avail);
    void drawLibraryPlaylists(ImVec2 avail);
    void drawLibrarySongs(ImVec2 avail);
    void drawAlbumDetail(ImVec2 avail);
    void drawPlaylistDetail(ImVec2 avail);
    void drawPlaying(ImVec2 avail);
    void drawPlayingApple(ImVec2 avail);
    void drawVinyl(ImVec2 avail);
    void drawMinimal(ImVec2 avail);
    void drawQueueTab(ImVec2 avail);
    void drawLyricsTab(ImVec2 avail);
    void drawAboutTab(ImVec2 avail);

    // helpers for the mobile UI
    float columnWidth() const;
    void requestOnlineLyrics();
    void updateOnlineLyrics();
    void drawArtworkBlock(ImDrawList* dl, const Track* t, ImVec2 a, ImVec2 b, float radius);

    // ---- state ----
    app::Config cfg;
    bool dirty = false;
    std::vector<Track> tracks;

    std::vector<int> order;
    int orderPos = -1;
    int currentTrackIndex = -1;
    std::vector<std::string> queueExcluded; // "Remove from Queue" (session only)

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
    std::string lyricsFor;          // fullPath the current lyrics belong to
    std::string lyricsError;
    bool lyricsLoading = false;
    bool lyricsTriedOnline = false;
    std::atomic<bool> lyricsThreadDone{false};
    std::mutex lyricsMutex;
    lyrics::Lyrics lyricsThreadResult;
    std::string lyricsThreadError;

    ImVec4 accent = {0.42f, 0.82f, 0.98f, 1.f};
    bool accentFromArtNow = false;
    bool blurDirty = true;
    bool fxPending = false;
    std::shared_ptr<sf::Texture> blurredTex;
    std::string blurredFor;
    float blurredRadius = -1.f;
    std::shared_ptr<sf::Texture> customBgTex;
    std::string customBgLoadedFrom;
    std::map<std::string, std::shared_ptr<sf::Texture>> texCache;
    // live FFT spectrum for the seek bar (512 log bands, mobile analyzer port)
    std::vector<float> spectrumBands;
    std::vector<float> frozenSpectrum;
    bool scrubbing = false;
    float scrubFraction = 0.f;
    std::vector<float> beatHistory;
    float lastBeatTime = -10.f;
    float beatIntensity = 0.f;
    float wallScroll = 0.f;
    float bpmEstimate = 0.f;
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
    float vinylDragVel = 0.f;
    bool vinylDragging = false;
    float vinylDragAngle = 0.f;
    float vinylScratchOffset = 0.f;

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
#endif

    Pal pal;

    // Launch flow: 0 intro, 1 setup, 2 mishID, 3 main
    int stage = 0;
    bool introStarted = false;
    int setupStep = 0;                 // 0 folder, 1 theme, 2 layout, 3 save
    std::string setupPath;
    std::string setupError;
    bool setupIndexing = false;
    float setupIndexStart = 0.f;
    int setupIndexCount = 0;
    bool setupFolderPicked = false;
    float setupSaveStart = 0.f;
    bool setupSaveStarted = false;
    bool mishIdEditing = false;
    std::string mishIdNameBuf;
    std::string mishIdUserBuf;

    // Tabs: 0 Library, 1 Playing, 2 Queue, 3 Lyrics, 4 About
    int tab = 0;
    int libTab = 0; // 0 Albums, 1 Playlists, 2 Songs
    bool libraryGrid = false;
    int libDetail = 0; // 0 none, 1 album, 2 playlist
    std::string detailArtist;
    std::string detailAlbum;
    int detailPlaylist = -1;
    std::set<std::string> likedPaths;

    // Sheets: 0 none, 1 Appearance, 2 Background, 3 Theme Studio, 4 Theme Editor,
    // 5 Audio FX, 6 AutoMix, 7 Last.fm, 8 Downloader, 9 Playlist editor, 10 Add Songs
    int sheet = 0;
    int themeEditIndex = -1;
    int plEditIndex = -1; // -1 = new playlist
    std::string plEditName;
    std::string plEditCover;
    int addSongsPlaylist = -1;
    std::string addSongsSearch;

    // misc UI state
    std::string urlText;
    std::string lastfmKeyBuf;
    std::string lastfmSecretBuf;
    std::string lfToken;
    std::string newPlaylistName;
    std::string customBgInput;
    int tapCount = 0;
    float lastTapTime = -100.f;
    struct ConfettiP { float x, y, vx, vy, rot, vr, t, life; ImVec4 col; };
    std::vector<ConfettiP> confetti;
    int trackMenuIndex = -1;       // library track row menu
    int trackMenuSection = 0;      // 0 songs, 1 queue, 2 album detail, 3 playlist detail

    // custom themes
    std::vector<ThemeDef> themes;
    int activeCustomTheme = -1;
};
