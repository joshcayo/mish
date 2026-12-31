#include <SFML/Graphics.hpp>
static std::string lowerAscii(std::string s);
#include <SFML/Audio.hpp>
#include <SFML/Graphics/Texture.hpp>
#include <memory>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "imgui.h"
#include "imgui-SFML.h"
#include "visualizer.h"
#include "ui.h"
#include "lastfm.h"
#include <optional>
#include <set>
#include <filesystem>
#include <fstream>
#include <vector>
#include <string>
#include <taglib/fileref.h>
#include <taglib/tag.h>
#include <taglib/audioproperties.h>
#include <taglib/mpegfile.h>
#include <taglib/id3v2tag.h>
#include <taglib/attachedpictureframe.h>
#include <taglib/flacfile.h>
#include <taglib/tfile.h>
#include <taglib/tfilestream.h>
#include <taglib/tbytevector.h>
#include <taglib/flacpicture.h>
#include <platform.h>
#include <iostream>
#include <algorithm>
#include <random>
#include <cstdlib>
#include <cmath>
#include <ctime>
#include <numeric>
#include "pathutil.h"
#ifndef __APPLE__
#include "discord_config.h"
#include "discordrpc.h"
#endif

namespace fs = std::filesystem;
const float AUTO_SCAN_INTERVAL = 120.0f;

// ---------------------------------------------------------------------------
// Metadata
// ---------------------------------------------------------------------------
void extractMetadata(Track& track) {
    std::cout << "\n[TagLib] Reading: " << track.filename << std::endl;

    track.title = track.filename;
    track.artist = "Unknown Artist";
    track.album = "Unknown Album";
    track.albumArt = nullptr;
    track.duration = 0;

    TagLib::FileRef f(track.path.c_str());

    if (!f.isNull() && f.tag()) {
        TagLib::Tag* tag = f.tag();

        if (!tag->title().isEmpty())
            track.title = tag->title().to8Bit(true);

        if (!tag->artist().isEmpty())
            track.artist = tag->artist().to8Bit(true);

        if (!tag->album().isEmpty())
            track.album = tag->album().to8Bit(true);

        if (f.audioProperties())
            track.duration = f.audioProperties()->lengthInSeconds();

        std::cout
            << "   -> Title:  " << track.title
            << "\n   -> Artist: " << track.artist
            << "\n   -> Album:  " << track.album
            << "\n";
    }
    else {
        std::cout << "   -> Failed reading basic tags\n";
    }

    size_t dotPos = track.fullPath.find_last_of('.');
    if (dotPos == std::string::npos)
        return;

    std::string ext = track.fullPath.substr(dotPos + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });

    if (ext == "mp3") {
        if (f.isNull()) return;
        TagLib::File* baseFile = f.file();
        auto* mpegFile = dynamic_cast<TagLib::MPEG::File*>(baseFile);
        if (!mpegFile) return;

        auto* id3 = mpegFile->ID3v2Tag();
        if (!id3) return;

        auto frames = id3->frameList();
        for (auto frame : frames) {
            if (frame->frameID() == TagLib::ByteVector("APIC")) {
                auto* picture = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame*>(frame);
                if (!picture) continue;
                auto data = picture->picture();
                auto texture = std::make_shared<sf::Texture>();
                if (texture->loadFromMemory(data.data(), data.size())) {
                    track.albumArt = texture;
                    return;
                }
            }
        }
    }
    else if (ext == "flac") {
        if (f.isNull()) return;
        TagLib::File* baseFile = f.file();
        auto* flacFile = dynamic_cast<TagLib::FLAC::File*>(baseFile);
        if (!flacFile) return;

        auto pictures = flacFile->pictureList();
        if (!pictures.isEmpty()) {
            TagLib::FLAC::Picture* cover = nullptr;
            for (auto* pic : pictures) {
                if (pic->type() == TagLib::FLAC::Picture::FrontCover) { cover = pic; break; }
            }
            if (!cover) cover = pictures.front();
            auto data = cover->data();
            auto texture = std::make_shared<sf::Texture>();
            if (texture->loadFromMemory(data.data(), data.size())) {
                track.albumArt = texture;
            }
        }
    }

    // Mobile ArtworkMetadataReader parity: fall back to folder artwork
    // (cover / folder / front / album / artwork) when nothing is embedded.
    if (!track.albumArt) {
        std::error_code ec;
        fs::path dir = track.path.parent_path();
        static const char* names[] = {"cover", "folder", "front", "album", "artwork"};
        static const char* exts[] = {".jpg", ".jpeg", ".png"};
        for (const char* nm : names) {
            bool found = false;
            for (const char* ex : exts) {
                fs::path cand = dir / (std::string(nm) + ex);
                if (!fs::exists(cand, ec)) {
                    cand.clear();
                    for (const auto& entry : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
                        std::string fn = lowerAscii(pathutil::toUtf8(entry.path().filename()));
                        if (fn == std::string(nm) + ex) { cand = entry.path(); break; }
                    }
                    if (cand.empty()) continue;
                }
                auto texture = std::make_shared<sf::Texture>();
                if (texture->loadFromFile(cand)) { track.albumArt = texture; found = true; break; }
            }
            if (found) break;
        }
    }
}

