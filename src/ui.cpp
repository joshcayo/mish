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
                 ImGuiInputTextFlags flags = 0, const char* hint = nullptr)
{
    std::vector<char> buf(maxLen + 1, 0);
    size_t n = std::min(value.size(), maxLen);
    if (n > 0) std::memcpy(buf.data(), value.data(), n);
    bool changed = hint ? ImGui::InputTextWithHint(label, hint, buf.data(), (int)buf.size(), flags)
                        : ImGui::InputText(label, buf.data(), (int)buf.size(), flags);
    if (changed) value.assign(buf.data());
    return changed;
}

std::string fmtClock(float sec)
{
    if (!(sec > 0.f)) sec = 0.f;
    int t = (int)sec;
    char b[32];
    std::snprintf(b, sizeof(b), "%d:%02d", t / 60, t % 60);
    return b;
}

std::string ellipsize(ImFont* font, float size, const std::string& s, float maxW)
{
    if (s.empty() || maxW <= 8.f) return s;
    if (!font) font = ImGui::GetFont();
    if (!font) return s;
    if (font->CalcTextSizeA(size, FLT_MAX, 0.f, s.c_str()).x <= maxW) return s;
    std::string out = s;
    while (out.size() > 1) {
        do { out.pop_back(); } while (!out.empty() && ((unsigned char)out.back() & 0xC0) == 0x80);
        std::string t = out + "...";
        if (font->CalcTextSizeA(size, FLT_MAX, 0.f, t.c_str()).x <= maxW) return t;
    }
    return "...";
}

void strokeArrow(ImDrawList* dl, ImVec2 tip, float dx, float dy, float sz, ImU32 col, float th)
{
    float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.0001f) return;
    dx /= len; dy /= len;
    float nx = -dy, ny = dx;
    dl->AddLine(tip, ImVec2(tip.x - dx * sz + nx * sz * 0.62f, tip.y - dy * sz + ny * sz * 0.62f), col, th);
    dl->AddLine(tip, ImVec2(tip.x - dx * sz - nx * sz * 0.62f, tip.y - dy * sz - ny * sz * 0.62f), col, th);
}

// Clean vector icon set drawn straight with ImDrawList (no icon font needed).
void drawIconShape(ImDrawList* dl, int icon, ImVec2 c, float s, ImU32 col)
{
    const float h = s * 0.5f;
    const float th = std::max(1.6f, s * 0.105f);
    switch (icon) {
        case IC_Play: {
            ImVec2 p0(c.x - h * 0.58f, c.y - h * 0.82f);
            ImVec2 p1(c.x - h * 0.58f, c.y + h * 0.82f);
            ImVec2 p2(c.x + h * 0.88f, c.y);
            dl->AddTriangleFilled(p0, p1, p2, col);
            dl->AddCircleFilled(p0, s * 0.045f, col, 8);
            dl->AddCircleFilled(p1, s * 0.045f, col, 8);
            dl->AddCircleFilled(p2, s * 0.045f, col, 8);
            break;
        }
        case IC_Pause: {
            float bw = s * 0.20f, bh = s * 0.78f, gap = s * 0.14f;
            dl->AddRectFilled(ImVec2(c.x - gap - bw, c.y - bh * 0.5f), ImVec2(c.x - gap, c.y + bh * 0.5f), col, bw * 0.32f);
            dl->AddRectFilled(ImVec2(c.x + gap, c.y - bh * 0.5f), ImVec2(c.x + gap + bw, c.y + bh * 0.5f), col, bw * 0.32f);
            break;
        }
        case IC_Prev: {
            float bw = s * 0.14f, bh = s * 0.68f;
            dl->AddRectFilled(ImVec2(c.x - h * 0.72f, c.y - bh * 0.5f), ImVec2(c.x - h * 0.72f + bw, c.y + bh * 0.5f), col, bw * 0.3f);
            dl->AddTriangleFilled(ImVec2(c.x + h * 0.70f, c.y - h * 0.72f), ImVec2(c.x + h * 0.70f, c.y + h * 0.72f), ImVec2(c.x - h * 0.42f, c.y), col);
            break;
        }
        case IC_Next: {
            float bw = s * 0.14f, bh = s * 0.68f;
            dl->AddRectFilled(ImVec2(c.x + h * 0.72f - bw, c.y - bh * 0.5f), ImVec2(c.x + h * 0.72f, c.y + bh * 0.5f), col, bw * 0.3f);
            dl->AddTriangleFilled(ImVec2(c.x - h * 0.70f, c.y - h * 0.72f), ImVec2(c.x - h * 0.70f, c.y + h * 0.72f), ImVec2(c.x + h * 0.42f, c.y), col);
            break;
        }
        case IC_Shuffle: {
            float x0 = c.x - h * 0.82f, x1 = c.x + h * 0.78f;
            float yTop = c.y - h * 0.34f, yBot = c.y + h * 0.34f;
            dl->AddLine(ImVec2(x0, yTop), ImVec2(x1, yBot), col, th);
            dl->AddLine(ImVec2(x0, yBot), ImVec2(x1, yTop), col, th);
            strokeArrow(dl, ImVec2(x1 + h * 0.12f, yBot + h * 0.10f), 1.f, 1.f, s * 0.28f, col, th);
            strokeArrow(dl, ImVec2(x1 + h * 0.12f, yTop - h * 0.10f), 1.f, -1.f, s * 0.28f, col, th);
            break;
        }
        case IC_Repeat:
        case IC_RepeatOne: {
            float x0 = c.x - h * 0.80f, x1 = c.x + h * 0.72f;
            float yTop = c.y - h * 0.30f, yBot = c.y + h * 0.30f;
            dl->AddLine(ImVec2(x0 + s * 0.06f, yTop), ImVec2(x1, yTop), col, th);
            strokeArrow(dl, ImVec2(x1 + s * 0.10f, yTop), 1.f, 0.f, s * 0.26f, col, th);
            dl->AddLine(ImVec2(x1 - s * 0.06f, yBot), ImVec2(x0, yBot), col, th);
            strokeArrow(dl, ImVec2(x0 - s * 0.10f, yBot), -1.f, 0.f, s * 0.26f, col, th);
            if (icon == IC_RepeatOne) {
                dl->AddLine(ImVec2(c.x + s * 0.02f, c.y - s * 0.13f), ImVec2(c.x + s * 0.02f, c.y + s * 0.13f), col, std::max(1.4f, s * 0.085f));
                dl->AddLine(ImVec2(c.x - s * 0.06f, c.y - s * 0.07f), ImVec2(c.x + s * 0.02f, c.y - s * 0.13f), col, std::max(1.4f, s * 0.085f));
            }
            break;
        }
        case IC_Volume: {
            dl->AddRectFilled(ImVec2(c.x - h * 0.86f, c.y - h * 0.24f), ImVec2(c.x - h * 0.42f, c.y + h * 0.24f), col, 1.5f);
            dl->AddQuadFilled(ImVec2(c.x - h * 0.44f, c.y - h * 0.26f), ImVec2(c.x + h * 0.04f, c.y - h * 0.74f),
                              ImVec2(c.x + h * 0.04f, c.y + h * 0.74f), ImVec2(c.x - h * 0.44f, c.y + h * 0.26f), col);
            for (int i = 0; i < 2; ++i) {
                float r = s * (0.28f + 0.20f * i);
                dl->PathArcTo(ImVec2(c.x + h * 0.04f, c.y), r, -0.85f, 0.85f, 12);
                dl->PathStroke(col, th * 0.9f, 0);
            }
            break;
        }
        case IC_PlayCircle: {
            dl->AddCircle(c, h * 0.86f, col, 28, th);
            dl->AddTriangleFilled(ImVec2(c.x - h * 0.24f, c.y - h * 0.42f), ImVec2(c.x - h * 0.24f, c.y + h * 0.42f), ImVec2(c.x + h * 0.44f, c.y), col);
            break;
        }
        case IC_Library: {
            float q = s * 0.34f, g = s * 0.12f;
            float x0 = c.x - q - g * 0.5f, y0 = c.y - q - g * 0.5f;
            dl->AddRectFilled(ImVec2(x0, y0), ImVec2(x0 + q, y0 + q), col, s * 0.10f);
            dl->AddRectFilled(ImVec2(x0 + q + g, y0), ImVec2(x0 + 2 * q + g, y0 + q), col, s * 0.10f);
            dl->AddRectFilled(ImVec2(x0, y0 + q + g), ImVec2(x0 + q, y0 + 2 * q + g), col, s * 0.10f);
            dl->AddRectFilled(ImVec2(x0 + q + g, y0 + q + g), ImVec2(x0 + 2 * q + g, y0 + 2 * q + g), col, s * 0.10f);
            break;
        }
        case IC_Lyrics: {
            float x0 = c.x - h * 0.72f, x1 = c.x + h * 0.72f;
            dl->AddLine(ImVec2(x0, c.y - h * 0.48f), ImVec2(x1, c.y - h * 0.48f), col, th);
            dl->AddLine(ImVec2(x0, c.y), ImVec2(x1 - h * 0.42f, c.y), col, th);
            dl->AddLine(ImVec2(x0, c.y + h * 0.48f), ImVec2(x1 - h * 0.16f, c.y + h * 0.48f), col, th);
            break;
        }
        case IC_Queue: {
            for (int i = -1; i <= 1; ++i) {
                float y = c.y + i * h * 0.56f;
                dl->AddCircleFilled(ImVec2(c.x - h * 0.68f, y), std::max(1.6f, s * 0.08f), col, 10);
                dl->AddLine(ImVec2(c.x - h * 0.36f, y), ImVec2(c.x + h * 0.72f, y), col, th);
            }
            break;
        }
        case IC_FX: {
            for (int i = -1; i <= 1; ++i) {
                float y = c.y + i * h * 0.56f;
                dl->AddLine(ImVec2(c.x - h * 0.78f, y), ImVec2(c.x + h * 0.78f, y), col, th * 0.8f);
                float kx = c.x + (i == -1 ? -h * 0.28f : (i == 0 ? h * 0.36f : -h * 0.02f));
                dl->AddCircleFilled(ImVec2(kx, y), std::max(2.2f, s * 0.13f), col, 12);
            }
            break;
        }
        case IC_Download: {
            dl->AddLine(ImVec2(c.x, c.y - h * 0.76f), ImVec2(c.x, c.y + h * 0.30f), col, th);
            strokeArrow(dl, ImVec2(c.x, c.y + h * 0.50f), 0.f, 1.f, s * 0.30f, col, th);
            dl->AddLine(ImVec2(c.x - h * 0.72f, c.y + h * 0.66f), ImVec2(c.x + h * 0.72f, c.y + h * 0.66f), col, th);
            break;
        }
        case IC_Lastfm: {
            dl->AddCircle(c, h * 0.72f, col, 24, th);
            dl->AddCircleFilled(c, h * 0.24f, col, 12);
            break;
        }
        case IC_Settings: {
            dl->AddCircle(c, h * 0.34f, col, 20, th);
            for (int i = 0; i < 8; ++i) {
                float a = (float)i * kPi / 4.f;
                ImVec2 d(std::cos(a), std::sin(a));
                dl->AddLine(ImVec2(c.x + d.x * h * 0.50f, c.y + d.y * h * 0.50f),
                            ImVec2(c.x + d.x * h * 0.80f, c.y + d.y * h * 0.80f), col, th);
            }
            break;
        }
        case IC_About: {
            dl->AddCircle(c, h * 0.80f, col, 24, th);
            dl->AddCircleFilled(ImVec2(c.x, c.y - h * 0.34f), std::max(1.6f, s * 0.065f), col, 10);
            dl->AddLine(ImVec2(c.x, c.y - h * 0.08f), ImVec2(c.x, c.y + h * 0.42f), col, th);
            break;
        }
        case IC_Search: {
            ImVec2 sc(c.x - h * 0.18f, c.y - h * 0.18f);
            dl->AddCircle(sc, h * 0.52f, col, 20, th);
            dl->AddLine(ImVec2(sc.x + h * 0.40f, sc.y + h * 0.40f), ImVec2(c.x + h * 0.72f, c.y + h * 0.72f), col, th);
            break;
        }
        case IC_Plus: {
            dl->AddLine(ImVec2(c.x, c.y - h * 0.60f), ImVec2(c.x, c.y + h * 0.60f), col, th);
            dl->AddLine(ImVec2(c.x - h * 0.60f, c.y), ImVec2(c.x + h * 0.60f, c.y), col, th);
            break;
        }
        case IC_More: {
            for (int i = -1; i <= 1; ++i) dl->AddCircleFilled(ImVec2(c.x + i * s * 0.26f, c.y), std::max(1.5f, s * 0.075f), col, 10);
            break;
        }
        case IC_ChevronUp: {
            dl->AddLine(ImVec2(c.x - h * 0.62f, c.y + h * 0.28f), ImVec2(c.x, c.y - h * 0.34f), col, th);
            dl->AddLine(ImVec2(c.x, c.y - h * 0.34f), ImVec2(c.x + h * 0.62f, c.y + h * 0.28f), col, th);
            break;
        }
        case IC_Check: {
            dl->AddLine(ImVec2(c.x - h * 0.60f, c.y), ImVec2(c.x - h * 0.12f, c.y + h * 0.48f), col, th);
            dl->AddLine(ImVec2(c.x - h * 0.12f, c.y + h * 0.48f), ImVec2(c.x + h * 0.66f, c.y - h * 0.46f), col, th);
            break;
        }
        default: break;
    }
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
        add(ed / "Resources");
        add(ed / "backgrounds");
    }
    fs::path cwd = fs::current_path(ec);
    auto upward = [&](fs::path root) {
        for (int i = 0; i < 7 && !root.empty(); ++i) {
            add(root / "assets");
            add(root / "Resources");
            fs::path parent = root.parent_path();
            if (parent == root) break;
            root = parent;
        }
    };
    if (!exe.empty()) upward(fs::path(exe).parent_path());
    if (!ec) upward(cwd);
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
    const ImVec4 appleRed(0.98f, 0.19f, 0.29f, 1.f);
    ImVec4 defaultAccent = appleRed;

    if (cfg.customTheme) {
        p.bgTop = ImVec4(cfg.customBg[0], cfg.customBg[1], cfg.customBg[2], 1.f);
        p.bgBot = mix4(p.bgTop, ImVec4(0, 0, 0, 1), 0.35f);
        light = luminance(p.bgTop) > 0.55f;
        defaultAccent = ImVec4(cfg.customAccent[0], cfg.customAccent[1], cfg.customAccent[2], 1.f);
    } else if (cfg.theme == 1) { // AMOLED
        p.bgTop = ImVec4(0, 0, 0, 1);
        p.bgBot = ImVec4(0, 0, 0, 1);
    } else if (cfg.theme == 2) { // Clear (iOS light)
        light = true;
        p.bgTop = ImVec4(0.96f, 0.96f, 0.97f, 1.f);
        p.bgBot = ImVec4(0.89f, 0.89f, 0.93f, 1.f);
        defaultAccent = ImVec4(0.92f, 0.14f, 0.25f, 1.f);
    } else { // Smoked (iOS dark)
        p.bgTop = ImVec4(0.085f, 0.085f, 0.10f, 1.f);
        p.bgBot = ImVec4(0.025f, 0.025f, 0.03f, 1.f);
    }

    ImVec4 accentC = (cfg.accentFromArt && accentFromArtNow) ? accent : defaultAccent;
    if (light && luminance(accentC) > 0.6f) accentC = mix4(accentC, ImVec4(0, 0, 0, 1), 0.35f);

    p.accent = accentC;
    p.light = light;
    p.text = light ? ImVec4(0.06f, 0.06f, 0.08f, 1.f) : ImVec4(0.97f, 0.97f, 0.98f, 1.f);
    p.dim = light ? ImVec4(0.38f, 0.38f, 0.43f, 1.f) : ImVec4(0.60f, 0.60f, 0.66f, 1.f);
    p.panel = light ? ImVec4(1, 1, 1, 0.72f) : ImVec4(1, 1, 1, 0.055f);
    p.panel2 = light ? ImVec4(0, 0, 0, 0.06f) : ImVec4(1, 1, 1, 0.095f);
    p.border = light ? ImVec4(0, 0, 0, 0.08f) : ImVec4(1, 1, 1, 0.085f);
    p.danger = ImVec4(0.98f, 0.30f, 0.30f, 1.f);

    if (specialMode() == 1) {
        // underscores look (mobile parity): black text on white.
        p.light = true;
        p.bgTop = ImVec4(0.97f, 0.97f, 0.98f, 1.f);
        p.bgBot = ImVec4(0.93f, 0.93f, 0.96f, 1.f);
        p.text = ImVec4(0.06f, 0.06f, 0.08f, 1.f);
        p.dim = ImVec4(0.32f, 0.33f, 0.38f, 1.f);
        p.panel = ImVec4(1, 1, 1, 0.50f);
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
    st.ChildRounding = 12.f;
    st.FrameRounding = 10.f;
    st.GrabRounding = 10.f;
    st.PopupRounding = 14.f;
    st.ScrollbarRounding = 8.f;
    st.TabRounding = 10.f;
    st.WindowPadding = ImVec2(0, 0);
    st.FramePadding = ImVec2(12, 7);
    st.ItemSpacing = ImVec2(12, 8);
    st.ItemInnerSpacing = ImVec2(8, 6);
    st.ScrollbarSize = 8.f;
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
    c[ImGuiCol_FrameBgHovered] = pal.light ? ImVec4(0, 0, 0, 0.09f) : ImVec4(1, 1, 1, 0.14f);
    c[ImGuiCol_FrameBgActive] = withA(pal.accent, 0.25f);
    c[ImGuiCol_Button] = pal.light ? ImVec4(0, 0, 0, 0.055f) : ImVec4(1, 1, 1, 0.10f);
    c[ImGuiCol_ButtonHovered] = pal.light ? ImVec4(0, 0, 0, 0.09f) : ImVec4(1, 1, 1, 0.16f);
    c[ImGuiCol_ButtonActive] = pal.light ? ImVec4(0, 0, 0, 0.13f) : ImVec4(1, 1, 1, 0.22f);
    c[ImGuiCol_CheckMark] = pal.accent;
    c[ImGuiCol_SliderGrab] = pal.text;
    c[ImGuiCol_SliderGrabActive] = pal.text;
    c[ImGuiCol_Header] = withA(pal.accent, 0.20f);
    c[ImGuiCol_HeaderHovered] = pal.light ? ImVec4(0, 0, 0, 0.06f) : ImVec4(1, 1, 1, 0.08f);
    c[ImGuiCol_HeaderActive] = pal.light ? ImVec4(0, 0, 0, 0.10f) : ImVec4(1, 1, 1, 0.12f);
    c[ImGuiCol_Separator] = pal.border;
    c[ImGuiCol_Tab] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_TabHovered] = pal.light ? ImVec4(0, 0, 0, 0.06f) : ImVec4(1, 1, 1, 0.08f);
    c[ImGuiCol_TabSelected] = pal.light ? ImVec4(0, 0, 0, 0.10f) : ImVec4(1, 1, 1, 0.12f);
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

    // Let the SFML visualizer peek through only when there is no artwork.
    float baseA = 1.f;
    if (!hasCustom && !hasBlur && mode == 0 && !doItVideoActive()) baseA = pal.light ? 0.84f : 0.72f;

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
        // Mobile Mish bleed: on Now Playing the blurred cover floods the whole
        // window and fades into the controls instead of sitting under a flat scrim.
        bool hero = (tab == 0 && mode == 0 && !doItVideoActive());
        if (hero) {
            drawTextureCover(dl, *blurredTex, size, pal.light ? 0.70f : 0.97f, ImVec4(1, 1, 1, 1));
            if (pal.light) {
                dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(size.x, 100.f),
                    IM_COL32(255, 255, 255, 90), IM_COL32(255, 255, 255, 90),
                    IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 0));
                float y0 = size.y * 0.42f, ym = size.y * 0.68f;
                ImU32 c0 = c32(pal.bgBot, 0.f), c1 = c32(pal.bgBot, 0.50f), c2 = c32(pal.bgBot, 0.84f);
                dl->AddRectFilledMultiColor(ImVec2(0, y0), ImVec2(size.x, ym), c0, c0, c1, c1);
                dl->AddRectFilledMultiColor(ImVec2(0, ym), size, c1, c1, c2, c2);
            } else {
                // Soft dark edges for sidebar / window chrome readability.
                dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(330.f, size.y),
                    IM_COL32(0, 0, 0, 120), IM_COL32(0, 0, 0, 0),
                    IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 120));
                dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(size.x, 110.f),
                    IM_COL32(0, 0, 0, 95), IM_COL32(0, 0, 0, 95),
                    IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
                // Art colour bleeds down through title, seek bar and transport,
                // fading into the theme base at the player bar (mobile parity).
                float y0 = size.y * 0.38f, ym = size.y * 0.66f;
                ImU32 c0 = c32(pal.bgBot, 0.f), c1 = c32(pal.bgBot, 0.46f), c2 = c32(pal.bgBot, 0.84f);
                dl->AddRectFilledMultiColor(ImVec2(0, y0), ImVec2(size.x, ym), c0, c0, c1, c1);
                dl->AddRectFilledMultiColor(ImVec2(0, ym), size, c1, c1, c2, c2);
            }
        } else {
            // Other tabs: calm blurred backdrop so lists stay readable.
            drawTextureCover(dl, *blurredTex, size, pal.light ? 0.62f : 0.70f, ImVec4(1, 1, 1, 1));
            if (pal.light) {
                dl->AddRectFilledMultiColor(ImVec2(0, 0), size,
                    IM_COL32(255, 255, 255, 150), IM_COL32(255, 255, 255, 150),
                    IM_COL32(255, 255, 255, 70), IM_COL32(255, 255, 255, 70));
            } else {
                dl->AddRectFilledMultiColor(ImVec2(0, 0), size,
                    IM_COL32(0, 0, 0, 80), IM_COL32(0, 0, 0, 80),
                    IM_COL32(0, 0, 0, 165), IM_COL32(0, 0, 0, 165));
            }
        }
    }

    if (mode == 5 || doItVideoActive()) drawArtistMode(dl, size);

    // Readability vignette top/bottom.
    bool heroNow = (hasBlur && tab == 0 && mode == 0 && !doItVideoActive());
    int va = pal.light ? 22 : (heroNow ? 40 : 85);
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(size.x, 90.f),
        IM_COL32(0, 0, 0, va), IM_COL32(0, 0, 0, va), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
    dl->AddRectFilledMultiColor(ImVec2(0, size.y - 150.f), size,
        IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
        IM_COL32(0, 0, 0, pal.light ? 18 : (heroNow ? 30 : 105)), IM_COL32(0, 0, 0, pal.light ? 18 : (heroNow ? 30 : 105)));
}

