#include "ui.h"
#include "platform.h"
#include "lastfm.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <fstream>
#include <map>
#include <random>
#include <set>
#include <sstream>

#ifndef __APPLE__
#include "discordrpc.h"
#endif

namespace {

constexpr float kPi = 3.14159265358979323846f;

ImVec4 withA(ImVec4 c, float a) { c.w = a; return c; }

ImVec4 mix4(const ImVec4& a, const ImVec4& b, float t)
{
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                  a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}

ImU32 c32(const ImVec4& c, float aMul = 1.f)
{
    return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, c.w * aMul));
}

float luminance(const ImVec4& c)
{
    return 0.299f * c.x + 0.587f * c.y + 0.114f * c.z;
}

ImTextureID texId(const sf::Texture& t)
{
    ImTextureID id = 0;
    unsigned int h = t.getNativeHandle();
    std::memcpy(&id, &h, sizeof(h));
    return id;
}

std::string lowerAscii(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string trimStr(std::string s)
{
    size_t a = 0;
    while (a < s.size() && std::isspace((unsigned char)s[a])) ++a;
    size_t b = s.size();
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}

std::string makeMishId()
{
    static std::mt19937 rng(std::random_device{}());
    static const char* chars = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    std::string id = "MISH-";
    for (int i = 0; i < 6; ++i) id.push_back(chars[rng() % 30]);
    return id;
}

bool inputString(const char* label, std::string& value, size_t maxLen = 512,
                 ImGuiInputTextFlags flags = 0)
{
    std::vector<char> buf(maxLen + 1, 0);
    size_t n = std::min(value.size(), maxLen);
    if (n > 0) std::memcpy(buf.data(), value.data(), n);
    bool changed = ImGui::InputText(label, buf.data(), (int)buf.size(), flags);
    if (changed) value.assign(buf.data());
    return changed;
}

// Downscales + box-blurs an image into a small smooth texture (used for the
// blurred album art / custom background). SFML has no built-in blur.
std::shared_ptr<sf::Texture> makeBlurredTexture(const sf::Texture& src, float blurRadius)
{
    sf::Image img = src.copyToImage();
    sf::Vector2u sz = img.getSize();
    if (sz.x == 0 || sz.y == 0) return nullptr;
    const std::uint8_t* px = img.getPixelsPtr();
    if (!px) return nullptr;

    const int W = 48, H = 48;
    std::vector<float> acc((size_t)W * H * 3, 0.f);

    for (int y = 0; y < H; ++y) {
        int y0 = y * (int)sz.y / H;
        int y1 = std::max(y0 + 1, (y + 1) * (int)sz.y / H);
        for (int x = 0; x < W; ++x) {
            int x0 = x * (int)sz.x / W;
            int x1 = std::max(x0 + 1, (x + 1) * (int)sz.x / W);
            float r = 0, g = 0, b = 0;
            int n = 0;
            int ys = std::max(1, (y1 - y0) / 6);
            int xs = std::max(1, (x1 - x0) / 6);
            for (int sy = y0; sy < y1; sy += ys) {
                for (int sx = x0; sx < x1; sx += xs) {
                    if (sx >= (int)sz.x || sy >= (int)sz.y) continue;
                    const std::uint8_t* p = px + ((size_t)sy * sz.x + (size_t)sx) * 4;
                    r += p[0]; g += p[1]; b += p[2]; ++n;
                }
            }
            if (n == 0) n = 1;
            size_t idx = ((size_t)y * W + x) * 3;
            acc[idx + 0] = r / (float)n / 255.f;
            acc[idx + 1] = g / (float)n / 255.f;
            acc[idx + 2] = b / (float)n / 255.f;
        }
    }

    int radius = (int)(blurRadius * 0.6f + 0.5f);
    radius = std::max(0, std::min(10, radius));
    for (int pass = 0; pass < 2 && radius > 0; ++pass) {
        std::vector<float> tmp = acc;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                float r = 0, g = 0, b = 0;
                int n = 0;
                for (int dy = -radius; dy <= radius; dy += 2) {
                    int yy = std::max(0, std::min(H - 1, y + dy));
                    for (int dx = -radius; dx <= radius; dx += 2) {
                        int xx = std::max(0, std::min(W - 1, x + dx));
                        size_t i = ((size_t)yy * W + xx) * 3;
                        r += tmp[i + 0]; g += tmp[i + 1]; b += tmp[i + 2];
                        ++n;
                    }
                }
                if (n == 0) n = 1;
                size_t o = ((size_t)y * W + x) * 3;
                acc[o + 0] = r / (float)n;
                acc[o + 1] = g / (float)n;
                acc[o + 2] = b / (float)n;
            }
        }
    }

    std::vector<std::uint8_t> out((size_t)W * H * 4, 255);
    for (int i = 0; i < W * H; ++i) {
        out[i * 4 + 0] = (std::uint8_t)std::max(0.f, std::min(1.f, acc[i * 3 + 0]) * 255.f);
        out[i * 4 + 1] = (std::uint8_t)std::max(0.f, std::min(1.f, acc[i * 3 + 1]) * 255.f);
        out[i * 4 + 2] = (std::uint8_t)std::max(0.f, std::min(1.f, acc[i * 3 + 2]) * 255.f);
        out[i * 4 + 3] = 255;
    }

    auto tex = std::make_shared<sf::Texture>();
    if (!tex->resize({(unsigned int)W, (unsigned int)H})) return nullptr;
    tex->update(out.data());
    tex->setSmooth(true);
    return tex;
}

ImVec4 accentFromTexture(const sf::Texture& tex)
{
    sf::Image img = tex.copyToImage();
    sf::Vector2u sz = img.getSize();
    const std::uint8_t* px = img.getPixelsPtr();
    if (sz.x == 0 || sz.y == 0 || !px) return ImVec4(0.42f, 0.82f, 0.98f, 1.f);

    float r = 0, g = 0, b = 0;
    int n = 0;
    for (int y = 0; y < 12; ++y) {
        for (int x = 0; x < 12; ++x) {
            unsigned int sx = (unsigned int)((x + 0.5f) * sz.x / 12.f);
            unsigned int sy = (unsigned int)((y + 0.5f) * sz.y / 12.f);
            if (sx >= sz.x) sx = sz.x - 1;
            if (sy >= sz.y) sy = sz.y - 1;
            const std::uint8_t* p = px + ((size_t)sy * sz.x + sx) * 4;
            r += p[0]; g += p[1]; b += p[2]; ++n;
        }
    }
    if (n == 0) n = 1;
    r /= n * 255.f; g /= n * 255.f; b /= n * 255.f;

    float mx = std::max(r, std::max(g, b));
    if (mx < 0.03f) return ImVec4(0.42f, 0.82f, 0.98f, 1.f);
    // Normalise brightness and add a little saturation so the accent pops.
    float scale = 0.95f / mx;
    r = std::min(1.f, r * scale);
    g = std::min(1.f, g * scale);
    b = std::min(1.f, b * scale);
    float avg = (r + g + b) / 3.f;
    r = std::min(1.f, avg + (r - avg) * 1.35f);
    g = std::min(1.f, avg + (g - avg) * 1.35f);
    b = std::min(1.f, avg + (b - avg) * 1.35f);
    return ImVec4(r, g, b, 1.f);
}

bool eqiTrim(const std::string& a, const std::string& b)
{
    return lowerAscii(trimStr(a)) == lowerAscii(trimStr(b));
}

// Fills the whole rect with a texture, cropping overflow (aspect fill / cover).
void drawCoverFull(ImDrawList* dl, const sf::Texture& tex, ImVec2 size, float alpha, const ImVec4& tint)
{
    sf::Vector2u ts = tex.getSize();
    if (ts.x == 0 || ts.y == 0 || size.x <= 0.f || size.y <= 0.f) return;
    float scale = std::max(size.x / (float)ts.x, size.y / (float)ts.y);
    float uvw = std::min(1.f, size.x / ((float)ts.x * scale));
    float uvh = std::min(1.f, size.y / ((float)ts.y * scale));
    ImVec2 uv0(0.5f - uvw * 0.5f, 0.5f - uvh * 0.5f);
    ImVec2 uv1(0.5f + uvw * 0.5f, 0.5f + uvh * 0.5f);
    dl->AddImage(texId(tex), ImVec2(0, 0), size, uv0, uv1, c32(tint, alpha));
}

// In-place radix-2 FFT (re/im size must be a power of two).
void fftRadix2(std::vector<float>& re, std::vector<float>& im)
{
    const int n = (int)re.size();
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            std::swap(re[(size_t)i], re[(size_t)j]);
            std::swap(im[(size_t)i], im[(size_t)j]);
        }
    }
    for (int len = 2; len <= n; len <<= 1) {
        double ang = -2.0 * 3.14159265358979323846 / (double)len;
        float wr = (float)std::cos(ang);
        float wi = (float)std::sin(ang);
        for (int i = 0; i < n; i += len) {
            float cr = 1.f, ci = 0.f;
            for (int k = 0; k < len / 2; ++k) {
                int a = i + k;
                int b = a + len / 2;
                float tr = re[(size_t)b] * cr - im[(size_t)b] * ci;
                float ti = re[(size_t)b] * ci + im[(size_t)b] * cr;
                re[(size_t)b] = re[(size_t)a] - tr;
                im[(size_t)b] = im[(size_t)a] - ti;
                re[(size_t)a] += tr;
                im[(size_t)a] += ti;
                float ncr = cr * wr - ci * wi;
                ci = cr * wi + ci * wr;
                cr = ncr;
            }
        }
    }
}

} // namespace

// ---------------------------------------------------------------------------
// Assets / theme
// ---------------------------------------------------------------------------
std::shared_ptr<sf::Texture> App::loadTexCached(const std::string& path)
{
    auto it = texCache.find(path);
    if (it != texCache.end()) return it->second;
    auto t = std::make_shared<sf::Texture>();
    if (path.empty() || !t->loadFromFile(path)) t.reset();
    texCache[path] = t;
    return t;
}

void App::updateArtAssets()
{
    const Track* t = currentTrack();
    accentFromArtNow = false;
    if (t && t->albumArt) {
        if (cfg.accentFromArt) {
            accent = accentFromTexture(*t->albumArt);
            accentFromArtNow = true;
        }
        if (cfg.blurredBg) {
            if (!blurredTex || blurredFor != t->fullPath) {
                blurredTex = makeBlurredTexture(*t->albumArt, cfg.bgBlur);
                blurredFor = t->fullPath;
            }
        } else {
            blurredTex.reset();
            blurredFor.clear();
        }
    } else {
        blurredTex.reset();
        blurredFor.clear();
    }
}

// Port of the mobile MishSpectrumAnalyzer + MishAudioSampler: 2048-sample Hann
// FFT window centered on the playback position, 512 log bands from 20 Hz to
// min(16 kHz, Nyquist), band value = min(1, log1p(peak*80)/log(81)).
void App::updateSpectrum()
{
    constexpr int kFftSize = 2048;
    constexpr int kBandCount = 512;
    if ((int)spectrumBands.size() != kBandCount) spectrumBands.assign(kBandCount, 0.f);

    auto decay = [&]() {
        for (float& v : spectrumBands) v *= 0.86f;
    };

    const Deck& d = decks[activeDeck];
    if (!d.hasTrack || d.rawSamples.empty() || d.channels == 0 || d.sampleRate == 0) {
        decay();
        return;
    }
    const auto st = d.sound.has_value() ? d.sound->getStatus() : sf::Sound::Status::Stopped;
    if (st == sf::Sound::Status::Stopped) {
        decay();
        return;
    }
    if (st == sf::Sound::Status::Paused) return; // hold the last spectrum while paused

    const size_t frames = d.rawSamples.size() / d.channels;
    if (frames == 0) {
        decay();
        return;
    }

    // Position on the raw (pre-FX) timeline so speed FX stays in sync.
    float playDur = deckDuration(d);
    float off = d.sound->getPlayingOffset().asSeconds();
    float frac = playDur > 0.f ? std::max(0.f, std::min(1.f, off / playDur)) : 0.f;
    long long target = (long long)((double)frac * (double)d.rawDuration * (double)d.sampleRate);
    long long start = std::max<long long>(0, target - kFftSize / 2);

    std::vector<float> re((size_t)kFftSize, 0.f), im((size_t)kFftSize, 0.f);
    for (int i = 0; i < kFftSize; ++i) {
        long long idx = start + i;
        float s = 0.f;
        if (idx >= 0 && idx < (long long)frames) {
            float mix = 0.f;
            for (unsigned c = 0; c < d.channels; ++c)
                mix += (float)d.rawSamples[(size_t)idx * d.channels + c];
            s = mix / (float)d.channels / 32768.f;
        }
        float w = 0.5f * (1.f - std::cos(2.f * kPi * (float)i / (float)(kFftSize - 1)));
        re[(size_t)i] = s * w;
    }
    fftRadix2(re, im);

    const float sr = (float)d.sampleRate;
    const float fMax = std::max(40.f, std::min(16000.f, sr * 0.5f));
    const float logMin = std::log10(20.f);
    const float logMax = std::log10(fMax);
    for (int b = 0; b < kBandCount; ++b) {
        float f0 = std::pow(10.f, logMin + (logMax - logMin) * (float)b / (float)kBandCount);
        float f1 = std::pow(10.f, logMin + (logMax - logMin) * (float)(b + 1) / (float)kBandCount);
        int k0 = (int)std::floor(f0 * (float)kFftSize / sr);
        int k1 = (int)std::ceil(f1 * (float)kFftSize / sr);
        k0 = std::max(1, std::min(k0, kFftSize / 2 - 1));
        k1 = std::max(k0, std::min(k1, kFftSize / 2 - 1));
        float peak = 0.f;
        for (int k = k0; k <= k1; ++k) {
            float mag = std::sqrt(re[(size_t)k] * re[(size_t)k] + im[(size_t)k] * im[(size_t)k]) / (float)kFftSize;
            if (mag > peak) peak = mag;
        }
        float v = std::min(1.f, std::log1p(peak * 80.f) / std::log(81.f));
        if (!std::isfinite(v) || v < 0.f) v = 0.f;
        // quick attack, gentle decay for a steady 60 fps look
        spectrumBands[(size_t)b] = std::max(v, spectrumBands[(size_t)b] * 0.86f);
    }
}