// ---------------------------------------------------------------------------
// Library scan
// ---------------------------------------------------------------------------
static std::string lowerAscii(std::string s);
static std::string trimStrM(const std::string& x) {
    size_t i = 0, j = x.size();
    while (i < j && std::isspace((unsigned char)x[i])) ++i;
    while (j > i && std::isspace((unsigned char)x[j - 1])) --j;
    return x.substr(i, j - i);
}
static bool eqiTrim(const std::string& a, const std::string& b) {
    return lowerAscii(trimStrM(a)) == lowerAscii(trimStrM(b));
}
static std::string lowerAscii(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

static bool isAudioExt(const std::string& extLower) {
    return extLower == ".mp3" || extLower == ".ogg" || extLower == ".wav" || extLower == ".flac" ||
           extLower == ".m4a" || extLower == ".aac" || extLower == ".opus" || extLower == ".caf" ||
           extLower == ".aiff" || extLower == ".aif" || extLower == ".alac";
}

std::vector<Track> scanLibrary(const app::Config& cfg) {
    std::vector<Track> out;
    std::vector<fs::path> files;

    auto scanFolder = [&](const std::string& folder) {
        if (folder.empty()) return;
        std::error_code ec;
        if (!fs::exists(folder, ec) || !fs::is_directory(folder, ec)) return;
        try {
            for (const auto& entry : fs::recursive_directory_iterator(
                     folder, fs::directory_options::skip_permission_denied)) {
                if (!entry.is_regular_file()) continue;
                const std::string ext = lowerAscii(pathutil::toUtf8(entry.path().extension()));
                if (!isAudioExt(ext)) continue;
                files.push_back(entry.path());
            }
        } catch (const fs::filesystem_error& e) {
            std::cerr << "[Filesystem Error during scan]: " << e.what() << '\n';
        }
    };

    scanFolder(cfg.musicDir);
    for (const std::string& f : cfg.extraFolders) scanFolder(f);

    for (const std::string& f : cfg.extraFiles) {
        std::error_code ec;
        fs::path p = pathutil::fromUtf8(f);
        if (!fs::exists(p, ec) || !fs::is_regular_file(p, ec)) continue;
        const std::string ext = lowerAscii(pathutil::toUtf8(p.extension()));
        if (isAudioExt(ext)) files.push_back(p);
    }

    // Dedupe + stable order
    std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
        return lowerAscii(pathutil::toUtf8(a)) < lowerAscii(pathutil::toUtf8(b));
    });
    files.erase(std::unique(files.begin(), files.end()), files.end());

    // "Remove" in the Songs list hides a track without deleting the file (mobile removeFromLibrary).
    {
        std::set<std::string> hidden(cfg.removedPaths.begin(), cfg.removedPaths.end());
        if (!hidden.empty()) {
            files.erase(std::remove_if(files.begin(), files.end(), [&](const fs::path& p) {
                return hidden.count(pathutil::toUtf8(p)) > 0;
            }), files.end());
        }
    }

    for (const fs::path& p : files) {
        Track track;
        track.path = p;
        track.fullPath = pathutil::toUtf8(p);
        track.filename = pathutil::toUtf8(p.filename());
        out.push_back(std::move(track));
        extractMetadata(out.back());
    }

    std::cout << "[Library] Scan complete: " << out.size() << " supported audio file(s)." << std::endl;
    return out;
}

// ---------------------------------------------------------------------------
// Audio FX / deck helpers
// ---------------------------------------------------------------------------
audiofx::Params fxParams(const app::Config& cfg) {
    audiofx::Params p;
    p.eqEnabled = cfg.eqEnabled;
    for (int i = 0; i < audiofx::kBandCount; ++i) p.gains[i] = cfg.eq[i];
    p.pitch = cfg.pitch;
    p.speed = cfg.speed;
    return p;
}

void rebuildDeckFx(Deck& d, const app::Config& cfg) {
    d.usingFx = false;
    audiofx::Params p = fxParams(cfg);
    if (!audiofx::isActive(p) || d.rawSamples.empty() || d.channels == 0) return;

    std::vector<std::int16_t> out;
    audiofx::process(d.rawSamples, d.channels, d.sampleRate, p, out);
    if (out.empty()) return;

    std::vector<sf::SoundChannel> map;
    if (d.channels == 1) map = {sf::SoundChannel::Mono};
    else if (d.channels == 2) map = {sf::SoundChannel::FrontLeft, sf::SoundChannel::FrontRight};
    else map.assign(d.channels, sf::SoundChannel::Unspecified);

    if (d.fxBuf.loadFromSamples(out.data(), (std::uint64_t)out.size(), d.channels, d.sampleRate, map))
        d.usingFx = true;
}

bool loadDeck(Deck& d, const Track& t, const app::Config& cfg) {
    d.sound.reset();
    d.usingFx = false;
    d.hasTrack = false;
    d.rawSamples.clear();

    if (!d.rawBuf.loadFromFile(t.path)) return false;

    const std::uint64_t n = d.rawBuf.getSampleCount();
    const std::int16_t* s = d.rawBuf.getSamples();
    if (s && n > 0) d.rawSamples.assign(s, s + (size_t)n);
    d.channels = d.rawBuf.getChannelCount();
    d.sampleRate = d.rawBuf.getSampleRate();
    d.rawDuration = d.rawBuf.getDuration().asSeconds();

    rebuildDeckFx(d, cfg);
    d.playDuration = deckDuration(d);
    d.hasTrack = true;
    return true;
}

const sf::SoundBuffer& deckBuffer(const Deck& d) {
    return d.usingFx ? d.fxBuf : d.rawBuf;
}

float deckDuration(const Deck& d) {
    return deckBuffer(d).getDuration().asSeconds();
}

void startDeck(Deck& d, float offsetSeconds, float pitchMul, float volume01) {
    if (!d.hasTrack) return;
    d.sound.emplace(deckBuffer(d));
    d.sound->setPitch(pitchMul);
    d.sound->setVolume(volume01 * 100.0f);
    float dur = deckDuration(d);
    if (offsetSeconds < 0.f) offsetSeconds = 0.f;
    if (offsetSeconds > dur) offsetSeconds = dur;
    if (offsetSeconds > 0.001f) d.sound->setPlayingOffset(sf::seconds(offsetSeconds));
    d.sound->play();
}

// ---------------------------------------------------------------------------
// Fonts (same as before; also mac font paths)
// ---------------------------------------------------------------------------
static void addMergedFont(const std::vector<std::string>& candidates, float size, const ImWchar* ranges)
{
    ImGuiIO& io = ImGui::GetIO();
    ImFontConfig cfg;
    cfg.MergeMode = true;
    cfg.PixelSnapH = true;
    for (const std::string& file : candidates) {
        std::error_code ec;
        if (!fs::exists(fs::path(file), ec)) continue;
        if (io.Fonts->AddFontFromFileTTF(file.c_str(), size, &cfg, ranges)) return;
    }
}

ImFont* gUiBoldFont = nullptr;
ImFont* gUiLogoFont = nullptr;