// ---------------------------------------------------------------------------
// UI helpers
// ---------------------------------------------------------------------------
void App::pushBold(float size)
{
    ImGui::PushFont(gUiBoldFont ? gUiBoldFont : nullptr, size);
}

void App::popBold()
{
    ImGui::PopFont();
}

void App::pageTitle(const char* title, const char* subtitle)
{
    pushBold(30.f);
    ImGui::TextUnformatted(title);
    popBold();
    if (subtitle && *subtitle) ImGui::TextColored(pal.dim, "%s", subtitle);
    ImGui::Dummy(ImVec2(0, 12));
}

void App::drawIcon(ImDrawList* dl, int icon, ImVec2 center, float size, ImU32 color)
{
    drawIconShape(dl, icon, center, size, color);
}

bool App::iconButton(const char* id, int icon, float size, bool active, bool primary)
{
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(id, ImVec2(size, size));
    bool hov = ImGui::IsItemHovered();
    bool act = ImGui::IsItemActive();
    if (hov || act) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (hov || act) {
        ImVec4 bgc = pal.light ? ImVec4(0, 0, 0, act ? 0.10f : 0.06f)
                               : ImVec4(1, 1, 1, act ? 0.14f : 0.08f);
        dl->AddCircleFilled(ImVec2(p.x + size * 0.5f, p.y + size * 0.5f), size * 0.46f, c32(bgc), 32);
    }
    ImVec4 col = primary ? pal.text : (active ? pal.accent : mix4(pal.dim, pal.text, 0.60f));
    drawIcon(dl, icon, ImVec2(p.x + size * 0.5f, p.y + size * 0.5f),
             size * (primary ? 0.64f : 0.50f), c32(col));
    return clicked;
}

void App::drawArtRounded(ImDrawList* dl, const sf::Texture& tex, ImVec2 a0, ImVec2 a1,
                         float radius, float alpha)
{
    sf::Vector2u ts = tex.getSize();
    float w = a1.x - a0.x, h = a1.y - a0.y;
    if (ts.x == 0 || ts.y == 0 || w <= 0.f || h <= 0.f) return;
    float scale = std::max(w / (float)ts.x, h / (float)ts.y);
    float uvw = std::min(1.f, w / ((float)ts.x * scale));
    float uvh = std::min(1.f, h / ((float)ts.y * scale));
    ImVec2 uv0(0.5f - uvw * 0.5f, 0.5f - uvh * 0.5f);
    ImVec2 uv1(0.5f + uvw * 0.5f, 0.5f + uvh * 0.5f);
    dl->AddImageRounded(texId(tex), a0, a1, uv0, uv1, c32(ImVec4(1, 1, 1, 1), alpha), radius);
}

void App::drawArtBox(ImDrawList* dl, const Track* tr, ImVec2 a0, ImVec2 a1, float radius)
{
    const sf::Texture* tex = tr ? displayArt(tr) : nullptr;
    if (tex) { drawArtRounded(dl, *tex, a0, a1, radius); return; }
    dl->AddRectFilled(a0, a1, c32(pal.panel2), radius);
    ImVec2 c((a0.x + a1.x) * 0.5f, (a0.y + a1.y) * 0.5f);
    float s = std::min(a1.x - a0.x, a1.y - a0.y) * 0.28f;
    drawIconShape(dl, IC_Library, c, s, c32(withA(pal.dim, 0.65f)));
}

bool App::accentButton(const char* label, bool active, ImVec2 size)
{
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.f);
    bool result;
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, c32(pal.accent));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, c32(mix4(pal.accent, ImVec4(1, 1, 1, 1), 0.12f)));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, c32(mix4(pal.accent, ImVec4(0, 0, 0, 1), 0.12f)));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 0.98f));
        result = ImGui::Button(label, size);
        ImGui::PopStyleColor(4);
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, pal.light ? ImVec4(0, 0, 0, 0.055f) : ImVec4(1, 1, 1, 0.10f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.light ? ImVec4(0, 0, 0, 0.09f) : ImVec4(1, 1, 1, 0.16f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.light ? ImVec4(0, 0, 0, 0.13f) : ImVec4(1, 1, 1, 0.22f));
        ImGui::PushStyleColor(ImGuiCol_Text, pal.text);
        result = ImGui::Button(label, size);
        ImGui::PopStyleColor(4);
    }
    ImGui::PopStyleVar();
    return result;
}

// ---------------------------------------------------------------------------
// Apple-ish custom controls
// ---------------------------------------------------------------------------
bool App::uiToggle(const char* id, bool& v)
{
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = 46.f, h = 26.f;
    bool clicked = ImGui::InvisibleButton(id, ImVec2(w, h));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (clicked) v = !v;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec4 tb = v ? pal.accent : (pal.light ? ImVec4(0, 0, 0, 0.16f) : ImVec4(1, 1, 1, 0.20f));
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), c32(tb), h * 0.5f);
    float kr = h * 0.5f - 2.5f;
    float kx = v ? p.x + w - h * 0.5f : p.x + h * 0.5f;
    dl->AddCircleFilled(ImVec2(kx, p.y + h * 0.5f), kr, IM_COL32(255, 255, 255, 250), 24);
    return clicked;
}

bool App::uiRowToggle(const char* label, bool& v)
{
    ImGui::PushID(label);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    const float h = 42.f;
    bool clicked = ImGui::InvisibleButton("##row", ImVec2(w, h));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* f = ImGui::GetFont();
    std::string txt = ellipsize(f, 15.f, label, w - 76.f);
    dl->AddText(f, 15.f, ImVec2(p.x + 2.f, p.y + (h - 20.f) * 0.5f), c32(pal.text), txt.c_str());
    float sw = 46.f, sh = 26.f;
    ImVec2 tp(p.x + w - sw - 4.f, p.y + (h - sh) * 0.5f);
    ImVec4 tb = v ? pal.accent : (pal.light ? ImVec4(0, 0, 0, 0.16f) : ImVec4(1, 1, 1, 0.20f));
    dl->AddRectFilled(tp, ImVec2(tp.x + sw, tp.y + sh), c32(tb), sh * 0.5f);
    float kr = sh * 0.5f - 2.5f;
    float kx = v ? tp.x + sw - sh * 0.5f : tp.x + sh * 0.5f;
    dl->AddCircleFilled(ImVec2(kx, tp.y + sh * 0.5f), kr, IM_COL32(255, 255, 255, 250), 24);
    dl->AddLine(ImVec2(p.x + 2.f, p.y + h - 0.5f), ImVec2(p.x + w - 2.f, p.y + h - 0.5f), c32(withA(pal.text, 0.07f)), 1.f);
    ImGui::Dummy(ImVec2(w, 0));
    ImGui::PopID();
    if (clicked) { v = !v; return true; }
    return false;
}

bool App::uiSelect(const char* id, int& v, const char* const* items, int count, float width)
{
    if (count <= 0) return false;
    if (width <= 0.f) width = ImGui::GetContentRegionAvail().x;
    ImGui::PushID(id);
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float h = 36.f;
    bool clicked = ImGui::InvisibleButton("##field", ImVec2(width, h));
    bool hov = ImGui::IsItemHovered();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec4 bg = hov ? (pal.light ? ImVec4(0, 0, 0, 0.085f) : ImVec4(1, 1, 1, 0.13f))
                    : (pal.light ? ImVec4(0, 0, 0, 0.055f) : ImVec4(1, 1, 1, 0.085f));
    dl->AddRectFilled(p, ImVec2(p.x + width, p.y + h), c32(bg), 10.f);
    ImFont* f = ImGui::GetFont();
    std::string cur = (v >= 0 && v < count) ? items[v] : "";
    cur = ellipsize(f, 14.f, cur, width - 46.f);
    dl->AddText(f, 14.f, ImVec2(p.x + 14.f, p.y + (h - 19.f) * 0.5f), c32(pal.text), cur.c_str());
    ImVec2 cc(p.x + width - 20.f, p.y + h * 0.5f);
    dl->AddLine(ImVec2(cc.x - 5.f, cc.y - 2.5f), ImVec2(cc.x, cc.y + 2.5f), c32(pal.dim), 1.8f);
    dl->AddLine(ImVec2(cc.x, cc.y + 2.5f), ImVec2(cc.x + 5.f, cc.y - 2.5f), c32(pal.dim), 1.8f);
    bool changed = false;
    if (clicked) ImGui::OpenPopup("##pop");
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 8));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 12.f);
    if (ImGui::BeginPopup("##pop")) {
        const float pw = 232.f, rh = 34.f;
        ImDrawList* pdl = ImGui::GetWindowDrawList();
        ImFont* pf = ImGui::GetFont();
        for (int i = 0; i < count; ++i) {
            ImGui::PushID(i);
            ImVec2 rp = ImGui::GetCursorScreenPos();
            bool hit = ImGui::InvisibleButton("##it", ImVec2(pw, rh));
            bool ih = ImGui::IsItemHovered();
            if (ih) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            bool sel = (i == v);
            if (sel) pdl->AddRectFilled(rp, ImVec2(rp.x + pw, rp.y + rh), c32(withA(pal.accent, 0.22f)), 8.f);
            else if (ih) pdl->AddRectFilled(rp, ImVec2(rp.x + pw, rp.y + rh), c32(withA(pal.text, 0.08f)), 8.f);
            pdl->AddText(pf, 14.f, ImVec2(rp.x + 12.f, rp.y + (rh - 19.f) * 0.5f), c32(pal.text), items[i]);
            if (sel) {
                ImVec2 ck(rp.x + pw - 20.f, rp.y + rh * 0.5f);
                pdl->AddLine(ImVec2(ck.x - 4.f, ck.y), ImVec2(ck.x - 1.f, ck.y + 3.5f), c32(pal.accent), 2.f);
                pdl->AddLine(ImVec2(ck.x - 1.f, ck.y + 3.5f), ImVec2(ck.x + 5.f, ck.y - 3.5f), c32(pal.accent), 2.f);
            }
            ImGui::PopID();
            if (hit) { v = i; changed = true; ImGui::CloseCurrentPopup(); }
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
    ImGui::PopID();
    return changed;
}

bool App::uiRowCombo(const char* label, int& v, const char* const* items, int count)
{
    ImGui::PushID(label);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    const float h = 44.f;
    bool clicked = ImGui::InvisibleButton("##row", ImVec2(w, h));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* f = ImGui::GetFont();
    std::string lab = ellipsize(f, 15.f, label, w * 0.56f);
    dl->AddText(f, 15.f, ImVec2(p.x + 2.f, p.y + (h - 20.f) * 0.5f), c32(pal.text), lab.c_str());
    std::string cur = (v >= 0 && v < count) ? items[v] : "";
    cur = ellipsize(f, 13.5f, cur, w * 0.40f);
    float tw = f->CalcTextSizeA(13.5f, FLT_MAX, 0.f, cur.c_str()).x;
    dl->AddText(f, 13.5f, ImVec2(p.x + w - 22.f - tw, p.y + (h - 19.f) * 0.5f), c32(pal.dim), cur.c_str());
    ImVec2 cc(p.x + w - 9.f, p.y + h * 0.5f);
    dl->AddLine(ImVec2(cc.x - 4.f, cc.y - 2.f), ImVec2(cc.x, cc.y + 2.f), c32(pal.dim), 1.6f);
    dl->AddLine(ImVec2(cc.x, cc.y + 2.f), ImVec2(cc.x + 4.f, cc.y - 2.f), c32(pal.dim), 1.6f);
    dl->AddLine(ImVec2(p.x + 2.f, p.y + h - 0.5f), ImVec2(p.x + w - 2.f, p.y + h - 0.5f), c32(withA(pal.text, 0.07f)), 1.f);
    bool changed = false;
    if (clicked) ImGui::OpenPopup("##pop");
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 8));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 12.f);
    if (ImGui::BeginPopup("##pop")) {
        const float pw = std::min(300.f, std::max(220.f, w - 20.f)), rh = 34.f;
        ImDrawList* pdl = ImGui::GetWindowDrawList();
        ImFont* pf = ImGui::GetFont();
        for (int i = 0; i < count; ++i) {
            ImGui::PushID(i);
            ImVec2 rp = ImGui::GetCursorScreenPos();
            bool hit = ImGui::InvisibleButton("##it", ImVec2(pw, rh));
            bool ih = ImGui::IsItemHovered();
            if (ih) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            bool sel = (i == v);
            if (sel) pdl->AddRectFilled(rp, ImVec2(rp.x + pw, rp.y + rh), c32(withA(pal.accent, 0.22f)), 8.f);
            else if (ih) pdl->AddRectFilled(rp, ImVec2(rp.x + pw, rp.y + rh), c32(withA(pal.text, 0.08f)), 8.f);
            std::string it = ellipsize(pf, 14.f, items[i], pw - 40.f);
            pdl->AddText(pf, 14.f, ImVec2(rp.x + 12.f, rp.y + (rh - 19.f) * 0.5f), c32(pal.text), it.c_str());
            if (sel) {
                ImVec2 ck(rp.x + pw - 20.f, rp.y + rh * 0.5f);
                pdl->AddLine(ImVec2(ck.x - 4.f, ck.y), ImVec2(ck.x - 1.f, ck.y + 3.5f), c32(pal.accent), 2.f);
                pdl->AddLine(ImVec2(ck.x - 1.f, ck.y + 3.5f), ImVec2(ck.x + 5.f, ck.y - 3.5f), c32(pal.accent), 2.f);
            }
            ImGui::PopID();
            if (hit) { v = i; changed = true; ImGui::CloseCurrentPopup(); }
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
    ImGui::PopID();
    return changed;
}

bool App::uiRowSlider(const char* label, float& v, float mn, float mx, const char* fmt)
{
    ImGui::PushID(label);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    if (w < 40.f) { ImGui::PopID(); return false; }
    const float h = 54.f;
    bool active = ImGui::InvisibleButton("##row", ImVec2(w, h));
    if (ImGui::IsItemHovered() || active) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* f = ImGui::GetFont();
    dl->AddText(f, 15.f, ImVec2(p.x + 2.f, p.y + 2.f), c32(pal.text), label);
    char buf[48];
    std::snprintf(buf, sizeof(buf), fmt, v);
    float tw = f->CalcTextSizeA(13.f, FLT_MAX, 0.f, buf).x;
    dl->AddText(f, 13.f, ImVec2(p.x + w - 2.f - tw, p.y + 4.f), c32(pal.dim), buf);
    bool changed = false;
    if (active) {
        float mxp = ImGui::GetIO().MousePos.x;
        float fr = std::max(0.f, std::min(1.f, (mxp - (p.x + 6.f)) / std::max(1.f, w - 12.f)));
        float nv = mn + fr * (mx - mn);
        if (std::fabs(nv - v) > 1e-4f) { v = nv; changed = true; }
    }
    float trackY = p.y + 34.f;
    float trackH = 6.f;
    ImVec2 t0(p.x + 6.f, trackY), t1(p.x + w - 6.f, trackY + trackH);
    dl->AddRectFilled(t0, t1, c32(withA(pal.text, pal.light ? 0.15f : 0.20f)), 3.f);
    float fr = std::max(0.f, std::min(1.f, (v - mn) / std::max(1e-5f, mx - mn)));
    float kx = t0.x + fr * (t1.x - t0.x);
    if (fr > 0.001f) dl->AddRectFilled(t0, ImVec2(std::max(kx, t0.x + trackH), t1.y), c32(withA(pal.text, 0.82f)), 3.f);
    dl->AddCircleFilled(ImVec2(kx, trackY + trackH * 0.5f), (active || ImGui::IsItemHovered()) ? 8.f : 7.f, c32(pal.text), 24);
    dl->AddLine(ImVec2(p.x + 2.f, p.y + h - 0.5f), ImVec2(p.x + w - 2.f, p.y + h - 0.5f), c32(withA(pal.text, 0.07f)), 1.f);
    ImGui::Dummy(ImVec2(w, 0));
    ImGui::PopID();
    return changed;
}

bool App::uiRowColor(const char* label, float col[4])
{
    ImGui::PushID(label);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    const float h = 42.f;
    bool clicked = ImGui::InvisibleButton("##row", ImVec2(w, h));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* f = ImGui::GetFont();
    dl->AddText(f, 15.f, ImVec2(p.x + 2.f, p.y + (h - 20.f) * 0.5f), c32(pal.text), label);
    ImVec2 s0(p.x + w - 50.f, p.y + (h - 26.f) * 0.5f), s1(p.x + w - 4.f, s0.y + 26.f);
    dl->AddRectFilled(s0, s1, c32(ImVec4(col[0], col[1], col[2], 1.f)), 8.f);
    dl->AddRect(s0, s1, c32(withA(pal.text, 0.22f)), 8.f, 0, 1.f);
    dl->AddLine(ImVec2(p.x + 2.f, p.y + h - 0.5f), ImVec2(p.x + w - 2.f, p.y + h - 0.5f), c32(withA(pal.text, 0.07f)), 1.f);
    bool changed = false;
    if (clicked) ImGui::OpenPopup("##cp");
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12, 12));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 14.f);
    if (ImGui::BeginPopup("##cp")) {
        ImGui::SetNextItemWidth(230.f);
        if (ImGui::ColorPicker4("##picker", col,
                ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_NoSidePreview |
                ImGuiColorEditFlags_NoSmallPreview | ImGuiColorEditFlags_NoLabel |
                ImGuiColorEditFlags_NoInputs))
            changed = true;
        ImGui::Dummy(ImVec2(0, 4));
        if (accentButton("done", true, ImVec2(230.f, 34.f))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
    ImGui::PopID();
    return changed;
}

bool App::uiInput(const char* id, std::string& value, size_t maxLen, const char* hint, bool password, float width)
{
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12, 8));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, pal.light ? ImVec4(0, 0, 0, 0.055f) : ImVec4(1, 1, 1, 0.075f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, pal.light ? ImVec4(0, 0, 0, 0.085f) : ImVec4(1, 1, 1, 0.11f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, pal.light ? ImVec4(0, 0, 0, 0.09f) : ImVec4(1, 1, 1, 0.13f));
    ImGui::PushStyleColor(ImGuiCol_Border, c32(withA(pal.text, 0.10f)));
    ImGui::SetNextItemWidth(width > 0.f ? width : -1.f);
    ImGuiInputTextFlags flags = password ? ImGuiInputTextFlags_Password : 0;
    bool ch = inputString(id, value, maxLen, flags, hint);
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(3);
    return ch;
}