float App::displayOffset() const
{
    float dur = currentDuration();
    if (scrubbing && dur > 0.f) return scrubFraction * dur;
    return currentOffset();
}

// ---- special artist modes (mobile parity) ----
std::string App::findAsset(const std::string& rel) const
{
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<fs::path> bases;
    auto add = [&](const fs::path& base) {
        if (base.empty()) return;
        bases.push_back(base);
    };
    std::string exe = executableDir();
    if (!exe.empty()) {
        fs::path ed(exe);
        add(ed / "../Resources");   // macOS .app bundle
        add(ed / "backgrounds");
        add(ed / "assets");
        add(ed / "../assets");
        add(ed / "../../assets");
    }
    fs::path cwd = fs::current_path(ec);
    if (!ec) {
        add(cwd / "assets");
        add(cwd / "../assets");
        add(cwd / "../../assets");
        add(cwd / "../Resources");
    }
    for (const fs::path& base : bases) {
        fs::path p = base / rel;
        if (fs::is_regular_file(p, ec)) return p.string();
    }
    return "";
}

int App::specialMode() const
{
    if (!cfg.artistModesEnabled) return 0;
    if (cfg.artistMode >= 1 && cfg.artistMode <= 5) {
        if (cfg.artistMode == 1) return 1;
        if (cfg.artistMode == 2) return 2;
        if (cfg.artistMode == 4) return 4;
        if (cfg.artistMode == 5) return 5;
        return 0; // 3 = Do It: standard background, the video is the artwork
    }
    const Track* t = currentTrack();
    if (!t) return 0;
    if (eqiTrim(t->title, "Beauty Sleep") && eqiTrim(t->artist, "Jane Remover")) return 4;
    if (eqiTrim(t->artist, "underscores")) {
        // underscores look = black text on white; skip on AMOLED where black text vanishes.
        if (cfg.theme == 1 && !cfg.customTheme) return 0;
        return 1;
    }
    if (eqiTrim(t->artist, "Jane Remover")) return 2;
    if (eqiTrim(t->album, "SMILE! :D plus+")) return 5;
    return 0;
}

bool App::doItVideoActive() const
{
    if (!cfg.artistModesEnabled) return false;
    if (cfg.artistMode == 3) return true;
    if (cfg.artistMode != 0) return false;
    const Track* t = currentTrack();
    return t && eqiTrim(t->title, "Do It") && eqiTrim(t->artist, "underscores");
}

bool App::beautySleepActive() const
{
    if (!cfg.artistModesEnabled) return false;
    if (cfg.artistMode == 4) return true;
    if (cfg.artistMode != 0) return false;
    const Track* t = currentTrack();
    return t && eqiTrim(t->title, "Beauty Sleep") && eqiTrim(t->artist, "Jane Remover");
}

const sf::Texture* App::displayArt(const Track* t) const
{
    if (t && t == currentTrack() && doItVideoActive() && doItVideo && doItVideo->ok() && doItVideo->texture())
        return doItVideo->texture();
    return t ? t->albumArt.get() : nullptr;
}

void App::ensureSpecialAssets()
{
    const int mode = specialMode();
    if (mode == 1 && !underscoreBgTried) {
        underscoreBgTried = true;
        std::string pth = findAsset("backgrounds/IMG_0451.jpg");
        if (!pth.empty()) {
            auto t = std::make_shared<sf::Texture>();
            if (t->loadFromFile(pth)) { t->setSmooth(true); underscoresBg = t; }
        }
    }
    if (mode == 2 && !janeBgTried) {
        janeBgTried = true;
        std::string pth = findAsset("backgrounds/IMG_0465.jpg");
        if (!pth.empty()) {
            auto t = std::make_shared<sf::Texture>();
            if (t->loadFromFile(pth)) { t->setSmooth(true); janeBg = t; }
        }
    }
    if (doItVideoActive() && !doItTried) {
        doItTried = true;
        auto v = std::make_unique<MishVideo>();
        std::string pth = findAsset("backgrounds/doItVideo.mishvid");
        if (!pth.empty() && v->load(pth)) doItVideo = std::move(v);
    }
    if (beautySleepActive() && !beautyTried) {
        beautyTried = true;
        auto v = std::make_unique<MishVideo>();
        std::string pth = findAsset("backgrounds/beautysleep.mishvid");
        if (!pth.empty() && v->load(pth)) beautySleepVideo = std::move(v);
    }
}

void App::updateSpecialMedia()
{
    if (doItVideo && doItVideo->ok() && doItVideoActive()) {
        const Deck& d = decks[activeDeck];
        float playDur = deckDuration(d);
        float frac = playDur > 0.01f ? currentOffset() / playDur : 0.f;
        frac = std::max(0.f, std::min(1.f, frac));
        float rawDur = d.rawDuration > 0.f ? d.rawDuration : playDur;
        // synced to the song clock, like the mobile Do It artwork player
        doItVideo->showAt(frac * rawDur);
    }
    if (beautySleepVideo && beautySleepVideo->ok() && beautySleepActive()) {
        beautySleepVideo->advance(dt, isPlayingNow());
    }
}

float App::currentOffset() const
{
    const Deck& d = decks[activeDeck];
    if (d.sound.has_value() && d.sound->getStatus() != sf::Sound::Status::Stopped)
        return d.sound->getPlayingOffset().asSeconds();
    return 0.f;
}

float App::currentDuration() const
{
    return deckDuration(decks[activeDeck]);
}

bool App::isPlayingNow() const
{
    const Deck& d = decks[activeDeck];
    return d.sound.has_value() && d.sound->getStatus() == sf::Sound::Status::Playing;
}

Pal App::makePal() const
{
    Pal p;
    bool light = false;
    ImVec4 defaultAccent(0.42f, 0.82f, 0.98f, 1.f);

    if (cfg.customTheme) {
        p.bgTop = ImVec4(cfg.customBg[0], cfg.customBg[1], cfg.customBg[2], 1.f);
        p.bgBot = mix4(p.bgTop, ImVec4(0, 0, 0, 1), 0.35f);
        light = luminance(p.bgTop) > 0.55f;
        defaultAccent = ImVec4(cfg.customAccent[0], cfg.customAccent[1], cfg.customAccent[2], 1.f);
    } else if (cfg.theme == 1) { // AMOLED
        p.bgTop = ImVec4(0, 0, 0, 1);
        p.bgBot = ImVec4(0, 0, 0, 1);
        defaultAccent = ImVec4(0.42f, 0.82f, 0.98f, 1.f);
    } else if (cfg.theme == 2) { // Clear
        light = true;
        p.bgTop = ImVec4(0.93f, 0.95f, 0.98f, 1.f);
        p.bgBot = ImVec4(0.84f, 0.88f, 0.94f, 1.f);
        defaultAccent = ImVec4(0.10f, 0.45f, 0.85f, 1.f);
    } else { // Smoked
        p.bgTop = ImVec4(0.12f, 0.11f, 0.13f, 1.f);
        p.bgBot = ImVec4(0.06f, 0.06f, 0.08f, 1.f);
        defaultAccent = ImVec4(0.42f, 0.82f, 0.98f, 1.f);
    }

    ImVec4 accentC = (cfg.accentFromArt && accentFromArtNow) ? accent : defaultAccent;
    if (light && luminance(accentC) > 0.6f) accentC = mix4(accentC, ImVec4(0, 0, 0, 1), 0.35f);

    p.accent = accentC;
    p.light = light;
    p.text = light ? ImVec4(0.07f, 0.07f, 0.09f, 1.f) : ImVec4(0.96f, 0.95f, 0.94f, 1.f);
    p.dim = light ? ImVec4(0.30f, 0.31f, 0.37f, 1.f) : ImVec4(0.64f, 0.63f, 0.66f, 1.f);
    p.panel = light ? ImVec4(1, 1, 1, 0.42f) : ImVec4(1, 1, 1, 0.065f);
    p.panel2 = light ? ImVec4(0, 0, 0, 0.07f) : ImVec4(1, 1, 1, 0.10f);
    p.border = light ? ImVec4(0, 0, 0, 0.12f) : ImVec4(1, 1, 1, 0.10f);
    p.danger = ImVec4(0.95f, 0.35f, 0.35f, 1.f);

    if (specialMode() == 1) {
        // underscores look (mobile parity): black text on white.
        p.light = true;
        p.bgTop = ImVec4(0.97f, 0.97f, 0.98f, 1.f);
        p.bgBot = ImVec4(0.93f, 0.93f, 0.96f, 1.f);
        p.text = ImVec4(0.06f, 0.06f, 0.08f, 1.f);
        p.dim = ImVec4(0.32f, 0.33f, 0.38f, 1.f);
        p.panel = ImVec4(1, 1, 1, 0.44f);
        p.panel2 = ImVec4(0, 0, 0, 0.07f);
        p.border = ImVec4(0, 0, 0, 0.12f);
        p.accent = ImVec4(0.08f, 0.08f, 0.10f, 1.f);
    }
    return p;
}

void App::applyStyle()
{
    pal = makePal();
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 0.f;
    st.ChildRounding = 14.f;
    st.FrameRounding = 8.f;
    st.GrabRounding = 8.f;
    st.PopupRounding = 12.f;
    st.ScrollbarRounding = 8.f;
    st.TabRounding = 8.f;
    st.WindowPadding = ImVec2(0, 0);
    st.FramePadding = ImVec2(10, 6);
    st.ItemSpacing = ImVec2(10, 8);
    st.ItemInnerSpacing = ImVec2(8, 6);
    st.ScrollbarSize = 10.f;
    st.GrabMinSize = 12.f;
    st.WindowBorderSize = 0.f;
    st.ChildBorderSize = 1.f;
    st.PopupBorderSize = 1.f;
    st.TabBarBorderSize = 0.f;

    ImVec4* c = st.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ChildBg] = pal.panel;
    c[ImGuiCol_PopupBg] = pal.light ? ImVec4(0.96f, 0.97f, 0.99f, 1.f) : ImVec4(0.09f, 0.09f, 0.11f, 1.f);
    c[ImGuiCol_Border] = pal.border;
    c[ImGuiCol_Text] = pal.text;
    c[ImGuiCol_TextDisabled] = pal.dim;
    c[ImGuiCol_FrameBg] = pal.panel2;
    c[ImGuiCol_FrameBgHovered] = pal.light ? ImVec4(0, 0, 0, 0.11f) : ImVec4(1, 1, 1, 0.16f);
    c[ImGuiCol_FrameBgActive] = withA(pal.accent, 0.30f);
    c[ImGuiCol_Button] = pal.light ? ImVec4(0, 0, 0, 0.06f) : ImVec4(1, 1, 1, 0.08f);
    c[ImGuiCol_ButtonHovered] = withA(pal.accent, 0.40f);
    c[ImGuiCol_ButtonActive] = withA(pal.accent, 0.65f);
    c[ImGuiCol_CheckMark] = pal.accent;
    c[ImGuiCol_SliderGrab] = pal.accent;
    c[ImGuiCol_SliderGrabActive] = mix4(pal.accent, ImVec4(1, 1, 1, 1), 0.25f);
    c[ImGuiCol_Header] = withA(pal.accent, 0.30f);
    c[ImGuiCol_HeaderHovered] = withA(pal.accent, 0.38f);
    c[ImGuiCol_HeaderActive] = withA(pal.accent, 0.50f);
    c[ImGuiCol_Separator] = pal.border;
    c[ImGuiCol_Tab] = pal.panel;
    c[ImGuiCol_TabHovered] = withA(pal.accent, 0.35f);
    c[ImGuiCol_TabSelected] = withA(pal.accent, 0.55f);
    c[ImGuiCol_TabSelectedOverline] = pal.accent;
    c[ImGuiCol_TableHeaderBg] = pal.panel;
    c[ImGuiCol_TableRowBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TableRowBgAlt] = pal.light ? ImVec4(0, 0, 0, 0.025f) : ImVec4(1, 1, 1, 0.025f);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = pal.light ? ImVec4(0, 0, 0, 0.22f) : ImVec4(1, 1, 1, 0.22f);
    c[ImGuiCol_ScrollbarGrabHovered] = withA(pal.accent, 0.6f);
    c[ImGuiCol_ScrollbarGrabActive] = pal.accent;
    c[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, 0.55f);
    c[ImGuiCol_PlotHistogram] = pal.accent;
    c[ImGuiCol_TextSelectedBg] = withA(pal.accent, 0.35f);
}