void setupUiFonts()
{
    ImGuiIO& io = ImGui::GetIO();

    static const ImWchar textRanges[] = {
        0x0100, 0x024F, // Latin Extended
        0x0370, 0x03FF, // Greek
        0x0400, 0x052F, // Cyrillic
        0
    };
    static const ImWchar symbolRanges[] = {
        0x2000, 0x206F, // punctuation
        0x2190, 0x21FF, // arrows
        0x2300, 0x23FF, // technical
        0x2500, 0x25FF, // shapes
        0x2600, 0x27BF, // misc symbols + dingbats
        0x2B00, 0x2BFF,
        0
    };

    std::vector<std::string> textFonts, boldFonts, symbolFonts, cjkFonts;
#ifdef _WIN32
    const char* winDir = std::getenv("WINDIR");
    const std::string fonts = std::string(winDir ? winDir : "C:\\Windows") + "\\Fonts\\";
    textFonts   = { fonts + "segoeui.ttf", fonts + "arial.ttf" };
    boldFonts   = { fonts + "seguisb.ttf", fonts + "segoeuib.ttf", fonts + "arialbd.ttf" };
    symbolFonts = { fonts + "seguisym.ttf" };
    cjkFonts    = { fonts + "YuGothM.ttc", fonts + "msgothic.ttc", fonts + "meiryo.ttc" };
#elif defined(__APPLE__)
    textFonts = {
        "/System/Library/Fonts/SFNS.ttf",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
        "/Library/Fonts/Arial Unicode.ttf"
    };
    boldFonts = {
        "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
        "/System/Library/Fonts/Supplemental/Arial.ttf"
    };
    symbolFonts = textFonts;
    cjkFonts = {
        "/System/Library/Fonts/PingFang.ttc",
        "/System/Library/Fonts/Hiragino Sans GB.ttc"
    };
#else
    textFonts = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "assets/fonts/DejaVuSans.ttf",
        "fonts/DejaVuSans.ttf"
    };
    boldFonts = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf",
        "assets/fonts/DejaVuSans-Bold.ttf",
        "fonts/DejaVuSans-Bold.ttf"
    };
    symbolFonts = textFonts;
    cjkFonts = {
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
        "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc"
    };
#endif

    auto loadPrimary = [&](const std::vector<std::string>& cands, float size) -> ImFont* {
        for (const std::string& file : cands) {
            std::error_code ec;
            if (!fs::exists(fs::path(file), ec)) continue;
            ImFontConfig fc;
            fc.PixelSnapH = true;
            if (ImFont* f = io.Fonts->AddFontFromFileTTF(file.c_str(), size, &fc)) return f;
        }
        return nullptr;
    };

    ImFont* primary = loadPrimary(textFonts, 15.0f);
    if (!primary) primary = io.Fonts->AddFontDefault();
    io.FontDefault = primary;

#if defined(IMGUI_VERSION_NUM) && IMGUI_VERSION_NUM >= 19200
    const float mergedSize = 0.0f;
#else
    const float mergedSize = 13.0f;
#endif
    if (primary) {
        // Extended ranges are merged into the primary font.
        addMergedFont(textFonts,   mergedSize, textRanges);
        addMergedFont(symbolFonts, mergedSize, symbolRanges);
        addMergedFont(cjkFonts,    mergedSize, io.Fonts->GetGlyphRangesJapanese());
    }
    gUiBoldFont = loadPrimary(boldFonts, 15.0f);
    if (gUiBoldFont) {
        addMergedFont(textFonts,   mergedSize, textRanges);
        addMergedFont(symbolFonts, mergedSize, symbolRanges);
        addMergedFont(cjkFonts,    mergedSize, io.Fonts->GetGlyphRangesJapanese());
    }

    // mish wordmark font: Dela Gothic One (the logo typeface). Regular UI text
    // keeps using the system font above (Segoe UI, SFNS, DejaVu, ...).
    auto loadLooseLogoFont = [&]() {
        std::vector<std::string> logoFonts = {
            "assets/fonts/DelaGothicOne-Regular.ttf",
            "fonts/DelaGothicOne-Regular.ttf"
        };
        std::string exeDir = executableDir();
        if (!exeDir.empty()) {
            logoFonts.push_back(exeDir + "/assets/fonts/DelaGothicOne-Regular.ttf");
            logoFonts.push_back(exeDir + "/../assets/fonts/DelaGothicOne-Regular.ttf");
            logoFonts.push_back(exeDir + "/../Resources/fonts/DelaGothicOne-Regular.ttf");
        }
        for (const std::string& file : logoFonts) {
            std::error_code ec;
            if (!fs::exists(fs::path(file), ec)) continue;
            ImFontConfig fc;
            fc.PixelSnapH = true;
            if (ImFont* f = io.Fonts->AddFontFromFileTTF(file.c_str(), 15.0f, &fc)) {
                gUiLogoFont = f;
                break;
            }
        }
    };
#ifdef _WIN32
    // Windows builds embed the font as RCDATA resource 102 (resource.rc) so
    // the exe never depends on a loose file next to it.
    {
        HRSRC hRes = FindResourceA(nullptr, MAKEINTRESOURCEA(102), RT_RCDATA);
        if (hRes) {
            HGLOBAL hGlob = LoadResource(nullptr, hRes);
            DWORD sz = SizeOfResource(nullptr, hRes);
            const void* data = hGlob ? LockResource(hGlob) : nullptr;
            if (data && sz > 0) {
                ImFontConfig fc;
                fc.PixelSnapH = true;
                fc.FontDataOwnedByAtlas = false; // resource memory lives in the exe image
                gUiLogoFont = io.Fonts->AddFontFromMemoryTTF((void*)data, (int)sz, 15.0f, &fc);
            }
        }
    }
#endif
    if (!gUiLogoFont) loadLooseLogoFont();

    if (!ImGui::SFML::UpdateFontTexture()) {
        std::cerr << "Warning: font texture update failed\n";
    }
}

// ---------------------------------------------------------------------------
// App
// ---------------------------------------------------------------------------
App::App() {}