bool App::uiRowInput(const char* label, std::string& value, size_t maxLen, const char* hint)
{
    ImGui::PushID(label);
    ImGui::TextColored(pal.dim, "%s", label);
    ImGui::Dummy(ImVec2(0, 1));
    bool ch = uiInput("##in", value, maxLen, hint, false, std::min(420.f, ImGui::GetContentRegionAvail().x));
    ImGui::Dummy(ImVec2(0, 3));
    ImGui::PopID();
    return ch;
}

bool App::uiVSlider(const char* id, float& v, float mn, float mx, float trackH,
                    const char* label, const char* fmt)
{
    ImGui::PushID(id);
    const float w = 46.f;
    ImGui::BeginGroup();
    char buf[32];
    std::snprintf(buf, sizeof(buf), fmt, v);
    ImFont* f = ImGui::GetFont();
    float tw = f ? f->CalcTextSizeA(11.f, FLT_MAX, 0.f, buf).x : 20.f;
    ImGui::PushStyleColor(ImGuiCol_Text, pal.dim);
    ImGui::PushFont(nullptr, 11.f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (w - tw) * 0.5f);
    ImGui::TextUnformatted(buf);
    ImGui::PopFont();
    ImGui::PopStyleColor();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (w - 30.f) * 0.5f);
    float before = v;
    bool active = ImGui::InvisibleButton("##track", ImVec2(30.f, trackH));
    ImVec2 rmin = ImGui::GetItemRectMin(), rmax = ImGui::GetItemRectMax();
    bool hov = ImGui::IsItemHovered();
    if (active) {
        float my = ImGui::GetIO().MousePos.y;
        float fr = std::max(0.f, std::min(1.f, 1.f - (my - rmin.y) / std::max(1.f, rmax.y - rmin.y)));
        v = mn + fr * (mx - mn);
    }
    if (active || hov) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float cx = (rmin.x + rmax.x) * 0.5f;
    float trackTop = rmin.y + 8.f, trackBot = rmax.y - 8.f;
    dl->AddRectFilled(ImVec2(cx - 3.f, trackTop), ImVec2(cx + 3.f, trackBot), c32(withA(pal.text, pal.light ? 0.16f : 0.22f)), 3.f);
    float frac = std::max(0.f, std::min(1.f, (v - mn) / std::max(1e-5f, mx - mn)));
    float ky = trackBot - (trackBot - trackTop) * frac;
    float zeroFrac = (mn < 0.f && mx > 0.f) ? (0.f - mn) / (mx - mn) : 0.f;
    float zy = trackBot - (trackBot - trackTop) * zeroFrac;
    if (std::fabs(ky - zy) > 0.5f)
        dl->AddRectFilled(ImVec2(cx - 3.f, std::min(ky, zy)), ImVec2(cx + 3.f, std::max(ky, zy)), c32(withA(pal.text, 0.80f)), 3.f);
    dl->AddCircleFilled(ImVec2(cx, ky), (active || hov) ? 8.f : 6.5f, c32(pal.text), 24);
    float lw = f ? f->CalcTextSizeA(11.f, FLT_MAX, 0.f, label).x : 20.f;
    ImVec2 lp = ImGui::GetCursorScreenPos();
    dl->AddText(f, 11.f, ImVec2(rmin.x + (30.f - lw) * 0.5f, lp.y + 4.f), c32(pal.dim), label);
    ImGui::Dummy(ImVec2(30.f, 18.f));
    ImGui::EndGroup();
    ImGui::PopID();
    return std::fabs(v - before) > 1e-5f;
}

void App::drawProgressBar(ImVec2 size, float frac, const char* overlay)
{
    if (size.x <= 0.f) size.x = ImGui::GetContentRegionAvail().x;
    if (size.y <= 0.f) size.y = 22.f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(size);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + size.x, p.y + size.y), c32(withA(pal.text, pal.light ? 0.10f : 0.14f)), size.y * 0.5f);
    frac = std::max(0.f, std::min(1.f, frac));
    if (frac > 0.002f)
        dl->AddRectFilled(p, ImVec2(p.x + std::max(size.y, size.x * frac), p.y + size.y), c32(pal.accent), size.y * 0.5f);
    if (overlay && *overlay) {
        ImFont* f = ImGui::GetFont();
        ImVec2 ts = f->CalcTextSizeA(11.5f, FLT_MAX, 0.f, overlay);
        dl->AddText(f, 11.5f, ImVec2(p.x + (size.x - ts.x) * 0.5f, p.y + (size.y - ts.y) * 0.5f), IM_COL32(255, 255, 255, 240), overlay);
    }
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
    ImGui::Dummy(ImVec2(0, 10));
    pushBold(16.f);
    ImGui::TextColored(pal.text, "%s", title);
    popBold();
    ImGui::Dummy(ImVec2(0, 3));
}

void App::drawTransport(float height)
{
    (void)height;
    const float sideS = 38.f, playS = 52.f, gap = 10.f;
    float total = sideS * 4.f + playS + gap * 4.f;
    float avail = ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (avail - total) * 0.5f));

    if (iconButton("##tr_shuf", IC_Shuffle, sideS, shuffleOn)) toggleShuffle();
    ImGui::SameLine(0, gap);
    if (iconButton("##tr_prev", IC_Prev, sideS)) prevTrack();
    ImGui::SameLine(0, gap);
    if (iconButton("##tr_play", isPlayingNow() ? IC_Pause : IC_Play, playS, false, true)) togglePlayPause();
    ImGui::SameLine(0, gap);
    if (iconButton("##tr_next", IC_Next, sideS)) nextTrack();
    ImGui::SameLine(0, gap);
    if (iconButton("##tr_rep", repeatMode == 2 ? IC_RepeatOne : IC_Repeat, sideS, repeatMode != 0)) toggleRepeat();
}

void App::drawAppleSeek(const char* id, float frac, float height)
{
    float w = ImGui::GetContentRegionAvail().x;
    if (w < 20.f) return;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton(id, ImVec2(w, height));
    const bool active = ImGui::IsItemActive();
    if (ImGui::IsItemActivated()) {
        scrubbing = true;
        scrubFraction = frac;
    }
    if (active) {
        float mx = ImGui::GetIO().MousePos.x;
        scrubFraction = std::max(0.f, std::min(1.f, (mx - p.x) / w));
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    }
    if (scrubbing && ImGui::IsItemDeactivated()) {
        scrubbing = false;
        float f = std::max(0.f, std::min(0.999f, scrubFraction));
        seekFraction(f);
        scrubFraction = f;
    }
    const float shown = scrubbing ? scrubFraction : frac;
    const bool hov = ImGui::IsItemHovered();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float cy = p.y + height - 9.f;
    float x0 = p.x, x1 = p.x + w;
    float kn = p.x + shown * w;
    ImU32 trackCol = c32(withA(pal.text, pal.light ? 0.16f : 0.22f));
    ImU32 fillCol = c32(withA(pal.text, 0.86f));

    // Apple-style timeline base line
    dl->AddRectFilled(ImVec2(x0, cy - 1.5f), ImVec2(x1, cy + 1.5f), trackCol, 1.5f);
    if (shown > 0.001f) dl->AddRectFilled(ImVec2(x0, cy - 1.5f), ImVec2(kn, cy + 1.5f), fillCol, 1.5f);

    // live spectrum bars (mobile MishSpectrumAnalyzer port) growing off the timeline
    const std::vector<float>& spec = (scrubbing && !frozenSpectrum.empty()) ? frozenSpectrum : spectrumBands;
    const int bars = 72;
    const float gap = 2.f;
    const float barW = std::max(1.f, (w - gap * (float)(bars - 1)) / (float)bars);
    const float maxBarH = std::max(4.f, height - 16.f);
    const int specN = (int)spec.size();
    if (specN > 0) {
        ImU32 playedCol = c32(withA(pal.text, 0.82f));
        ImU32 restCol = c32(withA(pal.text, pal.light ? 0.20f : 0.28f));
        for (int i = 0; i < bars; ++i) {
            int src = (int)(((long long)i * specN) / bars);
            src = std::max(0, std::min(specN - 1, src));
            float m = std::max(0.f, std::min(1.f, spec[(size_t)src]));
            if (m < 0.015f) continue;
            float bh = 2.f + m * maxBarH;
            float bx = x0 + (float)i * (barW + gap);
            bool played = (bx + barW * 0.5f) <= kn;
            dl->AddRectFilled(ImVec2(bx, cy - bh), ImVec2(bx + barW, cy + 1.f), played ? playedCol : restCol, barW * 0.5f);
        }
    }

    float kr = (hov || active) ? 8.f : 6.5f;
    dl->AddCircleFilled(ImVec2(kn, cy), kr + 1.2f, IM_COL32(0, 0, 0, 60), 24);
    dl->AddCircleFilled(ImVec2(kn, cy), kr, c32(pal.text), 24);
}

void App::drawVolumeSlider(float width)
{
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float iconW = 28.f;
    ImGui::InvisibleButton("##vol_slider", ImVec2(width, 24.f));
    bool active = ImGui::IsItemActive();
    bool hov = ImGui::IsItemHovered();
    if (active) {
        float x0 = p.x + iconW, x1 = p.x + width;
        float f = std::max(0.f, std::min(1.f, (ImGui::GetIO().MousePos.x - x0) / std::max(1.f, x1 - x0)));
        cfg.volume = f * 100.f;
        dirty = true;
    }
    if (hov || active) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float cy = p.y + 12.f;
    drawIconShape(dl, IC_Volume, ImVec2(p.x + 10.f, cy), 16.f, c32(pal.dim));
    float x0 = p.x + iconW, x1 = p.x + width;
    float f = std::max(0.f, std::min(1.f, cfg.volume / 100.f));
    dl->AddRectFilled(ImVec2(x0, cy - 3.f), ImVec2(x1, cy + 3.f), c32(withA(pal.text, pal.light ? 0.16f : 0.22f)), 3.f);
    if (f > 0.001f)
        dl->AddRectFilled(ImVec2(x0, cy - 3.f), ImVec2(x0 + (x1 - x0) * f, cy + 3.f), c32(withA(pal.text, 0.82f)), 3.f);
    float kx = x0 + (x1 - x0) * f;
    dl->AddCircleFilled(ImVec2(kx, cy), (hov || active) ? 7.f : 5.5f, c32(pal.text), 20);
}

void App::drawNowPlayingInfo(const Track* tr)
{
    if (!tr) return;
    pushBold(26.f);
    centeredText(tr->title, 0.f);
    popBold();
    ImGui::Dummy(ImVec2(0, 2));
    centeredText(tr->artist, 17.f, &pal.accent);
    if (!tr->album.empty() && lowerAscii(tr->album) != "unknown album") {
        ImGui::Dummy(ImVec2(0, 1));
        centeredText(tr->album, 12.5f, &pal.dim);
    }
}

void App::drawNowPlayingControls(float dur)
{
    float off = displayOffset();
    float frac = dur > 0.f ? std::max(0.f, std::min(1.f, off / dur)) : 0.f;
    drawAppleSeek("##np_seek", frac, 42.f);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 tp = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    std::string cur = fmtClock(off);
    std::string rem = "-" + fmtClock(std::max(0.f, dur - off));
    ImFont* f = ImGui::GetFont();
    float fw = f ? f->CalcTextSizeA(11.5f, FLT_MAX, 0.f, rem.c_str()).x : 40.f;
    dl->AddText(f, 11.5f, tp, c32(pal.dim), cur.c_str());
    dl->AddText(f, 11.5f, ImVec2(tp.x + w - fw, tp.y), c32(pal.dim), rem.c_str());
    ImGui::Dummy(ImVec2(w, 18.f));

    ImGui::Dummy(ImVec2(0, 8));
    drawTransport(40.f);
    ImGui::Dummy(ImVec2(0, 14));

    float vw = 280.f;
    float avail = ImGui::GetContentRegionAvail().x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (avail - vw) * 0.5f));
    drawVolumeSlider(vw);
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
// Intro / setup wizard (Apple shell)
// ---------------------------------------------------------------------------
static std::vector<std::string> wrapSetupLines(ImFont* f, float px, const std::string& text, float maxW)
{
    std::vector<std::string> lines;
    if (!f) { lines.push_back(text); return lines; }
    std::string cur;
    size_t i = 0;
    while (i < text.size()) {
        size_t j = text.find(' ', i);
        std::string word = text.substr(i, j == std::string::npos ? std::string::npos : j - i);
        std::string trial = cur.empty() ? word : cur + " " + word;
        if (!cur.empty() && f->CalcTextSizeA(px, FLT_MAX, 0.f, trial.c_str()).x > maxW) {
            lines.push_back(cur);
            cur = word;
        } else {
            cur = trial;
        }
        if (j == std::string::npos) break;
        i = j + 1;
    }
    if (!cur.empty()) lines.push_back(cur);
    return lines;
}

static void drawSetupGlow(ImDrawList* dl, ImVec2 c, float r, const ImVec4& col, float alpha)
{
    const int layers = 40;
    float a0 = 1.f - std::pow(std::max(0.02f, 1.f - alpha), 1.f / (float)layers);
    for (int i = 0; i < layers; ++i) {
        float k = 1.f - (float)i * 0.0185f;
        dl->AddCircleFilled(c, r * k, c32(col, a0), 72);
    }
}

static void drawSetupBackdrop(ImDrawList* dl, ImVec2 size, bool light)
{
    ImU32 top = c32(light ? ImVec4(0.975f, 0.975f, 0.98f, 1.f) : ImVec4(0.10f, 0.10f, 0.115f, 1.f));
    ImU32 bot = c32(light ? ImVec4(0.855f, 0.86f, 0.885f, 1.f) : ImVec4(0.022f, 0.022f, 0.028f, 1.f));
    dl->AddRectFilledMultiColor(ImVec2(0, 0), size, top, top, bot, bot);
    // White-on-black stage: soft monochrome sheen only, no colour washes.
    drawSetupGlow(dl, ImVec2(size.x * 0.50f, size.y * -0.04f), size.x * 0.62f, ImVec4(1, 1, 1, 1), light ? 0.55f : 0.11f);
    drawSetupGlow(dl, ImVec2(size.x * 0.86f, size.y * 0.98f), size.x * 0.42f, ImVec4(0, 0, 0, 1), light ? 0.06f : 0.32f);
}

// The real mish mark (assets/mishicon.png): a black tile with the white rotated
// mish logo. Stays monochrome so it works on both light and dark themes.
static const sf::Texture* mishLogoTexture()
{
    static std::shared_ptr<sf::Texture> tex;
    static bool tried = false;
    if (!tried) {
        tried = true;
        std::vector<std::string> cands = {
            "assets/mishicon.png", "../assets/mishicon.png", "../../assets/mishicon.png", "mishicon.png"
        };
        std::string exe = executableDir();
        if (!exe.empty()) {
            cands.push_back(exe + "/assets/mishicon.png");
            cands.push_back(exe + "/../assets/mishicon.png");
            cands.push_back(exe + "/../../assets/mishicon.png");
        }
        for (const std::string& p : cands) {
            std::error_code ec;
            if (!std::filesystem::exists(std::filesystem::path(p), ec)) continue;
            auto t = std::make_shared<sf::Texture>();
            if (t->loadFromFile(p)) { tex = t; break; }
        }
    }
    return tex.get();
}