void App::drawTextureCover(ImDrawList* dl, const sf::Texture& tex, ImVec2 size,
                           float alpha, const ImVec4& tint)
{
    const float zoom = 1.2f;
    float ox = 0.f, oy = 0.f;
    if (cfg.motion == 1) { // slow scrolling
        float ph = animTime * 0.10f;
        ox = std::sin(ph) * 0.05f;
        oy = std::cos(ph * 0.73f) * 0.045f;
    } else if (cfg.motion == 2) { // tilt parallax
        ImVec2 m = ImGui::GetIO().MousePos;
        float nx = size.x > 1.f ? (m.x / size.x - 0.5f) : 0.f;
        float ny = size.y > 1.f ? (m.y / size.y - 0.5f) : 0.f;
        ox = -nx * 0.11f;
        oy = -ny * 0.09f;
    }
    const float half = 0.5f / zoom;
    ImVec2 uv0(0.5f - half + ox, 0.5f - half + oy);
    ImVec2 uv1(0.5f + half + ox, 0.5f + half + oy);
    dl->AddImage(texId(tex), ImVec2(0, 0), size, uv0, uv1, c32(tint, alpha));
}

// Animated fallback (used when the Do It video pack is missing) and the
// SMILE! :D plus+ album-art wall. The other special looks now use the real
// mobile assets in drawBackground (see specialMode()).
void App::drawArtistMode(ImDrawList* dl, ImVec2 size)
{
    const float t = animTime;
    dl->PushClipRect(ImVec2(0, 0), size, true);

    if (doItVideoActive() && !(doItVideo && doItVideo->ok() && doItVideo->texture())) {
        // Do It fallback: red/black pulsing diagonal stripes.
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(18, 4, 6, 170));
        float pulse = 0.5f + 0.5f * std::sin(t * 4.f);
        for (int i = 0; i < 10; ++i) {
            float x = std::fmod(i * 150.f + t * 60.f, size.x + 320.f) - 180.f;
            float w = 44.f + 18.f * std::sin(t * 2.f + i);
            dl->AddQuadFilled(ImVec2(x, 0), ImVec2(x + w, 0),
                              ImVec2(x + w + size.y * 0.5f, size.y), ImVec2(x + size.y * 0.5f, size.y),
                              IM_COL32(230, 40 + (int)(40 * pulse), 55, 34));
        }
    } else if (specialMode() == 5) { // SMILE! :D plus+: bright wall of album art
        dl->AddRectFilledMultiColor(ImVec2(0, 0), size,
            IM_COL32(255, 214, 64, 92), IM_COL32(255, 120, 190, 92),
            IM_COL32(140, 90, 255, 150), IM_COL32(70, 40, 150, 170));
        std::vector<const sf::Texture*> covers;
        std::set<std::string> seen;
        for (const Track& tr : tracks) {
            if (tr.albumArt && seen.insert(tr.album).second) covers.push_back(tr.albumArt.get());
            if (covers.size() >= 24) break;
        }
        if (!covers.empty()) {
            const int cols = 6;
            float tile = size.x / (float)cols;
            int rows = (int)(size.y / tile) + 3;
            float scroll = std::fmod(t * 12.f, tile);
            int k = 0;
            for (int r = -2; r < rows; ++r) {
                for (int c = 0; c < cols; ++c, ++k) {
                    const sf::Texture* tex = covers[(size_t)k % covers.size()];
                    float x = c * tile - ((r & 1) ? tile * 0.5f : 0.f);
                    float y = r * tile + scroll;
                    float pad = 4.f;
                    dl->AddImageRounded(texId(*tex), ImVec2(x + pad, y + pad),
                                        ImVec2(x + tile - pad, y + tile - pad),
                                        ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 78), 10.f);
                }
            }
        }
    }

    dl->PopClipRect();
}

void App::drawBackground(ImDrawList* dl, ImVec2 size)
{
    const int mode = specialMode();

    auto vignette = [&](int va, int vbm) {
        dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(size.x, 90.f),
            IM_COL32(0, 0, 0, va), IM_COL32(0, 0, 0, va), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
        dl->AddRectFilledMultiColor(ImVec2(0, size.y - 150.f), size,
            IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, vbm), IM_COL32(0, 0, 0, vbm));
    };

    // Full-bleed special backgrounds from the real mobile assets.
    if (mode == 4 && beautySleepVideo && beautySleepVideo->ok() && beautySleepVideo->texture()) {
        // Beauty Sleep: looping muted video background + 0.20 black overlay (iOS parity).
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, 255));
        drawCoverFull(dl, *beautySleepVideo->texture(), size, 1.f, ImVec4(1, 1, 1, 1));
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, 51));
        vignette(70, 85);
        return;
    }
    if (mode == 1 && underscoresBg) {
        // underscores: white base + IMG_0451 + 0.16 white wash, black text (makePal).
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(255, 255, 255, 255));
        drawCoverFull(dl, *underscoresBg, size, 1.f, ImVec4(1, 1, 1, 1));
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(255, 255, 255, 41));
        vignette(10, 14);
        return;
    }
    if (mode == 2 && janeBg) {
        // Jane Remover: IMG_0465 cover, slightly darkened for readability.
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, 255));
        drawCoverFull(dl, *janeBg, size, 1.f, ImVec4(1, 1, 1, 1));
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, 64));
        vignette(70, 95);
        return;
    }

    bool hasCustom = cfg.customTheme && !cfg.customBgImage.empty();
    bool hasBlur = cfg.blurredBg && blurredTex != nullptr;

    // Without artwork or an artist scene, let the SFML visualizer peek through.
    float baseA = 1.f;
    if (!hasCustom && !hasBlur && mode == 0 && !doItVideoActive()) baseA = pal.light ? 0.86f : 0.80f;

    dl->AddRectFilledMultiColor(ImVec2(0, 0), size,
        c32(pal.bgTop, baseA), c32(pal.bgTop, baseA),
        c32(pal.bgBot, baseA), c32(pal.bgBot, baseA));

    if (hasCustom) {
        std::string key = cfg.customBgImage + "#" + std::to_string((int)(cfg.customBlur * 10.f + 0.5f));
        if (customBgLoadedFrom != key) {
            customBgLoadedFrom = key;
            customBgTex.reset();
            sf::Texture raw;
            if (raw.loadFromFile(cfg.customBgImage)) {
                if (cfg.customBlur > 0.05f) {
                    customBgTex = makeBlurredTexture(raw, cfg.customBlur);
                } else {
                    auto t = std::make_shared<sf::Texture>();
                    if (t->loadFromFile(cfg.customBgImage)) customBgTex = t;
                }
            }
        }
        if (customBgTex) {
            ImVec4 tint(cfg.customTint[0], cfg.customTint[1], cfg.customTint[2], 1.f);
            drawTextureCover(dl, *customBgTex, size, 0.9f, tint);
        }
    } else if (hasBlur) {
        ImVec4 tint = pal.light ? ImVec4(0.85f, 0.88f, 0.95f, 1.f) : ImVec4(0.60f, 0.60f, 0.70f, 1.f);
        tint = mix4(tint, ImVec4(pal.accent.x, pal.accent.y, pal.accent.z, 1.f), 0.10f);
        drawTextureCover(dl, *blurredTex, size, 0.80f, tint);
    }

    if (mode == 5 || doItVideoActive()) drawArtistMode(dl, size);

    // Readability vignette top/bottom.
    int va = pal.light ? 22 : 85;
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(size.x, 90.f),
        IM_COL32(0, 0, 0, va), IM_COL32(0, 0, 0, va), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
    dl->AddRectFilledMultiColor(ImVec2(0, size.y - 150.f), size,
        IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
        IM_COL32(0, 0, 0, pal.light ? 18 : 105), IM_COL32(0, 0, 0, pal.light ? 18 : 105));
}

// ---------------------------------------------------------------------------
// UI helpers
// ---------------------------------------------------------------------------
bool App::accentButton(const char* label, bool active, ImVec2 size)
{
    ImGui::PushStyleColor(ImGuiCol_Button, c32(active ? withA(pal.accent, 0.55f) : pal.panel));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, c32(withA(pal.accent, 0.45f)));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, c32(withA(pal.accent, 0.72f)));
    ImGui::PushStyleColor(ImGuiCol_Text, active ? ImVec4(1, 1, 1, 0.98f) : pal.text);
    bool result = ImGui::Button(label, size);
    ImGui::PopStyleColor(4);
    return result;
}

void App::centeredText(const std::string& s, float fontSize, const ImVec4* colorOverride)
{
    if (fontSize > 0.f) ImGui::PushFont(nullptr, fontSize);
    ImVec2 ts = ImGui::CalcTextSize(s.c_str());
    float avail = ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (avail - ts.x) * 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Text, colorOverride ? *colorOverride : pal.text);
    ImGui::TextUnformatted(s.c_str());
    ImGui::PopStyleColor();
    if (fontSize > 0.f) ImGui::PopFont();
}

void App::section(const char* title)
{
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::TextColored(pal.dim, "%s", title);
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0, 2));
}

void App::drawTransport(float height)
{
    ImGuiStyle& st = ImGui::GetStyle();
    float widths[5] = {104.f, 68.f, 92.f, 68.f, 104.f};
    float total = widths[0] + widths[1] + widths[2] + widths[3] + widths[4] + st.ItemSpacing.x * 4.f;
    float avail = ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (avail - total) * 0.5f));

    if (accentButton(shuffleOn ? "shuffle: on" : "shuffle", shuffleOn, ImVec2(widths[0], height))) toggleShuffle();
    ImGui::SameLine();
    if (ImGui::Button("prev", ImVec2(widths[1], height))) prevTrack();
    ImGui::SameLine();
    if (accentButton(isPlayingNow() ? "pause" : "play", true, ImVec2(widths[2], height))) togglePlayPause();
    ImGui::SameLine();
    if (ImGui::Button("next", ImVec2(widths[3], height))) nextTrack();
    ImGui::SameLine();
    const char* rep = repeatMode == 0 ? "repeat off" : (repeatMode == 1 ? "repeat one" : "repeat all");
    if (accentButton(rep, repeatMode != 0, ImVec2(widths[4], height))) toggleRepeat();
}