void App::init() {
    cfg = app::loadConfig();
    setupPath.clear();
    urlText.clear();
    lfToken.clear();
    newPlaylistName.clear();
    customBgInput = cfg.customBgImage;

    loadThemes();
    visualizer = std::make_unique<Visualizer>(1024, 768);

    downloader.setDestination(cfg.musicDir);
    downloader.setAllowedExtensions({".mp3", ".ogg", ".wav", ".flac"});

    lastfm::configure(cfg.lastfmKey, cfg.lastfmSecret, cfg.lastfmSession, cfg.lastfmUser);
    if (!cfg.lastfmSession.empty()) lastfm::flushOffline();

#ifndef __APPLE__
    popupAvailable = popup.init();
#endif

    if (cfg.setupComplete) ensureLibraryLoaded();
    introClock.restart();
    autoScanClock.restart();
    frameClock.restart();
}

Track* App::currentTrack() {
    if (currentTrackIndex < 0 || currentTrackIndex >= (int)tracks.size()) return nullptr;
    return &tracks[currentTrackIndex];
}
const Track* App::currentTrack() const {
    if (currentTrackIndex < 0 || currentTrackIndex >= (int)tracks.size()) return nullptr;
    return &tracks[currentTrackIndex];
}

void App::rebuildOrderAround(int idx) {
    order.clear();
    orderPos = -1;
    if (idx < 0 || idx >= (int)tracks.size()) {
        currentTrackIndex = -1;
        return;
    }
    if (shuffleOn) {
        order.push_back(idx);
        std::vector<int> rest;
        for (int i = 0; i < (int)tracks.size(); ++i) if (i != idx) rest.push_back(i);
        static std::mt19937 rng(std::random_device{}());
        std::shuffle(rest.begin(), rest.end(), rng);
        order.insert(order.end(), rest.begin(), rest.end());
        orderPos = 0;
    } else {
        order.resize(tracks.size());
        std::iota(order.begin(), order.end(), 0);
        orderPos = idx;
    }
    currentTrackIndex = idx;
}

void App::loadFirstPaused() {
    stopFade();
    decks[0].sound.reset();
    decks[1].sound.reset();
    activeDeck = 0;
    if (tracks.empty()) {
        currentTrackIndex = -1;
        order.clear();
        orderPos = -1;
        userStopped = true;
        playTimerOn = false;
        return;
    }
    currentTrackIndex = 0;
    rebuildOrderAround(0);
    if (loadDeck(decks[0], tracks[0], cfg)) {
        userStopped = true;
        playTimerOn = false;
        scrobbledThisTrack = false;
        onTrackChanged();
    }
}

void App::ensureLibraryLoaded() {
    tracks = scanLibrary(cfg);
    loadFirstPaused();
}

void App::rescanLibrary() {
    std::string curPath;
    if (currentTrackIndex >= 0 && currentTrackIndex < (int)tracks.size())
        curPath = tracks[currentTrackIndex].fullPath;

    tracks = scanLibrary(cfg);

    if (tracks.empty()) {
        stopFade();
        decks[activeDeck].sound.reset();
        decks[activeDeck].hasTrack = false;
        currentTrackIndex = -1;
        order.clear();
        orderPos = -1;
        userStopped = true;
        playTimerOn = false;
        return;
    }

    int idx = -1;
    for (int i = 0; i < (int)tracks.size(); ++i) {
        if (!curPath.empty() && tracks[i].fullPath == curPath) { idx = i; break; }
    }

    if (idx >= 0) {
        // Current track is still there: keep the deck playing, only refresh the order.
        rebuildOrderAround(idx);
        currentTrackIndex = idx;
    } else if (decks[activeDeck].hasTrack && !userStopped &&
               decks[activeDeck].sound.has_value() &&
               decks[activeDeck].sound->getStatus() != sf::Sound::Status::Stopped) {
        // Still playing a file that vanished from the scan: leave it alone for now.
        currentTrackIndex = -1;
        order.clear();
        orderPos = -1;
    } else {
        loadFirstPaused();
    }
}

// ---- playback ----
void App::stopFade() {
    if (fadeDeck >= 0) {
        decks[fadeDeck].sound.reset();
        fadeDeck = -1;
    }
    transitioning = false;
    transT = 0.f;
}

void App::finalizeScrobble() {
    if (!playTimerOn || scrobbledThisTrack) return;
    if (currentTrackIndex < 0 || currentTrackIndex >= (int)tracks.size()) return;
    const Track& t = tracks[currentTrackIndex];
    float dur = t.duration > 0 ? (float)t.duration : decks[activeDeck].rawDuration;
    if (dur <= 0.f) return;
    double elapsed = std::chrono::duration_cast<std::chrono::duration<double>>(
        std::chrono::steady_clock::now() - playStartedAt).count();
    float threshold = std::min(dur * 0.5f, 240.f);
    if (dur < 30.f) threshold = dur * 0.9f;
    if (elapsed >= (double)threshold) {
        lastfm::scrobble(t.artist, t.title, t.album, (long long)std::time(nullptr));
        scrobbledThisTrack = true;
    }
}

void App::onTrackChanged() {
    playTimerOn = false;
    scrobbledThisTrack = false;
    lastScrolledLyric = -1;
    if (const Track* t = currentTrack()) {
        lyricTrack = currentTrackIndex;
        queueExcluded.erase(std::remove(queueExcluded.begin(), queueExcluded.end(), t->fullPath), queueExcluded.end());
        lyr = lyrics::load(t->path);
        lyricsFor = t->fullPath;
        lyricsError.clear();
        lyricsTriedOnline = !lyr.lines.empty();
        lyricsLoading = false;
        lyricsThreadDone = false;
        if (!lyricsTriedOnline) requestOnlineLyrics();
        updateArtAssets();
        updateSpectrum();
        std::cout << "[Playback] Track: " << t->title << " | Artist: " << t->artist
                  << " | Album: " << t->album << std::endl;
    } else {
        lyricTrack = -1;
        lyr = lyrics::Lyrics{};
    }
}

void App::loadAndPlayOrderPos() {
    if (order.empty() || orderPos < 0 || orderPos >= (int)order.size()) return;
    stopFade();
    decks[0].sound.reset();
    decks[1].sound.reset();
    activeDeck = 0;
    currentTrackIndex = order[orderPos];
    if (currentTrackIndex < 0 || currentTrackIndex >= (int)tracks.size()) return;

    if (!loadDeck(decks[0], tracks[currentTrackIndex], cfg)) {
        std::cerr << "[Audio] ERROR: SFML could not load track: "
                  << tracks[currentTrackIndex].fullPath << std::endl;
        userStopped = true;
        return;
    }
    startDeck(decks[0], 0.f, 1.f, cfg.volume / 100.f);
    userStopped = false;
    onTrackChanged();

    const Track& t = tracks[currentTrackIndex];
    if (!cfg.lastfmSession.empty())
        lastfm::nowPlaying(t.artist, t.title, t.album, (float)t.duration);
}