static void drawMishLogo(ImDrawList* dl, ImVec2 c, float s, float alpha = 1.f)
{
    const float r = s * 0.235f;
    ImVec2 a0(c.x - s * 0.5f, c.y - s * 0.5f), a1(c.x + s * 0.5f, c.y + s * 0.5f);
    dl->AddRectFilled(ImVec2(a0.x + s * 0.02f, a0.y + s * 0.07f), ImVec2(a1.x + s * 0.02f, a1.y + s * 0.085f),
                      IM_COL32(0, 0, 0, (int)(110 * alpha)), r);
    if (const sf::Texture* tex = mishLogoTexture()) {
        dl->AddImageRounded(texId(*tex), a0, a1, ImVec2(0, 0), ImVec2(1, 1),
                            IM_COL32(255, 255, 255, (int)(255 * alpha)), r);
    } else {
        // Fallback if the asset is missing: black tile with a white "m".
        dl->AddRectFilled(a0, a1, IM_COL32(10, 10, 13, (int)(255 * alpha)), r);
        ImFont* f = gUiLogoFont ? gUiLogoFont : (gUiBoldFont ? gUiBoldFont : ImGui::GetFont());
        if (f) {
            ImVec2 ts = f->CalcTextSizeA(s * 0.56f, FLT_MAX, 0.f, "m");
            dl->AddText(f, s * 0.56f, ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.52f),
                        IM_COL32(255, 255, 255, (int)(248 * alpha)), "m");
        }
    }
    // Hairline edge so the black tile still reads on a dark card.
    dl->AddRect(a0, a1, IM_COL32(255, 255, 255, (int)(38 * alpha)), r, 0, std::max(1.f, s * 0.012f));
}

static void drawSetupFolderGlyph(ImDrawList* dl, ImVec2 c, float s, ImU32 col)
{
    float w = s * 0.92f, h = s * 0.66f;
    ImVec2 a0(c.x - w * 0.5f, c.y - h * 0.5f + s * 0.08f);
    dl->AddRectFilled(ImVec2(a0.x, a0.y - s * 0.15f), ImVec2(a0.x + w * 0.44f, a0.y + s * 0.09f), col, s * 0.08f);
    dl->AddRectFilled(a0, ImVec2(a0.x + w, a0.y + h), col, s * 0.10f);
}

// glyph: -1 folder, otherwise a UiIcon id.
static void drawSetupTile(ImDrawList* dl, ImVec2 c, float s, int glyph, float alpha = 1.f)
{
    const float r = s * 0.235f;
    ImVec2 a0(c.x - s * 0.5f, c.y - s * 0.5f), a1(c.x + s * 0.5f, c.y + s * 0.5f);
    dl->AddRectFilled(ImVec2(a0.x + s * 0.015f, a0.y + s * 0.06f), ImVec2(a1.x + s * 0.015f, a1.y + s * 0.075f),
                      IM_COL32(0, 0, 0, (int)(60 * alpha)), r);
    dl->AddRectFilled(a0, a1, IM_COL32(10, 10, 13, (int)(255 * alpha)), r);
    dl->AddRectFilled(ImVec2(a0.x + s * 0.06f, a0.y + s * 0.04f), ImVec2(a1.x - s * 0.06f, a0.y + s * 0.34f),
                      IM_COL32(255, 255, 255, (int)(20 * alpha)), r * 0.7f);
    ImU32 glyphCol = IM_COL32(255, 255, 255, (int)(248 * alpha));
    if (glyph < 0) drawSetupFolderGlyph(dl, ImVec2(c.x, c.y + s * 0.02f), s * 0.50f, glyphCol);
    else drawIconShape(dl, glyph, c, s * 0.52f, glyphCol);
    dl->AddRect(a0, a1, IM_COL32(255, 255, 255, (int)(38 * alpha)), r, 0, std::max(1.f, s * 0.012f));
}

static bool applePillButton(const Pal& pal, const char* id, const char* label, ImVec2 size, bool primary,
                            bool enabled = true, float alpha = 1.f, float fontSize = 14.5f)
{
    ImGui::PushID(id);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton("##pill", size);
    bool hov = enabled && ImGui::IsItemHovered();
    bool act = enabled && ImGui::IsItemActive();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float rad = 11.f;
    ImVec2 a1(p.x + size.x, p.y + size.y);
    float a = enabled ? alpha : alpha * 0.42f;
    if (primary) {
        ImVec4 base = enabled ? pal.accent : mix4(pal.accent, pal.bgBot, 0.45f);
        ImVec4 col = act ? mix4(base, ImVec4(0, 0, 0, 1), 0.10f)
                         : (hov ? mix4(base, ImVec4(1, 1, 1, 1), 0.12f) : base);
        if (enabled)
            dl->AddRectFilled(ImVec2(p.x, p.y + 2.f), ImVec2(a1.x, a1.y + 2.f), IM_COL32(0, 0, 0, 42), rad);
        dl->AddRectFilled(p, a1, c32(col, a), rad);
        dl->AddRectFilled(p, ImVec2(a1.x, p.y + size.y * 0.48f), IM_COL32(255, 255, 255, (int)(20 * a)), rad, ImDrawFlags_RoundCornersTop);
    } else {
        ImVec4 base = pal.light ? ImVec4(0, 0, 0, 0.06f) : ImVec4(1, 1, 1, 0.10f);
        ImVec4 col = act ? (pal.light ? ImVec4(0, 0, 0, 0.13f) : ImVec4(1, 1, 1, 0.20f))
                         : (hov ? (pal.light ? ImVec4(0, 0, 0, 0.09f) : ImVec4(1, 1, 1, 0.15f)) : base);
        dl->AddRectFilled(p, a1, c32(col, a), rad);
        dl->AddRect(p, a1, c32(withA(pal.text, 0.10f), a), rad, 0, 1.f);
    }
    ImFont* f = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    if (!f) f = ImGui::GetFont();
    ImVec2 ts = f->CalcTextSizeA(fontSize, FLT_MAX, 0.f, label);
    ImU32 tc = primary ? IM_COL32(255, 255, 255, (int)(248 * a)) : c32(pal.text, a);
    dl->AddText(f, fontSize, ImVec2(p.x + (size.x - ts.x) * 0.5f, p.y + (size.y - ts.y) * 0.5f - 0.5f), tc, label);
    ImGui::PopID();
    return clicked && enabled;
}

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
    drawSetupBackdrop(dl, disp, false);
    dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, 70));

    float t = introClock.getElapsedTime().asSeconds();
    float alpha = t < 0.6f ? std::min(1.f, t / 0.6f) : (t > 2.2f ? std::max(0.f, 1.f - (t - 2.2f) / 0.6f) : 1.f);
    const float cx = disp.x * 0.5f, cy = disp.y * 0.5f;
    ImFont* bf = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* lf = gUiLogoFont ? gUiLogoFont : bf;
    ImFont* rf = ImGui::GetFont();

    drawSetupGlow(dl, ImVec2(cx, cy - 86.f), 180.f, ImVec4(1, 1, 1, 1), 0.14f * alpha);
    drawMishLogo(dl, ImVec2(cx, cy - 86.f), 120.f, alpha);

    std::string title = "mish";
    float tw = lf->CalcTextSizeA(58.f, FLT_MAX, 0.f, title.c_str()).x;
    dl->AddText(lf, 58.f, ImVec2(cx - tw * 0.5f, cy + 2.f), IM_COL32(255, 255, 255, (int)(248 * alpha)), title.c_str());
    std::string tag = "a love letter to the 2000s";
    float gw = rf->CalcTextSizeA(15.f, FLT_MAX, 0.f, tag.c_str()).x;
    dl->AddText(rf, 15.f, ImVec2(cx - gw * 0.5f, cy + 72.f), IM_COL32(255, 255, 255, (int)(140 * alpha)), tag.c_str());

    const float pw = 180.f, ph = 4.f;
    ImVec2 p0(cx - pw * 0.5f, cy + 120.f), p1(cx + pw * 0.5f, cy + 120.f + ph);
    dl->AddRectFilled(p0, p1, IM_COL32(255, 255, 255, (int)(38 * alpha)), ph * 0.5f);
    float prog = std::max(0.f, std::min(1.f, t / 2.9f));
    if (prog > 0.002f)
        dl->AddRectFilled(p0, ImVec2(p0.x + std::max(ph, pw * prog), p1.y),
                          c32(mix4(pal.accent, ImVec4(1, 1, 1, 1), 0.18f), alpha), ph * 0.5f);

    ImVec2 bsize(88.f, 32.f);
    ImGui::SetCursorScreenPos(ImVec2(cx - bsize.x * 0.5f, cy + 150.f));
    bool skip = applePillButton(pal, "intro_skip", "Skip", bsize, false, true, alpha, 13.f);
    if (skip || t > 2.9f) {
        cfg.introSeen = true;
        app::saveConfig(cfg);
        dirty = false;
    }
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
    const bool light = pal.light;
    drawSetupBackdrop(dl, disp, light);

    const int totalSteps = 4;
    const int step = std::max(0, std::min(totalSteps - 1, setupStep));
    const float cardW = std::min(760.f, disp.x - 64.f);
    const float cardH = std::min(580.f, disp.y - 56.f);
    ImVec2 c0((disp.x - cardW) * 0.5f, (disp.y - cardH) * 0.5f);
    ImVec2 c1(c0.x + cardW, c0.y + cardH);

    // Soft drop shadow + frosted card.
    for (int i = 3; i >= 1; --i) {
        float o = (float)i * 6.f;
        dl->AddRectFilled(ImVec2(c0.x - o * 0.5f, c0.y + o * 0.55f), ImVec2(c1.x + o * 0.5f, c1.y + o * 0.9f),
                          IM_COL32(0, 0, 0, light ? 8 : 14), 30.f + o);
    }
    if (light) {
        dl->AddRectFilled(c0, c1, IM_COL32(255, 255, 255, 214), 26.f);
        dl->AddRect(c0, c1, c32(withA(pal.text, 0.08f)), 26.f, 0, 1.f);
        dl->AddRectFilled(ImVec2(c0.x + 14.f, c0.y + 1.f), ImVec2(c1.x - 14.f, c0.y + 2.f), IM_COL32(255, 255, 255, 240), 1.f);
    } else {
        dl->AddRectFilled(c0, c1, IM_COL32(22, 22, 27, 232), 26.f);
        dl->AddRectFilled(c0, ImVec2(c1.x, c0.y + cardH * 0.45f), IM_COL32(255, 255, 255, 9), 26.f, ImDrawFlags_RoundCornersTop);
        dl->AddRect(c0, c1, IM_COL32(255, 255, 255, 26), 26.f, 0, 1.f);
        dl->AddRectFilled(ImVec2(c0.x + 20.f, c0.y + 1.f), ImVec2(c1.x - 20.f, c0.y + 2.f), IM_COL32(255, 255, 255, 26), 1.f);
    }

    ImFont* bf = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* lf = gUiLogoFont ? gUiLogoFont : bf;
    ImFont* rf = ImGui::GetFont();
    const float cx = c0.x + cardW * 0.5f;
    const float x0 = c0.x + 56.f;
    const float cw = cardW - 112.f;
    const float contentTop = c0.y + 100.f;

    // Card header: app mark on the left, step count on the right.
    drawMishLogo(dl, ImVec2(c0.x + 45.f, c0.y + 41.f), 26.f);
    dl->AddText(lf, 18.f, ImVec2(c0.x + 65.f, c0.y + 31.f), c32(pal.text), "mish");
    {
        std::string stepLabel = "Step " + std::to_string(step + 1) + " of " + std::to_string(totalSteps);
        float slw = rf->CalcTextSizeA(12.f, FLT_MAX, 0.f, stepLabel.c_str()).x;
        dl->AddText(rf, 12.f, ImVec2(c1.x - 34.f - slw, c0.y + 34.f), c32(pal.dim), stepLabel.c_str());
    }
    {
        const float segW = 46.f, segH = 5.f, gap = 8.f;
        float totalW = totalSteps * segW + (totalSteps - 1) * gap;
        float sx = c0.x + (cardW - totalW) * 0.5f, sy = c0.y + 68.f;
        for (int i = 0; i < totalSteps; ++i) {
            ImVec2 s0(sx + i * (segW + gap), sy), s1(s0.x + segW, sy + segH);
            ImVec4 col = i <= step ? pal.accent : withA(pal.text, light ? 0.12f : 0.16f);
            dl->AddRectFilled(s0, s1, c32(col), segH * 0.5f);
        }
    }

    auto drawCentered = [&](float y, ImFont* f, float px, const std::string& s, ImU32 col) {
        float w = f->CalcTextSizeA(px, FLT_MAX, 0.f, s.c_str()).x;
        dl->AddText(f, px, ImVec2(c0.x + (cardW - w) * 0.5f, y), col, s.c_str());
    };
    auto wrapCentered = [&](float& y, float px, const std::string& text, ImU32 col, float maxW) {
        for (const std::string& line : wrapSetupLines(rf, px, text, maxW)) {
            float w = rf->CalcTextSizeA(px, FLT_MAX, 0.f, line.c_str()).x;
            dl->AddText(rf, px, ImVec2(c0.x + (cardW - w) * 0.5f, y), col, line.c_str());
            y += px + 7.f;
        }
    };

    std::string folderName;
    if (!setupPath.empty()) {
        folderName = std::filesystem::path(setupPath).filename().string();
        if (folderName.empty()) folderName = setupPath;
    }

    bool primaryClicked = false;
    bool primaryEnabled = true;
    bool goBack = false;
    float y = contentTop;

    if (step == 0) {
        drawMishLogo(dl, ImVec2(cx, y + 48.f), 96.f);
        y += 104.f;
        drawCentered(y, bf, 30.f, "Welcome to Mish", c32(pal.text));
        y += 40.f;
        wrapCentered(y, 14.5f, "A beautifully simple music player for your desktop. Let's get you set up.", c32(pal.dim), cardW - 190.f);
        y += 16.f;
        struct Feat { int icon; const char* text; };
        const Feat feats[3] = {
            { IC_PlayCircle, "Your music, beautifully organized" },
            { IC_FX, "EQ, lyrics and Last.fm built in" },
            { IC_Settings, "Pick your layout, theme and accent" }
        };
        const float fw = std::min(430.f, cw), rowH = 38.f;
        float fx0 = c0.x + (cardW - fw) * 0.5f;
        float fh = rowH * 3.f + 10.f;
        ImVec2 f0(fx0, y), f1(fx0 + fw, y + fh);
        dl->AddRectFilled(f0, f1, c32(withA(pal.text, light ? 0.045f : 0.055f)), 16.f);
        dl->AddRect(f0, f1, c32(withA(pal.text, 0.07f)), 16.f, 0, 1.f);
        for (int i = 0; i < 3; ++i) {
            float ry = f0.y + 5.f + (float)i * rowH;
            drawIconShape(dl, feats[i].icon, ImVec2(f0.x + 30.f, ry + rowH * 0.5f), 18.f, c32(withA(pal.text, 0.85f)));
            dl->AddText(rf, 14.f, ImVec2(f0.x + 54.f, ry + (rowH - 19.f) * 0.5f), c32(pal.text), feats[i].text);
            if (i < 2)
                dl->AddLine(ImVec2(f0.x + 54.f, ry + rowH - 0.5f), ImVec2(f1.x - 16.f, ry + rowH - 0.5f),
                            c32(withA(pal.text, 0.07f)), 1.f);
        }
    } else if (step == 1) {
        drawSetupTile(dl, ImVec2(cx, y + 34.f), 68.f, -1);
        y += 76.f;
        drawCentered(y, bf, 28.f, "Where's your music?", c32(pal.text));
        y += 38.f;
        wrapCentered(y, 14.f, "Choose the folder that holds your songs (mp3, ogg, wav, flac). Subfolders are scanned too.", c32(pal.dim), cardW - 170.f);
        y += 16.f;

        const float rowH = 84.f;
        ImVec2 r0(x0, y), r1(x0 + cw, y + rowH);
        ImGui::SetCursorScreenPos(r0);
        bool clickRow = ImGui::InvisibleButton("##folder_hit", ImVec2(cw - 144.f, rowH));
        bool hoverRow = ImGui::IsItemHovered();
        if (hoverRow) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        dl->AddRectFilled(r0, r1, c32(withA(pal.text, light ? 0.04f : 0.055f)), 16.f);
        dl->AddRect(r0, r1, c32(withA(pal.text, hoverRow ? 0.14f : 0.08f)), 16.f, 0, 1.f);
        drawSetupTile(dl, ImVec2(r0.x + 48.f, r0.y + rowH * 0.5f), 48.f, -1);
        std::string title = setupPath.empty() ? "No folder selected" : ellipsize(bf, 15.f, folderName, cw - 86.f - 140.f);
        std::string sub = setupPath.empty() ? "Pick a folder to get started" : ellipsize(rf, 12.f, setupPath, cw - 86.f - 140.f);
        dl->AddText(rf, 12.f, ImVec2(r0.x + 86.f, r0.y + 20.f), c32(pal.dim), "Music folder");
        dl->AddText(bf, 15.f, ImVec2(r0.x + 86.f, r0.y + 36.f), c32(pal.text), title.c_str());
        dl->AddText(rf, 12.f, ImVec2(r0.x + 86.f, r0.y + 58.f), c32(pal.dim), sub.c_str());

        ImVec2 bsz(112.f, 36.f);
        ImGui::SetCursorScreenPos(ImVec2(r1.x - bsz.x - 18.f, r0.y + (rowH - bsz.y) * 0.5f));
        bool doBrowse = clickRow;
        if (applePillButton(pal, "setup_browse", setupPath.empty() ? "Choose..." : "Change...", bsz, false, true, 1.f, 13.5f))
            doBrowse = true;
        if (doBrowse) {
            std::string chosen = openFolderDialog();
            if (!chosen.empty()) { setupPath = chosen; setupError.clear(); }
        }
        y += rowH + 14.f;

        if (!setupError.empty()) {
            ImVec2 e0(x0, y), e1(x0 + cw, y + 40.f);
            dl->AddRectFilled(e0, e1, c32(withA(pal.danger, 0.13f)), 12.f);
            dl->AddRect(e0, e1, c32(withA(pal.danger, 0.35f)), 12.f, 0, 1.f);
            ImVec2 ec(e0.x + 24.f, e0.y + 20.f);
            dl->AddCircle(ec, 8.f, c32(pal.danger), 20, 1.8f);
            dl->AddLine(ImVec2(ec.x, ec.y - 4.f), ImVec2(ec.x, ec.y + 1.f), c32(pal.danger), 1.8f);
            dl->AddCircleFilled(ImVec2(ec.x, ec.y + 4.2f), 1.2f, c32(pal.danger), 8);
            dl->AddText(rf, 13.f, ImVec2(e0.x + 42.f, e0.y + 11.f), c32(pal.danger),
                        ellipsize(rf, 13.f, setupError, cw - 66.f).c_str());
        }
        primaryEnabled = !setupPath.empty();
    } else if (step == 2) {
        std::string trimmed = trimStr(cfg.mishName);
        std::string initial = "m";
        if (!trimmed.empty()) initial = std::string(1, (char)std::toupper((unsigned char)trimmed[0]));
        ImVec2 ac(cx, y + 36.f);
        dl->AddCircleFilled(ImVec2(ac.x, ac.y + 3.f), 37.f, IM_COL32(0, 0, 0, 55), 48);
        dl->AddCircleFilled(ac, 36.f, IM_COL32(10, 10, 13, 255), 48);
        dl->AddCircle(ac, 36.f, IM_COL32(255, 255, 255, 42), 48, 1.f);
        float iw = bf->CalcTextSizeA(32.f, FLT_MAX, 0.f, initial.c_str()).x;
        dl->AddText(bf, 32.f, ImVec2(ac.x - iw * 0.5f - 1.f, ac.y - 18.f), IM_COL32(255, 255, 255, 245), initial.c_str());
        y += 82.f;
        drawCentered(y, bf, 28.f, "Make it yours", c32(pal.text));
        y += 38.f;
        wrapCentered(y, 14.f, "Tell us what to call you. This is just for the greeting and your Mish ID on this device.", c32(pal.dim), cardW - 170.f);
        y += 14.f;

        const float fw = std::min(420.f, cw - 20.f);
        const float fx = c0.x + (cardW - fw) * 0.5f;
        dl->AddText(bf, 13.f, ImVec2(fx, y), c32(pal.dim), "Your name");
        y += 22.f;
        ImGui::SetCursorScreenPos(ImVec2(fx, y));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(14, 12));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.f);
        ImGui::PushStyleColor(ImGuiCol_FrameBg, light ? ImVec4(1, 1, 1, 0.90f) : ImVec4(1, 1, 1, 0.075f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, light ? ImVec4(1, 1, 1, 1.f) : ImVec4(1, 1, 1, 0.11f));
        ImGui::PushStyleColor(ImGuiCol_FrameBgActive, light ? ImVec4(1, 1, 1, 1.f) : ImVec4(1, 1, 1, 0.13f));
        ImGui::PushStyleColor(ImGuiCol_Border, c32(withA(pal.text, 0.16f)));
        ImGui::SetNextItemWidth(fw);
        if (inputString("##setup_name", cfg.mishName, 48, 0, "Enter your name")) dirty = true;
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar(3);
        y += ImGui::GetItemRectSize().y + 18.f;

        const float idH = 62.f;
        ImVec2 i0(x0, y), i1(x0 + cw, y + idH);
        dl->AddRectFilled(i0, i1, c32(withA(pal.text, light ? 0.04f : 0.055f)), 16.f);
        dl->AddRect(i0, i1, c32(withA(pal.text, 0.08f)), 16.f, 0, 1.f);
        dl->AddCircleFilled(ImVec2(i0.x + 38.f, i0.y + idH * 0.5f), 18.f, c32(withA(pal.text, light ? 0.07f : 0.09f)), 32);
        dl->AddCircle(ImVec2(i0.x + 38.f, i0.y + idH * 0.5f), 18.f, c32(withA(pal.text, 0.16f)), 32, 1.f);
        {
            float tw2 = bf->CalcTextSizeA(11.5f, FLT_MAX, 0.f, "ID").x;
            dl->AddText(bf, 11.5f, ImVec2(i0.x + 38.f - tw2 * 0.5f, i0.y + idH * 0.5f - 7.f), c32(withA(pal.text, 0.78f)), "ID");
        }
        dl->AddText(rf, 12.f, ImVec2(i0.x + 68.f, i0.y + 13.f), c32(pal.dim), "Mish ID");
        std::string idVal = cfg.mishId.empty() ? "Not generated yet" : cfg.mishId;
        dl->AddText(bf, 14.5f, ImVec2(i0.x + 68.f, i0.y + 31.f), c32(cfg.mishId.empty() ? withA(pal.dim, 0.95f) : pal.text), idVal.c_str());
        ImVec2 gsz(118.f, 36.f);
        ImGui::SetCursorScreenPos(ImVec2(i1.x - gsz.x - 14.f, i0.y + (idH - gsz.y) * 0.5f));
        if (applePillButton(pal, "setup_newid", cfg.mishId.empty() ? "Generate" : "New ID", gsz, false, true, 1.f, 13.5f)) {
            cfg.mishId = makeMishId();
            dirty = true;
        }
        y += idH;
    } else {
        std::string trimmed = trimStr(cfg.mishName);
        ImVec2 checkC(cx, y + 36.f);
        dl->AddCircleFilled(ImVec2(checkC.x, checkC.y + 3.f), 37.f, IM_COL32(0, 0, 0, 55), 48);
        dl->AddCircleFilled(checkC, 36.f, IM_COL32(10, 10, 13, 255), 48);
        dl->AddCircle(checkC, 36.f, IM_COL32(255, 255, 255, 42), 48, 1.f);
        drawIconShape(dl, IC_Check, checkC, 30.f, IM_COL32(255, 255, 255, 248));
        y += 84.f;
        std::string hi = trimmed.empty() ? "You're all set" : ("You're all set, " + trimmed);
        hi = ellipsize(bf, 30.f, hi, cardW - 150.f);
        drawCentered(y, bf, 30.f, hi, c32(pal.text));
        y += 40.f;
        wrapCentered(y, 14.f, "Your library is ready. You can change themes, layouts and more in Settings anytime.", c32(pal.dim), cardW - 180.f);
        y += 16.f;

        struct Row { const char* k; std::string v; };
        std::vector<Row> rows = {
            {"Tracks", std::to_string(tracks.size()) + (tracks.size() == 1 ? " song" : " songs")},
            {"Music folder", folderName.empty() ? "Not selected" : folderName},
            {"Profile", trimmed.empty() ? "friend" : trimmed},
            {"Mish ID", cfg.mishId.empty() ? "Not generated" : cfg.mishId}
        };
        const float sumH = 38.f * (float)rows.size() + 8.f;
        ImVec2 s0(x0, y), s1(x0 + cw, y + sumH);
        dl->AddRectFilled(s0, s1, c32(withA(pal.text, light ? 0.04f : 0.055f)), 16.f);
        dl->AddRect(s0, s1, c32(withA(pal.text, 0.08f)), 16.f, 0, 1.f);
        for (size_t i = 0; i < rows.size(); ++i) {
            float ry = s0.y + 4.f + (float)i * 38.f;
            dl->AddText(rf, 13.f, ImVec2(s0.x + 18.f, ry + 9.5f), c32(pal.dim), rows[i].k);
            std::string rv = ellipsize(bf, 13.5f, rows[i].v, cw - 190.f);
            float vw = bf->CalcTextSizeA(13.5f, FLT_MAX, 0.f, rv.c_str()).x;
            dl->AddText(bf, 13.5f, ImVec2(s1.x - 18.f - vw, ry + 9.f), c32(pal.text), rv.c_str());
            if (i + 1 < rows.size())
                dl->AddRectFilled(ImVec2(s0.x + 18.f, ry + 37.f), ImVec2(s1.x - 18.f, ry + 38.f), c32(withA(pal.text, 0.07f)));
        }
        y += sumH;
    }

    // Footer: Back on the left, primary action on the right.
    dl->AddLine(ImVec2(c0.x + 28.f, c1.y - 78.f), ImVec2(c1.x - 28.f, c1.y - 78.f), c32(withA(pal.text, 0.08f)), 1.f);
    const float btnH = 40.f, btnY = c1.y - 58.f;
    if (step > 0) {
        ImGui::SetCursorScreenPos(ImVec2(c0.x + 36.f, btnY));
        if (applePillButton(pal, "setup_back", "Back", ImVec2(88.f, btnH), false, true, 1.f, 14.f)) goBack = true;
    }
    const char* primaryLabel = step == 0 ? "Get Started" : (step == 3 ? "Start Listening" : "Continue");
    const float pW = step == 0 ? 156.f : (step == 3 ? 176.f : 128.f);
    ImGui::SetCursorScreenPos(ImVec2(c1.x - 36.f - pW, btnY));
    if (applePillButton(pal, "setup_primary", primaryLabel, ImVec2(pW, btnH), true, primaryEnabled, 1.f, 14.f))
        primaryClicked = true;

    if (!ImGui::GetIO().WantTextInput &&
        (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)))
        primaryClicked = true;

    if (primaryClicked && primaryEnabled) {
        if (step == 0) {
            setupStep = 1;
        } else if (step == 1) {
            app::Config tmp = cfg;
            tmp.musicDir = setupPath;
            tmp.extraFolders.clear();
            tmp.extraFiles.clear();
            std::vector<Track> probe = scanLibrary(tmp);
            if (probe.empty()) {
                setupError = "No mp3 / ogg / wav / flac files found in that folder";
            } else {
                cfg.musicDir = setupPath;
                tracks = probe;
                setupError.clear();
                downloader.setDestination(cfg.musicDir);
                setupStep = 2;
            }
        } else if (step == 2) {
            if (trimStr(cfg.mishName).empty()) cfg.mishName = "friend";
            setupStep = 3;
        } else {
            cfg.setupComplete = true;
            cfg.introSeen = true;
            app::saveConfig(cfg);
            dirty = false;
            autoScanClock.restart();
            loadFirstPaused();
            tab = 0;
        }
    }
    if (goBack) setupStep = std::max(0, step - 1);

    ImGui::End();
}