// Mobile spectrum seek bar: 72 capsule bars driven by the live FFT spectrum
// (bar height = 3 + clamp01(spectrum[i*512/72]) * (h-3)), 2 px playhead, drag
// freezes the spectrum and seeks on release (see ContentView.swift seekBar /
// NowPlayingScreen.kt SeekBar).
bool App::waveformBar(const char* id, float& frac, float height)
{
    float w = ImGui::GetContentRegionAvail().x;
    if (w < 10.f) return false;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, ImVec2(w, height));

    const bool active = ImGui::IsItemActive();
    if (ImGui::IsItemActivated()) {
        scrubbing = true;
        frozenSpectrum = spectrumBands;
        scrubFraction = frac;
    }
    if (active) {
        float mx = ImGui::GetIO().MousePos.x;
        scrubFraction = std::max(0.f, std::min(1.f, (mx - p.x) / w));
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    }

    bool changed = false;
    if (scrubbing && ImGui::IsItemDeactivated()) {
        scrubbing = false;
        float f = std::max(0.f, std::min(0.999f, scrubFraction));
        seekFraction(f);
        frac = f;
        changed = true;
        frozenSpectrum.clear();
    }
    const float shown = scrubbing ? scrubFraction : frac;

    const std::vector<float>& spec = (scrubbing && !frozenSpectrum.empty()) ? frozenSpectrum : spectrumBands;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int bars = 72;
    const float gap = 2.f;
    const float barW = std::max(1.f, (w - gap * (float)(bars - 1)) / (float)bars);
    const float baseH = 3.f;
    const ImU32 barCol = pal.light ? IM_COL32(0, 0, 0, 128) : IM_COL32(255, 255, 255, 184);
    const ImU32 headCol = pal.light ? IM_COL32(0, 0, 0, 235) : IM_COL32(245, 245, 247, 240);
    const int specN = (int)spec.size();
    for (int i = 0; i < bars; ++i) {
        float m = 0.f;
        if (specN > 0) {
            int src = (int)(((long long)i * specN) / bars);
            src = std::max(0, std::min(specN - 1, src));
            m = std::max(0.f, std::min(1.f, spec[(size_t)src]));
        }
        float bh = baseH + m * (height - baseH);
        float x = p.x + (float)i * (barW + gap);
        float y0 = p.y + (height - bh) * 0.5f;
        dl->AddRectFilled(ImVec2(x, y0), ImVec2(x + barW, y0 + bh), barCol, barW * 0.5f);
    }
    float hx = p.x + shown * w;
    hx = std::max(p.x, std::min(p.x + w - 2.f, hx));
    dl->AddLine(ImVec2(hx, p.y), ImVec2(hx, p.y + height), headCol, 2.f);
    return changed;
}

// ---------------------------------------------------------------------------
// Intro / setup wizard
// ---------------------------------------------------------------------------
void App::drawIntro()
{
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::Begin("##intro", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                 ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilledMultiColor(ImVec2(0, 0), disp,
        IM_COL32(14, 12, 20, 255), IM_COL32(18, 14, 28, 255),
        IM_COL32(6, 6, 10, 255), IM_COL32(6, 6, 10, 255));

    float t = introClock.getElapsedTime().asSeconds();
    float alpha = t < 1.0f ? std::min(1.f, t / 1.0f) : (t > 2.2f ? std::max(0.f, 1.f - (t - 2.2f) / 0.6f) : 1.f);

    dl->AddCircleFilled(ImVec2(disp.x * 0.5f, disp.y * 0.45f),
                        150.f + 10.f * std::sin(t * 2.f), IM_COL32(80, 160, 255, (int)(20 * alpha)), 64);

    ImGui::PushFont(nullptr, 72.0f);
    ImVec2 ts = ImGui::CalcTextSize("mish");
    ImGui::SetCursorPos(ImVec2((disp.x - ts.x) * 0.5f, disp.y * 0.40f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.96f, 1.0f, alpha));
    ImGui::TextUnformatted("mish");
    ImGui::PopStyleColor();
    ImGui::PopFont();

    ImGui::SetCursorPos(ImVec2((disp.x - ImGui::CalcTextSize("a love letter to the 2000s").x) * 0.5f,
                               disp.y * 0.40f + 112.f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7f, 0.7f, 0.8f, alpha));
    ImGui::TextUnformatted("a love letter to the 2000s");
    ImGui::PopStyleColor();

    ImGui::SetCursorPos(ImVec2(disp.x * 0.5f - 60.f, disp.y * 0.40f + 165.f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1, 1, 1, 0.10f));
    if (ImGui::Button("skip", ImVec2(120, 34)) || t > 2.9f) {
        cfg.introSeen = true;
        app::saveConfig(cfg);
        dirty = false;
    }
    ImGui::PopStyleColor();
    ImGui::End();
}

void App::drawSetupWizard()
{
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::Begin("##setupbg", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                 ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilledMultiColor(ImVec2(0, 0), disp,
        c32(pal.bgTop), c32(pal.bgTop), c32(pal.bgBot), c32(pal.bgBot));

    const float cardW = 600.f, cardH = 470.f;
    ImVec2 c0((disp.x - cardW) * 0.5f, (disp.y - cardH) * 0.5f);
    ImVec2 c1(c0.x + cardW, c0.y + cardH);
    ImVec4 cardCol = pal.light ? ImVec4(1, 1, 1, 0.72f) : ImVec4(0.09f, 0.09f, 0.12f, 0.92f);
    dl->AddRectFilled(c0, c1, c32(cardCol), 20.f);
    dl->AddRect(c0, c1, c32(pal.border), 20.f, 0, 1.f);

    ImGui::SetCursorScreenPos(ImVec2(c0.x + 40.f, c0.y + 36.f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("##wizardcard", ImVec2(cardW - 80.f, cardH - 72.f),
                      ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10, 12));

    if (setupStep == 0) {
        ImGui::PushFont(nullptr, 38.0f);
        ImGui::TextColored(pal.accent, "mish");
        ImGui::PopFont();
        ImGui::TextColored(pal.text, "welcome to mish desktop");
        ImGui::Dummy(ImVec2(0, 6));
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(pal.dim, "a minimalist music player. let's get you set up: pick a music folder, make a profile, and start listening.");
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, 20));
        if (accentButton("get started", true, ImVec2(190, 42))) setupStep = 1;
    } else if (setupStep == 1) {
        ImGui::TextColored(pal.text, "where is your music?");
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(pal.dim, "pick the folder that holds your songs (mp3, ogg, wav, flac). subfolders are scanned too.");
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, 8));
        if (setupPath.empty())
            ImGui::TextColored(pal.dim, "selected path: [no folder selected]");
        else
            ImGui::TextColored(pal.text, "selected path: %s", setupPath.c_str());
        ImGui::Dummy(ImVec2(0, 6));
        if (accentButton("browse folder...", false, ImVec2(190, 40))) {
            std::string chosen = openFolderDialog();
            if (!chosen.empty()) { setupPath = chosen; setupError.clear(); }
        }
        if (!setupError.empty()) ImGui::TextColored(pal.danger, "%s", setupError.c_str());
        ImGui::Dummy(ImVec2(0, 12));
        if (!setupPath.empty()) {
            if (accentButton("save & continue", true, ImVec2(190, 42))) {
                app::Config tmp = cfg;
                tmp.musicDir = setupPath;
                tmp.extraFolders.clear();
                tmp.extraFiles.clear();
                std::vector<Track> probe = scanLibrary(tmp);
                if (probe.empty()) {
                    setupError = "no mp3 / ogg / wav / flac files found in that folder";
                } else {
                    cfg.musicDir = setupPath;
                    tracks = probe;
                    setupError.clear();
                    downloader.setDestination(cfg.musicDir);
                    setupStep = 2;
                }
            }
            ImGui::SameLine();
        }
        if (ImGui::Button("back", ImVec2(90, 42))) setupStep = 0;
    } else if (setupStep == 2) {
        ImGui::TextColored(pal.text, "make a profile");
        ImGui::TextColored(pal.dim, "this is just for the greeting and your Mish ID on this device.");
        ImGui::Dummy(ImVec2(0, 4));
        ImGui::SetNextItemWidth(320.f);
        if (inputString("name", cfg.mishName, 48)) dirty = true;
        ImGui::Dummy(ImVec2(0, 2));
        if (cfg.mishId.empty())
            ImGui::TextColored(pal.dim, "mish id: none yet");
        else
            ImGui::TextColored(pal.accent, "mish id: %s", cfg.mishId.c_str());
        if (accentButton(cfg.mishId.empty() ? "sign up for Mish ID" : "new Mish ID", false, ImVec2(220, 38))) {
            cfg.mishId = makeMishId();
            dirty = true;
        }
        ImGui::Dummy(ImVec2(0, 14));
        if (accentButton("continue", true, ImVec2(190, 42))) {
            if (trimStr(cfg.mishName).empty()) cfg.mishName = "friend";
            setupStep = 3;
        }
        ImGui::SameLine();
        if (ImGui::Button("back", ImVec2(90, 42))) setupStep = 1;
    } else {
        std::string hi = cfg.mishName.empty() ? "welcome" : ("welcome, " + cfg.mishName);
        ImGui::PushFont(nullptr, 30.0f);
        ImGui::TextColored(pal.accent, "%s", hi.c_str());
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0, 6));
        ImGui::TextColored(pal.text, "%zu tracks found in your library", tracks.size());
        if (!cfg.mishId.empty()) ImGui::TextColored(pal.dim, "mish id: %s", cfg.mishId.c_str());
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(pal.dim, "you can change the theme, layout, audio fx, last.fm and more in Settings. enjoy :)");
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, 18));
        if (accentButton("start listening", true, ImVec2(220, 44))) {
            cfg.setupComplete = true;
            cfg.introSeen = true;
            app::saveConfig(cfg);
            dirty = false;
            autoScanClock.restart();
            loadFirstPaused();
            tab = 0;
        }
        ImGui::SameLine();
        if (ImGui::Button("back", ImVec2(90, 44))) setupStep = 2;
    }

    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Main layout
// ---------------------------------------------------------------------------
void App::drawSidebar(ImVec2 size)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 18));
    ImGui::BeginChild("##sidebar", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);

    ImGui::PushFont(nullptr, 32.0f);
    ImGui::TextColored(pal.accent, "mish");
    ImGui::PopFont();
    ImGui::TextColored(pal.dim, "desktop");
    ImGui::Dummy(ImVec2(0, 12));

    static const char* items[] = {
        "Playing", "Library", "Lyrics", "Queue", "Audio FX",
        "Download", "Last.fm", "About", "Settings"
    };
    for (int i = 0; i < 9; ++i) {
        bool selected = (tab == i);
        ImGui::PushStyleColor(ImGuiCol_Header, c32(withA(pal.accent, selected ? 0.28f : 0.10f)));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, c32(withA(pal.accent, 0.22f)));
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, c32(withA(pal.accent, 0.35f)));
        ImGui::PushStyleColor(ImGuiCol_Text, selected ? pal.text : pal.dim);
        if (ImGui::Selectable(items[i], selected, 0, ImVec2(0, 34))) tab = i;
        ImGui::PopStyleColor(4);
    }

    float y = std::max(ImGui::GetCursorPosY() + 8.f, size.y - 104.f);
    ImGui::SetCursorPosY(y);
    ImGui::Separator();
    std::string greet = cfg.mishName.empty() ? "hi" : ("hi, " + cfg.mishName);
    ImGui::TextColored(pal.text, "%s", greet.c_str());
    if (!cfg.mishId.empty()) ImGui::TextColored(pal.dim, "%s", cfg.mishId.c_str());
    else ImGui::TextColored(pal.dim, "no mish id");
    if (cfg.supportersUnlocked) ImGui::TextColored(pal.dim, "supporter <3");

    ImGui::EndChild();
    ImGui::PopStyleVar();
}