void App::playLibraryIndex(int idx) {
    if (idx < 0 || idx >= (int)tracks.size()) return;
    finalizeScrobble();
    stopFade();
    order.clear();
    if (shuffleOn) {
        order.push_back(idx);
        std::vector<int> rest;
        for (int i = 0; i < (int)tracks.size(); ++i) if (i != idx) rest.push_back(i);
        static std::mt19937 rng(std::random_device{}());
        std::shuffle(rest.begin(), rest.end(), rng);
        order.insert(order.end(), rest.begin(), rest.end());
        orderPos = 0;
    } else {
        order.resize(tracks.size());
        std::iota(order.begin(), order.end(), 0);
        orderPos = idx;
    }
    loadAndPlayOrderPos();
}

void App::playAlbum(const std::string& album) {
    std::vector<int> idxs;
    for (int i = 0; i < (int)tracks.size(); ++i) {
        if (tracks[i].album == album) idxs.push_back(i);
    }
    if (idxs.empty()) return;
    finalizeScrobble();
    stopFade();
    order = idxs;
    if (shuffleOn) {
        static std::mt19937 rng(std::random_device{}());
        std::shuffle(order.begin(), order.end(), rng);
    }
    orderPos = 0;
    loadAndPlayOrderPos();
}

void App::playPlaylist(int pi) {
    if (pi < 0 || pi >= (int)cfg.playlists.size()) return;
    std::vector<int> idxs;
    for (const std::string& path : cfg.playlists[pi].paths) {
        for (int i = 0; i < (int)tracks.size(); ++i) {
            if (tracks[i].fullPath == path) { idxs.push_back(i); break; }
        }
    }
    if (idxs.empty()) return;
    finalizeScrobble();
    stopFade();
    order = idxs;
    if (shuffleOn) {
        static std::mt19937 rng(std::random_device{}());
        std::shuffle(order.begin(), order.end(), rng);
    }
    orderPos = 0;
    loadAndPlayOrderPos();
}

int App::nextOrderPos() const {
    if (order.empty() || orderPos < 0) return -1;
    int size = (int)order.size();
    for (int step = 1; step <= size; ++step) {
        int pos = orderPos + step;
        if (pos >= size) {
            if (repeatMode != 2) break;
            pos %= size;
        }
        if (pos == orderPos) break;
        int idx = order[(size_t)pos];
        if (idx < 0 || idx >= (int)tracks.size()) continue;
        if (std::find(queueExcluded.begin(), queueExcluded.end(), tracks[(size_t)idx].fullPath) != queueExcluded.end()) continue;
        return pos;
    }
    return -1;
}

std::vector<int> App::upNextTracks(int maxCount) const {
    std::vector<int> out;
    if (order.empty() || orderPos < 0) return out;
    int size = (int)order.size();
    for (int step = 1; step <= size && (int)out.size() < maxCount; ++step) {
        int pos = orderPos + step;
        if (pos >= size) {
            if (repeatMode != 2) break;
            pos %= size;
        }
        if (pos == orderPos) break;
        int idx = order[(size_t)pos];
        if (idx < 0 || idx >= (int)tracks.size()) continue;
        if (idx == currentTrackIndex) continue;
        if (std::find(queueExcluded.begin(), queueExcluded.end(), tracks[(size_t)idx].fullPath) != queueExcluded.end()) continue;
        out.push_back(idx);
    }
    return out;
}

void App::addMusicFolder(const std::string& dir) {
    if (dir.empty()) return;
    if (cfg.musicDir.empty()) cfg.musicDir = dir;
    else if (cfg.musicDir != dir) {
        bool have = false;
        for (const std::string& f : cfg.extraFolders) if (f == dir) have = true;
        if (!have) cfg.extraFolders.push_back(dir);
    }
    cfg.setupComplete = true;
    dirty = true;
    app::saveConfig(cfg);
    downloader.setDestination(cfg.musicDir);
    std::string cur;
    if (const Track* t = currentTrack()) cur = t->fullPath;
    if (cur.empty()) {
        tracks = scanLibrary(cfg);
        loadFirstPaused();
    } else {
        rescanLibrary();
    }
}

void App::addMusicFiles(const std::vector<std::string>& files) {
    if (files.empty()) return;
    for (const std::string& f : files) {
        if (f.empty()) continue;
        bool have = false;
        for (const std::string& e : cfg.extraFiles) if (e == f) have = true;
        if (!have) cfg.extraFiles.push_back(f);
    }
    cfg.setupComplete = true;
    dirty = true;
    app::saveConfig(cfg);
    rescanLibrary();
}

void App::appendMusicFiles() {
    std::string picked = openFileDialog({"mp3", "flac", "wav", "ogg", "m4a", "aac", "opus", "aiff", "aif", "caf"});
    if (!picked.empty()) addMusicFiles({picked});
}

void App::removeFromLibrary(const std::string& fullPath) {
    if (fullPath.empty()) return;
    bool wasCurrent = false;
    if (const Track* t = currentTrack()) wasCurrent = (t->fullPath == fullPath);
    if (wasCurrent) {
        stopPlayback();
        decks[activeDeck].sound.reset();
        decks[activeDeck].hasTrack = false;
        currentTrackIndex = -1;
        order.clear();
        orderPos = -1;
        userStopped = true;
    }
    if (std::find(cfg.removedPaths.begin(), cfg.removedPaths.end(), fullPath) == cfg.removedPaths.end())
        cfg.removedPaths.push_back(fullPath);
    dirty = true;
    app::saveConfig(cfg);
    rescanLibrary();
}

void App::removeFromQueue(const std::string& fullPath) {
    if (fullPath.empty()) return;
    if (const Track* t = currentTrack()) {
        if (t->fullPath == fullPath) return;
    }
    if (std::find(queueExcluded.begin(), queueExcluded.end(), fullPath) == queueExcluded.end())
        queueExcluded.push_back(fullPath);
}