// ---------------------------------------------------------------------------
// Main layout
// ---------------------------------------------------------------------------
void App::drawSidebar(ImVec2 size)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16, 20));
    ImGui::BeginChild("##sidebar", size, ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
    ImDrawList* dl = ImGui::GetWindowDrawList();

    ImGui::PushFont(gUiLogoFont ? gUiLogoFont : nullptr, 26.f);
    ImGui::TextUnformatted("mish");
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 14));

    auto navRow = [&](int icon, const char* label, int idx) {
        ImGui::PushID(idx);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        float h = 38.f;
        bool sel = (tab == idx);
        bool clicked = ImGui::InvisibleButton("##nav", ImVec2(w, h));
        bool hov = ImGui::IsItemHovered();
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (sel)
            dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), c32(withA(pal.text, pal.light ? 0.09f : 0.11f)), 9.f);
        else if (hov)
            dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), c32(withA(pal.text, pal.light ? 0.05f : 0.06f)), 9.f);
        drawIcon(dl, icon, ImVec2(p.x + 22.f, p.y + h * 0.5f), 17.f,
                 c32(sel ? pal.accent : withA(pal.dim, 0.95f)));
        ImFont* f = (sel && gUiBoldFont) ? gUiBoldFont : ImGui::GetFont();
        dl->AddText(f, 14.f, ImVec2(p.x + 42.f, p.y + (h - 16.f) * 0.5f),
                    c32(sel ? pal.text : withA(pal.text, 0.78f)), label);
        if (clicked) tab = idx;
        ImGui::PopID();
    };

    navRow(IC_PlayCircle, "Playing", 0);
    navRow(IC_Library, "Library", 1);
    navRow(IC_Lyrics, "Lyrics", 2);
    navRow(IC_Queue, "Queue", 3);

    ImGui::Dummy(ImVec2(0, 10));
    ImGui::PushStyleColor(ImGuiCol_Text, withA(pal.dim, 0.78f));
    ImGui::TextUnformatted("TOOLS");
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 2));
    navRow(IC_FX, "Audio FX", 4);
    navRow(IC_Download, "Download", 5);
    navRow(IC_Lastfm, "Last.fm", 6);

    float profileTop = size.y - 94.f;
    float settingsY = profileTop - 8.f - 2.f * 38.f - 10.f;
    if (ImGui::GetCursorPosY() < settingsY) ImGui::SetCursorPosY(settingsY);
    navRow(IC_Settings, "Settings", 8);
    navRow(IC_About, "About", 7);

    ImVec2 sp = ImGui::GetCursorScreenPos();
    float px = sp.x - 16.f;
    dl->AddLine(ImVec2(px + 16.f, sp.y + 2.f), ImVec2(px + size.x - 16.f, sp.y + 2.f), c32(pal.border), 1.f);
    ImGui::SetCursorPosY(profileTop);
    ImVec2 pp = ImGui::GetCursorScreenPos();
    ImVec2 ac(pp.x + 16.f, pp.y + 16.f);
    dl->AddCircleFilled(ac, 16.f, c32(pal.accent), 28);
    std::string initial = "m";
    if (!cfg.mishName.empty()) initial = std::string(1, (char)std::toupper((unsigned char)cfg.mishName[0]));
    ImFont* bf = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    float tw = bf->CalcTextSizeA(13.f, FLT_MAX, 0.f, initial.c_str()).x;
    dl->AddText(bf, 13.f, ImVec2(ac.x - tw * 0.5f, ac.y - 8.5f), IM_COL32(255, 255, 255, 245), initial.c_str());
    std::string name = cfg.mishName.empty() ? "you" : cfg.mishName;
    dl->AddText(bf, 13.5f, ImVec2(pp.x + 42.f, pp.y + 3.f), c32(pal.text), ellipsize(bf, 13.5f, name, size.x - 42.f - 24.f).c_str());
    std::string id = cfg.mishId.empty() ? "no mish id" : cfg.mishId;
    dl->AddText(ImGui::GetFont(), 10.5f, ImVec2(pp.x + 42.f, pp.y + 21.f), c32(withA(pal.dim, 0.9f)), id.c_str());
    ImGui::Dummy(ImVec2(1.f, 1.f));

    ImGui::EndChild();
    ImGui::PopStyleVar();
}