void App::drawMiniPlayer(ImVec2 size)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 10));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.light ? ImVec4(1, 1, 1, 0.40f) : ImVec4(0.04f, 0.04f, 0.06f, 0.62f));
    ImGui::BeginChild("##mini", size, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 wp = ImGui::GetWindowPos();
    dl->AddLine(ImVec2(wp.x, wp.y), ImVec2(wp.x + size.x, wp.y), c32(pal.border), 1.f);

    const Track* tr = currentTrack();
    const float artS = 58.f;
    ImVec2 ap = ImGui::GetCursorScreenPos();
    if (const sf::Texture* artTex = displayArt(tr)) {
        dl->AddImageRounded(texId(*artTex), ap, ImVec2(ap.x + artS, ap.y + artS),
                            ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, 10.f);
    } else {
        dl->AddRectFilled(ap, ImVec2(ap.x + artS, ap.y + artS), c32(pal.panel2), 10.f);
        dl->AddText(ImVec2(ap.x + 10.f, ap.y + 21.f), c32(pal.dim), "no art");
    }
    ImGui::Dummy(ImVec2(artS, artS));
    ImGui::SameLine();

    ImGui::BeginGroup();
    std::string title = tr ? tr->title : "nothing playing";
    std::string artist = tr ? tr->artist : "pick a song in the library";
    if (title.size() > 34) title = title.substr(0, 33) + "...";
    if (artist.size() > 38) artist = artist.substr(0, 37) + "...";
    ImGui::TextColored(pal.text, "%s", title.c_str());
    ImGui::TextColored(pal.dim, "%s", artist.c_str());
    int np = nextOrderPos();
    std::string upnext = "up next: ";
    if (np >= 0 && np < (int)order.size() && order[np] >= 0 && order[np] < (int)tracks.size())
        upnext += tracks[order[np]].title;
    else
        upnext += (repeatMode == 1 ? "repeat one" : "end of queue");
    if (upnext.size() > 38) upnext = upnext.substr(0, 37) + "...";
    ImGui::TextColored(pal.dim, "%s", upnext.c_str());
    ImGui::EndGroup();

    ImGui::SameLine();
    ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), size.x - 520.f));
    ImGui::BeginGroup();
    if (accentButton(shuffleOn ? "shuffle: on" : "shuffle", shuffleOn)) toggleShuffle();
    ImGui::SameLine();
    if (ImGui::Button("prev")) prevTrack();
    ImGui::SameLine();
    if (accentButton(isPlayingNow() ? "pause" : "play", true, ImVec2(68, 0))) togglePlayPause();
    ImGui::SameLine();
    if (ImGui::Button("next")) nextTrack();
    ImGui::SameLine();
    const char* rep = repeatMode == 0 ? "repeat off" : (repeatMode == 1 ? "repeat one" : "repeat all");
    if (accentButton(rep, repeatMode != 0)) toggleRepeat();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(90.f);
    if (ImGui::SliderFloat("##vol", &cfg.volume, 0.f, 100.f, "vol %.0f")) dirty = true;
    ImGui::EndGroup();

    float dur = currentDuration();
    float off = displayOffset();
    float frac = dur > 0.f ? std::max(0.f, std::min(1.f, off / dur)) : 0.f;
    waveformBar("##mini_wave", frac, 32.f);

    char tbuf[96];
    std::snprintf(tbuf, sizeof(tbuf), "%02d:%02d / %02d:%02d", (int)off / 60, (int)off % 60,
                  (int)dur / 60, (int)dur % 60);
    ImGui::TextColored(pal.dim, "%s", tbuf);
    if (cfg.automix) {
        ImGui::SameLine();
        static const char* styleNames[] = {"Auto", "Crossfade", "Filter sweep", "Echo freeze", "Tape stop"};
        int si = std::max(0, std::min(4, cfg.automixStyle));
        ImGui::TextColored(pal.dim, "  automix: %s", styleNames[si]);
    }

    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