void App::playAlbumKey(const std::string& artist, const std::string& album, const std::string& startPath, bool doShuffle) {
    std::vector<int> idxs;
    for (int i = 0; i < (int)tracks.size(); ++i) {
        if (eqiTrim(tracks[(size_t)i].album, album) && eqiTrim(tracks[(size_t)i].artist, artist)) idxs.push_back(i);
    }
    if (idxs.empty()) return;
    finalizeScrobble();
    stopFade();
    order = idxs;
    int startPos = 0;
    if (!startPath.empty()) {
        for (int i = 0; i < (int)order.size(); ++i) {
            if (tracks[(size_t)order[(size_t)i]].fullPath == startPath) { startPos = i; break; }
        }
    }
    if (doShuffle || (shuffleOn && startPath.empty())) {
        static std::mt19937 rng(std::random_device{}());
        std::shuffle(order.begin(), order.end(), rng);
        startPos = 0;
    }
    orderPos = startPos;
    loadAndPlayOrderPos();
}

void App::playPlaylistFrom(int pi, const std::string& startPath, bool doShuffle) {
    if (pi < 0 || pi >= (int)cfg.playlists.size()) return;
    std::vector<int> idxs;
    for (const std::string& path : cfg.playlists[(size_t)pi].paths) {
        for (int i = 0; i < (int)tracks.size(); ++i) {
            if (tracks[(size_t)i].fullPath == path) { idxs.push_back(i); break; }
        }
    }
    if (idxs.empty()) return;
    finalizeScrobble();
    stopFade();
    order = idxs;
    int startPos = 0;
    if (!startPath.empty()) {
        for (int i = 0; i < (int)order.size(); ++i) {
            if (tracks[(size_t)order[(size_t)i]].fullPath == startPath) { startPos = i; break; }
        }
    }
    if (doShuffle) {
        static std::mt19937 rng(std::random_device{}());
        std::shuffle(order.begin(), order.end(), rng);
        startPos = 0;
    } else if (shuffleOn && startPath.empty()) {
        static std::mt19937 rng(std::random_device{}());
        std::shuffle(order.begin(), order.end(), rng);
        startPos = 0;
    }
    orderPos = startPos;
    loadAndPlayOrderPos();
}

void App::playOrderPos(int pos) {
    if (order.empty() || pos < 0 || pos >= (int)order.size()) return;
    finalizeScrobble();
    stopFade();
    orderPos = pos;
    loadAndPlayOrderPos();
}

void App::togglePlayPause() {
    Deck& d = decks[activeDeck];
    if (!d.hasTrack || !d.sound.has_value()) {
        if (currentTrackIndex >= 0 && currentTrackIndex < (int)tracks.size())
            playLibraryIndex(currentTrackIndex);
        else if (!tracks.empty())
            playLibraryIndex(0);
        return;
    }
    const auto st = d.sound->getStatus();
    if (st == sf::Sound::Status::Playing) {
        d.sound->pause();
    } else if (st == sf::Sound::Status::Paused) {
        d.sound->play();
        userStopped = false;
    } else {
        // Stopped (either at the end or after pressing stop): restart from the top.
        stopFade();
        startDeck(d, 0.f, 1.f, cfg.volume / 100.f);
        userStopped = false;
        playTimerOn = false;
        scrobbledThisTrack = false;
        if (const Track* t = currentTrack()) {
            if (!cfg.lastfmSession.empty())
                lastfm::nowPlaying(t->artist, t->title, t->album, (float)t->duration);
        }
    }
}

void App::stopPlayback() {
    userStopped = true;
    stopFade();
    Deck& d = decks[activeDeck];
    if (d.sound.has_value()) d.sound->stop();
    playTimerOn = false;
}

void App::nextTrack() {
    int n = nextOrderPos();
    if (n < 0) return;
    finalizeScrobble();
    stopFade();
    orderPos = n;
    loadAndPlayOrderPos();
}

void App::prevTrack() {
    Deck& d = decks[activeDeck];
    if (d.sound.has_value() && d.sound->getStatus() != sf::Sound::Status::Stopped &&
        d.sound->getPlayingOffset().asSeconds() > 3.0f) {
        seekFraction(0.f);
        return;
    }
    int p = orderPos - 1;
    if (p < 0) {
        if (repeatMode == 2 && order.size() > 1) p = (int)order.size() - 1;
        else { seekFraction(0.f); return; }
    }
    finalizeScrobble();
    stopFade();
    orderPos = p;
    loadAndPlayOrderPos();
}

void App::toggleRepeat() {
    repeatMode = (repeatMode + 1) % 3;
}

void App::toggleShuffle() {
    shuffleOn = !shuffleOn;
    if (order.empty() || currentTrackIndex < 0) return;
    int cur = currentTrackIndex;
    if (shuffleOn) {
        // Shuffle the current queue context (library or playlist), keeping the
        // playing track first.
        std::vector<int> rest;
        for (int idx : order) if (idx != cur) rest.push_back(idx);
        static std::mt19937 rng(std::random_device{}());
        std::shuffle(rest.begin(), rest.end(), rng);
        order.clear();
        order.push_back(cur);
        order.insert(order.end(), rest.begin(), rest.end());
        orderPos = 0;
    } else {
        order.resize(tracks.size());
        std::iota(order.begin(), order.end(), 0);
        orderPos = cur < (int)order.size() ? cur : 0;
    }
}

void App::seekFraction(float frac) {
    frac = std::max(0.f, std::min(0.999f, frac));
    Deck& d = decks[activeDeck];
    if (!d.sound.has_value()) return;
    if (d.sound->getStatus() == sf::Sound::Status::Stopped) return;
    float dur = deckDuration(d);
    if (dur <= 0.f) return;
    d.sound->setPlayingOffset(sf::seconds(frac * dur));
}

void App::handleTrackEnded() {
    finalizeScrobble();
    if (repeatMode == 1) {
        Deck& d = decks[activeDeck];
        startDeck(d, 0.f, 1.f, cfg.volume / 100.f);
        userStopped = false;
        playTimerOn = false;
        return;
    }
    int n = nextOrderPos();
    if (n >= 0) {
        stopFade();
        orderPos = n;
        loadAndPlayOrderPos();
    } else {
        userStopped = true;
        playTimerOn = false;
    }
}