void App::drawMiniPlayer(ImVec2 size)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("##mini", size, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 wp = ImGui::GetWindowPos();
    ImVec2 wend(wp.x + size.x, wp.y + size.y);
    ImVec4 bg = pal.light ? ImVec4(0.97f, 0.97f, 0.98f, 0.95f) : ImVec4(0.06f, 0.06f, 0.075f, 0.97f);
    dl->AddRectFilled(wp, wend, c32(bg), 16.f, ImDrawFlags_RoundCornersTop);
    dl->AddLine(ImVec2(wp.x + 14.f, wp.y + 0.5f), ImVec2(wend.x - 14.f, wp.y + 0.5f), c32(pal.border), 1.f);

    const Track* tr = currentTrack();
    float dur = currentDuration();
    float off = displayOffset();
    float frac = dur > 0.f ? std::max(0.f, std::min(1.f, off / dur)) : 0.f;

    // slim seek line across the top edge
    ImGui::SetCursorScreenPos(wp);
    ImGui::InvisibleButton("##mini_seek", ImVec2(size.x, 16.f));
    const bool sactive = ImGui::IsItemActive();
    if (ImGui::IsItemActivated()) {
        scrubbing = true;
        scrubFraction = frac;
    }
    if (sactive) {
        float mx = ImGui::GetIO().MousePos.x;
        scrubFraction = std::max(0.f, std::min(1.f, (mx - wp.x) / std::max(1.f, size.x)));
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    }
    if (scrubbing && ImGui::IsItemDeactivated()) {
        scrubbing = false;
        float f = std::max(0.f, std::min(0.999f, scrubFraction));
        seekFraction(f);
        scrubFraction = f;
    }
    float shown = scrubbing ? scrubFraction : frac;
    float px0 = wp.x + 22.f, px1 = wend.x - 22.f, pcy = wp.y + 6.f;
    dl->AddRectFilled(ImVec2(px0, pcy - 1.5f), ImVec2(px1, pcy + 1.5f), c32(withA(pal.text, 0.16f)), 1.5f);
    if (shown > 0.001f)
        dl->AddRectFilled(ImVec2(px0, pcy - 1.5f), ImVec2(px0 + (px1 - px0) * shown, pcy + 1.5f), c32(withA(pal.text, 0.86f)), 1.5f);

    const float cy = wp.y + 16.f + (size.y - 16.f) * 0.5f;

    // left: artwork + track info (click opens now playing)
    float leftW = std::max(220.f, size.x * 0.34f);
    ImGui::SetCursorScreenPos(ImVec2(wp.x, wp.y + 16.f));
    if (ImGui::InvisibleButton("##mini_open", ImVec2(leftW, size.y - 16.f))) tab = 0;
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    const float artS = 58.f;
    ImVec2 a0(wp.x + 22.f, cy - artS * 0.5f);
    drawArtBox(dl, tr, a0, ImVec2(a0.x + artS, a0.y + artS), 9.f);

    ImFont* bf = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* rf = ImGui::GetFont();
    float tx = a0.x + artS + 14.f;
    float maxTW = std::max(60.f, leftW - (tx - wp.x) - 12.f);
    std::string title = tr ? tr->title : "Nothing Playing";
    std::string artist = tr ? tr->artist : "pick a song from your library";
    title = ellipsize(bf, 14.5f, title, maxTW);
    artist = ellipsize(rf, 12.5f, artist, maxTW);
    dl->AddText(bf, 14.5f, ImVec2(tx, cy - 17.f), c32(pal.text), title.c_str());
    dl->AddText(rf, 12.5f, ImVec2(tx, cy + 3.f), c32(pal.dim), artist.c_str());

    // center: prev / play / next
    float cx = wp.x + size.x * 0.5f;
    ImGui::SetCursorScreenPos(ImVec2(cx - 77.f, cy - 20.f));
    if (iconButton("##mini_prev", IC_Prev, 40.f)) prevTrack();
    ImGui::SetCursorScreenPos(ImVec2(cx - 23.f, cy - 23.f));
    if (iconButton("##mini_play", isPlayingNow() ? IC_Pause : IC_Play, 46.f, false, true)) togglePlayPause();
    ImGui::SetCursorScreenPos(ImVec2(cx + 37.f, cy - 20.f));
    if (iconButton("##mini_next", IC_Next, 40.f)) nextTrack();

    // right: volume + open now playing
    ImGui::SetCursorScreenPos(ImVec2(wend.x - 194.f, cy - 12.f));
    drawVolumeSlider(128.f);
    ImGui::SetCursorScreenPos(ImVec2(wend.x - 56.f, cy - 18.f));
    if (iconButton("##mini_up", IC_ChevronUp, 36.f)) tab = 0;

    ImGui::EndChild();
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

    const float sideW = 224.f;
    const float bottomH = 96.f;
    const float contentH = std::max(160.f, disp.y - bottomH);

    // frosted sidebar material
    ImVec4 sideBg = pal.light ? ImVec4(1, 1, 1, 0.55f) : ImVec4(0, 0, 0, 0.30f);
    dl->AddRectFilled(ImVec2(0, 0), ImVec2(sideW, contentH), c32(sideBg));
    dl->AddLine(ImVec2(sideW - 0.5f, 0), ImVec2(sideW - 0.5f, contentH), c32(pal.border), 1.f);

    ImGui::SetCursorPos(ImVec2(0, 0));
    drawSidebar(ImVec2(sideW, contentH));

    ImGui::SetCursorPos(ImVec2(sideW, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(30, 24));
    ImGui::BeginChild("##content", ImVec2(disp.x - sideW, contentH),
                      ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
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

    ImGui::SetCursorPos(ImVec2(0, contentH));
    drawMiniPlayer(ImVec2(disp.x, disp.y - contentH));

    ImGui::End();
}

// ---------------------------------------------------------------------------
// Playing
// ---------------------------------------------------------------------------
void App::drawPlaying(ImVec2 avail)
{
    if (!currentTrack()) {
        ImGui::Dummy(ImVec2(0, avail.y * 0.26f));
        pushBold(28.f);
        centeredText("Nothing Playing", 0.f);
        popBold();
        ImGui::Dummy(ImVec2(0, 8));
        centeredText("pick a song from your library to start listening", 14.f, &pal.dim);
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
    float colW = std::min(av.x, 600.f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (av.x - colW) * 0.5f));
    ImGui::BeginChild("##npcol", ImVec2(colW, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 2));
    ImVec2 cav = ImGui::GetContentRegionAvail();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    std::string from = "Playing from ";
    if (!tr->album.empty() && lowerAscii(tr->album) != "unknown album") from += tr->album;
    else from += "Your Library";
    centeredText(ellipsize(ImGui::GetFont(), 12.f, from, colW - 30.f), 12.f, &pal.dim);
    ImGui::Dummy(ImVec2(0, 10));

    float art = std::min(cav.y - 340.f, colW * 0.60f);
    art = std::max(170.f, std::min(art, 380.f));
    art = std::min(art, cav.x - 16.f);
    ImVec2 p = ImGui::GetCursorScreenPos();
    float ax = p.x + (cav.x - art) * 0.5f;
    ImVec2 a0(ax, p.y), a1(ax + art, p.y + art);
    for (int i = 3; i >= 0; --i) {
        float e = 5.f + i * 7.f;
        dl->AddRectFilled(ImVec2(a0.x - e * 0.45f, a0.y + 9.f + i * 4.f),
                          ImVec2(a1.x + e * 0.45f, a1.y + 12.f + i * 5.f),
                          IM_COL32(0, 0, 0, 26 - i * 5), cfg.bgRadius + e * 0.35f);
    }
    drawArtBox(dl, tr, a0, a1, cfg.bgRadius);
    ImGui::Dummy(ImVec2(cav.x, art));
    ImGui::Dummy(ImVec2(0, 22));

    drawNowPlayingInfo(tr);
    ImGui::Dummy(ImVec2(0, 16));
    drawNowPlayingControls(currentDuration());

    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::EndChild();
}

void App::drawVinyl(ImVec2 avail)
{
    const Track* tr = currentTrack();
    if (!tr) return;
    ImGui::BeginChild("##playing_scroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImVec2 av = ImGui::GetContentRegionAvail();
    float colW = std::min(av.x, 600.f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (av.x - colW) * 0.5f));
    ImGui::BeginChild("##vinylcol", ImVec2(colW, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 2));
    ImVec2 cav = ImGui::GetContentRegionAvail();
    ImDrawList* dl = ImGui::GetWindowDrawList();

    float R = std::min(colW * 0.42f, cav.y * 0.28f);
    R = std::max(90.f, std::min(R, 172.f));
    float areaH = R * 2.f + 20.f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    float cx = p.x + cav.x * 0.5f;
    float cy = p.y + areaH * 0.5f;

    dl->AddCircleFilled(ImVec2(cx + 6.f, cy + 10.f), R, IM_COL32(0, 0, 0, 70), 72);
    dl->AddCircleFilled(ImVec2(cx, cy), R, IM_COL32(16, 16, 20, 255), 80);
    for (int i = 1; i <= 6; ++i)
        dl->AddCircle(ImVec2(cx, cy), R * (1.f - i * 0.075f), IM_COL32(46, 46, 54, 255), 80, 1.2f);

    float ang = vinylAngle * kPi / 180.f;
    dl->AddCircleFilled(ImVec2(cx + std::cos(ang) * R * 0.74f, cy + std::sin(ang) * R * 0.74f),
                        3.5f, IM_COL32(255, 255, 255, 130), 12);

    float lr = R * 0.42f;
    drawArtBox(dl, tr, ImVec2(cx - lr, cy - lr), ImVec2(cx + lr, cy + lr), lr);
    dl->AddCircleFilled(ImVec2(cx, cy), std::max(5.f, R * 0.035f), IM_COL32(12, 12, 14, 255), 20);
    ImGui::Dummy(ImVec2(cav.x, areaH));
    ImGui::Dummy(ImVec2(0, 20));

    drawNowPlayingInfo(tr);
    ImGui::Dummy(ImVec2(0, 16));
    drawNowPlayingControls(currentDuration());
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::EndChild();
}

void App::drawMinimal(ImVec2 avail)
{
    const Track* tr = currentTrack();
    if (!tr) return;
    ImGui::BeginChild("##playing_scroll", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImVec2 av = ImGui::GetContentRegionAvail();
    float colW = std::min(av.x, 560.f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (av.x - colW) * 0.5f));
    ImGui::BeginChild("##mincol", ImVec2(colW, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8, 2));
    ImVec2 cav = ImGui::GetContentRegionAvail();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::Dummy(ImVec2(0, 24));

    const float art = 170.f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    float ax = p.x + (cav.x - art) * 0.5f;
    ImVec2 a0(ax, p.y), a1(ax + art, p.y + art);
    for (int i = 2; i >= 0; --i) {
        float e = 4.f + i * 6.f;
        dl->AddRectFilled(ImVec2(a0.x - e * 0.4f, a0.y + 8.f + i * 4.f), ImVec2(a1.x + e * 0.4f, a1.y + 10.f + i * 5.f),
                          IM_COL32(0, 0, 0, 24 - i * 6), std::min(cfg.bgRadius, 24.f) + e * 0.35f);
    }
    drawArtBox(dl, tr, a0, a1, std::min(cfg.bgRadius, 24.f));
    ImGui::Dummy(ImVec2(cav.x, art));
    ImGui::Dummy(ImVec2(0, 26));

    drawNowPlayingInfo(tr);
    ImGui::Dummy(ImVec2(0, 18));
    drawNowPlayingControls(currentDuration());
    ImGui::PopStyleVar();
    ImGui::EndChild();
    ImGui::EndChild();
}

// ---------------------------------------------------------------------------
// Library
// ---------------------------------------------------------------------------
void App::drawLibrary(ImVec2 avail)
{
    (void)avail;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    pushBold(30.f);
    ImGui::TextUnformatted("Library");
    popBold();
    ImGui::TextColored(pal.dim, "%zu songs", tracks.size());
    ImGui::Dummy(ImVec2(0, 10));

    float availW = ImGui::GetContentRegionAvail().x;
    ImVec2 rowPos = ImGui::GetCursorScreenPos();

    // segmented control: Songs / Albums / Playlists
    const char* segLabels[3] = {"Songs", "Albums", "Playlists"};
    const float segH = 34.f, segPad = 3.f;
    float segW = 276.f;
    dl->AddRectFilled(rowPos, ImVec2(rowPos.x + segW, rowPos.y + segH),
                      c32(pal.light ? ImVec4(0, 0, 0, 0.055f) : ImVec4(1, 1, 1, 0.075f)), 10.f);
    float itemW = (segW - segPad * 2.f) / 3.f;
    for (int i = 0; i < 3; ++i) {
        ImGui::PushID(900 + i);
        ImVec2 ip(rowPos.x + segPad + itemW * (float)i, rowPos.y + segPad);
        ImGui::SetCursorScreenPos(ip);
        bool click = ImGui::InvisibleButton("##seg", ImVec2(itemW, segH - segPad * 2.f));
        bool hov = ImGui::IsItemHovered();
        if (click) libTab = i;
        bool sel = (libTab == i);
        if (sel) {
            ImVec4 pill = pal.light ? ImVec4(1, 1, 1, 0.96f) : ImVec4(1, 1, 1, 0.17f);
            dl->AddRectFilled(ip, ImVec2(ip.x + itemW, ip.y + segH - segPad * 2.f), c32(pill), 8.f);
        } else if (hov) {
            dl->AddRectFilled(ip, ImVec2(ip.x + itemW, ip.y + segH - segPad * 2.f),
                              c32(pal.light ? ImVec4(0, 0, 0, 0.04f) : ImVec4(1, 1, 1, 0.05f)), 8.f);
        }
        ImFont* f = sel && gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
        float tw = f->CalcTextSizeA(13.f, FLT_MAX, 0.f, segLabels[i]).x;
        dl->AddText(f, 13.f, ImVec2(ip.x + (itemW - tw) * 0.5f, ip.y + (segH - segPad * 2.f - 17.f) * 0.5f),
                    c32(sel ? pal.text : pal.dim), segLabels[i]);
        ImGui::PopID();
    }

    // subtle right-aligned actions
    const char* actLabels[3] = {"Import folder", "Import files", "Rescan"};
    float actW[3];
    float totalAct = 0.f;
    for (int i = 0; i < 3; ++i) {
        actW[i] = ImGui::CalcTextSize(actLabels[i]).x + 22.f;
        totalAct += actW[i] + 4.f;
    }
    float ax = rowPos.x + std::min(availW, 10000.f) - totalAct;
    for (int i = 0; i < 3; ++i) {
        ImGui::PushID(920 + i);
        ImGui::SetCursorScreenPos(ImVec2(ax, rowPos.y + 2.f));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 9.f);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.light ? ImVec4(0, 0, 0, 0.055f) : ImVec4(1, 1, 1, 0.08f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.light ? ImVec4(0, 0, 0, 0.10f) : ImVec4(1, 1, 1, 0.13f));
        ImGui::PushStyleColor(ImGuiCol_Text, withA(pal.text, 0.85f));
        bool clicked = ImGui::Button(actLabels[i], ImVec2(actW[i], 30.f));
        ImGui::PopStyleColor(4);
        ImGui::PopStyleVar();
        if (clicked) {
            if (i == 0) {
                std::string f = openFolderDialog();
                if (!f.empty()) {
                    if (std::find(cfg.extraFolders.begin(), cfg.extraFolders.end(), f) == cfg.extraFolders.end())
                        cfg.extraFolders.push_back(f);
                    rescanLibrary();
                    dirty = true;
                }
            } else if (i == 1) {
                std::string f = openFileDialog({"mp3", "ogg", "wav", "flac"});
                if (!f.empty()) {
                    cfg.extraFiles.push_back(f);
                    rescanLibrary();
                    dirty = true;
                }
            } else {
                rescanLibrary();
                autoScanClock.restart();
            }
        }
        ax += actW[i] + 4.f;
        ImGui::PopID();
    }

    ImGui::SetCursorScreenPos(ImVec2(rowPos.x, rowPos.y + segH + 14.f));

    // search field
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.f);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, pal.light ? ImVec4(0, 0, 0, 0.055f) : ImVec4(1, 1, 1, 0.075f));
    ImGui::SetNextItemWidth(std::min(340.f, ImGui::GetContentRegionAvail().x));
    inputString("##libsearch", searchText, 128, 0, "Search songs, artists, albums");
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    ImGui::Dummy(ImVec2(0, 8));

    if (libTab == 0) drawSongsTab(avail);
    else if (libTab == 1) drawAlbumsTab(avail);
    else drawPlaylistsTab(avail);
}