void App::drawMainUI(sf::RenderWindow& window)
{
    (void)window;
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::Begin("##root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                 ImGuiWindowFlags_NoBringToFrontOnFocus);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    drawBackground(dl, disp);

    const float sideW = 200.f;
    const float bottomH = 160.f;

    ImGui::SetCursorPos(ImVec2(0, 0));
    drawSidebar(ImVec2(sideW, disp.y));

    const float contentH = std::max(160.f, disp.y - bottomH);
    ImGui::SetCursorPos(ImVec2(sideW, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22, 18));
    ImGui::BeginChild("##content", ImVec2(disp.x - sideW, contentH),
                      ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImVec2 avail = ImGui::GetContentRegionAvail();
    switch (tab) {
        case 0: drawPlaying(avail); break;
        case 1: drawLibrary(avail); break;
        case 2: drawLyricsTab(avail); break;
        case 3: drawQueueTab(avail); break;
        case 4: drawFxTab(avail); break;
        case 5: drawDownloadTab(avail); break;
        case 6: drawLastfmTab(avail); break;
        case 7: drawAboutTab(avail); break;
        case 8: drawSettingsTab(avail); break;
        default: break;
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();

    ImGui::SetCursorPos(ImVec2(sideW, contentH));
    drawMiniPlayer(ImVec2(disp.x - sideW, bottomH));

    ImGui::End();
}

// ---------------------------------------------------------------------------
// Playing
// ---------------------------------------------------------------------------
void App::drawPlaying(ImVec2 avail)
{
    if (!currentTrack()) {
        ImGui::Dummy(ImVec2(0, avail.y * 0.24f));
        centeredText("nothing playing", 30.f);
        ImGui::Dummy(ImVec2(0, 6));
        centeredText("your library is empty - open Library and import a folder", 14.f, &pal.dim);
        return;
    }
    if (cfg.layout == 1) drawVinyl(avail);
    else if (cfg.layout == 2) drawMinimal(avail);
    else drawClassic(avail);
}

void App::drawClassic(ImVec2 avail)
{
    const Track* tr = currentTrack();
    if (!tr) return;
    ImGui::BeginChild("##playing_scroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImVec2 av = ImGui::GetContentRegionAvail();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    float art = std::min(std::max(140.f, av.y - 330.f), 310.f);
    ImVec2 ap = ImGui::GetCursorScreenPos();
    float ax = ap.x + (av.x - art) * 0.5f;
    ImVec2 a0(ax, ap.y), a1(ax + art, ap.y + art);
    if (const sf::Texture* artTex = displayArt(tr)) {
        dl->AddImageRounded(texId(*artTex), a0, a1, ImVec2(0, 0), ImVec2(1, 1),
                            IM_COL32_WHITE, cfg.bgRadius);
    } else {
        dl->AddRectFilled(a0, a1, c32(pal.panel2), cfg.bgRadius);
        float tw = ImGui::CalcTextSize("no art").x;
        dl->AddText(ImVec2(a0.x + (art - tw) * 0.5f, a0.y + art * 0.46f), c32(pal.dim), "no art");
    }

    // Current lyric over the bottom of the art.
    int cl = lyrics::currentLine(lyr, currentOffset());
    if (cl >= 0 && cl < (int)lyr.lines.size()) {
        std::string line = lyr.lines[cl].text;
        if (line.size() > 46) line = line.substr(0, 45) + "...";
        dl->AddRectFilledMultiColor(ImVec2(a0.x, a0.y + art * 0.62f), a1,
            IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 180), IM_COL32(0, 0, 0, 180));
        float lw = ImGui::CalcTextSize(line.c_str()).x;
        dl->AddText(ImVec2(a0.x + std::max(12.f, (art - lw) * 0.5f), a1.y - 32.f),
                    IM_COL32(255, 255, 255, 240), line.c_str());
    }
    ImGui::Dummy(ImVec2(av.x, art));
    ImGui::Dummy(ImVec2(0, 4));

    centeredText(tr->title, 23.f);
    centeredText(tr->artist, 14.f, &pal.dim);
    ImGui::Dummy(ImVec2(0, 4));

    float dur = currentDuration();
    float off = displayOffset();
    float frac = dur > 0.f ? std::max(0.f, std::min(1.f, off / dur)) : 0.f;
    waveformBar("##wave_play", frac, 46.f);
    char tb[64];
    std::snprintf(tb, sizeof(tb), "%02d:%02d / %02d:%02d", (int)off / 60, (int)off % 60,
                  (int)dur / 60, (int)dur % 60);
    centeredText(tb, 12.f, &pal.dim);
    ImGui::Dummy(ImVec2(0, 4));

    drawTransport(38.f);
    ImGui::Dummy(ImVec2(0, 6));

    int np = nextOrderPos();
    std::string up = "up next: ";
    if (np >= 0 && np < (int)order.size() && order[np] >= 0 && order[np] < (int)tracks.size())
        up += tracks[order[np]].title + " - " + tracks[order[np]].artist;
    else
        up += (repeatMode == 1 ? "repeat one" : "end of queue");
    centeredText(up, 13.f, &pal.dim);
    ImGui::EndChild();
}

void App::drawVinyl(ImVec2 avail)
{
    const Track* tr = currentTrack();
    if (!tr) return;
    ImGui::BeginChild("##playing_scroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImVec2 av = ImGui::GetContentRegionAvail();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    float R = std::min(av.x, av.y) * 0.26f;
    R = std::max(90.f, std::min(R, 185.f));
    float areaH = R * 2.f + 24.f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    float cx = p.x + av.x * 0.5f;
    float cy = p.y + areaH * 0.5f;

    dl->AddCircleFilled(ImVec2(cx + 7.f, cy + 9.f), R, IM_COL32(0, 0, 0, 80), 72);
    dl->AddCircleFilled(ImVec2(cx, cy), R, IM_COL32(17, 17, 21, 255), 80);
    for (int i = 1; i <= 6; ++i) {
        dl->AddCircle(ImVec2(cx, cy), R * (1.f - i * 0.075f), IM_COL32(48, 48, 56, 255), 80, 1.2f);
    }
    dl->AddCircle(ImVec2(cx, cy), R * 0.99f, c32(withA(pal.accent, 0.6f)), 80, 2.f);

    float ang = vinylAngle * kPi / 180.f;
    dl->AddCircleFilled(ImVec2(cx + std::cos(ang) * R * 0.74f, cy + std::sin(ang) * R * 0.74f),
                        4.f, IM_COL32(255, 255, 255, 160), 12);

    float lr = R * 0.42f;
    if (const sf::Texture* artTex = displayArt(tr)) {
        dl->AddImageRounded(texId(*artTex), ImVec2(cx - lr, cy - lr), ImVec2(cx + lr, cy + lr),
                            ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, lr);
    } else {
        dl->AddCircleFilled(ImVec2(cx, cy), lr, c32(withA(pal.accent, 0.5f)), 56);
    }
    dl->AddCircleFilled(ImVec2(cx, cy), std::max(5.f, R * 0.035f), IM_COL32(12, 12, 14, 255), 20);
    ImGui::Dummy(ImVec2(av.x, areaH));

    centeredText(tr->title, 23.f);
    centeredText(tr->artist, 14.f, &pal.dim);
    ImGui::Dummy(ImVec2(0, 4));

    float dur = currentDuration();
    float off = displayOffset();
    float frac = dur > 0.f ? std::max(0.f, std::min(1.f, off / dur)) : 0.f;
    waveformBar("##wave_play", frac, 44.f);
    char tb[64];
    std::snprintf(tb, sizeof(tb), "%02d:%02d / %02d:%02d", (int)off / 60, (int)off % 60,
                  (int)dur / 60, (int)dur % 60);
    centeredText(tb, 12.f, &pal.dim);
    ImGui::Dummy(ImVec2(0, 4));
    drawTransport(38.f);
    ImGui::Dummy(ImVec2(0, 6));
    int np = nextOrderPos();
    std::string up = "up next: ";
    if (np >= 0 && np < (int)order.size() && order[np] >= 0 && order[np] < (int)tracks.size())
        up += tracks[order[np]].title + " - " + tracks[order[np]].artist;
    else
        up += (repeatMode == 1 ? "repeat one" : "end of queue");
    centeredText(up, 13.f, &pal.dim);
    ImGui::EndChild();
}

void App::drawMinimal(ImVec2 avail)
{
    const Track* tr = currentTrack();
    if (!tr) return;
    ImGui::BeginChild("##playing_scroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImVec2 av = ImGui::GetContentRegionAvail();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::Dummy(ImVec2(0, 18));

    const float art = 132.f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    float ax = p.x + (av.x - art) * 0.5f;
    if (const sf::Texture* artTex = displayArt(tr)) {
        dl->AddImageRounded(texId(*artTex), ImVec2(ax, p.y), ImVec2(ax + art, p.y + art),
                            ImVec2(0, 0), ImVec2(1, 1), IM_COL32_WHITE, std::min(cfg.bgRadius, 24.f));
    } else {
        dl->AddRectFilled(ImVec2(ax, p.y), ImVec2(ax + art, p.y + art), c32(pal.panel2), 14.f);
    }
    ImGui::Dummy(ImVec2(av.x, art));
    ImGui::Dummy(ImVec2(0, 6));

    centeredText(tr->title, 26.f);
    centeredText(tr->artist, 14.f, &pal.dim);
    ImGui::Dummy(ImVec2(0, 8));

    float dur = currentDuration();
    float off = displayOffset();
    float frac = dur > 0.f ? std::max(0.f, std::min(1.f, off / dur)) : 0.f;
    waveformBar("##wave_play", frac, 26.f);
    char tb[64];
    std::snprintf(tb, sizeof(tb), "%02d:%02d / %02d:%02d", (int)off / 60, (int)off % 60,
                  (int)dur / 60, (int)dur % 60);
    centeredText(tb, 11.f, &pal.dim);
    ImGui::Dummy(ImVec2(0, 2));
    drawTransport(34.f);
    ImGui::Dummy(ImVec2(0, 4));
    int np = nextOrderPos();
    std::string up = "up next: ";
    if (np >= 0 && np < (int)order.size() && order[np] >= 0 && order[np] < (int)tracks.size())
        up += tracks[order[np]].title;
    else
        up += (repeatMode == 1 ? "repeat one" : "end of queue");
    centeredText(up, 12.f, &pal.dim);
    ImGui::EndChild();
}

// ---------------------------------------------------------------------------
// Library
// ---------------------------------------------------------------------------
void App::drawLibrary(ImVec2 avail)
{
    (void)avail;
    ImGui::PushFont(nullptr, 26.0f);
    ImGui::TextColored(pal.text, "library");
    ImGui::PopFont();

    if (ImGui::Button("import folder...")) {
        std::string f = openFolderDialog();
        if (!f.empty()) {
            if (std::find(cfg.extraFolders.begin(), cfg.extraFolders.end(), f) == cfg.extraFolders.end())
                cfg.extraFolders.push_back(f);
            rescanLibrary();
            dirty = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("import files...")) {
        std::string f = openFileDialog({"mp3", "ogg", "wav", "flac"});
        if (!f.empty()) {
            cfg.extraFiles.push_back(f);
            rescanLibrary();
            dirty = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("force scan")) {
        rescanLibrary();
        autoScanClock.restart();
    }
    ImGui::SameLine();
    ImGui::TextColored(pal.dim, "%zu tracks", tracks.size());
    ImGui::Dummy(ImVec2(0, 2));

    if (ImGui::BeginTabBar("##libtabs")) {
        if (ImGui::BeginTabItem("songs")) { libTab = 0; drawSongsTab(avail); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("albums")) { libTab = 1; drawAlbumsTab(avail); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem("playlists")) { libTab = 2; drawPlaylistsTab(avail); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
}

void App::drawSongsTab(ImVec2)
{
    ImGui::SetNextItemWidth(280.f);
    inputString("search songs...", searchText, 128);
    std::string q = lowerAscii(searchText);
    ImGui::BeginChild("##songs", ImVec2(0, 0));
    bool clickedPlay = false;
    int clickIdx = -1;

    if (ImGui::BeginTable("##songtable", 4,
            ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("title", ImGuiTableColumnFlags_WidthStretch, 3.0f);
        ImGui::TableSetupColumn("artist", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("album", ImGuiTableColumnFlags_WidthStretch, 2.0f);
        ImGui::TableSetupColumn("##act", ImGuiTableColumnFlags_WidthFixed, 84.f);
        ImGui::TableHeadersRow();

        for (int i = 0; i < (int)tracks.size(); ++i) {
            const Track& t = tracks[i];
            if (!q.empty()) {
                std::string hay = lowerAscii(t.title + " " + t.artist + " " + t.album + " " + t.filename);
                if (hay.find(q) == std::string::npos) continue;
            }
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::PushID(i);
            bool sel = (i == currentTrackIndex);
            if (ImGui::Selectable(t.title.c_str(), sel, ImGuiSelectableFlags_SpanAllColumns, ImVec2(0, 0))) {
                clickedPlay = true;
                clickIdx = i;
            }
            ImGui::TableSetColumnIndex(1);
            ImGui::TextColored(pal.dim, "%s", t.artist.c_str());
            ImGui::TableSetColumnIndex(2);
            ImGui::TextColored(pal.dim, "%s", t.album.c_str());
            ImGui::TableSetColumnIndex(3);
            if (ImGui::SmallButton("+ playlist")) {
                addTrackForPopup = i;
                openAddPopup = true;
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (tracks.empty()) {
        ImGui::Dummy(ImVec2(0, 20));
        centeredText("no songs yet - import a folder or files above", 15.f, &pal.dim);
    }
    ImGui::EndChild();

    if (clickedPlay && clickIdx >= 0) playLibraryIndex(clickIdx);
    if (openAddPopup) {
        ImGui::OpenPopup("add to playlist");
        openAddPopup = false;
    }

    if (ImGui::BeginPopupModal("add to playlist", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("add to which playlist?");
        if (cfg.playlists.empty()) {
            ImGui::TextColored(pal.dim, "no playlists yet - create one in the Playlists tab");
        }
        for (int pi = 0; pi < (int)cfg.playlists.size(); ++pi) {
            ImGui::PushID(pi);
            if (ImGui::Button(cfg.playlists[pi].name.c_str(), ImVec2(240, 0))) {
                if (addTrackForPopup >= 0 && addTrackForPopup < (int)tracks.size()) {
                    std::string path = tracks[addTrackForPopup].fullPath;
                    auto& paths = cfg.playlists[pi].paths;
                    if (std::find(paths.begin(), paths.end(), path) == paths.end()) paths.push_back(path);
                    dirty = true;
                }
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopID();
        }
        ImGui::Dummy(ImVec2(0, 4));
        if (ImGui::Button("cancel", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void App::drawAlbumsTab(ImVec2)
{
    std::map<std::string, std::vector<int>> albums;
    for (int i = 0; i < (int)tracks.size(); ++i) albums[tracks[i].album].push_back(i);

    ImGui::BeginChild("##albums", ImVec2(0, 0));
    if (albums.empty()) {
        ImGui::Dummy(ImVec2(0, 20));
        centeredText("no albums yet - import music first", 15.f, &pal.dim);
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    std::string playNow;
    for (auto& kv : albums) {
        const std::string& album = kv.first;
        const std::vector<int>& idxs = kv.second;
        ImGui::PushID(album.c_str());
        ImVec2 p = ImGui::GetCursorScreenPos();
        const sf::Texture* art = nullptr;
        for (int idx : idxs) {
            if (idx >= 0 && idx < (int)tracks.size() && tracks[idx].albumArt) {
                art = tracks[idx].albumArt.get();
                break;
            }
        }
        const float sz = 58.f;
        if (art) {
            dl->AddImageRounded(texId(*art), p, ImVec2(p.x + sz, p.y + sz), ImVec2(0, 0), ImVec2(1, 1),
                                IM_COL32_WHITE, 10.f);
        } else {
            dl->AddRectFilled(p, ImVec2(p.x + sz, p.y + sz), c32(pal.panel2), 10.f);
        }
        ImGui::Dummy(ImVec2(sz, sz));
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::TextColored(pal.text, "%s", album.c_str());
        ImGui::TextColored(pal.dim, "%s - %d tracks", tracks[idxs[0]].artist.c_str(), (int)idxs.size());
        if (accentButton("play album", false, ImVec2(110, 0))) playNow = album;
        ImGui::EndGroup();
        ImGui::Separator();
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (!playNow.empty()) playAlbum(playNow);
}

void App::drawPlaylistsTab(ImVec2)
{
    ImGui::BeginChild("##plwrap", ImVec2(0, 0));
    if (ImGui::BeginTable("##pltable", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("left", ImGuiTableColumnFlags_WidthFixed, 250.f);
        ImGui::TableSetupColumn("right", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextRow();

        ImGui::TableSetColumnIndex(0);
        ImGui::SetNextItemWidth(-1.f);
        inputString("##newname", newPlaylistName, 48);
        if (ImGui::Button("create playlist", ImVec2(-1.f, 0))) {
            std::string name = trimStr(newPlaylistName);
            if (!name.empty()) {
                app::Playlist p;
                p.name = name;
                cfg.playlists.push_back(p);
                selectedPlaylist = (int)cfg.playlists.size() - 1;
                newPlaylistName.clear();
                dirty = true;
            }
        }
        ImGui::Separator();
        if (cfg.playlists.empty()) ImGui::TextColored(pal.dim, "no playlists yet");
        for (int pi = 0; pi < (int)cfg.playlists.size(); ++pi) {
            ImGui::PushID(pi);
            if (ImGui::Selectable(cfg.playlists[pi].name.c_str(), selectedPlaylist == pi, 0, ImVec2(0, 30)))
                selectedPlaylist = pi;
            ImGui::PopID();
        }

        ImGui::TableSetColumnIndex(1);
        if (selectedPlaylist >= 0 && selectedPlaylist < (int)cfg.playlists.size()) {
            app::Playlist& pl = cfg.playlists[selectedPlaylist];
            ImDrawList* dl = ImGui::GetWindowDrawList();

            // Cover: custom cover first, else first song's album art.
            const sf::Texture* cover = nullptr;
            if (!pl.coverPath.empty()) cover = loadTexCached(pl.coverPath).get();
            if (!cover) {
                for (const std::string& path : pl.paths) {
                    for (const Track& t : tracks) {
                        if (t.fullPath == path && t.albumArt) { cover = t.albumArt.get(); break; }
                    }
                    if (cover) break;
                }
            }
            const float cs = 118.f;
            ImVec2 p = ImGui::GetCursorScreenPos();
            if (cover) {
                dl->AddImageRounded(texId(*cover), p, ImVec2(p.x + cs, p.y + cs), ImVec2(0, 0), ImVec2(1, 1),
                                    IM_COL32_WHITE, 14.f);
            } else {
                dl->AddRectFilled(p, ImVec2(p.x + cs, p.y + cs), c32(pal.panel2), 14.f);
                dl->AddText(ImVec2(p.x + 28.f, p.y + 50.f), c32(pal.dim), "no cover");
            }
            ImGui::Dummy(ImVec2(cs, cs));
            ImGui::SameLine();
            ImGui::BeginGroup();
            ImGui::PushFont(nullptr, 22.0f);
            ImGui::TextColored(pal.text, "%s", pl.name.c_str());
            ImGui::PopFont();
            ImGui::TextColored(pal.dim, "%d songs", (int)pl.paths.size());
            if (accentButton("play playlist", true, ImVec2(130, 0))) playPlaylist(selectedPlaylist);
            ImGui::SameLine();
            if (ImGui::Button("set cover...")) {
                std::string f = openFileDialog({"png", "jpg", "jpeg", "bmp", "webp"});
                if (!f.empty()) { pl.coverPath = f; dirty = true; }
            }
            ImGui::SameLine();
            bool deleteClicked = ImGui::Button("delete playlist");
            ImGui::EndGroup();
            ImGui::Separator();

            if (deleteClicked) {
                cfg.playlists.erase(cfg.playlists.begin() + selectedPlaylist);
                selectedPlaylist = -1;
                dirty = true;
            } else {
                // Song list
                ImGui::BeginChild("##plsongs", ImVec2(0, 0));
                int removeIdx = -1;
                int jumpIdx = -1;
                for (int i = 0; i < (int)pl.paths.size(); ++i) {
                    const std::string& path = pl.paths[i];
                    std::string label = path;
                    for (const Track& t : tracks) {
                        if (t.fullPath == path) { label = t.title + " - " + t.artist; break; }
                    }
                    ImGui::PushID(i);
                    if (ImGui::Selectable(label.c_str(), false, 0, ImVec2(ImGui::GetContentRegionAvail().x - 80.f, 0)))
                        jumpIdx = i;
                    ImGui::SameLine();
                    if (ImGui::SmallButton("remove")) removeIdx = i;
                    ImGui::PopID();
                }
                ImGui::EndChild();

                if (removeIdx >= 0 && removeIdx < (int)pl.paths.size()) {
                    pl.paths.erase(pl.paths.begin() + removeIdx);
                    dirty = true;
                } else if (jumpIdx >= 0) {
                    // Play the playlist starting from the clicked song.
                    std::vector<int> idxs;
                    for (const std::string& path : pl.paths) {
                        for (int ti = 0; ti < (int)tracks.size(); ++ti) {
                            if (tracks[ti].fullPath == path) { idxs.push_back(ti); break; }
                        }
                    }
                    if (jumpIdx < (int)idxs.size()) {
                        finalizeScrobble();
                        stopFade();
                        order = idxs;
                        orderPos = jumpIdx;
                        loadAndPlayOrderPos();
                    }
                }
            }
        } else {
            ImGui::Dummy(ImVec2(0, 10));
            ImGui::TextColored(pal.dim, "select or create a playlist on the left");
            ImGui::Dummy(ImVec2(0, 4));
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(pal.dim, "create one, then add songs from the Songs tab with the \"+ playlist\" button. you can set a custom cover for each playlist.");
            ImGui::PopTextWrapPos();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
}

// ---------------------------------------------------------------------------
// Lyrics
// ---------------------------------------------------------------------------
void App::drawLyricsTab(ImVec2)
{
    const Track* tr = currentTrack();
    if (!tr) {
        centeredText("no track playing", 20.f);
        return;
    }
    ImGui::PushFont(nullptr, 24.0f);
    ImGui::TextColored(pal.text, "lyrics");
    ImGui::PopFont();
    ImGui::TextColored(pal.dim, "%s - %s", tr->title.c_str(), tr->artist.c_str());
    ImGui::Separator();

    if (lyr.lines.empty()) {
        ImGui::Dummy(ImVec2(0, 40));
        centeredText("no lyrics for this track", 20.f);
        ImGui::Dummy(ImVec2(0, 4));
        centeredText("drop a .lrc file next to the song, or embed lyrics in the tags", 13.f, &pal.dim);
        return;
    }
    ImGui::TextColored(pal.dim, "%s", lyr.synced ? "synced lyrics" : "lyrics (unsynced)");
    ImGui::BeginChild("##lyrics", ImVec2(0, 0));
    int active = lyrics::currentLine(lyr, currentOffset());
    for (int i = 0; i < (int)lyr.lines.size(); ++i) {
        bool isActive = lyr.synced && i == active;
        if (isActive) {
            ImGui::PushFont(nullptr, 21.0f);
            ImGui::PushStyleColor(ImGuiCol_Text, pal.accent);
        } else {
            ImVec4 col = (lyr.synced && i < active) ? withA(pal.text, 0.85f) : pal.dim;
            ImGui::PushStyleColor(ImGuiCol_Text, col);
        }
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 24.f);
        ImGui::PushTextWrapPos(ImGui::GetContentRegionAvail().x - 24.f + ImGui::GetCursorPosX());
        ImGui::TextWrapped("%s", lyr.lines[i].text.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        if (isActive) ImGui::PopFont();
        ImGui::Dummy(ImVec2(0, 3));
        if (isActive && lastScrolledLyric != active) {
            ImGui::SetScrollHereY(0.42f);
            lastScrolledLyric = active;
        }
    }
    ImGui::EndChild();
}

// ---------------------------------------------------------------------------
// Queue
// ---------------------------------------------------------------------------
void App::drawQueueTab(ImVec2)
{
    ImGui::PushFont(nullptr, 26.0f);
    ImGui::TextColored(pal.text, "queue");
    ImGui::PopFont();

    const Track* cur = currentTrack();
    section("now playing");
    if (cur) ImGui::TextColored(pal.text, "%s - %s", cur->title.c_str(), cur->artist.c_str());
    else ImGui::TextColored(pal.dim, "nothing playing");

    section("next track");
    int np = nextOrderPos();
    if (np >= 0 && np < (int)order.size() && order[np] >= 0 && order[np] < (int)tracks.size()) {
        const Track& t = tracks[order[np]];
        ImGui::TextColored(pal.accent, "%s - %s", t.title.c_str(), t.artist.c_str());
    } else {
        ImGui::TextColored(pal.dim, "end of queue");
    }

    section("up next");
    ImGui::BeginChild("##queue");
    int jumpPos = -1, removePos = -1;
    if (order.empty()) {
        ImGui::TextColored(pal.dim, "the queue is empty");
    }
    float rowW = std::max(160.f, ImGui::GetContentRegionAvail().x - 96.f);
    for (int pos = orderPos + 1; pos < (int)order.size(); ++pos) {
        int idx = order[pos];
        if (idx < 0 || idx >= (int)tracks.size()) continue;
        const Track& t = tracks[idx];
        ImGui::PushID(pos);
        std::string label = t.title + " - " + t.artist;
        if (ImGui::Selectable(label.c_str(), false, 0, ImVec2(rowW, 0))) jumpPos = pos;
        ImGui::SameLine();
        if (ImGui::SmallButton("remove")) removePos = pos;
        ImGui::PopID();
    }
    ImGui::EndChild();

    if (removePos > orderPos && removePos < (int)order.size()) {
        order.erase(order.begin() + removePos);
    } else if (jumpPos >= 0 && jumpPos < (int)order.size()) {
        finalizeScrobble();
        stopFade();
        orderPos = jumpPos;
        loadAndPlayOrderPos();
    }
}

// ---------------------------------------------------------------------------
// Audio FX + AutoMix
// ---------------------------------------------------------------------------
void App::drawFxTab(ImVec2)
{
    ImGui::PushFont(nullptr, 26.0f);
    ImGui::TextColored(pal.text, "audio fx");
    ImGui::PopFont();

    bool changed = false;
    section("equalizer (9 bands)");
    if (ImGui::Checkbox("Enable EQ", &cfg.eqEnabled)) changed = true;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(170.f);
    int preset = cfg.eqPreset;
    if (ImGui::Combo("##eqpreset", &preset,
                     "Flat\0Bass\0Warm\0Vocal\0Rock\0Air\0Lo-fi\0")) {
        cfg.eqPreset = std::max(0, std::min(audiofx::kPresetCount - 1, preset));
        for (int i = 0; i < audiofx::kBandCount; ++i) cfg.eq[i] = audiofx::kPresets[cfg.eqPreset][i];
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("reset EQ")) {
        cfg.eqPreset = 0;
        for (int i = 0; i < audiofx::kBandCount; ++i) cfg.eq[i] = 0.f;
        changed = true;
    }
    ImGui::SameLine();
    ImGui::TextColored(pal.dim, "presets: flat, bass, warm, vocal, rock, air, lo-fi");

    if (!cfg.eqEnabled) ImGui::BeginDisabled();
    ImGui::BeginGroup();
    for (int b = 0; b < audiofx::kBandCount; ++b) {
        if (b) ImGui::SameLine();
        ImGui::BeginGroup();
        char lbl[16];
        if (audiofx::kBandFreqs[b] >= 1000.f)
            std::snprintf(lbl, sizeof(lbl), "%dk", (int)(audiofx::kBandFreqs[b] / 1000.f));
        else
            std::snprintf(lbl, sizeof(lbl), "%d", (int)audiofx::kBandFreqs[b]);
        ImGui::PushID(b);
        if (ImGui::VSliderFloat("##band", ImVec2(30.f, 150.f), &cfg.eq[b], -12.f, 12.f, "%.1f"))
            changed = true;
        ImGui::PopID();
        ImGui::TextColored(pal.dim, "%s", lbl);
        ImGui::EndGroup();
    }
    ImGui::EndGroup();
    if (!cfg.eqEnabled) ImGui::EndDisabled();
    ImGui::TextColored(pal.dim, "bands: 60 120 250 500 1k 2k 4k 8k 16k Hz (-12 .. +12 dB)");

    section("pitch & speed");
    ImGui::SetNextItemWidth(280.f);
    if (ImGui::SliderFloat("##pitch", &cfg.pitch, -12.f, 12.f, "pitch %.1f st")) changed = true;
    ImGui::SameLine();
    if (ImGui::Button("reset pitch")) { cfg.pitch = 0.f; changed = true; }
    ImGui::SetNextItemWidth(280.f);
    if (ImGui::SliderFloat("##speed", &cfg.speed, 0.5f, 2.0f, "speed %.2fx")) changed = true;
    ImGui::SameLine();
    if (ImGui::Button("reset speed")) { cfg.speed = 1.f; changed = true; }
    ImGui::Dummy(ImVec2(0, 2));
    if (ImGui::Button("reset all FX")) {
        cfg.eqPreset = 0;
        for (int i = 0; i < audiofx::kBandCount; ++i) cfg.eq[i] = 0.f;
        cfg.eqEnabled = false;
        cfg.pitch = 0.f;
        cfg.speed = 1.f;
        changed = true;
    }
    ImGui::SameLine();
    if (accentButton("save FX settings", false, ImVec2(160, 0))) {
        app::saveConfig(cfg);
        dirty = false;
    }
    ImGui::SameLine();
    audiofx::Params pr = fxParams(cfg);
    if (audiofx::isActive(pr))
        ImGui::TextColored(pal.accent, "FX active");
    else
        ImGui::TextColored(pal.dim, "no FX active (original audio)");

    section("automix");
    if (ImGui::Checkbox("Enable AutoMix", &cfg.automix)) dirty = true;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(190.f);
    int style = cfg.automixStyle;
    if (ImGui::Combo("##amstyle", &style,
                     "Auto (crossfade)\0Crossfade\0Filter sweep\0Echo freeze\0Tape stop\0")) {
        cfg.automixStyle = std::max(0, std::min(4, style));
        dirty = true;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(200.f);
    if (ImGui::SliderFloat("##amsec", &cfg.automixSeconds, 1.f, 10.f, "overlap %.0f s")) dirty = true;
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(pal.dim, "Auto uses crossfade. Crossfade and tape stop play real transitions; filter sweep and echo freeze use a fade-out fallback (same as Android). Tape stop slows the outgoing track to a halt.");
    ImGui::PopTextWrapPos();

    if (changed) {
        dirty = true;
        fxPending = true; // applied after mouse release in App::update()
    }
}

// ---------------------------------------------------------------------------
// Downloader
// ---------------------------------------------------------------------------
void App::drawDownloadTab(ImVec2)
{
    ImGui::PushFont(nullptr, 26.0f);
    ImGui::TextColored(pal.text, "download");
    ImGui::PopFont();
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(pal.dim, "paste a direct audio link (.mp3 / .ogg / .wav / .flac). mish downloads it with curl in the background and saves it into your music folder.");
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, 4));

    float availW = ImGui::GetContentRegionAvail().x;
    ImGui::SetNextItemWidth(std::max(220.f, availW - 160.f));
    inputString("https://...", urlText, 900);
    ImGui::SameLine();
    bool add = accentButton("add to queue", true, ImVec2(140, 0));
    if (add) {
        std::string u = trimStr(urlText);
        if (u.rfind("http://", 0) == 0 || u.rfind("https://", 0) == 0) {
            downloader.enqueue(u);
            urlText.clear();
        }
    }
    ImGui::Dummy(ImVec2(0, 4));

    std::vector<dl::Item> items = downloader.snapshot();
    ImGui::BeginChild("##dllist");
    if (items.empty()) {
        ImGui::Dummy(ImVec2(0, 10));
        ImGui::TextColored(pal.dim, "queue is empty");
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (const dl::Item& it : items) {
        ImGui::PushID(it.id);
        ImGui::Separator();
        std::string name = it.filename.empty() ? it.url : it.filename;
        ImGui::TextColored(pal.text, "%s", name.c_str());
        ImGui::TextColored(pal.dim, "%s", it.url.c_str());
        if (it.status == dl::Status::Downloading) {
            float p = it.total > 0 ? it.progress : (0.5f + 0.5f * std::sin(animTime * 4.f));
            char overlay[96];
            if (it.total > 0)
                std::snprintf(overlay, sizeof(overlay), "%.0f%%  (%lld / %lld KB)", it.progress * 100.f,
                              it.bytes / 1024, it.total / 1024);
            else
                std::snprintf(overlay, sizeof(overlay), "%lld KB", it.bytes / 1024);
            ImGui::ProgressBar(p, ImVec2(std::min(availW - 20.f, 460.f), 0.f), overlay);
        } else if (it.status == dl::Status::Queued) {
            ImGui::TextColored(pal.dim, "queued");
        } else if (it.status == dl::Status::Done) {
            ImGui::TextColored(pal.accent, "saved to library");
        } else {
            ImGui::TextColored(pal.danger, "failed - %s", it.error.c_str());
        }
        ImGui::PopID();
    }
    (void)dl;
    ImGui::EndChild();

    if (ImGui::Button("clear finished")) downloader.clearFinished();
    ImGui::SameLine();
    ImGui::TextColored(pal.dim, "%d downloaded", downloader.doneCount());
}

// ---------------------------------------------------------------------------
// Last.fm
// ---------------------------------------------------------------------------
void App::drawLastfmTab(ImVec2)
{
    ImGui::PushFont(nullptr, 26.0f);
    ImGui::TextColored(pal.text, "last.fm");
    ImGui::PopFont();

    lastfm::Snapshot snap = lastfm::snapshot();
    if (!cfg.lastfmSession.empty())
        ImGui::TextColored(pal.accent, "connected as %s", cfg.lastfmUser.empty() ? snap.user.c_str() : cfg.lastfmUser.c_str());
    else
        ImGui::TextColored(pal.dim, "not connected");

    section("api credentials");
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(pal.dim, "bring your own API key/secret from last.fm/api/account/create and paste them here. they are saved in mish_config.txt on this device.");
    ImGui::PopTextWrapPos();
    bool credChanged = false;
    ImGui::SetNextItemWidth(340.f);
    credChanged |= inputString("api key", cfg.lastfmKey, 120);
    ImGui::SetNextItemWidth(340.f);
    credChanged |= inputString("api secret", cfg.lastfmSecret, 120, ImGuiInputTextFlags_Password);
    if (credChanged) {
        lastfm::configure(cfg.lastfmKey, cfg.lastfmSecret, cfg.lastfmSession, cfg.lastfmUser);
        dirty = true;
    }

    section("connection");
    if (accentButton("connect in browser", false, ImVec2(190, 36))) {
        if (cfg.lastfmKey.empty() || cfg.lastfmSecret.empty()) {
            cfg.lastfmStatus = "enter api key and secret first";
            dirty = true;
        } else {
            std::string err;
            std::string token = lastfm::requestToken(cfg.lastfmKey, cfg.lastfmSecret, err);
            if (token.empty()) {
                cfg.lastfmStatus = "token error: " + err;
            } else {
                lfToken = token;
                openUrl(lastfm::authUrl(cfg.lastfmKey, token));
                cfg.lastfmStatus = "authorize mish in your browser, then press finish connection";
            }
            dirty = true;
        }
    }
    ImGui::SameLine();
    if (accentButton("finish connection", true, ImVec2(190, 36))) {
        if (lfToken.empty()) {
            cfg.lastfmStatus = "press connect in browser first (no token)";
        } else {
            std::string sess, user, err;
            if (lastfm::finishAuth(cfg.lastfmKey, cfg.lastfmSecret, lfToken, sess, user, err)) {
                cfg.lastfmSession = sess;
                cfg.lastfmUser = user;
                cfg.lastfmStatus = "Connected as " + user;
                lfToken.clear();
            } else {
                cfg.lastfmStatus = "finish failed: " + err;
            }
        }
        dirty = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("disconnect", ImVec2(120, 36))) {
        lastfm::disconnect();
        cfg.lastfmSession.clear();
        cfg.lastfmUser.clear();
        cfg.lastfmStatus = "Disconnected";
        dirty = true;
    }
    if (!lfToken.empty()) ImGui::TextColored(pal.dim, "pending token: %s", lfToken.c_str());

    section("status");
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(pal.dim, "last status: %s", cfg.lastfmStatus.empty() ? "none yet" : cfg.lastfmStatus.c_str());
    ImGui::PopTextWrapPos();
    snap = lastfm::snapshot();
    ImGui::TextColored(pal.dim, "offline scrobbles waiting: %d", snap.offlineCount);
    if (!cfg.lastfmSession.empty() && snap.offlineCount > 0) {
        if (ImGui::Button("flush offline scrobbles")) lastfm::flushOffline();
        ImGui::SameLine();
    }
    ImGui::TextColored(pal.dim, "queue file: mish_scrobbles.txt");

    if (!snap.offlineLabels.empty()) {
        ImGui::BeginChild("##offline", ImVec2(0, std::min(220.f, 24.f * snap.offlineLabels.size() + 12.f)));
        for (const std::string& label : snap.offlineLabels) {
            ImGui::TextColored(pal.dim, "%s", label.c_str());
        }
        ImGui::EndChild();
    }
}

// ---------------------------------------------------------------------------
// About
// ---------------------------------------------------------------------------
void App::drawAboutTab(ImVec2)
{
    section("about mish");
    ImGui::PushFont(nullptr, 42.0f);
    ImGui::TextColored(pal.accent, "mish");
    ImGui::PopFont();
    ImGui::TextColored(pal.text, "v0.3.0-desktop (parity build)");
    ImGui::TextColored(pal.dim, "made by josh");
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(pal.dim, "a minimalist music player, designed as a love letter to the 2000s.");
    ImGui::PopTextWrapPos();

    // 7-tap secret
    ImGui::Dummy(ImVec2(0, 2));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.05f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1, 1, 1, 0.10f));
    if (ImGui::Button("tap mish 7 times", ImVec2(0, 0))) {
        if (animTime - lastTapTime < 1.2f) ++tapCount;
        else tapCount = 1;
        lastTapTime = animTime;
        if (tapCount >= 7) {
            cfg.supportersUnlocked = true;
            tapCount = 0;
            dirty = true;
        }
    }
    ImGui::PopStyleColor(3);
    if (cfg.supportersUnlocked) {
        section("supporters <3");
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(pal.text, "7 taps unlocked the secret. thank you to everyone who supports mish: early listeners, people who shared it, and everyone using it right now.");
        ImGui::PopTextWrapPos();
        ImGui::TextColored(pal.dim, "built with SFML 3, Dear ImGui and TagLib");
    } else {
        ImGui::TextColored(pal.dim, "(psst: tap the button above 7 times)");
    }

    section("discord rich presence");
#ifndef __APPLE__
    if (ImGui::Checkbox("enable discord status", &cfg.discordEnabled)) dirty = true;
    ImGui::TextColored(pal.dim, "status log (mish_discord.log):");
    ImGui::BeginChild("##dlog", ImVec2(0, 150));
    {
        std::ifstream f("mish_discord.log");
        std::deque<std::string> tail;
        std::string line;
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            tail.push_back(line);
            if (tail.size() > 10) tail.pop_front();
        }
        if (tail.empty()) {
            ImGui::TextColored(pal.dim, "no log lines yet");
        } else {
            for (const std::string& l : tail) ImGui::TextColored(pal.dim, "%s", l.c_str());
        }
    }
    ImGui::EndChild();
#else
    ImGui::TextColored(pal.dim, "discord rich presence is not built for macOS in this build");
#endif

    section("library & debug");
    ImGui::TextColored(pal.dim, "tracks in library: %zu", tracks.size());
    ImGui::TextColored(pal.dim, "music folder: %s", cfg.musicDir.c_str());
    ImGui::TextColored(pal.dim, "imported folders: %zu   imported files: %zu", cfg.extraFolders.size(), cfg.extraFiles.size());
    static const char* layoutNames[] = {"Classic", "Vinyl", "Minimal"};
    static const char* themeNames[] = {"Smoked", "AMOLED", "Clear"};
    ImGui::TextColored(pal.dim, "layout: %s   theme: %s%s", layoutNames[std::max(0, std::min(2, cfg.layout))],
                       themeNames[std::max(0, std::min(2, cfg.theme))], cfg.customTheme ? " (custom)" : "");
    const Track* tr = currentTrack();
    ImGui::TextColored(pal.dim, "now playing: %s", tr ? tr->fullPath.c_str() : "nothing");
    ImGui::TextColored(pal.dim, "config: mish_config.txt (working dir: %s)", std::filesystem::current_path().string().c_str());
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------
void App::drawSettingsTab(ImVec2)
{
    ImGui::PushFont(nullptr, 26.0f);
    ImGui::TextColored(pal.text, "settings");
    ImGui::PopFont();

    section("appearance");
    int layout = cfg.layout;
    if (ImGui::Combo("layout", &layout, "Classic\0Vinyl\0Minimal\0")) {
        cfg.layout = std::max(0, std::min(2, layout));
        dirty = true;
    }
    int theme = cfg.theme;
    if (ImGui::Combo("theme preset", &theme, "Smoked\0AMOLED\0Clear\0")) {
        cfg.theme = std::max(0, std::min(2, theme));
        dirty = true;
    }
    if (ImGui::Checkbox("accent colour from album art", &cfg.accentFromArt)) dirty = true;
    ImGui::SameLine();
    if (ImGui::Checkbox("blurred album art background", &cfg.blurredBg)) {
        dirty = true;
        blurredFor.clear();
        blurDirty = true;
    }
    ImGui::SetNextItemWidth(240.f);
    if (ImGui::SliderFloat("background blur", &cfg.bgBlur, 0.f, 20.f, "%.1f")) {
        dirty = true;
        blurredFor.clear();
        blurDirty = true;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(240.f);
    if (ImGui::SliderFloat("art corner radius", &cfg.bgRadius, 0.f, 32.f, "%.0f")) dirty = true;

    section("custom theme editor");
    if (ImGui::Checkbox("use custom theme (overrides preset)", &cfg.customTheme)) dirty = true;
    ImGui::BeginDisabled(!cfg.customTheme);
    if (ImGui::ColorEdit4("background colour", cfg.customBg)) dirty = true;
    if (ImGui::ColorEdit4("accent colour", cfg.customAccent)) dirty = true;
    if (ImGui::ColorEdit4("background tint", cfg.customTint)) dirty = true;
    ImGui::SetNextItemWidth(240.f);
    if (ImGui::SliderFloat("custom background blur", &cfg.customBlur, 0.f, 20.f, "%.1f")) {
        dirty = true;
        customBgLoadedFrom.clear();
    }
    ImGui::SetNextItemWidth(320.f);
    inputString("background image path", customBgInput, 400);
    ImGui::SameLine();
    if (ImGui::Button("browse...")) {
        std::string f = openFileDialog({"png", "jpg", "jpeg", "bmp", "webp"});
        if (!f.empty()) customBgInput = f;
    }
    ImGui::SameLine();
    if (ImGui::Button("clear")) customBgInput.clear();
    if (customBgInput != cfg.customBgImage) {
        cfg.customBgImage = customBgInput;
        customBgLoadedFrom.clear();
        dirty = true;
    }
    ImGui::EndDisabled();
    int motion = cfg.motion;
    if (ImGui::Combo("background motion", &motion, "Still\0Slow scrolling\0Tilt parallax\0")) {
        cfg.motion = std::max(0, std::min(2, motion));
        dirty = true;
    }

    section("special artist modes");
    if (ImGui::Checkbox("special artist modes (auto by track/artist)", &cfg.artistModesEnabled)) dirty = true;
    int am = cfg.artistMode;
    if (ImGui::Combo("artist mode", &am,
                     "Auto (match playing track)\0underscores\0Jane Remover\0Do It video\0Beauty Sleep video\0SMILE! :D plus+ album wall\0")) {
        cfg.artistMode = std::max(0, std::min(5, am));
        dirty = true;
    }
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(pal.dim, "auto: underscores -> white theme + IMG_0451, Jane Remover -> IMG_0465, Do It -> synced video art, Beauty Sleep -> looping video background, SMILE! :D plus+ -> album wall. real mobile assets live in assets/backgrounds.");
    ImGui::PopTextWrapPos();

    section("playback");
    if (ImGui::Checkbox("AutoMix", &cfg.automix)) dirty = true;
    ImGui::SameLine();
    ImGui::SetNextItemWidth(180.f);
    int ams = cfg.automixStyle;
    if (ImGui::Combo("##settings_amstyle", &ams,
                     "Auto (crossfade)\0Crossfade\0Filter sweep\0Echo freeze\0Tape stop\0")) {
        cfg.automixStyle = std::max(0, std::min(4, ams));
        dirty = true;
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(170.f);
    if (ImGui::SliderFloat("##settings_amsec", &cfg.automixSeconds, 1.f, 10.f, "overlap %.0f s")) dirty = true;
    ImGui::SetNextItemWidth(220.f);
    if (ImGui::SliderFloat("volume", &cfg.volume, 0.f, 100.f, "%.0f")) dirty = true;
    ImGui::SameLine();
    if (ImGui::Button(visualizer && visualizer->isCalmMode() ? "visualizer: calm" : "visualizer: portal")) {
        if (visualizer) visualizer->toggleCalmMode();
    }
#ifndef __APPLE__
    if (ImGui::Checkbox("winamp-style now playing popup", &cfg.popupEnabled)) dirty = true;
    ImGui::SameLine();
#endif
    if (ImGui::Checkbox("discord rich presence", &cfg.discordEnabled)) dirty = true;

    section("library");
    ImGui::TextColored(pal.dim, "music folder: %s", cfg.musicDir.c_str());
    if (ImGui::Button("change music folder...")) {
        std::string f = openFolderDialog();
        if (!f.empty()) {
            cfg.musicDir = f;
            dirty = true;
            downloader.setDestination(f);
            rescanLibrary();
            autoScanClock.restart();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("rescan now")) {
        rescanLibrary();
        autoScanClock.restart();
    }
    ImGui::SameLine();
    if (ImGui::Button("clear imported folders/files")) {
        cfg.extraFolders.clear();
        cfg.extraFiles.clear();
        dirty = true;
        rescanLibrary();
    }
    ImGui::TextColored(pal.dim, "imported %zu folder(s) and %zu file(s)", cfg.extraFolders.size(), cfg.extraFiles.size());

    section("profile");
    ImGui::SetNextItemWidth(260.f);
    if (inputString("name", cfg.mishName, 48)) dirty = true;
    ImGui::TextColored(pal.dim, "mish id: %s", cfg.mishId.empty() ? "none" : cfg.mishId.c_str());
    if (ImGui::Button("generate new Mish ID")) {
        cfg.mishId = makeMishId();
        dirty = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("run setup wizard again")) {
        cfg.setupComplete = false;
        setupStep = 0;
        setupPath = cfg.musicDir;
        setupError.clear();
        stopPlayback();
    }

    section("config");
    if (accentButton("save settings now", false, ImVec2(180, 0))) {
        app::saveConfig(cfg);
        dirty = false;
    }
    ImGui::SameLine();
    ImGui::TextColored(pal.dim, "settings also save automatically");
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------
void App::frame(sf::RenderWindow& window)
{
    applyStyle();
    if (!cfg.introSeen) { drawIntro(); return; }
    if (!cfg.setupComplete) { drawSetupWizard(); return; }
    drawMainUI(window);
}