void App::beginTransition(int nextPos) {
    if (nextPos < 0 || nextPos >= (int)order.size()) return;
    int idx = order[nextPos];
    if (idx < 0 || idx >= (int)tracks.size()) return;
    int other = 1 - activeDeck;
    int style = cfg.automixStyle == 0 ? 1 : cfg.automixStyle; // Auto -> crossfade

    finalizeScrobble();

    decks[other].sound.reset();
    if (!loadDeck(decks[other], tracks[idx], cfg)) return;

    fadeDeck = activeDeck;
    activeDeck = other;
    orderPos = nextPos;
    currentTrackIndex = idx;
    transitionStyle = style;
    transDur = std::max(0.3f, cfg.automixSeconds);
    if (style == 4) transDur = std::min(transDur, 1.6f); // tape stop is short
    transT = 0.f;
    startDeck(decks[activeDeck], 0.f, 1.f, 0.f);
    if (decks[fadeDeck].sound.has_value()) decks[fadeDeck].sound->setPitch(1.f);
    transitioning = true;

    onTrackChanged();
    const Track& t = tracks[idx];
    if (!cfg.lastfmSession.empty())
        lastfm::nowPlaying(t.artist, t.title, t.album, (float)t.duration);
}

void App::updateTransition() {
    transT += (transDur > 0.01f) ? (dt / transDur) : 1.f;
    float t = std::max(0.f, std::min(1.f, transT));
    float vol = cfg.volume / 100.f;
    Deck& in = decks[activeDeck];

    if (in.sound.has_value()) {
        float inGain = (transitionStyle == 4) ? std::max(0.f, (t - 0.3f) / 0.7f) : t;
        in.sound->setVolume(vol * inGain * 100.f);
    }
    if (fadeDeck >= 0 && decks[fadeDeck].sound.has_value()) {
        Deck& out = decks[fadeDeck];
        float outGain = 1.f - t;
        if (transitionStyle == 4) {
            float pitch = 1.f - 0.95f * t * t; // tape stop: pitch + speed slide to a halt
            out.sound->setPitch(std::max(0.05f, pitch));
        }
        out.sound->setVolume(vol * outGain * 100.f);
    }

    if (t >= 1.f) {
        if (fadeDeck >= 0) {
            decks[fadeDeck].sound.reset();
            fadeDeck = -1;
        }
        if (in.sound.has_value()) in.sound->setVolume(vol * 100.f);
        transitioning = false;
        transT = 0.f;
    }
}

void App::rebuildFxAndResume() {
    if (transitioning) stopFade();
    Deck& d = decks[activeDeck];
    if (!d.hasTrack) return;

    float oldDur = deckDuration(d);
    float frac = 0.f;
    auto st = sf::Sound::Status::Stopped;
    if (d.sound.has_value()) {
        st = d.sound->getStatus();
        if (oldDur > 0.f && st != sf::Sound::Status::Stopped)
            frac = d.sound->getPlayingOffset().asSeconds() / oldDur;
    }
    d.sound.reset();
    rebuildDeckFx(d, cfg);
    d.playDuration = deckDuration(d);

    if (st != sf::Sound::Status::Stopped) {
        startDeck(d, frac * d.playDuration, 1.f, cfg.volume / 100.f);
        if (st == sf::Sound::Status::Paused && d.sound.has_value()) d.sound->pause();
    }
}