void App::drawSongsTab(ImVec2)
{
    std::string q = lowerAscii(trimStr(searchText));
    ImGui::BeginChild("##songs", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    bool clickedPlay = false;
    int clickIdx = -1;

    float w = ImGui::GetContentRegionAvail().x;
    const float rowH = 54.f;
    ImFont* bf = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* rf = ImGui::GetFont();
    int shown = 0;
    for (int i = 0; i < (int)tracks.size(); ++i) {
        const Track& t = tracks[i];
        if (!q.empty()) {
            std::string hay = lowerAscii(t.title + " " + t.artist + " " + t.album + " " + t.filename);
            if (hay.find(q) == std::string::npos) continue;
        }
        ++shown;
        ImGui::PushID(i);
        ImVec2 rp = ImGui::GetCursorScreenPos();
        float rowBtnW = std::max(160.f, w - 44.f);
        bool sel = (i == currentTrackIndex);
        if (ImGui::InvisibleButton("##row", ImVec2(rowBtnW, rowH))) {
            clickedPlay = true;
            clickIdx = i;
        }
        bool hov = ImGui::IsItemHovered();
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (sel)
            dl->AddRectFilled(ImVec2(rp.x, rp.y + 2.f), ImVec2(rp.x + rowBtnW, rp.y + rowH - 2.f),
                              c32(pal.light ? ImVec4(0, 0, 0, 0.055f) : ImVec4(1, 1, 1, 0.09f)), 9.f);
        else if (hov)
            dl->AddRectFilled(ImVec2(rp.x, rp.y + 2.f), ImVec2(rp.x + rowBtnW, rp.y + rowH - 2.f),
                              c32(pal.light ? ImVec4(0, 0, 0, 0.035f) : ImVec4(1, 1, 1, 0.055f)), 9.f);

        const float artS = 38.f;
        ImVec2 a0(rp.x + 8.f, rp.y + (rowH - artS) * 0.5f);
        drawArtBox(dl, &t, a0, ImVec2(a0.x + artS, a0.y + artS), 7.f);
        float tx = rp.x + 58.f;
        float maxTW = std::max(40.f, (rp.x + rowBtnW) - tx - 96.f);
        std::string title = ellipsize(bf, 14.5f, t.title, maxTW);
        std::string sub = t.artist;
        if (!t.album.empty() && lowerAscii(t.album) != "unknown album") sub += " \xE2\x80\xA2 " + t.album;
        sub = ellipsize(rf, 12.f, sub, maxTW);
        dl->AddText(bf, 14.5f, ImVec2(tx, rp.y + 10.f), c32(sel ? pal.accent : pal.text), title.c_str());
        dl->AddText(rf, 12.f, ImVec2(tx, rp.y + 31.f), c32(pal.dim), sub.c_str());
        if (t.duration > 0) {
            std::string ds = fmtClock((float)t.duration);
            float dw = rf->CalcTextSizeA(12.f, FLT_MAX, 0.f, ds.c_str()).x;
            dl->AddText(rf, 12.f, ImVec2(rp.x + rowBtnW - 30.f - dw, rp.y + (rowH - 16.f) * 0.5f), c32(pal.dim), ds.c_str());
        }
        dl->AddLine(ImVec2(tx, rp.y + rowH - 0.5f), ImVec2(rp.x + rowBtnW - 8.f, rp.y + rowH - 0.5f),
                    c32(pal.border, 0.45f), 1.f);
        ImGui::SetCursorScreenPos(ImVec2(rp.x + rowBtnW + 4.f, rp.y + (rowH - 30.f) * 0.5f));
        if (iconButton("##more", IC_More, 30.f)) {
            addTrackForPopup = i;
            openAddPopup = true;
        }
        ImGui::SetCursorScreenPos(ImVec2(rp.x, rp.y + rowH));
        ImGui::PopID();
    }
    if (tracks.empty()) {
        ImGui::Dummy(ImVec2(0, 20));
        centeredText("no songs yet - import a folder or files above", 15.f, &pal.dim);
    } else if (shown == 0) {
        ImGui::Dummy(ImVec2(0, 20));
        centeredText("no songs match your search", 15.f, &pal.dim);
    }
    ImGui::EndChild();

    if (clickedPlay && clickIdx >= 0) playLibraryIndex(clickIdx);
    if (openAddPopup) {
        ImGui::OpenPopup("add to playlist");
        openAddPopup = false;
    }

    if (ImGui::BeginPopupModal("add to playlist", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        pushBold(18.f);
        ImGui::TextUnformatted("Add to Playlist");
        popBold();
        ImGui::Dummy(ImVec2(0, 4));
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

    ImGui::BeginChild("##albums", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    if (albums.empty()) {
        ImGui::Dummy(ImVec2(0, 20));
        centeredText("no albums yet - import music first", 15.f, &pal.dim);
        ImGui::EndChild();
        return;
    }
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 origin = ImGui::GetCursorScreenPos();
    float availW = ImGui::GetContentRegionAvail().x;
    const float gap = 20.f;
    const float minCard = 158.f;
    int cols = std::max(1, (int)((availW + gap) / (minCard + gap)));
    cols = std::min(cols, 6);
    float cardW = (availW - gap * (float)(cols - 1)) / (float)cols;
    float artS = cardW;
    float cardH = artS + 54.f;
    ImFont* bf = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* rf = ImGui::GetFont();
    std::string playNow;
    int idx = 0;
    for (auto& kv : albums) {
        int col = idx % cols, row = idx / cols;
        ImVec2 pos(origin.x + (float)col * (cardW + gap), origin.y + (float)row * (cardH + gap));
        ImGui::SetCursorScreenPos(pos);
        ImGui::PushID(kv.first.c_str());
        bool click = ImGui::InvisibleButton("##card", ImVec2(cardW, cardH));
        bool hov = ImGui::IsItemHovered();
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImVec2 a0 = pos;
        ImVec2 a1(pos.x + artS, pos.y + artS);
        dl->AddRectFilled(ImVec2(a0.x + 4.f, a0.y + 7.f), ImVec2(a1.x - 4.f, a1.y + 9.f), IM_COL32(0, 0, 0, 32), 14.f);
        const sf::Texture* art = nullptr;
        for (int ti : kv.second) {
            if (ti >= 0 && ti < (int)tracks.size() && tracks[ti].albumArt) {
                art = tracks[ti].albumArt.get();
                break;
            }
        }
        if (art) {
            drawArtRounded(dl, *art, a0, a1, 12.f);
        } else {
            dl->AddRectFilled(a0, a1, c32(pal.panel2), 12.f);
            drawIconShape(dl, IC_Library,
                          ImVec2((a0.x + a1.x) * 0.5f, (a0.y + a1.y) * 0.5f), artS * 0.28f, c32(withA(pal.dim, 0.65f)));
        }
        if (hov) {
            dl->AddRectFilled(a0, a1, IM_COL32(0, 0, 0, 55), 12.f);
            ImVec2 c((a0.x + a1.x) * 0.5f, (a0.y + a1.y) * 0.5f);
            dl->AddCircleFilled(c, artS * 0.16f, IM_COL32(255, 255, 255, 235), 32);
            drawIconShape(dl, IC_Play, c, artS * 0.21f, IM_COL32(15, 15, 18, 255));
        }
        std::string albumName = ellipsize(bf, 14.f, kv.first, cardW);
        std::string artist = ellipsize(rf, 12.f, tracks[kv.second[0]].artist, cardW);
        dl->AddText(bf, 14.f, ImVec2(pos.x, pos.y + artS + 9.f), c32(pal.text), albumName.c_str());
        dl->AddText(rf, 12.f, ImVec2(pos.x, pos.y + artS + 29.f), c32(pal.dim), artist.c_str());
        if (click) playNow = kv.first;
        ImGui::PopID();
        ++idx;
    }
    int rows = (idx + cols - 1) / cols;
    ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + (float)rows * (cardH + gap)));
    ImGui::Dummy(ImVec2(1, 1));
    ImGui::EndChild();
    if (!playNow.empty()) playAlbum(playNow);
}

void App::drawPlaylistsTab(ImVec2)
{
    ImGui::BeginChild("##plwrap", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    float fullW = ImGui::GetContentRegionAvail().x;
    float fullH = ImGui::GetContentRegionAvail().y;
    float leftW = 244.f;
    ImDrawList* dl = ImGui::GetWindowDrawList();

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 14));
    ImGui::PushStyleColor(ImGuiCol_ChildBg, pal.light ? ImVec4(1, 1, 1, 0.58f) : ImVec4(1, 1, 1, 0.05f));
    ImGui::BeginChild("##plleft", ImVec2(leftW, fullH), ImGuiChildFlags_AlwaysUseWindowPadding);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.f);
    ImGui::SetNextItemWidth(-1.f);
    inputString("##newname", newPlaylistName, 48, 0, "New playlist");
    if (accentButton("Create", true, ImVec2(-1.f, 34.f))) {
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
    ImGui::PopStyleVar();
    ImGui::Dummy(ImVec2(0, 10));
    if (cfg.playlists.empty()) {
        ImGui::TextColored(pal.dim, "no playlists yet");
    }
    ImDrawList* ldl = ImGui::GetWindowDrawList();
    ImFont* bf = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* rf = ImGui::GetFont();
    float listW = ImGui::GetContentRegionAvail().x;
    for (int pi = 0; pi < (int)cfg.playlists.size(); ++pi) {
        ImGui::PushID(pi);
        ImVec2 rp = ImGui::GetCursorScreenPos();
        bool selP = (selectedPlaylist == pi);
        bool click = ImGui::InvisibleButton("##plrow", ImVec2(listW, 36.f));
        bool hov = ImGui::IsItemHovered();
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (selP)
            ldl->AddRectFilled(rp, ImVec2(rp.x + listW, rp.y + 36.f), c32(pal.light ? ImVec4(0, 0, 0, 0.065f) : ImVec4(1, 1, 1, 0.12f)), 8.f);
        else if (hov)
            ldl->AddRectFilled(rp, ImVec2(rp.x + listW, rp.y + 36.f), c32(pal.light ? ImVec4(0, 0, 0, 0.035f) : ImVec4(1, 1, 1, 0.06f)), 8.f);
        ImFont* f = (selP && gUiBoldFont) ? gUiBoldFont : rf;
        std::string pname = ellipsize(f, 13.5f, cfg.playlists[pi].name, listW - 20.f);
        ldl->AddText(f, 13.5f, ImVec2(rp.x + 10.f, rp.y + 9.f), c32(selP ? pal.text : withA(pal.text, 0.84f)), pname.c_str());
        if (click) selectedPlaylist = pi;
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();

    ImGui::SameLine(0, 16);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 18));
    ImGui::BeginChild("##plright", ImVec2(std::max(100.f, fullW - leftW - 16.f), fullH),
                      ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
    if (selectedPlaylist >= 0 && selectedPlaylist < (int)cfg.playlists.size()) {
        app::Playlist& pl = cfg.playlists[selectedPlaylist];
        ImDrawList* rdl = ImGui::GetWindowDrawList();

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
        const float cs = 150.f;
        ImVec2 p = ImGui::GetCursorScreenPos();
        rdl->AddRectFilled(ImVec2(p.x + 4.f, p.y + 7.f), ImVec2(p.x + cs - 4.f, p.y + cs + 9.f), IM_COL32(0, 0, 0, 32), 16.f);
        if (cover) {
            drawArtRounded(rdl, *cover, p, ImVec2(p.x + cs, p.y + cs), 14.f);
        } else {
            rdl->AddRectFilled(p, ImVec2(p.x + cs, p.y + cs), c32(pal.panel2), 14.f);
            drawIconShape(rdl, IC_Library, ImVec2(p.x + cs * 0.5f, p.y + cs * 0.5f), cs * 0.26f, c32(withA(pal.dim, 0.65f)));
        }
        ImGui::Dummy(ImVec2(cs, cs));
        ImGui::SameLine(0, 20);
        ImGui::BeginGroup();
        pushBold(28.f);
        ImGui::TextUnformatted(pl.name.c_str());
        popBold();
        ImGui::TextColored(pal.dim, "%d songs", (int)pl.paths.size());
        ImGui::Dummy(ImVec2(0, 8));
        if (accentButton("Play", true, ImVec2(108.f, 36.f))) playPlaylist(selectedPlaylist);
        ImGui::SameLine();
        if (ImGui::Button("Set Cover", ImVec2(104.f, 36.f))) {
            std::string f = openFileDialog({"png", "jpg", "jpeg", "bmp", "webp"});
            if (!f.empty()) { pl.coverPath = f; dirty = true; }
        }
        ImGui::SameLine();
        bool deleteClicked = ImGui::Button("Delete", ImVec2(84.f, 36.f));
        ImGui::EndGroup();
        ImGui::Dummy(ImVec2(0, 12));

        if (deleteClicked) {
            cfg.playlists.erase(cfg.playlists.begin() + selectedPlaylist);
            selectedPlaylist = -1;
            dirty = true;
        } else {
            ImGui::BeginChild("##plsongs", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
            int removeIdx = -1;
            int jumpIdx = -1;
            float w = ImGui::GetContentRegionAvail().x;
            const float rowH = 48.f;
            ImDrawList* sdl = ImGui::GetWindowDrawList();
            for (int i = 0; i < (int)pl.paths.size(); ++i) {
                const std::string& path = pl.paths[i];
                const Track* trk = nullptr;
                for (const Track& t : tracks) {
                    if (t.fullPath == path) { trk = &t; break; }
                }
                std::string title = trk ? trk->title : path;
                std::string artist = trk ? trk->artist : "";
                ImGui::PushID(i);
                ImVec2 rp = ImGui::GetCursorScreenPos();
                float rowBtnW = std::max(120.f, w - 78.f);
                if (ImGui::InvisibleButton("##plsong", ImVec2(rowBtnW, rowH))) jumpIdx = i;
                bool hov = ImGui::IsItemHovered();
                if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if (hov)
                    sdl->AddRectFilled(ImVec2(rp.x, rp.y + 2.f), ImVec2(rp.x + rowBtnW, rp.y + rowH - 2.f),
                                       c32(pal.light ? ImVec4(0, 0, 0, 0.04f) : ImVec4(1, 1, 1, 0.06f)), 8.f);
                ImVec2 a0(rp.x + 4.f, rp.y + (rowH - 34.f) * 0.5f);
                drawArtBox(sdl, trk, a0, ImVec2(a0.x + 34.f, a0.y + 34.f), 6.f);
                float tx = rp.x + 48.f;
                float maxTW = std::max(40.f, rowBtnW - 48.f - 12.f);
                sdl->AddText(bf, 14.f, ImVec2(tx, rp.y + 8.f), c32(pal.text), ellipsize(bf, 14.f, title, maxTW).c_str());
                sdl->AddText(rf, 11.5f, ImVec2(tx, rp.y + 27.f), c32(pal.dim), ellipsize(rf, 11.5f, artist, maxTW).c_str());
                sdl->AddLine(ImVec2(tx, rp.y + rowH - 0.5f), ImVec2(rp.x + rowBtnW - 4.f, rp.y + rowH - 0.5f), c32(pal.border, 0.4f), 1.f);

                ImGui::SetCursorScreenPos(ImVec2(rp.x + rowBtnW + 4.f, rp.y + (rowH - 28.f) * 0.5f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.f);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, pal.light ? ImVec4(0, 0, 0, 0.055f) : ImVec4(1, 1, 1, 0.08f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, pal.light ? ImVec4(0, 0, 0, 0.10f) : ImVec4(1, 1, 1, 0.13f));
                ImGui::PushStyleColor(ImGuiCol_Text, pal.dim);
                if (ImGui::Button("Remove", ImVec2(64.f, 28.f))) removeIdx = i;
                ImGui::PopStyleColor(4);
                ImGui::PopStyleVar();
                ImGui::SetCursorScreenPos(ImVec2(rp.x, rp.y + rowH));
                ImGui::PopID();
            }
            if (pl.paths.empty()) {
                ImGui::Dummy(ImVec2(0, 10));
                ImGui::TextColored(pal.dim, "no songs yet - add some from the Songs tab");
            }
            ImGui::EndChild();

            if (removeIdx >= 0 && removeIdx < (int)pl.paths.size()) {
                pl.paths.erase(pl.paths.begin() + removeIdx);
                dirty = true;
            } else if (jumpIdx >= 0) {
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
        ImGui::Dummy(ImVec2(0, 12));
        pushBold(22.f);
        ImGui::TextUnformatted("Playlists");
        popBold();
        ImGui::Dummy(ImVec2(0, 6));
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(pal.dim, "create a playlist on the left, then add songs from the Songs tab with the ... menu on a song row. you can set a custom cover for each playlist.");
        ImGui::PopTextWrapPos();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::EndChild();
    (void)dl;
}

// ---------------------------------------------------------------------------
// Lyrics
// ---------------------------------------------------------------------------
void App::drawLyricsTab(ImVec2)
{
    const Track* tr = currentTrack();
    if (!tr) {
        pageTitle("Lyrics");
        ImGui::Dummy(ImVec2(0, 30));
        centeredText("no track playing", 18.f, &pal.dim);
        return;
    }
    std::string sub = tr->title + " \xE2\x80\xA2 " + tr->artist;
    pageTitle("Lyrics", sub.c_str());

    if (lyr.lines.empty()) {
        ImGui::Dummy(ImVec2(0, 40));
        pushBold(20.f);
        centeredText("No Lyrics", 0.f);
        popBold();
        ImGui::Dummy(ImVec2(0, 6));
        centeredText("drop a .lrc file next to the song, or embed lyrics in the tags", 13.f, &pal.dim);
        return;
    }
    ImGui::BeginChild("##lyrics", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    ImVec2 lav = ImGui::GetContentRegionAvail();
    float colW = std::min(lav.x, 680.f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.f, (lav.x - colW) * 0.5f));
    ImGui::BeginChild("##lyrcol", ImVec2(colW, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    int active = lyrics::currentLine(lyr, currentOffset());
    ImGui::Dummy(ImVec2(0, 8));
    for (int i = 0; i < (int)lyr.lines.size(); ++i) {
        bool isActive = lyr.synced && i == active;
        ImVec4 col;
        if (isActive) col = pal.text;
        else if (!lyr.synced) col = withA(pal.text, 0.88f);
        else if (i < active) col = withA(pal.text, 0.72f);
        else if (i > active + 2) col = withA(pal.dim, 0.55f);
        else col = pal.dim;
        if (isActive) pushBold(24.f);
        else ImGui::PushFont(nullptr, 20.f);
        ImGui::PushStyleColor(ImGuiCol_Text, col);
        ImGui::PushTextWrapPos(colW);
        ImGui::TextWrapped("%s", lyr.lines[i].text.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopStyleColor();
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0, isActive ? 16.f : 11.f));
        if (isActive && lastScrolledLyric != active) {
            ImGui::SetScrollHereY(0.42f);
            lastScrolledLyric = active;
        }
    }
    ImGui::EndChild();
    ImGui::EndChild();
}

// ---------------------------------------------------------------------------
// Queue
// ---------------------------------------------------------------------------
void App::drawQueueTab(ImVec2)
{
    pageTitle("Queue", "up next in your listening session");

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
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* f = ImGui::GetFont();
    int jumpPos = -1, removePos = -1;
    int shown = 0;
    float w = ImGui::GetContentRegionAvail().x;
    const float rowH = 46.f;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12, 4));
    for (int pos = orderPos + 1; pos < (int)order.size(); ++pos) {
        int idx = order[pos];
        if (idx < 0 || idx >= (int)tracks.size()) continue;
        const Track& t = tracks[idx];
        ImGui::PushID(pos);
        ImVec2 p = ImGui::GetCursorScreenPos();
        bool clicked = ImGui::InvisibleButton("##row", ImVec2(w, rowH));
        bool hov = ImGui::IsItemHovered();
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (hov) dl->AddRectFilled(p, ImVec2(p.x + w, p.y + rowH), c32(withA(pal.text, pal.light ? 0.05f : 0.07f)), 10.f);
        float titleW = w - 90.f;
        std::string title = ellipsize(f, 14.5f, t.title, titleW * 0.55f);
        std::string artist = ellipsize(f, 12.5f, t.artist, titleW * 0.42f);
        float ty = p.y + (rowH - 20.f) * 0.5f;
        dl->AddText(f, 14.5f, ImVec2(p.x + 12.f, ty), c32(pal.text), title.c_str());
        float tw = f->CalcTextSizeA(14.5f, FLT_MAX, 0.f, title.c_str()).x;
        dl->AddText(f, 12.5f, ImVec2(p.x + 12.f + tw + 8.f, ty + 2.f), c32(pal.dim), artist.c_str());
        // Trash / remove glyph on the right edge of the row.
        ImVec2 xc(p.x + w - 24.f, p.y + rowH * 0.5f);
        ImU32 xcol = hov ? c32(pal.text) : c32(withA(pal.dim, 0.85f));
        dl->AddLine(ImVec2(xc.x - 5.f, xc.y - 5.f), ImVec2(xc.x + 5.f, xc.y + 5.f), xcol, 1.7f);
        dl->AddLine(ImVec2(xc.x - 5.f, xc.y + 5.f), ImVec2(xc.x + 5.f, xc.y - 5.f), xcol, 1.7f);
        dl->AddLine(ImVec2(p.x + 8.f, p.y + rowH - 0.5f), ImVec2(p.x + w - 8.f, p.y + rowH - 0.5f), c32(withA(pal.text, 0.06f)), 1.f);
        if (clicked) {
            float mx = ImGui::GetIO().MousePos.x;
            if (mx >= p.x + w - 48.f) removePos = pos;
            else jumpPos = pos;
        }
        ImGui::PopID();
        ++shown;
        if (shown >= 60) break;
    }
    if (shown == 0) ImGui::TextColored(pal.dim, "the queue is empty");
    ImGui::PopStyleVar();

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
    pageTitle("Audio FX", "equalizer, pitch, speed and automix");
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12, 4));

    bool changed = false;
    section("equalizer");
    if (uiRowToggle("Enable EQ", cfg.eqEnabled)) changed = true;
    static const char* eqPresetNames[] = {"Flat", "Bass", "Warm", "Vocal", "Rock", "Air", "Lo-fi"};
    int preset = cfg.eqPreset;
    if (uiRowCombo("preset", preset, eqPresetNames, audiofx::kPresetCount)) {
        cfg.eqPreset = std::max(0, std::min(audiofx::kPresetCount - 1, preset));
        for (int i = 0; i < audiofx::kBandCount; ++i) cfg.eq[i] = audiofx::kPresets[cfg.eqPreset][i];
        changed = true;
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* f = ImGui::GetFont();
    const int n = audiofx::kBandCount;
    const float bandW = 46.f, gap = 12.f, panelPad = 16.f;
    float panelW = std::min(ImGui::GetContentRegionAvail().x, panelPad * 2.f + n * bandW + (n - 1) * gap);
    float panelH = 222.f;
    ImVec2 pp = ImGui::GetCursorScreenPos();
    dl->AddRectFilled(pp, ImVec2(pp.x + panelW, pp.y + panelH), c32(withA(pal.text, pal.light ? 0.045f : 0.065f)), 18.f);
    dl->AddRect(pp, ImVec2(pp.x + panelW, pp.y + panelH), c32(withA(pal.text, 0.07f)), 18.f, 0, 1.f);
    float startX = pp.x + (panelW - (n * bandW + (n - 1) * gap)) * 0.5f;
    for (int b = 0; b < n; ++b) {
        char lbl[16];
        if (audiofx::kBandFreqs[b] >= 1000.f)
            std::snprintf(lbl, sizeof(lbl), "%dk", (int)(audiofx::kBandFreqs[b] / 1000.f));
        else
            std::snprintf(lbl, sizeof(lbl), "%d", (int)audiofx::kBandFreqs[b]);
        ImGui::SetCursorScreenPos(ImVec2(startX + b * (bandW + gap), pp.y + 16.f));
        ImGui::PushID(b);
        if (!cfg.eqEnabled) ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.35f);
        if (uiVSlider("##band", cfg.eq[b], -12.f, 12.f, 150.f, lbl, "%.1f")) changed = true;
        if (!cfg.eqEnabled) ImGui::PopStyleVar();
        ImGui::PopID();
    }
    if (!cfg.eqEnabled) dl->AddRectFilled(pp, ImVec2(pp.x + panelW, pp.y + panelH), c32(pal.bgBot, 0.28f), 18.f);
    ImGui::SetCursorScreenPos(ImVec2(pp.x, pp.y + panelH + 10.f));
    ImGui::TextColored(pal.dim, "60 Hz to 16 kHz  -12 to +12 dB");
    ImGui::Dummy(ImVec2(0, 2));
    if (accentButton("reset EQ", false, ImVec2(130, 34))) {
        cfg.eqPreset = 0;
        for (int i = 0; i < audiofx::kBandCount; ++i) cfg.eq[i] = 0.f;
        changed = true;
    }
    ImGui::SameLine();
    audiofx::Params pr = fxParams(cfg);
    if (audiofx::isActive(pr))
        ImGui::TextColored(pal.accent, "FX active");
    else
        ImGui::TextColored(pal.dim, "no FX active (original audio)");

    section("pitch & speed");
    if (uiRowSlider("pitch", cfg.pitch, -12.f, 12.f, "%.1f st")) changed = true;
    if (uiRowSlider("speed", cfg.speed, 0.5f, 2.0f, "%.2fx")) changed = true;
    ImGui::Dummy(ImVec2(0, 4));
    if (accentButton("reset pitch", false, ImVec2(140, 34))) { cfg.pitch = 0.f; changed = true; }
    ImGui::SameLine();
    if (accentButton("reset speed", false, ImVec2(140, 34))) { cfg.speed = 1.f; changed = true; }
    ImGui::SameLine();
    if (accentButton("reset all FX", false, ImVec2(150, 34))) {
        cfg.eqPreset = 0;
        for (int i = 0; i < audiofx::kBandCount; ++i) cfg.eq[i] = 0.f;
        cfg.eqEnabled = false;
        cfg.pitch = 0.f;
        cfg.speed = 1.f;
        changed = true;
    }

    section("automix");
    if (uiRowToggle("Enable AutoMix", cfg.automix)) dirty = true;
    static const char* amNames[] = {"Auto (crossfade)", "Crossfade", "Filter sweep", "Echo freeze", "Tape stop"};
    int style = cfg.automixStyle;
    if (uiRowCombo("transition", style, amNames, 5)) {
        cfg.automixStyle = std::max(0, std::min(4, style));
        dirty = true;
    }
    if (uiRowSlider("overlap", cfg.automixSeconds, 1.f, 10.f, "%.0f s")) dirty = true;
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(pal.dim, "Auto uses crossfade. Crossfade and tape stop play real transitions; filter sweep and echo freeze use a fade-out fallback (same as Android). Tape stop slows the outgoing track to a halt.");
    ImGui::PopTextWrapPos();

    ImGui::Dummy(ImVec2(0, 6));
    if (accentButton("save FX settings", false, ImVec2(170, 36))) {
        app::saveConfig(cfg);
        dirty = false;
    }

    if (changed) {
        dirty = true;
        fxPending = true;
    }
    ImGui::PopStyleVar();
}


// ---------------------------------------------------------------------------
// Downloader
// ---------------------------------------------------------------------------
void App::drawDownloadTab(ImVec2)
{
    pageTitle("Download", "save direct audio links to your library");
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12, 4));
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(pal.dim, "paste a direct audio link (.mp3 / .ogg / .wav / .flac). mish downloads it with curl in the background and saves it into your music folder.");
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, 6));

    float availW = ImGui::GetContentRegionAvail().x;
    float btnW = 140.f, inputW = std::max(220.f, availW - btnW - 10.f);
    ImGui::TextColored(pal.dim, "audio link");
    ImGui::Dummy(ImVec2(0, 1));
    uiInput("##dlurl", urlText, 900, "https://...", false, inputW);
    ImGui::SameLine();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + 2.f);
    bool add = accentButton("add to queue", true, ImVec2(btnW, 34));
    if (add) {
        std::string u = trimStr(urlText);
        if (u.rfind("http://", 0) == 0 || u.rfind("https://", 0) == 0) {
            downloader.enqueue(u);
            urlText.clear();
        }
    }
    ImGui::Dummy(ImVec2(0, 8));

    std::vector<dl::Item> items = downloader.snapshot();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* f = ImGui::GetFont();
    ImFont* bf = gUiBoldFont ? gUiBoldFont : f;
    if (items.empty()) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + 72.f), c32(withA(pal.text, pal.light ? 0.04f : 0.06f)), 14.f);
        std::string msg = "Queue is empty";
        ImVec2 ts = f->CalcTextSizeA(14.f, FLT_MAX, 0.f, msg.c_str());
        dl->AddText(f, 14.f, ImVec2(p.x + (w - ts.x) * 0.5f, p.y + 26.f), c32(pal.dim), msg.c_str());
        ImGui::Dummy(ImVec2(w, 72.f));
    }
    for (const dl::Item& it : items) {
        float w = ImGui::GetContentRegionAvail().x;
        bool downloading = (it.status == dl::Status::Downloading);
        bool failed = (it.status == dl::Status::Failed);
        float cardH = downloading ? 96.f : 82.f;
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(it.id);
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + cardH), c32(withA(pal.text, pal.light ? 0.045f : 0.065f)), 14.f);
        std::string name = it.filename.empty() ? it.url : it.filename;
        name = ellipsize(bf, 15.f, name, w - 190.f);
        dl->AddText(bf, 15.f, ImVec2(p.x + 16.f, p.y + 12.f), c32(pal.text), name.c_str());
        const char* st = downloading ? "downloading" : (it.status == dl::Status::Queued ? "queued" : (it.status == dl::Status::Done ? "saved" : "failed"));
        ImVec4 stc = downloading || it.status == dl::Status::Done ? pal.accent : (failed ? pal.danger : pal.dim);
        float stw = f->CalcTextSizeA(12.5f, FLT_MAX, 0.f, st).x;
        dl->AddText(f, 12.5f, ImVec2(p.x + w - 16.f - stw, p.y + 15.f), c32(stc), st);
        std::string url = ellipsize(f, 12.5f, it.url, w - 32.f);
        dl->AddText(f, 12.5f, ImVec2(p.x + 16.f, p.y + 36.f), c32(pal.dim), url.c_str());
        if (downloading) {
            float frac = it.total > 0 ? it.progress : (0.5f + 0.5f * std::sin(animTime * 4.f) * 0.35f);
            frac = std::max(0.f, std::min(1.f, frac));
            ImVec2 t0(p.x + 16.f, p.y + 60.f), t1(p.x + w - 16.f, p.y + 66.f);
            dl->AddRectFilled(t0, t1, c32(withA(pal.text, 0.14f)), 3.f);
            dl->AddRectFilled(t0, ImVec2(t0.x + std::max(6.f, (t1.x - t0.x) * frac), t1.y), c32(pal.accent), 3.f);
            char info[96];
            if (it.total > 0)
                std::snprintf(info, sizeof(info), "%.0f%%  (%lld / %lld KB)", it.progress * 100.f, it.bytes / 1024, it.total / 1024);
            else
                std::snprintf(info, sizeof(info), "%lld KB", it.bytes / 1024);
            dl->AddText(f, 11.5f, ImVec2(p.x + 16.f, p.y + 72.f), c32(pal.dim), info);
        } else if (failed) {
            std::string err = ellipsize(f, 12.f, it.error.empty() ? "download failed" : ("failed - " + it.error), w - 32.f);
            dl->AddText(f, 12.f, ImVec2(p.x + 16.f, p.y + 56.f), c32(pal.danger), err.c_str());
        } else if (it.status == dl::Status::Queued) {
            dl->AddText(f, 12.f, ImVec2(p.x + 16.f, p.y + 56.f), c32(pal.dim), "waiting in queue");
        } else {
            dl->AddText(f, 12.f, ImVec2(p.x + 16.f, p.y + 56.f), c32(pal.accent), "saved to library");
        }
        ImGui::Dummy(ImVec2(w, cardH));
        ImGui::PopID();
    }

    ImGui::Dummy(ImVec2(0, 4));
    if (accentButton("clear finished", false, ImVec2(150, 34))) downloader.clearFinished();
    ImGui::SameLine();
    ImGui::TextColored(pal.dim, "%d downloaded", downloader.doneCount());
    ImGui::PopStyleVar();
}