// ---- per-frame logic ----
void App::update() {
    dt = frameClock.restart().asSeconds();
    if (dt < 0.f) dt = 0.f;
    if (dt > 0.1f) dt = 0.1f;
    animTime += dt;
    saveTimer += dt;

    if (dirty && saveTimer > 0.4f) {
        app::saveConfig(cfg);
        dirty = false;
        saveTimer = 0.f;
    }

    if (!cfg.introSeen || !cfg.setupComplete) return;

    if (autoScanClock.getElapsedTime().asSeconds() >= AUTO_SCAN_INTERVAL) {
        autoScanClock.restart();
        rescanLibrary();
    }

    int dc = downloader.doneCount();
    if (dc != dlDoneSeen) {
        dlDoneSeen = dc;
        rescanLibrary();
    }

    if (blurDirty) {
        blurDirty = false;
        updateArtAssets();
    }

    // FX sliders are rebuilt once the user lets go (reprocessing a whole track
    // on every drag frame would freeze the UI).
    if (fxPending && !ImGui::GetIO().MouseDown[0] && !ImGui::GetIO().MouseDown[1]) {
        fxPending = false;
        rebuildFxAndResume();
    }

    Deck& d = decks[activeDeck];
    if (d.sound.has_value()) {
        const auto st = d.sound->getStatus();
        if (st == sf::Sound::Status::Playing && !playTimerOn) {
            playTimerOn = true;
            playStartedAt = std::chrono::steady_clock::now();
        }
        if (st == sf::Sound::Status::Stopped && !transitioning && !userStopped &&
            currentTrackIndex >= 0) {
            handleTrackEnded();
        }
    }

    // AutoMix: start the transition just before the current track ends.
    if (cfg.automix && !transitioning && !userStopped && repeatMode != 1 &&
        currentTrackIndex >= 0 && d.sound.has_value() &&
        d.sound->getStatus() == sf::Sound::Status::Playing) {
        float dur = deckDuration(d);
        float off = d.sound->getPlayingOffset().asSeconds();
        int n = nextOrderPos();
        if (n >= 0 && dur > 0.5f && (dur - off) <= cfg.automixSeconds + 0.05f) {
            beginTransition(n);
        }
    }

    if (transitioning) {
        updateTransition();
    } else if (d.sound.has_value() && d.sound->getStatus() != sf::Sound::Status::Stopped) {
        d.sound->setVolume(cfg.volume);
    }

    if (d.sound.has_value() && d.sound->getStatus() == sf::Sound::Status::Playing) {
        vinylAngle += dt * 70.f;
        if (vinylAngle >= 360.f) vinylAngle -= 360.f;
    }

    if (visualizer) {
        if (d.sound.has_value()) visualizer->update(*d.sound, deckBuffer(d));
    }

    // Special artist assets/videos (real mobile background assets) + live
    // spectrum for the mobile-style seek bar.
    ensureSpecialAssets();
    updateSpecialMedia();
    updateSpectrum();

    // Online lyrics (lrclib.net, like the mobile app) fetched on a worker thread.
    updateOnlineLyrics();

    // Beat detector / BPM estimate (mobile MishBeatDetector): bass energy from
    // the first 12 spectrum bands, 2 s rolling average, 0.25 s debounce.
    if (!spectrumBands.empty()) {
        float bass = 0.f;
        for (int i = 0; i < 12 && i < (int)spectrumBands.size(); ++i) bass += spectrumBands[(size_t)i];
        bass /= 12.f;
        beatHistory.push_back(bass);
        if (beatHistory.size() > 120) beatHistory.erase(beatHistory.begin());
        float avg = 0.f;
        for (float v : beatHistory) avg += v;
        if (!beatHistory.empty()) avg /= (float)beatHistory.size();
        float rise = bass - avg;
        float thr = std::max(0.025f, avg * 0.35f);
        if (rise > thr && animTime - lastBeatTime > 0.25f && isPlayingNow()) {
            float interval = animTime - lastBeatTime;
            lastBeatTime = animTime;
            beatIntensity = std::max(0.f, std::min(1.f, rise * 8.f));
            if (interval > 0.33f && interval < 1.0f) {
                bpmEstimate = bpmEstimate > 0.f ? (bpmEstimate * 0.7f + (60.f / interval) * 0.3f) : (60.f / interval);
            }
        }
        beatIntensity *= 0.92f;
    }
    {
        float speed = 12.f + (std::max(60.f, std::min(180.f, bpmEstimate > 0.f ? bpmEstimate : 100.f)) - 60.f) / 120.f * 55.f;
        wallScroll += dt * (speed + beatIntensity * 5.f);
    }

    // Keep config in sync with Last.fm state.
    lastfm::Snapshot snap = lastfm::snapshot();
    if (snap.session != cfg.lastfmSession || snap.user != cfg.lastfmUser ||
        snap.status != cfg.lastfmStatus) {
        cfg.lastfmSession = snap.session;
        cfg.lastfmUser = snap.user;
        cfg.lastfmStatus = snap.status;
        dirty = true;
    }

#ifndef __APPLE__
    if (currentTrackIndex >= 0 && currentTrackIndex < (int)tracks.size() && d.sound.has_value()) {
        const Track& t = tracks[currentTrackIndex];
        const auto status = d.sound->getStatus();

        if (status == sf::Sound::Status::Playing) {
            if (cfg.popupEnabled && popupAvailable && t.fullPath != lastNotifiedPath) {
                lastNotifiedPath = t.fullPath;
                popup.show(t.title, t.artist, t.album, t.albumArt);
            }
        } else if (status == sf::Sound::Status::Stopped) {
            lastNotifiedPath.clear();
        }

        if (cfg.discordEnabled) {
            DiscordRPC::Presence presence;
            presence.title = t.title;
            presence.artist = t.artist;
            presence.album = t.album;
            presence.filePath = t.fullPath;
            presence.positionSeconds = d.sound->getPlayingOffset().asSeconds();
            presence.durationSeconds = deckDuration(d);
            switch (status) {
                case sf::Sound::Status::Playing: presence.state = DiscordRPC::PlayState::Playing; break;
                case sf::Sound::Status::Paused:  presence.state = DiscordRPC::PlayState::Paused; break;
                default:                         presence.state = DiscordRPC::PlayState::Stopped; break;
            }
            DiscordRPC::setPresence(presence);
        } else {
            DiscordRPC::setPresence({});
        }
    } else if (cfg.setupComplete) {
        DiscordRPC::setPresence({});
    }
#endif
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main() {
    sf::RenderWindow window(
        sf::VideoMode(sf::Vector2u(1280, 820)),
        "mish"
    );
    window.setFramerateLimit(60);

    sf::Image icon;
    if (loadAppIcon(icon)) {
        window.setIcon(icon);
    } else {
        std::cerr << "Warning: Could not load bundled PNG icon from resources\n";
    }

    sf::VideoMode desktop = sf::VideoMode::getDesktopMode();
    window.setPosition(sf::Vector2i(
        static_cast<int>((desktop.size.x - window.getSize().x) / 2),
        static_cast<int>((desktop.size.y - window.getSize().y) / 2)
    ));

    if (!ImGui::SFML::Init(window, false)) {
        std::cerr << "Failed to initialize ImGui-SFML\n";
        return -1;
    }
    setupUiFonts();

#ifndef __APPLE__
    DiscordRPC::init(kDiscordAppId);
#endif

    App app;
    app.init();
    if (app.visualizer) app.visualizer->resize(window.getSize().x, window.getSize().y);

#ifndef __APPLE__
    window.requestFocus();
    bool popupEnabled = true;
    (void)popupEnabled;
#else
    (void)window.requestFocus();
#endif

    const char* testAutoplay = std::getenv("MISH_TEST_AUTOPLAY");
    if (testAutoplay && std::string(testAutoplay) == "1") {
        if (!app.tracks.empty()) app.playLibraryIndex(app.currentTrackIndex >= 0 ? app.currentTrackIndex : 0);
    }

    sf::Clock deltaClock;

    while (window.isOpen()) {
        while (auto event = window.pollEvent()) {
            ImGui::SFML::ProcessEvent(window, *event);

            if (event->is<sf::Event::Closed>()) {
                window.close();
            } else if (const auto* resized = event->getIf<sf::Event::Resized>()) {
                if (resized->size.x > 0 && resized->size.y > 0) {
                    window.setView(sf::View(sf::FloatRect(
                        {0.f, 0.f}, sf::Vector2f(resized->size))));
                    if (app.visualizer) app.visualizer->resize(resized->size.x, resized->size.y);
                }
            }
        }

        ImGui::SFML::Update(window, deltaClock.restart());

        app.update();

        window.clear(sf::Color(8, 8, 10));
        if (app.visualizer) app.visualizer->draw(window);
        app.frame(window);
        ImGui::SFML::Render(window);
        window.display();

#ifndef __APPLE__
        app.popup.update();
#endif
        (void)window.setActive(true);
    }

#ifndef __APPLE__
    DiscordRPC::shutdown();
#endif
    ImGui::SFML::Shutdown();
    return 0;
}