// ---------------------------------------------------------------------------
// Last.fm
// ---------------------------------------------------------------------------
void App::drawLastfmTab(ImVec2)
{
    pageTitle("Last.fm", "scrobbling");
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12, 4));

    lastfm::Snapshot snap = lastfm::snapshot();
    if (!cfg.lastfmSession.empty())
        ImGui::TextColored(pal.accent, "connected as %s", cfg.lastfmUser.empty() ? snap.user.c_str() : cfg.lastfmUser.c_str());
    else
        ImGui::TextColored(pal.dim, "not connected");

    section("API credentials");
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(pal.dim, "bring your own API key/secret from last.fm/api/account/create and paste them here. they are saved in mish_config.txt on this device.");
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, 4));
    float inW = std::min(420.f, ImGui::GetContentRegionAvail().x);
    bool credChanged = false;
    ImGui::TextColored(pal.dim, "api key");
    ImGui::Dummy(ImVec2(0, 1));
    credChanged |= uiInput("##lfkey", cfg.lastfmKey, 120, "paste API key", false, inW);
    ImGui::Dummy(ImVec2(0, 4));
    ImGui::TextColored(pal.dim, "api secret");
    ImGui::Dummy(ImVec2(0, 1));
    credChanged |= uiInput("##lfsecret", cfg.lastfmSecret, 120, "paste API secret", true, inW);
    if (credChanged) {
        lastfm::configure(cfg.lastfmKey, cfg.lastfmSecret, cfg.lastfmSession, cfg.lastfmUser);
        dirty = true;
    }

    section("connection");
    ImGui::Dummy(ImVec2(0, 4));
    if (accentButton("connect in browser", true, ImVec2(200, 38))) {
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
    ImGui::SameLine(0, 8);
    if (accentButton("finish connection", false, ImVec2(200, 38))) {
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
    ImGui::SameLine(0, 8);
    if (accentButton("disconnect", false, ImVec2(130, 38))) {
        lastfm::disconnect();
        cfg.lastfmSession.clear();
        cfg.lastfmUser.clear();
        cfg.lastfmStatus = "Disconnected";
        dirty = true;
    }
    if (!lfToken.empty()) ImGui::TextColored(pal.dim, "pending token: %s", lfToken.c_str());

    section("status");
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(pal.dim, "last status: %s", cfg.lastfmStatus.empty() ? "none yet" : cfg.lastfmStatus.c_str());
    ImGui::PopTextWrapPos();
    snap = lastfm::snapshot();
    ImGui::TextColored(pal.dim, "offline scrobbles waiting: %d", snap.offlineCount);
    ImGui::TextColored(pal.dim, "queue file: mish_scrobbles.txt");
    if (!cfg.lastfmSession.empty() && snap.offlineCount > 0) {
        ImGui::Dummy(ImVec2(0, 2));
        if (accentButton("flush offline scrobbles", false, ImVec2(210, 34))) lastfm::flushOffline();
    }

    if (!snap.offlineLabels.empty()) {
        ImGui::Dummy(ImVec2(0, 4));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImFont* f = ImGui::GetFont();
        float w = ImGui::GetContentRegionAvail().x;
        int lines = std::min((int)snap.offlineLabels.size(), 8);
        float panelH = 20.f + lines * 22.f;
        ImVec2 p = ImGui::GetCursorScreenPos();
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + panelH), c32(withA(pal.text, pal.light ? 0.045f : 0.065f)), 14.f);
        for (int i = 0; i < lines; ++i) {
            std::string lbl = ellipsize(f, 13.f, snap.offlineLabels[(size_t)i], w - 32.f);
            dl->AddText(f, 13.f, ImVec2(p.x + 16.f, p.y + 12.f + i * 22.f), c32(pal.dim), lbl.c_str());
        }
        ImGui::Dummy(ImVec2(w, panelH));
    }
    ImGui::PopStyleVar();
}


// ---------------------------------------------------------------------------
// About
// ---------------------------------------------------------------------------
void App::drawAboutTab(ImVec2)
{
    section("about mish");
    ImGui::PushFont(gUiLogoFont ? gUiLogoFont : nullptr, 42.0f);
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
    if (uiRowToggle("enable discord status", cfg.discordEnabled)) dirty = true;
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
    pageTitle("Settings");
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(12, 4));

    section("Appearance");
    static const char* layoutNames[] = {"Classic", "Vinyl", "Minimal"};
    int layout = cfg.layout;
    if (uiRowCombo("layout", layout, layoutNames, 3)) {
        cfg.layout = std::max(0, std::min(2, layout));
        dirty = true;
    }
    static const char* themeNames[] = {"Smoked", "AMOLED", "Clear"};
    int theme = cfg.theme;
    if (uiRowCombo("theme preset", theme, themeNames, 3)) {
        cfg.theme = std::max(0, std::min(2, theme));
        dirty = true;
    }
    if (uiRowToggle("accent colour from album art", cfg.accentFromArt)) dirty = true;
    if (uiRowToggle("blurred album art background", cfg.blurredBg)) {
        dirty = true;
        blurredFor.clear();
        blurDirty = true;
    }
    if (uiRowSlider("background blur", cfg.bgBlur, 0.f, 20.f, "%.1f")) {
        dirty = true;
        blurredFor.clear();
        blurDirty = true;
    }
    if (uiRowSlider("art corner radius", cfg.bgRadius, 0.f, 32.f, "%.0f")) dirty = true;

    section("Custom theme editor");
    if (uiRowToggle("use custom theme (overrides preset)", cfg.customTheme)) dirty = true;
    if (uiRowColor("background colour", cfg.customBg)) dirty = true;
    if (uiRowColor("accent colour", cfg.customAccent)) dirty = true;
    if (uiRowColor("background tint", cfg.customTint)) dirty = true;
    if (uiRowSlider("custom background blur", cfg.customBlur, 0.f, 20.f, "%.1f")) {
        dirty = true;
        customBgLoadedFrom.clear();
    }
    ImGui::TextColored(pal.dim, "background image path");
    ImGui::Dummy(ImVec2(0, 1));
    float pathW = std::min(420.f, std::max(180.f, ImGui::GetContentRegionAvail().x - 190.f));
    uiInput("##bgpath", customBgInput, 400, "path to an image", false, pathW);
    ImGui::SameLine(0, 8);
    if (accentButton("browse...", false, ImVec2(100, 34))) {
        std::string f = openFileDialog({"png", "jpg", "jpeg", "bmp", "webp"});
        if (!f.empty()) customBgInput = f;
    }
    ImGui::SameLine(0, 8);
    if (accentButton("clear", false, ImVec2(72, 34))) customBgInput.clear();
    if (customBgInput != cfg.customBgImage) {
        cfg.customBgImage = customBgInput;
        customBgLoadedFrom.clear();
        dirty = true;
    }
    ImGui::Dummy(ImVec2(0, 2));
    static const char* motionNames[] = {"Still", "Slow scrolling", "Tilt parallax"};
    int motion = cfg.motion;
    if (uiRowCombo("background motion", motion, motionNames, 3)) {
        cfg.motion = std::max(0, std::min(2, motion));
        dirty = true;
    }

    section("Special artist modes");
    if (uiRowToggle("special artist modes (auto by track/artist)", cfg.artistModesEnabled)) dirty = true;
    static const char* artistModeNames[] = {
        "Auto (match playing track)", "underscores", "Jane Remover", "Do It video",
        "Beauty Sleep video", "SMILE! :D plus+ album wall"
    };
    int am = cfg.artistMode;
    if (uiRowCombo("artist mode", am, artistModeNames, 6)) {
        cfg.artistMode = std::max(0, std::min(5, am));
        dirty = true;
    }
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(pal.dim, "auto: underscores -> white theme + IMG_0451, Jane Remover -> IMG_0465, Do It -> synced video art, Beauty Sleep -> looping video background, SMILE! :D plus+ -> album wall. real mobile assets live in assets/backgrounds.");
    ImGui::PopTextWrapPos();

    section("Playback");
    if (uiRowToggle("AutoMix", cfg.automix)) dirty = true;
    static const char* autoStyleNames[] = {"Auto (crossfade)", "Crossfade", "Filter sweep", "Echo freeze", "Tape stop"};
    int ams = cfg.automixStyle;
    if (uiRowCombo("automix transition", ams, autoStyleNames, 5)) {
        cfg.automixStyle = std::max(0, std::min(4, ams));
        dirty = true;
    }
    if (uiRowSlider("automix overlap", cfg.automixSeconds, 1.f, 10.f, "%.0f s")) dirty = true;
    if (uiRowSlider("volume", cfg.volume, 0.f, 100.f, "%.0f")) dirty = true;
#ifndef __APPLE__
    if (uiRowToggle("winamp-style now playing popup", cfg.popupEnabled)) dirty = true;
#endif
    if (uiRowToggle("discord rich presence", cfg.discordEnabled)) dirty = true;
    ImGui::Dummy(ImVec2(0, 4));
    if (accentButton(visualizer && visualizer->isCalmMode() ? "visualizer: calm" : "visualizer: portal", false, ImVec2(190, 34))) {
        if (visualizer) visualizer->toggleCalmMode();
    }
    ImGui::SameLine();
    ImGui::TextColored(pal.dim, "background visualizer style");

    section("Library");
    ImGui::PushTextWrapPos(0.f);
    ImGui::TextColored(pal.dim, "music folder: %s", cfg.musicDir.c_str());
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, 4));
    if (accentButton("change music folder...", false, ImVec2(200, 34))) {
        std::string f = openFolderDialog();
        if (!f.empty()) {
            cfg.musicDir = f;
            dirty = true;
            downloader.setDestination(f);
            rescanLibrary();
            autoScanClock.restart();
        }
    }
    ImGui::SameLine(0, 8);
    if (accentButton("rescan now", false, ImVec2(130, 34))) {
        rescanLibrary();
        autoScanClock.restart();
    }
    ImGui::SameLine(0, 8);
    if (accentButton("clear imported folders/files", false, ImVec2(240, 34))) {
        cfg.extraFolders.clear();
        cfg.extraFiles.clear();
        dirty = true;
        rescanLibrary();
    }
    ImGui::TextColored(pal.dim, "imported %zu folder(s) and %zu file(s)", cfg.extraFolders.size(), cfg.extraFiles.size());

    section("Profile");
    ImGui::PushID("profile_name");
    ImGui::TextColored(pal.dim, "name");
    ImGui::Dummy(ImVec2(0, 1));
    if (uiInput("##name", cfg.mishName, 48, "your name", false, std::min(320.f, ImGui::GetContentRegionAvail().x))) dirty = true;
    ImGui::PopID();
    ImGui::TextColored(pal.dim, "mish id: %s", cfg.mishId.empty() ? "none" : cfg.mishId.c_str());
    ImGui::Dummy(ImVec2(0, 4));
    if (accentButton("generate new Mish ID", false, ImVec2(190, 34))) {
        cfg.mishId = makeMishId();
        dirty = true;
    }
    ImGui::SameLine(0, 8);
    if (accentButton("run setup wizard again", false, ImVec2(210, 34))) {
        cfg.setupComplete = false;
        setupStep = 0;
        setupPath = cfg.musicDir;
        setupError.clear();
        stopPlayback();
    }

    section("Config");
    if (accentButton("save settings now", true, ImVec2(180, 36))) {
        app::saveConfig(cfg);
        dirty = false;
    }
    ImGui::SameLine();
    ImGui::TextColored(pal.dim, "settings also save automatically");

    ImGui::PopStyleVar();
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
