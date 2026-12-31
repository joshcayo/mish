#include "ui.h"
#include "platform.h"
#include "pathutil.h"
#include "lastfm.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <thread>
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
            float bw = s * 0.26f, bh = s * 0.86f, gap = s * 0.12f;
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
        case IC_Menu: {
            for (int i = -1; i <= 1; ++i)
                dl->AddLine(ImVec2(c.x - h * 0.62f, c.y + i * h * 0.42f), ImVec2(c.x + h * 0.62f, c.y + i * h * 0.42f), col, th);
            break;
        }
        case IC_Brush: {
            dl->AddLine(ImVec2(c.x + h * 0.42f, c.y - h * 0.62f), ImVec2(c.x - h * 0.20f, c.y + h * 0.28f), col, th * 1.3f);
            dl->AddCircleFilled(ImVec2(c.x - h * 0.44f, c.y + h * 0.52f), std::max(2.2f, s * 0.16f), col, 14);
            break;
        }
        case IC_Sliders: {
            for (int i = -1; i <= 1; ++i) {
                float y = c.y + i * h * 0.56f;
                dl->AddLine(ImVec2(c.x - h * 0.78f, y), ImVec2(c.x + h * 0.78f, y), col, th * 0.8f);
                float kx = c.x + (i == -1 ? -h * 0.28f : (i == 0 ? h * 0.36f : -h * 0.02f));
                dl->AddCircleFilled(ImVec2(kx, y), std::max(2.2f, s * 0.13f), col, 12);
            }
            break;
        }
        case IC_Heart:
        case IC_HeartFill: {
            float r = s * 0.21f;
            ImVec2 l(c.x - r * 0.92f, c.y - r * 0.30f), rr(c.x + r * 0.92f, c.y - r * 0.30f);
            if (icon == IC_HeartFill) {
                dl->AddCircleFilled(l, r, col, 20);
                dl->AddCircleFilled(rr, r, col, 20);
                dl->AddTriangleFilled(ImVec2(c.x - r * 1.86f, c.y + r * 0.05f), ImVec2(c.x + r * 1.86f, c.y + r * 0.05f), ImVec2(c.x, c.y + s * 0.46f), col);
            } else {
                dl->AddCircle(l, r, col, 20, th);
                dl->AddCircle(rr, r, col, 20, th);
                dl->AddLine(ImVec2(c.x - r * 1.82f, c.y - r * 0.02f), ImVec2(c.x, c.y + s * 0.45f), col, th);
                dl->AddLine(ImVec2(c.x + r * 1.82f, c.y - r * 0.02f), ImVec2(c.x, c.y + s * 0.45f), col, th);
            }
            break;
        }
        case IC_Grid: {
            float q = s * 0.30f, g = s * 0.10f;
            for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) {
                ImVec2 a(c.x - q - g * 0.5f + i * (q + g), c.y - q - g * 0.5f + j * (q + g));
                dl->AddRect(a, ImVec2(a.x + q, a.y + q), col, s * 0.06f, 0, th);
            }
            break;
        }
        case IC_List: {
            for (int i = -1; i <= 1; ++i) {
                float y = c.y + i * h * 0.50f;
                dl->AddCircleFilled(ImVec2(c.x - h * 0.68f, y), std::max(1.5f, s * 0.07f), col, 10);
                dl->AddLine(ImVec2(c.x - h * 0.40f, y), ImVec2(c.x + h * 0.70f, y), col, th);
            }
            break;
        }
        case IC_Camera: {
            dl->AddRectFilled(ImVec2(c.x - h * 0.74f, c.y - h * 0.44f), ImVec2(c.x + h * 0.74f, c.y + h * 0.58f), col, s * 0.12f);
            dl->AddRectFilled(ImVec2(c.x - h * 0.28f, c.y - h * 0.66f), ImVec2(c.x + h * 0.28f, c.y - h * 0.40f), col, s * 0.06f);
            dl->AddCircleFilled(c, h * 0.28f, IM_COL32(20, 20, 24, 255), 16);
            break;
        }
        case IC_Person: {
            dl->AddCircleFilled(ImVec2(c.x, c.y - h * 0.36f), h * 0.34f, col, 18);
            dl->AddRectFilled(ImVec2(c.x - h * 0.62f, c.y + h * 0.10f), ImVec2(c.x + h * 0.62f, c.y + h * 0.70f), col, h * 0.30f);
            break;
        }
        case IC_Back: {
            dl->AddLine(ImVec2(c.x + h * 0.30f, c.y - h * 0.60f), ImVec2(c.x - h * 0.34f, c.y), col, th);
            dl->AddLine(ImVec2(c.x - h * 0.34f, c.y), ImVec2(c.x + h * 0.30f, c.y + h * 0.60f), col, th);
            break;
        }
        case IC_Trash: {
            dl->AddLine(ImVec2(c.x - h * 0.64f, c.y - h * 0.42f), ImVec2(c.x + h * 0.64f, c.y - h * 0.42f), col, th);
            dl->AddLine(ImVec2(c.x - h * 0.22f, c.y - h * 0.62f), ImVec2(c.x + h * 0.22f, c.y - h * 0.62f), col, th);
            dl->AddRect(ImVec2(c.x - h * 0.46f, c.y - h * 0.24f), ImVec2(c.x + h * 0.46f, c.y + h * 0.66f), col, 3.f, 0, th);
            break;
        }
        case IC_Up: {
            dl->AddLine(ImVec2(c.x - h * 0.56f, c.y + h * 0.26f), ImVec2(c.x, c.y - h * 0.32f), col, th);
            dl->AddLine(ImVec2(c.x, c.y - h * 0.32f), ImVec2(c.x + h * 0.56f, c.y + h * 0.26f), col, th);
            break;
        }
        case IC_Down: {
            dl->AddLine(ImVec2(c.x - h * 0.56f, c.y - h * 0.26f), ImVec2(c.x, c.y + h * 0.32f), col, th);
            dl->AddLine(ImVec2(c.x, c.y + h * 0.32f), ImVec2(c.x + h * 0.56f, c.y - h * 0.26f), col, th);
            break;
        }
        case IC_Music: {
            dl->AddLine(ImVec2(c.x + h * 0.10f, c.y - h * 0.64f), ImVec2(c.x + h * 0.10f, c.y + h * 0.36f), col, th);
            dl->AddLine(ImVec2(c.x + h * 0.10f, c.y - h * 0.64f), ImVec2(c.x + h * 0.66f, c.y - h * 0.44f), col, th);
            dl->AddCircleFilled(ImVec2(c.x - h * 0.10f, c.y + h * 0.42f), h * 0.30f, col, 14);
            dl->AddCircleFilled(ImVec2(c.x + h * 0.46f, c.y + h * 0.60f), h * 0.26f, col, 14);
            break;
        }
        case IC_X: {
            dl->AddLine(ImVec2(c.x - h * 0.52f, c.y - h * 0.52f), ImVec2(c.x + h * 0.52f, c.y + h * 0.52f), col, th);
            dl->AddLine(ImVec2(c.x + h * 0.52f, c.y - h * 0.52f), ImVec2(c.x - h * 0.52f, c.y + h * 0.52f), col, th);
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
        const ThemeDef* th = (activeCustomTheme >= 0 && activeCustomTheme < (int)themes.size()) ? &themes[(size_t)activeCustomTheme] : nullptr;
        bool wantBlur = cfg.blurredBg;
        float radius = cfg.bgBlur;
        if (th) {
            if (!th->bgImage.empty()) { blurredTex.reset(); blurredFor.clear(); return; }
            if (th->overridesBlur) { wantBlur = th->blurEnabled; radius = th->blurRadius; }
            else wantBlur = th->blurEnabled ? true : wantBlur;
        }
        if (wantBlur) {
            if (!blurredTex || blurredFor != t->fullPath || std::fabs(blurredRadius - radius) > 0.01f) {
                blurredTex = makeBlurredTexture(*t->albumArt, std::max(0.f, radius * 0.2f));
                blurredFor = t->fullPath;
                blurredRadius = radius;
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
        if (cfg.artistMode == 5) return cfg.smileWall ? 5 : 0;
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
    if (eqiTrim(t->album, "SMILE! :D plus+")) return cfg.smileWall ? 5 : 0;
    if (eqiTrim(t->artist, "Jane Remover")) return 2;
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
    ImVec4 defaultAccent(0.651f, 0.890f, 0.631f, 1.f); // mishGreen #A6E3A1
    ImVec4 mainText(0.961f, 0.961f, 0.969f, 1.f);        // #F5F5F7
    const ThemeDef* th = (activeCustomTheme >= 0 && activeCustomTheme < (int)themes.size())
                             ? &themes[(size_t)activeCustomTheme] : nullptr;

    if (th) {
        p.bgTop = ImVec4(th->bg[0], th->bg[1], th->bg[2], 1.f);
        p.bgBot = mix4(p.bgTop, ImVec4(0, 0, 0, 1), 0.38f);
        light = luminance(p.bgTop) > 0.55f;
        defaultAccent = ImVec4(th->accent[0], th->accent[1], th->accent[2], 1.f);
        mainText = ImVec4(th->main[0], th->main[1], th->main[2], 1.f);
    } else if (cfg.customTheme) { // legacy custom colour editor
        p.bgTop = ImVec4(cfg.customBg[0], cfg.customBg[1], cfg.customBg[2], 1.f);
        p.bgBot = mix4(p.bgTop, ImVec4(0, 0, 0, 1), 0.35f);
        light = luminance(p.bgTop) > 0.55f;
        defaultAccent = ImVec4(cfg.customAccent[0], cfg.customAccent[1], cfg.customAccent[2], 1.f);
    } else if (cfg.theme == 1) { // AMOLED
        p.bgTop = ImVec4(0, 0, 0, 1);
        p.bgBot = ImVec4(0, 0, 0, 1);
    } else if (cfg.theme == 2) { // Clear: frosted glass over colour (green -> blue -> purple)
        p.bgTop = ImVec4(0.13f, 0.19f, 0.22f, 1.f);
        p.bgBot = ImVec4(0.10f, 0.08f, 0.17f, 1.f);
    } else { // Smoked: soft charcoal
        p.bgTop = ImVec4(0.10f, 0.10f, 0.115f, 1.f);
        p.bgBot = ImVec4(0.03f, 0.03f, 0.04f, 1.f);
    }

    ImVec4 accentC = (cfg.accentFromArt && accentFromArtNow) ? accent : defaultAccent;
    if (light && luminance(accentC) > 0.6f) accentC = mix4(accentC, ImVec4(0, 0, 0, 1), 0.35f);

    p.accent = accentC;
    p.light = light;
    p.text = light ? ImVec4(0.06f, 0.06f, 0.08f, 1.f) : mainText;
    p.dim = light ? ImVec4(0.38f, 0.38f, 0.43f, 1.f) : ImVec4(0.58f, 0.58f, 0.64f, 1.f);
    p.panel = light ? ImVec4(1, 1, 1, 0.72f) : ImVec4(1, 1, 1, 0.06f);
    p.panel2 = light ? ImVec4(0, 0, 0, 0.06f) : ImVec4(1, 1, 1, 0.09f);
    p.border = light ? ImVec4(0, 0, 0, 0.08f) : ImVec4(1, 1, 1, 0.09f);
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
// SMILE! :D plus+ album-art wall (mobile SmilePlusAlbumWall: grid of the
// current album art, rows scroll in opposite directions, speed follows BPM,
// everything pulses with the beat).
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
    } else if (specialMode() == 5) {
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, 255));
        const Track* tr = currentTrack();
        const sf::Texture* art = tr ? tr->albumArt.get() : nullptr;
        if (art) {
            const float tile = 150.f;
            const float spacing = 8.f;
            const float step = tile + spacing;
            const float offset = std::fmod(wallScroll, step);
            float pulse = std::max(0.f, std::min(1.f, beatIntensity));
            float scale = 1.f + pulse * 0.008f;
            int cols = (int)(size.x / step) + 4;
            int rows = (int)(size.y / step) + 5;
            float cx = size.x * 0.5f, cy = size.y * 0.5f;
            for (int r = -rows / 2 - 1; r <= rows / 2 + 1; ++r) {
                float dir = (r & 1) ? -1.f : 1.f;
                float o = offset * dir;
                for (int c = -cols / 2 - 1; c <= cols / 2 + 1; ++c) {
                    float x = cx + c * step + o;
                    float y = cy + r * step;
                    float hs = tile * 0.5f * scale;
                    if (x + hs < -spacing || x - hs > size.x + spacing || y + hs < -spacing || y - hs > size.y + spacing) continue;
                    dl->AddImageRounded(texId(*art), ImVec2(x - hs, y - hs), ImVec2(x + hs, y + hs),
                                        ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), 6.f);
                }
            }
        }
    }

    dl->PopClipRect();
}

void App::drawBackground(ImDrawList* dl, ImVec2 size)
{
    const int mode = specialMode();
    const ThemeDef* th = (activeCustomTheme >= 0 && activeCustomTheme < (int)themes.size())
                             ? &themes[(size_t)activeCustomTheme] : nullptr;

    auto vignette = [&](int va, int vbm) {
        dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(size.x, 90.f),
            IM_COL32(0, 0, 0, va), IM_COL32(0, 0, 0, va), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
        dl->AddRectFilledMultiColor(ImVec2(0, size.y - 150.f), size,
            IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, vbm), IM_COL32(0, 0, 0, vbm));
    };

    // Full-bleed special backgrounds from the real mobile assets.
    if (mode == 4 && beautySleepVideo && beautySleepVideo->ok() && beautySleepVideo->texture()) {
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, 255));
        drawCoverFull(dl, *beautySleepVideo->texture(), size, 1.f, ImVec4(1, 1, 1, 1));
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, tab == 1 ? 51 : 122));
        vignette(70, 85);
        return;
    }
    if (mode == 1 && underscoresBg) {
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(255, 255, 255, 255));
        drawCoverFull(dl, *underscoresBg, size, 1.f, ImVec4(1, 1, 1, 1));
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, tab == 1 ? 0 : 26));
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(255, 255, 255, tab == 1 ? 41 : 20));
        vignette(10, 14);
        return;
    }
    if (mode == 2 && janeBg) {
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, 255));
        drawCoverFull(dl, *janeBg, size, 1.f, ImVec4(1, 1, 1, 1));
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, tab == 1 ? 64 : 120));
        vignette(70, 95);
        return;
    }

    // Base fill.
    dl->AddRectFilledMultiColor(ImVec2(0, 0), size,
        c32(pal.bgTop), c32(pal.bgTop), c32(pal.bgBot), c32(pal.bgBot));

    // Clear base theme: frosted glass over colour (green -> blue -> purple).
    if (!th && !cfg.customTheme && cfg.theme == 2) {
        dl->AddRectFilledMultiColor(ImVec2(0, 0), size,
            IM_COL32(166, 227, 161, 92), IM_COL32(90, 140, 220, 64),
            IM_COL32(120, 220, 170, 70), IM_COL32(150, 100, 220, 92));
        dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(255, 255, 255, 14));
    }

    if (th && !th->bgImage.empty()) {
        // Custom theme background picture with theme blur, tint and motion.
        std::string key = th->bgImage + "#" + std::to_string((int)(th->blurRadius * 10.f + 0.5f)) + (th->blurEnabled ? "b" : "n");
        if (customBgLoadedFrom != key) {
            customBgLoadedFrom = key;
            customBgTex.reset();
            sf::Texture raw;
            if (raw.loadFromFile(th->bgImage)) {
                if (th->blurEnabled && th->blurRadius > 0.5f) {
                    customBgTex = makeBlurredTexture(raw, th->blurRadius * 0.2f);
                } else {
                    auto t2 = std::make_shared<sf::Texture>();
                    if (t2->loadFromFile(th->bgImage)) customBgTex = t2;
                }
            }
        }
        if (customBgTex) {
            float ox = 0.f, oy = 0.f;
            const float zoom = (th->motion == 0) ? 1.04f : 1.22f;
            if (th->motion == 1) {
                float ph = animTime * 0.2f;
                ox = std::sin(ph) * 0.09f;
                oy = std::cos(ph * 0.7f) * 0.05f;
            } else if (th->motion == 2) {
                ImVec2 m = ImGui::GetIO().MousePos;
                if (size.x > 1.f && size.y > 1.f) {
                    ox = -(m.x / size.x - 0.5f) * 0.18f;
                    oy = -(m.y / size.y - 0.5f) * 0.10f;
                }
            }
            const float half = 0.5f / zoom;
            ImVec2 uv0(0.5f - half + ox, 0.5f - half + oy);
            ImVec2 uv1(0.5f + half + ox, 0.5f + half + oy);
            dl->AddImage(texId(*customBgTex), ImVec2(0, 0), size, uv0, uv1, IM_COL32(255, 255, 255, 255));
        }
        float a = std::max(0.f, std::min(0.9f, (float)th->overlay));
        dl->AddRectFilled(ImVec2(0, 0), size, c32(ImVec4(th->bg[0], th->bg[1], th->bg[2], 1.f), a));
    } else if (cfg.customTheme && !cfg.customBgImage.empty() && !th) {
        std::string key = cfg.customBgImage + "#" + std::to_string((int)(cfg.customBlur * 10.f + 0.5f));
        if (customBgLoadedFrom != key) {
            customBgLoadedFrom = key;
            customBgTex.reset();
            sf::Texture raw;
            if (raw.loadFromFile(cfg.customBgImage)) {
                if (cfg.customBlur > 0.05f) customBgTex = makeBlurredTexture(raw, cfg.customBlur);
                else { auto t2 = std::make_shared<sf::Texture>(); if (t2->loadFromFile(cfg.customBgImage)) customBgTex = t2; }
            }
        }
        if (customBgTex) {
            ImVec4 tint(cfg.customTint[0], cfg.customTint[1], cfg.customTint[2], 1.f);
            drawTextureCover(dl, *customBgTex, size, 0.9f, tint);
        }
    } else if (cfg.blurredBg && blurredTex) {
        // Full-bleed Apple Music style backdrop: blurred cover floods the window
        // and fades through title / seek / transport into the base theme.
        bool hero = (tab == 1 && mode == 0 && !doItVideoActive());
        if (hero) {
            drawTextureCover(dl, *blurredTex, size, 0.97f, ImVec4(1, 1, 1, 1));
            dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(size.x, 110.f),
                IM_COL32(0, 0, 0, 60), IM_COL32(0, 0, 0, 60), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
            float y0 = size.y * 0.34f, ym = size.y * 0.62f;
            ImU32 c0 = c32(pal.bgBot, 0.f), c1 = c32(pal.bgBot, 0.52f), c2 = c32(pal.bgBot, 0.88f);
            dl->AddRectFilledMultiColor(ImVec2(0, y0), ImVec2(size.x, ym), c0, c0, c1, c1);
            dl->AddRectFilledMultiColor(ImVec2(0, ym), size, c1, c1, c2, c2);
        } else {
            drawTextureCover(dl, *blurredTex, size, 0.80f, ImVec4(1, 1, 1, 1));
            dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, 112));
            dl->AddRectFilledMultiColor(ImVec2(0, 0), size,
                IM_COL32(0, 0, 0, 60), IM_COL32(0, 0, 0, 60),
                IM_COL32(0, 0, 0, 170), IM_COL32(0, 0, 0, 170));
        }
    }

    if (mode == 5 || doItVideoActive()) drawArtistMode(dl, size);
    if (mode == 5) dl->AddRectFilled(ImVec2(0, 0), size, IM_COL32(0, 0, 0, tab == 1 ? 96 : 128));

    bool heroNow = (cfg.blurredBg && blurredTex && tab == 1 && mode == 0 && !doItVideoActive());
    int va = heroNow ? 46 : 85;
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(size.x, 90.f),
        IM_COL32(0, 0, 0, va), IM_COL32(0, 0, 0, va), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
    dl->AddRectFilledMultiColor(ImVec2(0, size.y - 150.f), size,
        IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
        IM_COL32(0, 0, 0, heroNow ? 40 : 105), IM_COL32(0, 0, 0, heroNow ? 40 : 105));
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
    dl->AddCircleFilled(ImVec2(cx, ky), (active || hov) ? 8.f : 6.5f, (active || hov) ? c32(pal.accent) : c32(pal.text), 24);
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
        bool haveSpec = false;
        for (int k = 0; k < specN; ++k) if (spec[(size_t)k] > 0.02f) { haveSpec = true; break; }
        if (haveSpec) {
            int src = (int)(((long long)i * specN) / bars);
            src = std::max(0, std::min(specN - 1, src));
            m = std::max(0.f, std::min(1.f, spec[(size_t)src]));
        } else {
            // no analyser data (no audio device / paused): show a gentle BPM-less wave
            float ph = (float)i * 0.42f;
            float tt = animTime;
            float env = 0.35f + 0.25f * std::sin(ph * 0.31f + 0.7f);
            m = env * (0.55f + 0.45f * std::sin(ph + tt * 2.6f)) + 0.10f * std::sin(ph * 2.7f - tt * 4.1f);
            m = std::max(0.05f, std::min(1.f, m));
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
// Shared helpers for the mobile shell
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

static void drawSetupFolderGlyph(ImDrawList* dl, ImVec2 c, float s, ImU32 col)
{
    float w = s * 0.92f, h = s * 0.66f;
    ImVec2 a0(c.x - w * 0.5f, c.y - h * 0.5f + s * 0.08f);
    dl->AddRectFilled(ImVec2(a0.x, a0.y - s * 0.15f), ImVec2(a0.x + w * 0.44f, a0.y + s * 0.09f), col, s * 0.08f);
    dl->AddRectFilled(a0, ImVec2(a0.x + w, a0.y + h), col, s * 0.10f);
}

// ===========================================================================
// Mobile shell (port of the iOS app: MishLaunchFlow / ContentView / views)
// ===========================================================================
namespace {

const ImVec4 kInkOnAccent(0.07f, 0.094f, 0.063f, 1.f); // #121812 text on mishGreen
const ImVec4 kMishGreen(0.651f, 0.890f, 0.631f, 1.f);  // #A6E3A1

float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }
float easeOutCubic(float t) { t = clamp01(t); float u = 1.f - t; return 1.f - u * u * u; }
float easeInOut(float t) { t = clamp01(t); return t < 0.5f ? 2.f * t * t : 1.f - std::pow(-2.f * t + 2.f, 2.f) * 0.5f; }
float easeOutBack(float t) {
    t = clamp01(t);
    const float c1 = 1.70158f, c3 = c1 + 1.f;
    float u = t - 1.f;
    return 1.f + c3 * u * u * u + c1 * u * u;
}

std::string sanitizeUsername(const std::string& in)
{
    std::string out;
    for (unsigned char c : in) {
        if (c >= 'A' && c <= 'Z') out.push_back((char)(c - 'A' + 'a'));
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_') out.push_back((char)c);
    }
    return out;
}

std::string songCountLabel(int n)
{
    char b[64];
    std::snprintf(b, sizeof(b), "%d song%s", n, n == 1 ? "" : "s");
    return b;
}

std::string greetingFor(const std::string& name)
{
    if (name.empty()) return "";
    static std::mt19937 rng(std::random_device{}());
    int roll = (int)(rng() % 4);
    if (roll == 0) {
        static const char* variants[] = {"Hi", "Hio", "Hiu", "Hiou"};
        return std::string(variants[rng() % 4]) + ", " + name + ".";
    }
    std::time_t now = std::time(nullptr);
    std::tm* lt = std::localtime(&now);
    int h = lt ? lt->tm_hour : 12;
    if (h >= 23 || h < 5) return "Up late, " + name + "?";
    if (h < 12) return "Morning, " + name + ".";
    if (h < 17) return "Good afternoon, " + name + ".";
    return "Evening, " + name + ".";
}

// circle-clipped image
void drawCircleArt(ImDrawList* dl, const sf::Texture& tex, ImVec2 c, float r, float alpha)
{
    sf::Vector2u ts = tex.getSize();
    if (ts.x == 0 || ts.y == 0) return;
    float req = r * 2.f;
    float scale = std::max(req / (float)ts.x, req / (float)ts.y);
    float uvw = std::min(1.f, req / ((float)ts.x * scale));
    float uvh = std::min(1.f, req / ((float)ts.y * scale));
    ImVec2 uv0(0.5f - uvw * 0.5f, 0.5f - uvh * 0.5f);
    ImVec2 uv1(0.5f + uvw * 0.5f, 0.5f + uvh * 0.5f);
    dl->AddImageRounded(texId(tex), ImVec2(c.x - r, c.y - r), ImVec2(c.x + r, c.y + r),
                        uv0, uv1, IM_COL32(255, 255, 255, (int)(255 * alpha)), r, ImDrawFlags_RoundCornersAll);
}

// Soft drop shadow behind a rounded rect.
void drawShadow(ImDrawList* dl, ImVec2 a, ImVec2 b, float radius, float spread, float alpha)
{
    for (int i = 3; i >= 1; --i) {
        float e = spread * (float)i / 3.f;
        dl->AddRectFilled(ImVec2(a.x - e * 0.5f, a.y - e * 0.3f + spread * 0.35f),
                          ImVec2(b.x + e * 0.5f, b.y + e * 0.7f + spread * 0.35f),
                          IM_COL32(0, 0, 0, (int)(alpha * 255.f / (float)(i * 2))), radius + e * 0.5f);
    }
}

// Glassy card fill + hairline border (mobile .white.opacity(0.06) cards).
void drawCard(ImDrawList* dl, ImVec2 a, ImVec2 b, float radius, float fillA = 0.06f, bool border = true)
{
    dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, (int)(255 * fillA)), radius);
    if (border) dl->AddRect(a, b, IM_COL32(255, 255, 255, 28), radius, 0, 1.f);
}

void drawTextAt(ImDrawList* dl, ImFont* f, float size, ImVec2 pos, ImU32 col, const std::string& s)
{
    if (s.empty()) return;
    if (!f) f = ImGui::GetFont();
    if (!f) return;
    dl->AddText(f, size, pos, col, s.c_str());
}

ImVec2 textSize(ImFont* f, float size, const std::string& s)
{
    if (!f) f = ImGui::GetFont();
    if (!f) return ImVec2(0, 0);
    return f->CalcTextSizeA(size, FLT_MAX, 0.f, s.c_str());
}

// Vertically centred single line text (ellipsized to maxW).
void drawTextClipped(ImDrawList* dl, ImFont* f, float size, ImVec2 pos, float maxW, ImU32 col, const std::string& s)
{
    if (!f) f = ImGui::GetFont();
    std::string t = ellipsize(f, size, s, maxW);
    drawTextAt(dl, f, size, pos, col, t);
}

// Track artwork placeholder (mobile: 45-degree gradient #353639 -> #252629 with "m")
void drawArtPlaceholder(ImDrawList* dl, ImVec2 a, ImVec2 b, float radius)
{
    ImU32 c0 = IM_COL32(0x35, 0x36, 0x39, 255), c1 = IM_COL32(0x25, 0x26, 0x29, 255);
    dl->AddRectFilled(a, b, c1, radius);
    dl->AddRectFilledMultiColor(a, b, c0, c0, c1, c1);
    ImFont* f = gUiLogoFont ? gUiLogoFont : gUiBoldFont;
    float size = std::max(14.f, std::min(b.x - a.x, b.y - a.y) * 0.42f);
    if (f) {
        ImVec2 ts = f->CalcTextSizeA(size, FLT_MAX, 0.f, "m");
        dl->AddText(f, size, ImVec2((a.x + b.x - ts.x) * 0.5f, (a.y + b.y - ts.y) * 0.5f), IM_COL32(0xC9, 0xC9, 0xCD, 255), "m");
    }
}

// Album grouping (mobile MishAlbumGroup: artist + album, insertion order).
struct AlbumGroup {
    std::string artist;
    std::string album;
    std::vector<int> tracks;
};

std::vector<AlbumGroup> buildAlbums(const std::vector<Track>& tracks)
{
    std::vector<AlbumGroup> out;
    std::map<std::string, size_t> index;
    for (int i = 0; i < (int)tracks.size(); ++i) {
        std::string artist = trimStr(tracks[(size_t)i].artist);
        std::string album = trimStr(tracks[(size_t)i].album);
        if (artist.empty()) artist = "Unknown Artist";
        if (album.empty()) album = "Unknown Album";
        std::string key = lowerAscii(artist) + "\x1f" + lowerAscii(album);
        auto it = index.find(key);
        if (it == index.end()) {
            index[key] = out.size();
            out.push_back({artist, album, {i}});
        } else {
            out[it->second].tracks.push_back(i);
        }
    }
    return out;
}

const sf::Texture* firstArt(const std::vector<Track>& tracks, const std::vector<int>& idxs)
{
    for (int i : idxs) {
        if (i >= 0 && i < (int)tracks.size() && tracks[(size_t)i].albumArt) return tracks[(size_t)i].albumArt.get();
    }
    return nullptr;
}

// Playlist cover: custom cover first, then art of the first 8 songs.
const sf::Texture* playlistCover(App& app, int pi, std::shared_ptr<sf::Texture>& holder)
{
    holder.reset();
    if (pi < 0 || pi >= (int)app.cfg.playlists.size()) return nullptr;
    const app::Playlist& pl = app.cfg.playlists[(size_t)pi];
    if (!pl.coverPath.empty()) {
        holder = app.loadTexCached(pl.coverPath);
        if (holder) return holder.get();
    }
    int n = 0;
    for (const std::string& path : pl.paths) {
        for (const Track& t : app.tracks) {
            if (t.fullPath == path && t.albumArt) {
                holder = t.albumArt;
                return holder.get();
            }
        }
        if (++n >= 8) break;
    }
    return nullptr;
}

bool applePillOK(const Pal& pal, const char* id, const char* label, ImVec2 size, bool enabled = true, float fontSize = 15.f)
{
    ImGui::PushID(id);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton("##pill", size);
    bool hov = enabled && ImGui::IsItemHovered();
    bool act = enabled && ImGui::IsItemActive();
    if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float rad = size.y * 0.5f;
    ImVec2 a1(p.x + size.x, p.y + size.y);
    float a = enabled ? 1.f : 0.32f;
    ImVec4 base = pal.accent;
    ImVec4 col = act ? mix4(base, ImVec4(0, 0, 0, 1), 0.12f) : (hov ? mix4(base, ImVec4(1, 1, 1, 1), 0.12f) : base);
    dl->AddRectFilled(p, a1, c32(col, a), rad);
    ImFont* f = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImVec2 ts = textSize(f, fontSize, label);
    dl->AddText(f, fontSize, ImVec2(p.x + (size.x - ts.x) * 0.5f, p.y + (size.y - ts.y) * 0.5f - 0.5f),
                c32(kInkOnAccent, enabled ? 1.f : 0.55f), label);
    ImGui::PopID();
    return clicked && enabled;
}

} // namespace

// ---------------------------------------------------------------------------
// Theme Studio persistence (mish_themes.txt)
// ---------------------------------------------------------------------------
void App::loadThemes()
{
    themes.clear();
    activeCustomTheme = -1;
    std::ifstream f("mish_themes.txt");
    if (!f.is_open()) return;
    std::string line;
    auto floats = [](const std::string& s, float* out) {
        std::stringstream ss(s);
        std::string item;
        int i = 0;
        while (std::getline(ss, item, ',') && i < 3) { try { out[i] = std::stof(item); } catch (...) {} ++i; }
    };
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("active=", 0) == 0) {
            try { activeCustomTheme = std::stoi(line.substr(7)); } catch (...) {}
            continue;
        }
        if (line.rfind("theme=", 0) != 0) continue;
        std::vector<std::string> p;
        std::string cur;
        for (char c : line.substr(6)) {
            if (c == '\t') { p.push_back(cur); cur.clear(); } else cur.push_back(c);
        }
        p.push_back(cur);
        if (p.size() < 10) continue;
        ThemeDef t;
        t.name = p[0];
        floats(p[1], t.accent);
        floats(p[2], t.main);
        floats(p[3], t.bg);
        try { t.overlay = std::stof(p[4]); } catch (...) {}
        t.blurEnabled = p[5] == "1";
        try { t.blurRadius = std::stof(p[6]); } catch (...) {}
        t.overridesBlur = p[7] == "1";
        try { t.motion = std::stoi(p[8]); } catch (...) {}
        t.bgImage = p[9];
        t.accent[3] = t.main[3] = t.bg[3] = 1.f;
        themes.push_back(t);
    }
    if (activeCustomTheme < -1 || activeCustomTheme >= (int)themes.size()) activeCustomTheme = -1;
}

void App::saveThemes()
{
    std::ofstream f("mish_themes.txt");
    if (!f.is_open()) return;
    auto enc = [](const float* v) {
        std::ostringstream ss;
        ss.precision(5);
        ss << v[0] << "," << v[1] << "," << v[2];
        return ss.str();
    };
    auto clean = [](std::string s) {
        for (char& c : s) if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        return s;
    };
    f << "active=" << activeCustomTheme << "\n";
    for (const ThemeDef& t : themes) {
        f << "theme=" << clean(t.name) << '\t' << enc(t.accent) << '\t' << enc(t.main) << '\t' << enc(t.bg)
          << '\t' << t.overlay << '\t' << (t.blurEnabled ? "1" : "0") << '\t' << t.blurRadius
          << '\t' << (t.overridesBlur ? "1" : "0") << '\t' << t.motion << '\t' << clean(t.bgImage) << "\n";
    }
}

int App::activeThemeIndex() const { return activeCustomTheme; }

void App::applyThemeDeletion(int index)
{
    if (index < 0 || index >= (int)themes.size() || themes.size() <= 1) return;
    themes.erase(themes.begin() + index);
    if (activeCustomTheme == index) activeCustomTheme = themes.empty() ? -1 : 0;
    else if (activeCustomTheme > index) --activeCustomTheme;
    saveThemes();
    blurDirty = true;
}

// ---------------------------------------------------------------------------
// Splash / logo intro (MishLogoIntro)
// ---------------------------------------------------------------------------
void App::drawIntro()
{
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    if (!introStarted) {
        introStarted = true;
        introClock.restart();
        cfg.introSeen = true;
    }
    float t = introClock.getElapsedTime().asSeconds();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::Begin("##intro", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground |
                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(8, 8, 10, 255));

    ImFont* f = gUiLogoFont;
    if (!f) f = gUiBoldFont;
    const float fontSize = std::min(disp.x * 0.25f, 112.f) * 1.35f;
    const char* letters = "mish";
    const float centerX = disp.x * 0.5f, centerY = disp.y * 0.5f;

    float totalW = 0.f;
    float widths[4] = {0, 0, 0, 0};
    if (f) {
        for (int i = 0; i < 4; ++i) {
            char ch[2] = {letters[i], 0};
            widths[i] = f->CalcTextSizeA(fontSize, FLT_MAX, 0.f, ch).x;
            totalW += widths[i];
        }
    }
    float leftX = centerX - totalW * 0.5f;
    float baseY = centerY - fontSize * 0.56f;

    float glow = 0.f;
    if (t >= 0.85f) glow = t < 0.93f ? 1.f : std::max(0.f, 1.f - (t - 0.93f) / 0.6f);
    float curPulse = (t >= 0.85f && t < 0.93f) ? 1.f : (t >= 0.93f ? std::max(0.f, 1.f - (t - 0.93f) / 0.26f) : 0.f);
    float logoScale = 1.f + 0.07f * curPulse;

    auto drawEcho = [&](float startT, float dur, float endScale, float startOpacity) {
        float p = (t - startT) / dur;
        if (p < 0.f || p > 1.f || !f) return;
        float e = easeOutCubic(p);
        float sc = 1.f + (endScale - 1.f) * e;
        float alpha = startOpacity * (1.f - e);
        dl->AddText(f, fontSize * sc, ImVec2(centerX - totalW * sc * 0.5f, centerY - fontSize * sc * 0.56f),
                    IM_COL32(255, 255, 255, (int)(255 * alpha)), "mish");
    };
    drawEcho(0.85f, 0.70f, 1.4f, 0.45f);
    drawEcho(1.00f, 0.90f, 1.8f, 0.25f);

    if (f) {
        if (glow > 0.f) {
            for (int g = 6; g >= 1; --g) {
                dl->AddText(f, fontSize * logoScale, ImVec2(centerX - totalW * logoScale * 0.5f, centerY - fontSize * logoScale * 0.56f),
                            IM_COL32(255, 255, 255, (int)(16 * glow)), "mish");
            }
        }
        float x = leftX;
        for (int i = 0; i < 4; ++i) {
            float start = 0.3f + (float)i * 0.12f;
            float p = (t - start) / 0.38f;
            float e = p <= 0.f ? 0.f : easeOutBack(p);
            float alpha = clamp01(p * 2.2f);
            float offY = -(1.f - e) * fontSize * 1.4f;
            float sc = 1.f + (1.f - std::min(1.f, e)) * 0.25f;
            char ch[2] = {letters[i], 0};
            float w = widths[i];
            float es = sc * logoScale;
            ImVec2 pos(x + (w - w * es) * 0.5f, baseY + offY + fontSize * (1.f - es) * 0.5f);
            dl->AddText(f, fontSize * es, pos, IM_COL32(255, 255, 255, (int)(255 * alpha)), ch);
            x += w;
        }
        // Shine sweep: dark band masked over the logo
        float sh = (t - 1.1f) / 0.7f;
        if (sh > 0.f && sh < 1.f) {
            float e = easeInOut(sh);
            float bx = leftX + (-0.4f + 1.4f * e) * totalW;
            float bw = totalW * 0.4f;
            ImVec2 ts = f->CalcTextSizeA(fontSize, FLT_MAX, 0.f, "mish");
            ImVec2 basePos(centerX - ts.x * 0.5f, centerY - ts.y * 0.5f);
            ImVec2 textMin(basePos.x, basePos.y);
            ImVec2 textMax(basePos.x + ts.x, basePos.y + ts.y);
            dl->PushClipRect(ImVec2(std::max(textMin.x, bx), textMin.y), ImVec2(std::min(textMax.x, bx + bw), textMax.y), true);
            dl->AddText(f, fontSize, basePos, IM_COL32(8, 8, 10, 230), "mish");
            dl->PopClipRect();
        }
    }

    ImGui::End();
}

// ---------------------------------------------------------------------------
// Setup wizard (MishSetupWizard): folder -> theme -> layout -> save
// ---------------------------------------------------------------------------
void App::drawSetupWizard()
{
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float colW = columnWidth();
    const float x0 = (disp.x - colW) * 0.5f;

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::Begin("##setup", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground |
                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(8, 8, 10, 255));
    {
        ImVec4 a = pal.accent;
        dl->AddRectFilledMultiColor(ImVec2(0, disp.y * 0.25f), ImVec2(disp.x, disp.y), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                                    c32(withA(a, 0.24f)), c32(withA(a, 0.14f)));
    }
    dl->PushClipRect(ImVec2(x0, 0), ImVec2(x0 + colW, disp.y), true);

    ImFont* f = ImGui::GetFont();
    ImFont* bold = gUiBoldFont ? gUiBoldFont : f;
    ImFont* logo = gUiLogoFont ? gUiLogoFont : bold;
    const ImU32 white = IM_COL32(255, 255, 255, 240);
    const ImU32 white65 = IM_COL32(255, 255, 255, 166);
    const ImU32 white60 = IM_COL32(255, 255, 255, 153);
    const ImU32 green = c32(pal.accent);
    const float cx = x0 + colW * 0.5f;

    auto centered = [&](ImFont* fn, float size, float y, ImU32 col, const std::string& s) {
        ImVec2 ts = textSize(fn, size, s);
        drawTextAt(dl, fn, size, ImVec2(cx - ts.x * 0.5f, y), col, s);
    };
    auto wrappedCentered = [&](float size, float y, ImU32 col, const std::string& s, float maxW) {
        auto lines = wrapSetupLines(bold, size, s, maxW);
        for (const std::string& l : lines) {
            ImVec2 ts = textSize(bold, size, l);
            drawTextAt(dl, bold, size, ImVec2(cx - ts.x * 0.5f, y), col, l);
            y += ts.y + 4.f;
        }
        return y;
    };

    ImGui::SetCursorScreenPos(ImVec2(x0, 0));
    ImGui::BeginChild("##setup_content", ImVec2(colW, disp.y), false,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);

    // progress dots (steps 0..2)
    if (setupStep <= 2) {
        float dy = 44.f;
        float totalW = 3 * 8.f + 2 * 10.f + 14.f;
        float dx = (colW - totalW) * 0.5f;
        for (int i = 0; i < 3; ++i) {
            if (i == setupStep) {
                dl->AddRectFilled(ImVec2(x0 + dx, dy), ImVec2(x0 + dx + 22.f, dy + 8.f), green, 4.f);
                dx += 22.f + 10.f;
            } else {
                dl->AddRectFilled(ImVec2(x0 + dx, dy), ImVec2(x0 + dx + 8.f, dy + 8.f), IM_COL32(255, 255, 255, 64), 4.f);
                dx += 8.f + 10.f;
            }
        }
    }

    auto drawHeader = [&](const std::string& title, const std::string& subtitle, float y) {
        centered(logo, 34.f, y, green, title);
        return wrappedCentered(13.5f, y + 44.f, white65, subtitle, colW - 48.f);
    };

    auto pickFolder = [&]() {
        setupError.clear();
        setupPath = openFolderDialog();
        if (setupPath.empty()) return;
        setupFolderPicked = true;
        setupIndexing = true;
        setupIndexStart = (float)ImGui::GetTime();
        setupIndexCount = 0;
        std::error_code ec;
        for (auto it = std::filesystem::recursive_directory_iterator(
                 pathutil::fromUtf8(setupPath), std::filesystem::directory_options::skip_permission_denied, ec);
             it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (!it->is_regular_file(ec)) continue;
            std::string fn = lowerAscii(pathutil::toUtf8(it->path().filename()));
            if (!fn.empty() && fn[0] == '.') continue;
            std::string ext = lowerAscii(pathutil::toUtf8(it->path().extension()));
            if (ext == ".mp3" || ext == ".m4a" || ext == ".aac" || ext == ".flac" || ext == ".wav" ||
                ext == ".aiff" || ext == ".aif" || ext == ".alac" || ext == ".ogg" || ext == ".opus" || ext == ".caf")
                ++setupIndexCount;
        }
        if (setupIndexCount > 0) {
            cfg.musicDir = setupPath;
            cfg.setupComplete = true;
            dirty = true;
            addMusicFolder(setupPath);
        } else {
            setupFolderPicked = false;
            setupError = "No songs found in that folder.";
        }
    };

    if (setupStep == 0) {
        float y = 100.f;
        y = drawHeader("Where's your music?", "Pick the folder your songs live in. Mish will take it from there.", y);
        if (setupIndexing) {
            float spinT = (float)ImGui::GetTime() - setupIndexStart;
            float r = 42.f;
            float cyS = y + 110.f;
            dl->AddCircle(ImVec2(cx, cyS), r, IM_COL32(255, 255, 255, 26), 48, 8.f);
            float a0 = (float)std::fmod(spinT / 0.9f, 1.f) * 2.f * kPi;
            dl->PathArcTo(ImVec2(cx, cyS), r, a0, a0 + 0.28f * 2.f * kPi, 24);
            dl->PathStroke(green, 0, 8.f);
            int dots = ((int)(spinT / 0.4f)) % 4;
            std::string lbl = "INDEXING" + std::string((size_t)std::max(0, dots), '.');
            ImVec2 ts = textSize(bold, 18.f, lbl);
            drawTextAt(dl, bold, 18.f, ImVec2(cx - ts.x * 0.5f, cyS + 62.f), white, lbl);
            if (spinT > 2.2f) setupIndexing = false;
        } else if (setupFolderPicked) {
            float cyS = y + 86.f;
            dl->AddCircleFilled(ImVec2(cx, cyS), 36.f, green, 40);
            drawIconShape(dl, IC_Check, ImVec2(cx, cyS), 36.f, c32(kInkOnAccent));
            centered(bold, 17.f, cyS + 54.f, white, std::to_string(setupIndexCount) + (setupIndexCount == 1 ? " song found" : " songs found"));
            ImGui::SetCursorScreenPos(ImVec2(x0 + 24.f, disp.y - 92.f));
            if (applePillOK(pal, "setup_continue", "Continue", ImVec2(colW - 48.f, 52.f))) setupStep = 1;
        } else if (!setupError.empty()) {
            float cyS = y + 80.f;
            drawIconShape(dl, IC_About, ImVec2(cx, cyS), 56.f, IM_COL32(255, 159, 10, 255));
            wrappedCentered(13.5f, cyS + 42.f, IM_COL32(255, 255, 255, 178), "Couldn't open that folder. Try another one.", colW - 60.f);
            ImGui::SetCursorScreenPos(ImVec2(x0 + 24.f, disp.y - 92.f));
            if (applePillOK(pal, "setup_choose2", "Choose music folder", ImVec2(colW - 48.f, 52.f))) pickFolder();
        } else {
            float cyS = y + 86.f;
            drawSetupFolderGlyph(dl, ImVec2(cx, cyS), 72.f, green);
            ImGui::SetCursorScreenPos(ImVec2(x0 + 24.f, disp.y - 92.f));
            if (applePillOK(pal, "setup_choose", "Choose music folder", ImVec2(colW - 48.f, 52.f))) pickFolder();
        }
    } else if (setupStep == 1) {
        float y = 100.f;
        y = drawHeader("Pick your base", "You can change this later in settings.", y);
        struct BaseOpt { const char* title; const char* blurb; };
        static const BaseOpt opts[3] = {
            {"Smoked", "Soft charcoal, easy on the eyes"},
            {"AMOLED", "Pure black, battery friendly"},
            {"Clear", "Frosted glass over color"},
        };
        float cy = y + 8.f;
        for (int i = 0; i < 3; ++i) {
            ImVec2 a(x0 + 24.f, cy), b(x0 + colW - 24.f, cy + 74.f);
            bool sel = cfg.theme == i;
            ImGui::SetCursorScreenPos(ImVec2(x0 + 24.f, cy));
            ImGui::PushID(i);
            bool hit = ImGui::InvisibleButton("##base", ImVec2(colW - 48.f, 74.f));
            ImGui::PopID();
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, 20), 16.f);
            if (sel) dl->AddRect(a, b, green, 16.f, 0, 2.f);
            ImVec2 pa(a.x + 12.f, a.y + 9.f), pb(pa.x + 56.f, pa.y + 56.f);
            if (i == 0) {
                dl->AddRectFilledMultiColor(pa, pb, IM_COL32(255, 255, 255, 44), IM_COL32(255, 255, 255, 44), IM_COL32(255, 255, 255, 16), IM_COL32(255, 255, 255, 16));
            } else if (i == 1) {
                dl->AddRectFilled(pa, pb, IM_COL32(0, 0, 0, 255), 12.f);
            } else {
                dl->AddRectFilledMultiColor(pa, pb, IM_COL32(166, 227, 161, 115), IM_COL32(90, 140, 220, 100), IM_COL32(150, 100, 220, 95), IM_COL32(166, 227, 161, 115));
            }
            dl->AddRect(pa, pb, IM_COL32(255, 255, 255, 60), 12.f, 0, 1.f);
            drawTextAt(dl, bold, 15.f, ImVec2(pb.x + 14.f, a.y + 16.f), white, opts[i].title);
            drawTextAt(dl, f, 12.f, ImVec2(pb.x + 14.f, a.y + 38.f), white60, opts[i].blurb);
            ImVec2 cc(b.x - 26.f, a.y + 37.f);
            if (sel) {
                dl->AddCircleFilled(cc, 10.f, green, 20);
                drawIconShape(dl, IC_Check, cc, 10.f, c32(kInkOnAccent));
            } else {
                dl->AddCircle(cc, 10.f, IM_COL32(255, 255, 255, 78), 20, 1.6f);
            }
            if (hit && cfg.theme != i) { cfg.theme = i; dirty = true; blurDirty = true; }
            cy += 84.f;
        }
        {
            ImVec2 a(x0 + 24.f, cy + 6.f), b(x0 + colW - 24.f, cy + 6.f + 62.f);
            drawCard(dl, a, b, 16.f, 0.07f, false);
            ImGui::SetCursorScreenPos(ImVec2(x0 + 24.f, cy + 6.f));
            bool hit = ImGui::InvisibleButton("##matchsong", ImVec2(colW - 48.f, 62.f));
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            drawTextAt(dl, bold, 14.5f, ImVec2(a.x + 16.f, a.y + 12.f), white, "Match the song");
            drawTextAt(dl, f, 11.5f, ImVec2(a.x + 16.f, a.y + 34.f), white60, "Use the album art's colors as the accent");
            float sw = 46.f, sh = 26.f;
            ImVec2 tp(b.x - sw - 14.f, a.y + (62.f - sh) * 0.5f);
            dl->AddRectFilled(tp, ImVec2(tp.x + sw, tp.y + sh), cfg.accentFromArt ? green : IM_COL32(255, 255, 255, 46), 13.f);
            dl->AddCircleFilled(ImVec2(cfg.accentFromArt ? tp.x + sw - 13.f : tp.x + 13.f, tp.y + 13.f), 10.5f, IM_COL32(255, 255, 255, 250), 20);
            if (hit) { cfg.accentFromArt = !cfg.accentFromArt; dirty = true; }
        }
        ImGui::SetCursorScreenPos(ImVec2(x0 + 24.f, disp.y - 92.f));
        if (applePillOK(pal, "setup_theme_next", "Continue", ImVec2(colW - 48.f, 52.f))) setupStep = 2;
    } else if (setupStep == 2) {
        float y = 100.f;
        y = drawHeader("How should it look?", "Choose a player layout.", y);
        static const char* names[3] = {"Classic", "Vinyl", "Minimal"};
        float gap = 14.f;
        float cw = (colW - 48.f - gap) * 0.5f;
        for (int i = 0; i < 3; ++i) {
            int col = i % 2, row = i / 2;
            ImVec2 a(x0 + 24.f + col * (cw + gap), y + 10.f + row * (188.f + gap));
            ImVec2 b(a.x + cw, a.y + 188.f);
            bool sel = cfg.layout == i;
            ImGui::SetCursorScreenPos(ImVec2(a.x, a.y));
            ImGui::PushID(i);
            bool hit = ImGui::InvisibleButton("##layoutcard", ImVec2(cw, 188.f));
            ImGui::PopID();
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, 18), 18.f);
            if (sel) dl->AddRect(a, b, green, 18.f, 0, 2.f);
            ImVec2 pa(a.x + 10.f, a.y + 10.f), pb(b.x - 10.f, a.y + 140.f);
            dl->AddRectFilled(pa, pb, IM_COL32(255, 255, 255, 18), 12.f);
            float mx = (pa.x + pb.x) * 0.5f;
            ImU32 cov = c32(withA(pal.accent, 0.75f));
            if (i == 0) {
                float s = 62.f;
                dl->AddRectFilled(ImVec2(mx - s * 0.5f, pa.y + 14.f), ImVec2(mx + s * 0.5f, pa.y + 14.f + s), cov, 10.f);
                dl->AddRectFilled(ImVec2(mx - 34.f, pa.y + 88.f), ImVec2(mx + 34.f, pa.y + 95.f), IM_COL32(255, 255, 255, 140), 3.5f);
                dl->AddRectFilled(ImVec2(mx - 22.f, pa.y + 103.f), ImVec2(mx + 22.f, pa.y + 110.f), IM_COL32(255, 255, 255, 102), 3.5f);
                for (int k = 0; k < 3; ++k) dl->AddCircleFilled(ImVec2(mx - 22.f + k * 22.f, pa.y + 126.f), 5.f, IM_COL32(255, 255, 255, 128), 12);
            } else if (i == 1) {
                ImVec2 dc(mx, pa.y + 62.f);
                dl->AddCircleFilled(dc, 33.f, cov, 32);
                dl->AddCircleFilled(dc, 9.f, IM_COL32(0, 0, 0, 160), 16);
                dl->AddRectFilled(ImVec2(mx - 34.f, pa.y + 100.f), ImVec2(mx + 34.f, pa.y + 107.f), IM_COL32(255, 255, 255, 140), 3.5f);
                dl->AddRectFilled(ImVec2(mx - 22.f, pa.y + 115.f), ImVec2(mx + 22.f, pa.y + 122.f), IM_COL32(255, 255, 255, 102), 3.5f);
            } else {
                dl->AddRectFilled(ImVec2(pa.x + 16.f, pa.y + 72.f), ImVec2(pa.x + 50.f, pa.y + 106.f), cov, 8.f);
                dl->AddRectFilled(ImVec2(pa.x + 60.f, pa.y + 80.f), ImVec2(pa.x + 100.f, pa.y + 87.f), IM_COL32(255, 255, 255, 140), 3.5f);
                dl->AddRectFilled(ImVec2(pa.x + 60.f, pa.y + 96.f), ImVec2(pa.x + 86.f, pa.y + 103.f), IM_COL32(255, 255, 255, 102), 3.5f);
                dl->AddRectFilled(ImVec2(pa.x + 16.f, pa.y + 118.f), ImVec2(pb.x - 16.f, pa.y + 122.f), IM_COL32(255, 255, 255, 64), 2.f);
            }
            drawTextAt(dl, bold, 15.f, ImVec2(a.x + 14.f, b.y - 34.f), white, names[i]);
            if (hit && cfg.layout != i) { cfg.layout = i; dirty = true; }
            (void)b;
        }
        ImGui::SetCursorScreenPos(ImVec2(x0 + 24.f, disp.y - 92.f));
        if (applePillOK(pal, "setup_layout_next", "Continue", ImVec2(colW - 48.f, 52.f))) {
            setupStep = 3;
            setupSaveStarted = false;
            setupSaveStart = 0.f;
        }
    } else {
        if (!setupSaveStarted) { setupSaveStarted = true; setupSaveStart = (float)ImGui::GetTime(); }
        float t = (float)ImGui::GetTime() - setupSaveStart;
        float p = easeOutBack(t / 1.1f);
        float cyS = disp.y * 0.42f;
        float alpha = clamp01(t / 0.35f);
        float sc = 0.01f + 0.99f * p;
        float s = 96.f * sc;
        ImVec2 a(cx - s * 0.5f, cyS - s * 0.5f), b(cx + s * 0.5f, cyS + s * 0.5f);
        dl->AddRectFilled(a, b, c32(pal.accent, alpha), 12.f);
        dl->AddRectFilled(ImVec2(a.x + s * 0.14f, a.y + s * 0.06f), ImVec2(a.x + s * 0.62f, a.y + s * 0.36f), IM_COL32(217, 217, 217, (int)(255 * alpha)), 3.f);
        dl->AddRectFilled(ImVec2(b.x - s * 0.34f, a.y + s * 0.06f), ImVec2(b.x - s * 0.20f, a.y + s * 0.36f), IM_COL32(0, 0, 0, (int)(150 * alpha)), 2.f);
        dl->AddRectFilled(ImVec2(a.x + s * 0.17f, a.y + s * 0.55f), ImVec2(b.x - s * 0.17f, b.y - s * 0.07f), IM_COL32(245, 245, 245, (int)(235 * alpha)), 3.f);
        dl->AddRectFilled(ImVec2(a.x + s * 0.30f, a.y + s * 0.66f), ImVec2(a.x + s * 0.76f, a.y + s * 0.66f + 3.f), IM_COL32(0, 0, 0, (int)(51 * alpha)), 1.5f);
        dl->AddRectFilled(ImVec2(a.x + s * 0.30f, a.y + s * 0.78f), ImVec2(a.x + s * 0.66f, a.y + s * 0.78f + 3.f), IM_COL32(0, 0, 0, (int)(51 * alpha)), 1.5f);
        if (t >= 1.4f) {
            float bt = (t - 1.4f) / 0.4f;
            float bs = 30.f * (0.01f + 0.99f * easeOutBack(bt));
            ImVec2 bc(cx + 46.f, cyS + 46.f);
            dl->AddCircleFilled(bc, bs * 0.5f, IM_COL32(10, 20, 12, 255), 28);
            dl->AddCircle(bc, bs * 0.5f, green, 28, 2.f);
            drawIconShape(dl, IC_Check, bc, bs * 0.55f, green);
            centered(logo, 28.f, cyS + 96.f, green, "Setup complete");
        } else {
            centered(logo, 28.f, cyS + 96.f, green, "Saving your setup...");
        }
        if (t >= 2.7f) {
            setupSaveStart = 0.f;
            setupSaveStarted = false;
            cfg.setupComplete = true;
            dirty = true;
            app::saveConfig(cfg);
            bool signedUp = !cfg.mishName.empty() && !cfg.mishUser.empty();
            stage = signedUp ? 3 : 2;
            if (stage == 3 && tracks.empty()) loadFirstPaused();
            mishIdNameBuf = cfg.mishName;
            mishIdUserBuf = cfg.mishUser;
        }
    }

    ImGui::EndChild();
    dl->PopClipRect();
    ImGui::End();
}

// ---------------------------------------------------------------------------
// mishID signup / edit (MishID.swift)
// ---------------------------------------------------------------------------
void App::drawMishIdSignup(bool editing)
{
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float colW = columnWidth();
    const float x0 = (disp.x - colW) * 0.5f;
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* logo = gUiLogoFont ? gUiLogoFont : bold;

    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::SetNextWindowFocus();
    ImGui::Begin("##mishid", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground |
                 ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoSavedSettings);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(8, 8, 10, 250));
    dl->AddRectFilledMultiColor(ImVec2(0, disp.y * 0.25f), ImVec2(disp.x, disp.y), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                                c32(withA(pal.accent, 0.20f)), c32(withA(pal.accent, 0.12f)));
    dl->PushClipRect(ImVec2(x0, 0), ImVec2(x0 + colW, disp.y), true);
    const ImU32 white = IM_COL32(255, 255, 255, 242);
    const ImU32 white60 = IM_COL32(255, 255, 255, 153);
    const ImU32 green = c32(pal.accent);
    const float cx = x0 + colW * 0.5f;

    bool closeAfter = false;
    ImGui::SetCursorScreenPos(ImVec2(x0, 0));
    ImGui::BeginChild("##mishid_content", ImVec2(colW, disp.y), false, ImGuiWindowFlags_NoBackground);

    float y = 64.f;
    if (!editing) {
        ImVec2 ts = textSize(logo, 32.f, "create your mishID");
        drawTextAt(dl, logo, 32.f, ImVec2(cx - ts.x * 0.5f, y), white, "create your mishID");
        y += 46.f;
        ImVec2 ts2 = textSize(ImGui::GetFont(), 14.f, "Just for this device. Nothing gets uploaded.");
        drawTextAt(dl, ImGui::GetFont(), 14.f, ImVec2(cx - ts2.x * 0.5f, y), white60, "Just for this device. Nothing gets uploaded.");
        y += 40.f;
    } else {
        ImGui::SetCursorScreenPos(ImVec2(x0 + 16.f, 14.f));
        if (ImGui::Button("Cancel", ImVec2(80.f, 36.f))) closeAfter = true;
        ImGui::SetCursorScreenPos(ImVec2(x0 + colW - 96.f, 14.f));
        bool valid = !trimStr(mishIdNameBuf).empty() && !trimStr(mishIdUserBuf).empty();
        if (!valid) ImGui::BeginDisabled();
        if (ImGui::Button("Save", ImVec2(80.f, 36.f))) {
            cfg.mishName = trimStr(mishIdNameBuf);
            cfg.mishUser = sanitizeUsername(mishIdUserBuf);
            if (cfg.mishId.empty()) cfg.mishId = makeMishId();
            dirty = true;
            app::saveConfig(cfg);
            mishIdEditing = false;
            closeAfter = true;
        }
        if (!valid) ImGui::EndDisabled();
        ImVec2 ts = textSize(bold, 18.f, "Your mishID");
        drawTextAt(dl, bold, 18.f, ImVec2(cx - ts.x * 0.5f, 22.f), white, "Your mishID");
        y = 76.f;
    }

    {
        float cyA = y + 58.f;
        ImVec2 cc(x0 + colW * 0.5f, cyA);
        dl->AddCircleFilled(cc, 56.f, IM_COL32(255, 255, 255, 31), 48);
        drawIconShape(dl, IC_Person, ImVec2(cc.x, cc.y + 2.f), 46.f, IM_COL32(255, 255, 255, 178));
        dl->AddCircle(cc, 56.f, IM_COL32(255, 255, 255, 46), 48, 1.f);
        ImVec2 bc(cc.x + 38.f, cc.y + 38.f);
        dl->AddCircleFilled(bc, 15.f, green, 24);
        drawIconShape(dl, IC_Camera, bc, 15.f, c32(kInkOnAccent));
        y += 132.f;
    }

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 14.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(16.f, 14.f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1, 1, 1, 0.08f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(1, 1, 1, 0.11f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(1, 1, 1, 0.13f));
    ImGui::SetCursorScreenPos(ImVec2(x0 + 28.f, y));
    ImGui::SetNextItemWidth(colW - 56.f);
    inputString("##id_first", mishIdNameBuf, 48, 0, "First name");
    ImGui::SetCursorScreenPos(ImVec2(x0 + 28.f, y + 62.f));
    ImGui::SetNextItemWidth(colW - 56.f);
    if (inputString("##id_user", mishIdUserBuf, 48, 0, "Username")) mishIdUserBuf = sanitizeUsername(mishIdUserBuf);
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
    y += 132.f;

    bool valid = !trimStr(mishIdNameBuf).empty() && !trimStr(mishIdUserBuf).empty();
    if (!editing) {
        ImGui::SetCursorScreenPos(ImVec2(x0 + 28.f, disp.y - 96.f));
        if (applePillOK(pal, "mishid_continue", "Continue", ImVec2(colW - 56.f, 52.f), valid)) {
            cfg.mishName = trimStr(mishIdNameBuf);
            cfg.mishUser = sanitizeUsername(mishIdUserBuf);
            if (cfg.mishId.empty()) cfg.mishId = makeMishId();
            dirty = true;
            app::saveConfig(cfg);
            stage = 3;
            if (tracks.empty()) loadFirstPaused();
        }
    }

    ImGui::EndChild();
    dl->PopClipRect();
    ImGui::End();
    if (closeAfter) { sheet = 0; }
}

// ---------------------------------------------------------------------------
// Online lyrics (lrclib.net) - mobile LyricsModel parity
// ---------------------------------------------------------------------------
void App::requestOnlineLyrics()
{
    const Track* t = currentTrack();
    if (!t) return;
    lyricsLoading = true;
    lyricsError.clear();
    lyricsTriedOnline = true;
    lyricsThreadDone = false;
    std::string artist = t->artist, title = t->title;
    lyricsThreadResult = lyrics::Lyrics{};
    lyricsThreadError.clear();
    std::thread([this, artist, title]() {
        std::string err;
        lyrics::Lyrics res = lyrics::fetchOnline(artist, title, err);
        {
            std::lock_guard<std::mutex> lk(lyricsMutex);
            lyricsThreadResult = res;
            lyricsThreadError = err;
        }
        lyricsThreadDone = true;
    }).detach();
}

void App::updateOnlineLyrics()
{
    if (lyricsThreadDone.exchange(false)) {
        std::lock_guard<std::mutex> lk(lyricsMutex);
        lyricsLoading = false;
        if (!lyricsThreadResult.lines.empty()) {
            lyr = lyricsThreadResult;
            lastScrolledLyric = -1;
            lyricsError.clear();
        } else {
            lyricsError = lyricsThreadError.empty() ? "Lyrics will appear here." : lyricsThreadError;
        }
    }
}

float App::columnWidth() const
{
    return std::min(ImGui::GetIO().DisplaySize.x, 620.f);
}

void App::drawArtworkBlock(ImDrawList* dl, const Track* t, ImVec2 a, ImVec2 b, float radius)
{
    const sf::Texture* tex = t ? displayArt(t) : nullptr;
    if (tex) {
        dl->AddImageRounded(texId(*tex), a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), radius);
    } else {
        drawArtPlaceholder(dl, a, b, radius);
    }
}

// ---------------------------------------------------------------------------
// Top bar / bottom nav
// ---------------------------------------------------------------------------
void App::drawTopBar(ImDrawList* dl, float x0, float w, float y)
{
    (void)y;
    const Track* cur = currentTrack();
    bool fb = (tab == 1 && cfg.layout == 0 && specialMode() == 0 && !doItVideoActive() && cur && displayArt(cur) && cfg.theme != 1);
    ImU32 fg = fb ? IM_COL32(255, 255, 255, 245) : c32(pal.text);

    ImGui::SetCursorScreenPos(ImVec2(x0 + 8.f, 6.f));
    bool menuHit = ImGui::InvisibleButton("##hamburger", ImVec2(44.f, 44.f));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (menuHit) ImGui::OpenPopup("##hamburger_menu");
    drawIconShape(dl, IC_Menu, ImVec2(x0 + 30.f, 28.f), 14.f, fg);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 8));
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 14.f);
    if (ImGui::BeginPopup("##hamburger_menu")) {
        auto item = [&](const char* label) -> bool {
            return ImGui::Selectable(label, false, 0, ImVec2(250.f, 32.f));
        };
        if (item("Add music folder...")) {
            std::string dir = openFolderDialog();
            if (!dir.empty()) addMusicFolder(dir);
        }
        if (item("Add music files...")) appendMusicFiles();
        if (item("Download audio...")) { sheet = 8; }
        ImGui::Separator();
        if (item("Appearance")) { sheet = 1; }
        if (item("Audio FX")) { sheet = 5; }
        if (item(cfg.discordEnabled ? "Disconnect Discord" : "Connect Discord")) { cfg.discordEnabled = !cfg.discordEnabled; dirty = true; }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);

    // wordmark centred
    ImFont* logo = gUiLogoFont ? gUiLogoFont : gUiBoldFont;
    float size = 17.f;
    ImVec2 ts = textSize(logo, size, "mish");
    drawTextAt(dl, logo, size, ImVec2(x0 + w * 0.5f - ts.x * 0.5f, 28.f - ts.y * 0.5f), fg, "mish");

    // right: brush (Theme Studio) + sliders (Background settings)
    ImGui::SetCursorScreenPos(ImVec2(x0 + w - 88.f, 6.f));
    bool brushHit = ImGui::InvisibleButton("##themestudio", ImVec2(40.f, 44.f));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    drawIconShape(dl, IC_Brush, ImVec2(x0 + w - 68.f, 28.f), 15.f, fg);
    if (brushHit) { sheet = 3; }

    ImGui::SetCursorScreenPos(ImVec2(x0 + w - 44.f, 6.f));
    bool bgHit = ImGui::InvisibleButton("##bgsettings", ImVec2(40.f, 44.f));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    drawIconShape(dl, IC_Sliders, ImVec2(x0 + w - 24.f, 28.f), 15.f, fg);
    if (bgHit) { sheet = 2; }
}

void App::drawBottomNav(ImDrawList* dl, float x0, float w, float y)
{
    static const int icons[5] = {IC_Library, IC_Music, IC_Queue, IC_Lyrics, IC_About};
    static const char* labels[5] = {"Library", "Playing", "Queue", "Lyrics", "About"};
    (void)dl;
    const float navH = 64.f;
    // soft fade above the nav so lists scroll under it cleanly
    ImDrawList* sdl = ImGui::GetWindowDrawList();
    sdl->AddRectFilledMultiColor(ImVec2(x0, y - 22.f), ImVec2(x0 + w, y), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0),
                                 IM_COL32(0, 0, 0, 120), IM_COL32(0, 0, 0, 120));
    sdl->AddRectFilled(ImVec2(x0, y), ImVec2(x0 + w, y + navH), IM_COL32(8, 8, 10, 255));
    float iw = w / 5.f;
    for (int i = 0; i < 5; ++i) {
        ImGui::SetCursorPos(ImVec2(x0 + i * iw, y + 4.f));
        ImGui::PushID(i);
        bool hit = ImGui::InvisibleButton("##nav", ImVec2(iw, 46.f));
        ImGui::PopID();
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        bool active = (tab == i);
        ImU32 col = active ? IM_COL32(255, 255, 255, 250) : IM_COL32(255, 255, 255, 148);
        float cx = x0 + i * iw + iw * 0.5f;
        drawIconShape(sdl, icons[i], ImVec2(cx, y + 20.f), 17.f, col);
        ImFont* f = active ? gUiBoldFont : ImGui::GetFont();
        ImVec2 ts = textSize(f, 11.f, labels[i]);
        drawTextAt(sdl, f, 11.f, ImVec2(cx - ts.x * 0.5f, y + 36.f), col, labels[i]);
        if (hit) { tab = i; libDetail = 0; }
    }
    (void)navH;
}

// ---------------------------------------------------------------------------
// Track-row menu popup (Add to Playlist / Remove / Remove from Queue)
// ---------------------------------------------------------------------------
void App::drawTrackMenuPopup()
{
    if (trackMenuIndex < 0) return;
    if (trackMenuIndex >= (int)tracks.size()) { trackMenuIndex = -1; return; }
    const Track& t = tracks[(size_t)trackMenuIndex];
    ImGui::PushID(trackMenuIndex);
    if (ImGui::BeginPopup("##trackmenu")) {
        ImGui::TextColored(withA(pal.dim, 1.f), "%s", ellipsize(ImGui::GetFont(), 12.f, t.title, 240.f).c_str());
        ImGui::Separator();
        if (ImGui::BeginMenu("Add to Playlist")) {
            if (cfg.playlists.empty()) ImGui::MenuItem("No playlists yet. Tap + in Library to make one.", nullptr, false, false);
            for (int pi = 0; pi < (int)cfg.playlists.size(); ++pi) {
                ImGui::PushID(pi);
                if (ImGui::MenuItem(cfg.playlists[(size_t)pi].name.c_str())) {
                    app::Playlist& pl = cfg.playlists[(size_t)pi];
                    if (std::find(pl.paths.begin(), pl.paths.end(), t.fullPath) == pl.paths.end()) {
                        pl.paths.push_back(t.fullPath);
                        dirty = true;
                        app::saveConfig(cfg);
                    }
                }
                ImGui::PopID();
            }
            ImGui::EndMenu();
        }
        if (trackMenuSection == 1) {
            if (ImGui::MenuItem("Remove from Queue")) removeFromQueue(t.fullPath);
        } else {
            if (ImGui::MenuItem("Remove")) removeFromLibrary(t.fullPath);
        }
        ImGui::EndPopup();
    } else {
        trackMenuIndex = -1;
    }
    ImGui::PopID();
}

// ---------------------------------------------------------------------------
// Library tab
// ---------------------------------------------------------------------------
void App::drawLibrary(ImVec2 avail)
{
    if (libDetail == 1) { drawAlbumDetail(avail); return; }
    if (libDetail == 2) { drawPlaylistDetail(avail); return; }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    float w = avail.x;
    float x0 = ImGui::GetCursorScreenPos().x;

    // header: greeting + avatar + "+"
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(w, 6.f));
    std::string greet = greetingFor(cfg.mishName);
    if (greet.empty()) greet = "Your Library";
    drawTextClipped(dl, bold, 22.f, ImVec2(x0, p.y + 4.f), w - 120.f, c32(pal.text), greet);

    // avatar button (opens edit mishID)
    ImGui::SetCursorScreenPos(ImVec2(x0 + w - 84.f, p.y));
    if (ImGui::InvisibleButton("##libavatar", ImVec2(36.f, 36.f))) {
        mishIdNameBuf = cfg.mishName;
        mishIdUserBuf = cfg.mishUser;
        mishIdEditing = true;
        sheet = 11;
    }
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* adl = ImGui::GetWindowDrawList();
    adl->AddCircleFilled(ImVec2(x0 + w - 66.f, p.y + 18.f), 17.f, IM_COL32(255, 255, 255, 31), 24);
    drawIconShape(adl, IC_Person, ImVec2(x0 + w - 66.f, p.y + 19.f), 15.f, c32(pal.text, 0.75f));
    adl->AddCircle(ImVec2(x0 + w - 66.f, p.y + 18.f), 17.f, IM_COL32(255, 255, 255, 46), 24, 1.f);

    // "+" new playlist
    ImGui::SetCursorScreenPos(ImVec2(x0 + w - 42.f, p.y));
    if (ImGui::InvisibleButton("##newpl", ImVec2(36.f, 36.f))) {
        plEditIndex = -1;
        plEditName = "My Playlist " + std::to_string(cfg.playlists.size() + 1);
        plEditCover.clear();
        sheet = 9;
    }
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    drawIconShape(adl, IC_Plus, ImVec2(x0 + w - 24.f, p.y + 18.f), 15.f, c32(pal.text));
    ImGui::SetCursorScreenPos(ImVec2(x0, p.y + 42.f));

    // chip row
    static const char* chips[3] = {"Albums", "Playlists", "Songs"};
    const float rowY = p.y + 46.f;
    float cx = x0;
    ImDrawList* cdl = ImGui::GetWindowDrawList();
    for (int i = 0; i < 3; ++i) {
        ImFont* cf = bold;
        ImVec2 ts = textSize(cf, 13.f, chips[i]);
        float cw = ts.x + 28.f, ch = 30.f;
        ImGui::SetCursorScreenPos(ImVec2(cx, rowY));
        ImGui::PushID(i);
        bool hit = ImGui::InvisibleButton("##chip", ImVec2(cw, ch));
        ImGui::PopID();
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        bool sel = libTab == i;
        cdl->AddRectFilled(ImVec2(cx, rowY), ImVec2(cx + cw, rowY + ch), sel ? c32(pal.accent) : IM_COL32(255, 255, 255, 30), ch * 0.5f);
        cdl->AddText(cf, 13.f, ImVec2(cx + (cw - ts.x) * 0.5f, rowY + (ch - ts.y) * 0.5f),
                     sel ? c32(kInkOnAccent) : c32(pal.text, 0.9f), chips[i]);
        if (hit) { libTab = i; }
        cx += cw + 8.f;
    }
    // grid/list toggle on Albums chip row
    if (libTab == 0) {
        ImVec2 gp(x0 + w - 34.f, rowY);
        ImGui::SetCursorScreenPos(gp);
        if (ImGui::InvisibleButton("##gridtoggle", ImVec2(34.f, 30.f))) { libraryGrid = !libraryGrid; }
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        drawIconShape(cdl, libraryGrid ? IC_List : IC_Grid, ImVec2(gp.x + 17.f, gp.y + 15.f), 15.f, c32(pal.text, 0.9f));
    }
    ImGui::SetCursorScreenPos(ImVec2(x0, rowY + 42.f));
    ImGui::Dummy(ImVec2(w, 0));

    if (libTab == 0) drawLibraryAlbums(avail);
    else if (libTab == 1) drawLibraryPlaylists(avail);
    else drawLibrarySongs(avail);
}

void App::drawLibraryAlbums(ImVec2 avail)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    float w = avail.x;
    float x0 = ImGui::GetCursorScreenPos().x;
    auto albums = buildAlbums(tracks);
    if (albums.empty()) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        drawIconShape(dl, IC_Music, ImVec2(x0 + w * 0.5f, p.y + 60.f), 40.f, c32(pal.dim, 0.7f));
        ImVec2 ts = textSize(bold, 18.f, "No albums yet");
        drawTextAt(dl, bold, 18.f, ImVec2(x0 + w * 0.5f - ts.x * 0.5f, p.y + 100.f), c32(pal.text), "No albums yet");
        ImVec2 ts2 = textSize(ImGui::GetFont(), 12.f, "Add some music to start your collection.");
        drawTextAt(dl, ImGui::GetFont(), 12.f, ImVec2(x0 + w * 0.5f - ts2.x * 0.5f, p.y + 128.f), c32(pal.dim), "Add some music to start your collection.");
        return;
    }
    if (libraryGrid) {
        float gap = 14.f;
        float cw = (w - 40.f - gap) * 0.5f;
        ImGui::SetCursorScreenPos(ImVec2(x0 + 20.f, ImGui::GetCursorScreenPos().y + 4.f));
        for (int i = 0; i < (int)albums.size(); ++i) {
            if (i % 2 == 0 && i > 0) ImGui::SetCursorPosX(20.f);
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::PushID(i);
            bool hit = ImGui::InvisibleButton("##albumcell", ImVec2(cw, cw + 46.f));
            ImGui::PopID();
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImDrawList* d = ImGui::GetWindowDrawList();
            const sf::Texture* art = firstArt(tracks, albums[(size_t)i].tracks);
            ImVec2 a(p.x, p.y), b(p.x + cw, p.y + cw);
            if (art) d->AddImageRounded(texId(*art), a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), 10.f);
            else drawArtPlaceholder(d, a, b, 10.f);
            drawTextClipped(d, bold, 14.f, ImVec2(p.x, p.y + cw + 8.f), cw, c32(pal.text), albums[(size_t)i].album);
            drawTextClipped(d, ImGui::GetFont(), 12.f, ImVec2(p.x, p.y + cw + 27.f), cw, c32(pal.dim), albums[(size_t)i].artist);
            if (hit) { libDetail = 1; detailArtist = albums[(size_t)i].artist; detailAlbum = albums[(size_t)i].album; }
            if (i % 2 == 0) ImGui::SameLine(0, gap);
        }
    } else {
        for (int i = 0; i < (int)albums.size(); ++i) {
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::PushID(i);
            bool hit = ImGui::InvisibleButton("##albumrow", ImVec2(w, 68.f));
            ImGui::PopID();
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImDrawList* d = ImGui::GetWindowDrawList();
            const sf::Texture* art = firstArt(tracks, albums[(size_t)i].tracks);
            ImVec2 a(p.x + 20.f, p.y + 6.f), b(p.x + 76.f, p.y + 62.f);
            if (art) d->AddImageRounded(texId(*art), a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), 8.f);
            else drawArtPlaceholder(d, a, b, 8.f);
            drawTextClipped(d, bold, 15.f, ImVec2(p.x + 88.f, p.y + 14.f), w - 108.f, c32(pal.text), albums[(size_t)i].album);
            drawTextClipped(d, ImGui::GetFont(), 12.f, ImVec2(p.x + 88.f, p.y + 36.f), w - 108.f, c32(pal.dim),
                            "Album \xC2\xB7 " + albums[(size_t)i].artist);
            if (hit) { libDetail = 1; detailArtist = albums[(size_t)i].artist; detailAlbum = albums[(size_t)i].album; }
        }
    }
}

void App::drawLibraryPlaylists(ImVec2 avail)
{
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    float w = avail.x;
    float x0 = ImGui::GetCursorScreenPos().x;

    // New playlist row
    {
        ImVec2 p = ImGui::GetCursorScreenPos();
        bool hit = ImGui::InvisibleButton("##newplrow", ImVec2(w, 68.f));
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImDrawList* d = ImGui::GetWindowDrawList();
        d->AddRectFilled(ImVec2(p.x + 20.f, p.y + 6.f), ImVec2(p.x + 76.f, p.y + 62.f), IM_COL32(255, 255, 255, 36), 10.f);
        drawIconShape(d, IC_Plus, ImVec2(p.x + 48.f, p.y + 34.f), 18.f, c32(pal.text));
        drawTextAt(d, bold, 15.f, ImVec2(p.x + 88.f, p.y + 22.f), c32(pal.text), "New playlist");
        if (hit) {
            plEditIndex = -1;
            plEditName = "My Playlist " + std::to_string(cfg.playlists.size() + 1);
            plEditCover.clear();
            sheet = 9;
        }
    }
    for (int i = 0; i < (int)cfg.playlists.size(); ++i) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(i);
        bool hit = ImGui::InvisibleButton("##plrow", ImVec2(w - 48.f, 68.f));
        ImGui::PopID();
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - 46.f, p.y + 12.f));
        ImGui::PushID(i + 500);
        bool delHit = ImGui::InvisibleButton("##pldel", ImVec2(36.f, 44.f));
        ImGui::PopID();
        ImVec2 mp = ImGui::GetMousePos();
        (void)mp;
        ImDrawList* d = ImGui::GetWindowDrawList();
        std::shared_ptr<sf::Texture> holder;
        const sf::Texture* cov = playlistCover(*this, i, holder);
        ImVec2 a(p.x + 20.f, p.y + 6.f), b(p.x + 76.f, p.y + 62.f);
        if (cov) d->AddImageRounded(texId(*cov), a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), 8.f);
        else { d->AddRectFilled(a, b, IM_COL32(34, 34, 40, 255), 8.f); drawIconShape(d, IC_Queue, ImVec2(p.x + 48.f, p.y + 34.f), 18.f, IM_COL32(255, 255, 255, 180)); }
        drawTextClipped(d, bold, 15.f, ImVec2(p.x + 88.f, p.y + 14.f), w - 180.f, c32(pal.text), cfg.playlists[(size_t)i].name);
        drawTextClipped(d, ImGui::GetFont(), 12.f, ImVec2(p.x + 88.f, p.y + 36.f), w - 180.f, c32(pal.dim),
                        "Playlist \xC2\xB7 " + songCountLabel((int)cfg.playlists[(size_t)i].paths.size()));
        drawIconShape(d, IC_Trash, ImVec2(p.x + w - 28.f, p.y + 34.f), 14.f, c32(pal.danger, 0.85f));
        if (delHit) {
            cfg.playlists.erase(cfg.playlists.begin() + i);
            dirty = true;
            app::saveConfig(cfg);
            break;
        } else if (hit) {
            libDetail = 2;
            detailPlaylist = i;
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 68.f));
    }
    (void)x0;
}

void App::drawLibrarySongs(ImVec2 avail)
{
    float w = avail.x;
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* f = ImGui::GetFont();
    for (int i = 0; i < (int)tracks.size(); ++i) {
        const Track& t = tracks[(size_t)i];
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(i);
        bool hit = ImGui::InvisibleButton("##songrow", ImVec2(w - 46.f, 63.f));
        ImGui::PopID();
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - 44.f, p.y + 10.f));
        ImGui::PushID(i + 1000);
        bool moreHit = ImGui::InvisibleButton("##songmore", ImVec2(36.f, 43.f));
        ImGui::PopID();
        ImDrawList* d = ImGui::GetWindowDrawList();
        ImVec2 a(p.x + 20.f, p.y + 12.f), b(p.x + 59.f, p.y + 51.f);
        if (t.albumArt) d->AddImageRounded(texId(*t.albumArt), a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), 8.f);
        else drawArtPlaceholder(d, a, b, 8.f);
        bool nowPlaying = (i == currentTrackIndex);
        drawTextClipped(d, bold, 12.5f, ImVec2(p.x + 70.f, p.y + 15.f), w - 170.f, nowPlaying ? c32(pal.accent) : c32(pal.text), t.title);
        drawTextClipped(d, f, 11.f, ImVec2(p.x + 70.f, p.y + 35.f), w - 170.f, c32(pal.dim), t.artist);
        std::string dur = fmtClock((float)t.duration);
        drawTextAt(d, f, 11.f, ImVec2(p.x + w - 96.f, p.y + 25.f), c32(pal.dim), dur);
        drawIconShape(d, IC_More, ImVec2(p.x + w - 26.f, p.y + 32.f), 12.f, c32(pal.dim));
        if (moreHit) {
            trackMenuIndex = i;
            trackMenuSection = 0;
            ImGui::OpenPopup("##trackmenu");
        } else if (hit) {
            playLibraryIndex(i);
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 63.f));
    }
    if (tracks.empty()) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        drawIconShape(ImGui::GetWindowDrawList(), IC_Music, ImVec2(p.x + w * 0.5f, p.y + 50.f), 40.f, IM_COL32(255, 255, 255, 100));
    }
    drawTrackMenuPopup();
}

void App::drawAlbumDetail(ImVec2 avail)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* f = ImGui::GetFont();
    float w = avail.x;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    float x0 = p0.x;

    // back button
    ImGui::SetCursorScreenPos(ImVec2(x0 + 8.f, p0.y - 2.f));
    bool backHit = ImGui::InvisibleButton("##backlib", ImVec2(96.f, 34.f));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    drawIconShape(dl, IC_Back, ImVec2(x0 + 22.f, p0.y + 15.f), 9.f, c32(pal.text));
    drawTextAt(dl, f, 14.f, ImVec2(x0 + 34.f, p0.y + 5.f), c32(pal.text), "Library");
    if (backHit) { libDetail = 0; return; }

    auto albums = buildAlbums(tracks);
    const AlbumGroup* grp = nullptr;
    for (const auto& g : albums) {
        if (lowerAscii(g.artist) == lowerAscii(detailArtist) && lowerAscii(g.album) == lowerAscii(detailAlbum)) { grp = &g; break; }
    }
    ImGui::SetCursorScreenPos(ImVec2(x0, p0.y + 40.f));
    ImGui::Dummy(ImVec2(w, 0.f));
    if (!grp) {
        ImVec2 ts = textSize(bold, 20.f, "Album not found");
        drawTextAt(dl, bold, 20.f, ImVec2(x0 + w * 0.5f - ts.x * 0.5f, p0.y + 150.f), c32(pal.text), "Album not found");
        ImVec2 ts2 = textSize(f, 12.f, "It may have been removed from your library.");
        drawTextAt(dl, f, 12.f, ImVec2(x0 + w * 0.5f - ts2.x * 0.5f, p0.y + 180.f), c32(pal.dim), "It may have been removed from your library.");
        return;
    }

    ImVec2 h = ImGui::GetCursorScreenPos();
    const sf::Texture* art = firstArt(tracks, grp->tracks);
    ImVec2 a(x0 + 20.f, h.y + 6.f), b(a.x + 112.f, a.y + 112.f);
    if (art) dl->AddImageRounded(texId(*art), a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), 8.f);
    else drawArtPlaceholder(dl, a, b, 8.f);
    drawTextClipped(dl, bold, 20.f, ImVec2(b.x + 14.f, a.y + 8.f), w - 180.f, c32(pal.text), grp->album);
    drawTextClipped(dl, f, 14.f, ImVec2(b.x + 14.f, a.y + 40.f), w - 180.f, c32(pal.accent), grp->artist);
    drawTextClipped(dl, f, 12.f, ImVec2(b.x + 14.f, a.y + 64.f), w - 180.f, c32(pal.dim),
                    "Album \xC2\xB7 " + songCountLabel((int)grp->tracks.size()));
    ImGui::SetCursorScreenPos(ImVec2(x0, a.y + 124.f));

    // Play / Shuffle pills
    ImVec2 ap = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos(ImVec2(x0 + 20.f, ap.y));
    ImDrawList* pdl = ImGui::GetWindowDrawList();
    {
        ImVec2 bp = ImGui::GetCursorScreenPos();
        bool hit = ImGui::InvisibleButton("##albumplay", ImVec2(86.f, 36.f));
        pdl->AddRectFilled(bp, ImVec2(bp.x + 86.f, bp.y + 36.f), c32(pal.accent), 18.f);
        ImVec2 ts = textSize(bold, 13.5f, "Play");
        pdl->AddText(bold, 13.5f, ImVec2(bp.x + 43.f - ts.x * 0.5f, bp.y + 18.f - ts.y * 0.5f), c32(kInkOnAccent), "Play");
        if (hit) playAlbumKey(grp->artist, grp->album, "", false);
        ImGui::SameLine(0, 10.f);
        ImVec2 sp = ImGui::GetCursorScreenPos();
        bool shit = ImGui::InvisibleButton("##albumshuffle", ImVec2(100.f, 36.f));
        pdl->AddRectFilled(sp, ImVec2(sp.x + 100.f, sp.y + 36.f), IM_COL32(255, 255, 255, 36), 18.f);
        ImVec2 ts2 = textSize(bold, 13.5f, "Shuffle");
        pdl->AddText(bold, 13.5f, ImVec2(sp.x + 50.f - ts2.x * 0.5f, sp.y + 18.f - ts2.y * 0.5f), c32(pal.text), "Shuffle");
        if (shit) { playAlbumKey(grp->artist, grp->album, grp->tracks.empty() ? "" : tracks[(size_t)grp->tracks[0]].fullPath, true); }
    }
    ImGui::SetCursorScreenPos(ImVec2(x0, ap.y + 46.f));
    ImGui::Dummy(ImVec2(w, 0));

    // rows
    for (int i : grp->tracks) {
        const Track& t = tracks[(size_t)i];
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(i + 2000);
        bool hit = ImGui::InvisibleButton("##albumtrack", ImVec2(w, 63.f));
        ImGui::PopID();
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImDrawList* d = ImGui::GetWindowDrawList();
        ImVec2 aa(p.x + 20.f, p.y + 12.f), bb(p.x + 59.f, p.y + 51.f);
        if (t.albumArt) d->AddImageRounded(texId(*t.albumArt), aa, bb, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), 8.f);
        else drawArtPlaceholder(d, aa, bb, 8.f);
        drawTextClipped(d, bold, 12.5f, ImVec2(p.x + 70.f, p.y + 15.f), w - 160.f, i == currentTrackIndex ? c32(pal.accent) : c32(pal.text), t.title);
        drawTextClipped(d, f, 11.f, ImVec2(p.x + 70.f, p.y + 35.f), w - 160.f, c32(pal.dim), t.artist);
        std::string dur = fmtClock((float)t.duration);
        drawTextAt(d, f, 11.f, ImVec2(p.x + w - 86.f, p.y + 25.f), c32(pal.dim), dur);
        if (hit) playAlbumKey(grp->artist, grp->album, t.fullPath, false);
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 63.f));
    }
    (void)p0;
}

void App::drawPlaylistDetail(ImVec2 avail)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* f = ImGui::GetFont();
    float w = avail.x;
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    float x0 = p0.x;

    ImGui::SetCursorScreenPos(ImVec2(x0 + 8.f, p0.y - 2.f));
    bool backHit = ImGui::InvisibleButton("##backpl", ImVec2(96.f, 34.f));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    drawIconShape(dl, IC_Back, ImVec2(x0 + 22.f, p0.y + 15.f), 9.f, c32(pal.text));
    drawTextAt(dl, f, 14.f, ImVec2(x0 + 34.f, p0.y + 5.f), c32(pal.text), "Library");
    if (backHit) { libDetail = 0; return; }
    if (detailPlaylist < 0 || detailPlaylist >= (int)cfg.playlists.size()) {
        ImVec2 ts = textSize(bold, 20.f, "Playlist not found");
        drawTextAt(dl, bold, 20.f, ImVec2(x0 + w * 0.5f - ts.x * 0.5f, p0.y + 150.f), c32(pal.text), "Playlist not found");
        ImVec2 ts2 = textSize(f, 12.f, "This playlist may have been deleted.");
        drawTextAt(dl, f, 12.f, ImVec2(x0 + w * 0.5f - ts2.x * 0.5f, p0.y + 180.f), c32(pal.dim), "This playlist may have been deleted.");
        return;
    }
    int pi = detailPlaylist;
    app::Playlist& pl = cfg.playlists[(size_t)pi];

    // options menu (Add songs / Edit name & cover / Delete)
    ImGui::SetCursorScreenPos(ImVec2(x0 + w - 48.f, p0.y - 4.f));
    if (ImGui::InvisibleButton("##ploptions", ImVec2(36.f, 36.f))) ImGui::OpenPopup("##ploptionsmenu");
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    drawIconShape(dl, IC_More, ImVec2(x0 + w - 30.f, p0.y + 14.f), 14.f, c32(pal.text));
    if (ImGui::BeginPopup("##ploptionsmenu")) {
        if (ImGui::Selectable("Add songs", false, 0, ImVec2(200.f, 30.f))) { addSongsPlaylist = pi; addSongsSearch.clear(); sheet = 10; }
        if (ImGui::Selectable("Edit name & cover", false, 0, ImVec2(200.f, 30.f))) { plEditIndex = pi; plEditName = pl.name; plEditCover = pl.coverPath; sheet = 9; }
        ImGui::Separator();
        if (ImGui::Selectable("Delete playlist", false, 0, ImVec2(200.f, 30.f))) {
            cfg.playlists.erase(cfg.playlists.begin() + pi);
            dirty = true;
            app::saveConfig(cfg);
            libDetail = 0;
            ImGui::EndPopup();
            return;
        }
        ImGui::EndPopup();
    }

    ImGui::SetCursorScreenPos(ImVec2(x0, p0.y + 40.f));
    ImVec2 h = ImGui::GetCursorScreenPos();
    std::shared_ptr<sf::Texture> holder;
    const sf::Texture* cov = playlistCover(*this, pi, holder);
    ImVec2 a(x0 + 20.f, h.y + 6.f), b(a.x + 112.f, a.y + 112.f);
    if (cov) dl->AddImageRounded(texId(*cov), a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), 8.f);
    else { dl->AddRectFilled(a, b, IM_COL32(34, 34, 40, 255), 10.f); drawIconShape(dl, IC_Queue, ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), 30.f, IM_COL32(255, 255, 255, 190)); }
    drawTextClipped(dl, bold, 20.f, ImVec2(b.x + 14.f, a.y + 16.f), w - 180.f, c32(pal.text), pl.name);
    drawTextClipped(dl, f, 12.f, ImVec2(b.x + 14.f, a.y + 48.f), w - 180.f, c32(pal.dim),
                    "Playlist \xC2\xB7 " + songCountLabel((int)pl.paths.size()));
    ImGui::SetCursorScreenPos(ImVec2(x0, a.y + 124.f));

    ImGui::SetCursorScreenPos(ImVec2(x0 + 20.f, ImGui::GetCursorScreenPos().y));
    {
        ImVec2 bp = ImGui::GetCursorScreenPos();
        bool hit = ImGui::InvisibleButton("##plplay", ImVec2(86.f, 36.f));
        dl->AddRectFilled(bp, ImVec2(bp.x + 86.f, bp.y + 36.f), c32(pal.accent), 18.f);
        ImVec2 ts = textSize(bold, 13.5f, "Play");
        dl->AddText(bold, 13.5f, ImVec2(bp.x + 43.f - ts.x * 0.5f, bp.y + 18.f - ts.y * 0.5f), c32(kInkOnAccent), "Play");
        if (hit && !pl.paths.empty()) playPlaylistFrom(pi, "", false);
        ImGui::SameLine(0, 10.f);
        ImVec2 sp = ImGui::GetCursorScreenPos();
        bool shit = ImGui::InvisibleButton("##plshuffle", ImVec2(100.f, 36.f));
        dl->AddRectFilled(sp, ImVec2(sp.x + 100.f, sp.y + 36.f), IM_COL32(255, 255, 255, 36), 18.f);
        ImVec2 ts2 = textSize(bold, 13.5f, "Shuffle");
        dl->AddText(bold, 13.5f, ImVec2(sp.x + 50.f - ts2.x * 0.5f, sp.y + 18.f - ts2.y * 0.5f), c32(pal.text), "Shuffle");
        if (shit && !pl.paths.empty()) playPlaylistFrom(pi, "", true);
        ImGui::SameLine(0, 12.f);
        ImVec2 pp = ImGui::GetCursorScreenPos();
        bool plusHit = ImGui::InvisibleButton("##pladd", ImVec2(34.f, 36.f));
        dl->AddCircleFilled(ImVec2(pp.x + 17.f, pp.y + 18.f), 15.f, c32(pal.accent), 24);
        drawIconShape(dl, IC_Plus, ImVec2(pp.x + 17.f, pp.y + 18.f), 11.f, c32(kInkOnAccent));
        if (plusHit) { addSongsPlaylist = pi; addSongsSearch.clear(); sheet = 10; }
    }
    ImGui::SetCursorScreenPos(ImVec2(x0, ImGui::GetCursorScreenPos().y + 42.f));
    ImGui::Dummy(ImVec2(w, 0));

    if (pl.paths.empty()) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImVec2 ts = textSize(f, 12.f, "This playlist is empty. Tap + to add songs from your library.");
        drawTextAt(dl, f, 12.f, ImVec2(x0 + w * 0.5f - ts.x * 0.5f, p.y + 18.f), c32(pal.dim), "This playlist is empty. Tap + to add songs from your library.");
        return;
    }
    for (int idx = 0; idx < (int)pl.paths.size(); ++idx) {
        const std::string& path = pl.paths[(size_t)idx];
        const Track* tr = nullptr;
        for (const Track& t : tracks) if (t.fullPath == path) { tr = &t; break; }
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(idx + 3000);
        bool hit = ImGui::InvisibleButton("##pltrack", ImVec2(w - 132.f, 63.f));
        ImGui::PopID();
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        // reorder + remove buttons on the right
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - 130.f, p.y + 14.f));
        ImGui::PushID(idx + 4000);
        bool upHit = ImGui::InvisibleButton("##plup", ImVec2(30.f, 32.f));
        ImGui::SameLine(0, 2.f);
        bool downHit = ImGui::InvisibleButton("##pldown", ImVec2(30.f, 32.f));
        ImGui::SameLine(0, 2.f);
        bool rmHit = ImGui::InvisibleButton("##plrm", ImVec2(32.f, 32.f));
        ImGui::PopID();
        ImDrawList* d = ImGui::GetWindowDrawList();
        drawIconShape(d, IC_Up, ImVec2(p.x + w - 114.f, p.y + 30.f), 11.f, c32(pal.dim, idx == 0 ? 0.3f : 0.9f));
        drawIconShape(d, IC_Down, ImVec2(p.x + w - 82.f, p.y + 30.f), 11.f, c32(pal.dim, idx == (int)pl.paths.size() - 1 ? 0.3f : 0.9f));
        drawIconShape(d, IC_Trash, ImVec2(p.x + w - 49.f, p.y + 30.f), 12.f, c32(pal.danger, 0.9f));
        if (tr) {
            ImVec2 aa(p.x + 20.f, p.y + 12.f), bb(p.x + 59.f, p.y + 51.f);
            if (tr->albumArt) d->AddImageRounded(texId(*tr->albumArt), aa, bb, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), 8.f);
            else drawArtPlaceholder(d, aa, bb, 8.f);
            bool nowPlaying = (tr == currentTrack());
            drawTextClipped(d, bold, 12.5f, ImVec2(p.x + 70.f, p.y + 15.f), w - 210.f, nowPlaying ? c32(pal.accent) : c32(pal.text), tr->title);
            drawTextClipped(d, f, 11.f, ImVec2(p.x + 70.f, p.y + 35.f), w - 210.f, c32(pal.dim), tr->artist);
        } else {
            drawIconShape(d, IC_About, ImVec2(p.x + 40.f, p.y + 32.f), 18.f, c32(pal.dim));
            std::string fn = std::filesystem::path(path).filename().string();
            drawTextClipped(d, bold, 12.f, ImVec2(p.x + 70.f, p.y + 15.f), w - 210.f, c32(pal.text, 0.7f), fn);
            drawTextClipped(d, f, 10.f, ImVec2(p.x + 70.f, p.y + 35.f), w - 210.f, c32(pal.dim, 0.7f), "File unavailable in library");
        }
        if (rmHit) {
            pl.paths.erase(pl.paths.begin() + idx);
            dirty = true;
            app::saveConfig(cfg);
            return;
        } else if (upHit && idx > 0) {
            std::swap(pl.paths[(size_t)idx], pl.paths[(size_t)idx - 1]);
            dirty = true;
            app::saveConfig(cfg);
            return;
        } else if (downHit && idx + 1 < (int)pl.paths.size()) {
            std::swap(pl.paths[(size_t)idx], pl.paths[(size_t)idx + 1]);
            dirty = true;
            app::saveConfig(cfg);
            return;
        } else if (hit && tr) {
            playPlaylistFrom(pi, tr->fullPath, false);
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 63.f));
    }
}

// ---------------------------------------------------------------------------
// Playing tab
// ---------------------------------------------------------------------------
void App::drawPlayingApple(ImVec2 avail)
{
    const Track* t = currentTrack();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* f = ImGui::GetFont();
    float w = avail.x;
    ImVec2 origin = ImGui::GetCursorScreenPos();
    float x0 = origin.x, y0 = origin.y;
    (void)avail;

    // artwork block: full column width, fades into the background at the bottom
    const float artH = std::max(240.f, std::min(400.f, ImGui::GetIO().DisplaySize.y * 0.44f));
    const sf::Texture* tex = t ? displayArt(t) : nullptr;
    if (tex) {
        // aspect-fill crop
        sf::Vector2u ts = tex->getSize();
        float reqW = w, reqH = artH;
        float scale = std::max(reqW / (float)ts.x, reqH / (float)ts.y);
        float uvw = std::min(1.f, reqW / ((float)ts.x * scale));
        float uvh = std::min(1.f, reqH / ((float)ts.y * scale));
        ImVec2 uv0(0.5f - uvw * 0.5f, 0.5f - uvh * 0.5f), uv1(0.5f + uvw * 0.5f, 0.5f + uvh * 0.5f);
        dl->AddImage(texId(*tex), ImVec2(x0, y0), ImVec2(x0 + w, y0 + artH), uv0, uv1, IM_COL32(255, 255, 255, 255));
    } else {
        drawArtPlaceholder(dl, ImVec2(x0, y0), ImVec2(x0 + w, y0 + artH), 0.f);
    }
    // black gradient over the bottom 45% for lyric/title readability
    dl->AddRectFilledMultiColor(ImVec2(x0, y0 + artH * 0.55f), ImVec2(x0 + w, y0 + artH),
                                IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 140), IM_COL32(0, 0, 0, 140));
    // mask fade into the blurred background (white logo mask 0.6 -> 0.82 55% -> clear at 1.0)
    dl->AddRectFilledMultiColor(ImVec2(x0, y0 + artH * 0.66f), ImVec2(x0 + w, y0 + artH),
                                IM_COL32(10, 10, 13, 0), IM_COL32(10, 10, 13, 0), IM_COL32(10, 10, 13, 235), IM_COL32(10, 10, 13, 235));

    // current synced lyric line, bottom-left over the art
    std::string line;
    int curLine = lyrics::currentLine(lyr, currentOffset());
    if (lyr.synced && curLine >= 0) line = lyr.lines[(size_t)curLine].text;
    else if (!lyr.lines.empty()) line = lyr.lines[0].text;
    else if (lyricsLoading) line = "Finding lyrics...";
    if (!line.empty()) {
        std::string shown = ellipsize(bold, 16.f, line, w - 48.f);
        float ly = y0 + artH - 34.f;
        drawTextAt(dl, bold, 16.f, ImVec2(x0 + 24.f + 1.f, ly + 1.f), IM_COL32(0, 0, 0, 170), shown);
        drawTextAt(dl, bold, 16.f, ImVec2(x0 + 24.f, ly), IM_COL32(255, 255, 255, 245), shown);
    }
    // tap art -> lyrics tab
    ImGui::SetCursorScreenPos(ImVec2(x0, y0));
    if (ImGui::InvisibleButton("##arttap", ImVec2(w, artH - 10.f))) tab = 3;
    ImGui::SetCursorScreenPos(ImVec2(x0, y0 + artH - 10.f));
    ImGui::Dummy(ImVec2(w, 0));

    float pad = 22.f;
    float cx = x0 + pad;
    float contentW = w - pad * 2.f;

    // title row: title + heart + "..."
    ImVec2 p = ImGui::GetCursorScreenPos();
    std::string title = t ? t->title : "Nothing playing";
    auto titleLines = wrapSetupLines(bold, 23.f, title, contentW - 96.f);
    if (titleLines.size() > 2) { titleLines.resize(2); titleLines[1] = ellipsize(bold, 23.f, titleLines[1] + "...", contentW - 96.f); }
    float ty = p.y + 6.f;
    for (const std::string& l : titleLines) {
        drawTextAt(dl, bold, 23.f, ImVec2(cx, ty), IM_COL32(255, 255, 255, 245), l);
        ty += 29.f;
    }
    bool liked = t && likedPaths.count(t->fullPath) > 0;
    {
        ImVec2 hp(x0 + w - pad - 84.f, p.y);
        ImGui::SetCursorScreenPos(hp);
        if (ImGui::InvisibleButton("##like", ImVec2(40.f, 40.f)) && t) {
            if (liked) likedPaths.erase(t->fullPath); else likedPaths.insert(t->fullPath);
        }
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        drawIconShape(dl, liked ? IC_HeartFill : IC_Heart, ImVec2(hp.x + 20.f, hp.y + 20.f), 18.f,
                      liked ? c32(pal.accent) : IM_COL32(255, 255, 255, 230));
        ImVec2 mp(x0 + w - pad - 42.f, p.y);
        ImGui::SetCursorScreenPos(mp);
        if (ImGui::InvisibleButton("##playingmore", ImVec2(40.f, 40.f))) ImGui::OpenPopup("##playingmoremenu");
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        drawIconShape(dl, IC_More, ImVec2(mp.x + 20.f, mp.y + 20.f), 13.f, IM_COL32(255, 255, 255, 230));
        if (ImGui::BeginPopup("##playingmoremenu")) {
            if (ImGui::Selectable("Open lyrics", false, 0, ImVec2(170.f, 30.f))) tab = 3;
            if (ImGui::Selectable("Open queue", false, 0, ImVec2(170.f, 30.f))) tab = 2;
            ImGui::EndPopup();
        }
    }
    ty += 4.f;
    // subtitle: artist · album
    if (t) {
        std::string sub = t->artist;
        if (!t->album.empty() && lowerAscii(t->album) != "unknown album") sub += " \xC2\xB7 " + t->album;
        drawTextClipped(dl, f, 13.f, ImVec2(cx, ty), contentW, IM_COL32(167, 168, 179, 255), sub);
    }
    ty += 28.f;
    ImGui::SetCursorScreenPos(ImVec2(x0, ty));
    ImGui::Dummy(ImVec2(w, 0));

    // seek bar (72 spectrum capsule bars) + time row
    float dur = currentDuration();
    float off = displayOffset();
    float frac = dur > 0.f ? std::max(0.f, std::min(1.f, off / dur)) : 0.f;
    ImGui::SetCursorScreenPos(ImVec2(cx, ImGui::GetCursorScreenPos().y + 12.f));
    float f2 = frac;
    waveformBar("##np_seek", f2, 40.f);
    {
        ImVec2 tp = ImGui::GetCursorScreenPos();
        ImFont* tf = f;
        drawTextAt(dl, tf, 11.f, ImVec2(cx, tp.y), IM_COL32(167, 168, 179, 255), fmtClock(off));
        std::string dstr = fmtClock(dur);
        ImVec2 dts = textSize(tf, 11.f, dstr);
        drawTextAt(dl, tf, 11.f, ImVec2(cx + contentW - dts.x, tp.y), IM_COL32(167, 168, 179, 255), dstr);
        ImGui::Dummy(ImVec2(contentW, 18.f));
    }

    // controls: shuffle - prev - glossy play - next - repeat
    {
        float cy = ImGui::GetCursorScreenPos().y + 26.f;
        float lg = x0 + w * 0.5f;
        float sideOff = std::min(150.f, contentW * 0.34f);
        auto sideBtn = [&](const char* id, ImVec2 c, float s, int icon, bool active) {
            ImGui::SetCursorScreenPos(ImVec2(c.x - s * 0.5f, c.y - s * 0.5f));
            bool hit = ImGui::InvisibleButton(id, ImVec2(s, s));
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            drawIconShape(dl, icon, c, 15.f, active ? c32(pal.accent) : IM_COL32(255, 255, 255, 235));
            return hit;
        };
        if (sideBtn("##shuffle", ImVec2(lg - sideOff, cy), 44.f, IC_Shuffle, shuffleOn)) toggleShuffle();
        if (sideBtn("##prev", ImVec2(lg - sideOff * 0.40f, cy), 48.f, IC_Prev, false)) prevTrack();
        if (sideBtn("##next", ImVec2(lg + sideOff * 0.40f, cy), 48.f, IC_Next, false)) nextTrack();
        if (sideBtn("##repeat", ImVec2(lg + sideOff, cy), 44.f, repeatMode == 2 ? IC_RepeatOne : IC_Repeat, repeatMode != 0)) toggleRepeat();
        // glossy play/pause circle (58 px)
        float r = 29.f;
        ImGui::SetCursorScreenPos(ImVec2(lg - r, cy - r));
        bool hit = ImGui::InvisibleButton("##playgloss", ImVec2(r * 2.f, r * 2.f));
        bool hov = ImGui::IsItemHovered();
        bool act = ImGui::IsItemActive();
        ImDrawList* d = ImGui::GetWindowDrawList();
        float rr = act ? r * 0.94f : r;
        if (!act) drawShadow(d, ImVec2(lg - rr, cy - rr), ImVec2(lg + rr, cy + rr), rr, 8.f, 0.35f);
        // simple vertical gradient disc approximation with bands
        for (int i = 0; i < 18; ++i) {
            float y0f = -1.f + (float)i / 9.f, y1f = -1.f + (float)(i + 1) / 9.f;
            float ym = (y0f + y1f) * 0.5f;
            float half = std::sqrt(std::max(0.f, 1.f - ym * ym));
            ImU32 bandCol;
            if (act) {
                float t = (ym + 1.f) * 0.5f;
                bandCol = IM_COL32((int)(0xAE + (0xE0 - 0xAE) * t), (int)(0xB3 + (0xE3 - 0xB3) * t), (int)(0xBC + (0xE9 - 0xBC) * t), 255);
            } else {
                float t = (ym + 1.f) * 0.5f;
                float rC, gC, bC;
                if (t < 0.45f) { float u = t / 0.45f; rC = 1.f + (0.867f - 1.f) * u; gC = 1.f + (0.882f - 1.f) * u; bC = 1.f + (0.910f - 1.f) * u; }
                else { float u = (t - 0.45f) / 0.55f; rC = 0.867f + (0.682f - 0.867f) * u; gC = 0.882f + (0.710f - 0.882f) * u; bC = 0.910f + (0.753f - 0.910f) * u; }
                bandCol = IM_COL32((int)(rC * 255), (int)(gC * 255), (int)(bC * 255), 255);
            }
            d->AddRectFilled(ImVec2(lg - half * rr, cy + y0f * rr), ImVec2(lg + half * rr, cy + y1f * rr + 0.5f), bandCol);
        }
        d->AddCircle(ImVec2(lg, cy), rr, IM_COL32(255, 255, 255, 220), 48, 1.f);
        drawIconShape(d, isPlayingNow() ? IC_Pause : IC_Play, ImVec2(lg + (isPlayingNow() ? 0.f : 1.5f), cy), 21.f, IM_COL32(0x24, 0x28, 0x31, 255));
        if (hit) togglePlayPause();
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetCursorScreenPos(ImVec2(x0, cy + 44.f));
        ImGui::Dummy(ImVec2(w, 0));
        (void)sideOff;
    }

    // Audio FX pill (summary)
    {
        std::string summary;
        if (std::fabs(cfg.speed - 1.f) > 0.001f) {
            char b[32]; std::snprintf(b, sizeof(b), "%.2f", cfg.speed);
            std::string s(b);
            while (!s.empty() && s.back() == '0') s.pop_back();
            if (!s.empty() && s.back() == '.') s.pop_back();
            summary += s + "\xC3\x97";
        }
        if (std::fabs(cfg.pitch) > 0.01f) {
            char b[32]; std::snprintf(b, sizeof(b), "%+.1f st", cfg.pitch);
            if (!summary.empty()) summary += " \xC2\xB7 ";
            summary += b;
        }
        bool eqOn = cfg.eqEnabled;
        if (eqOn) { for (int i = 0; i < 9; ++i) if (std::fabs(cfg.eq[i]) >= 0.05f) { if (!summary.empty()) summary += " \xC2\xB7 "; summary += "EQ"; break; } }
        bool fxActive = !summary.empty();
        if (!fxActive) summary = "Audio FX";
        ImVec2 bp = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(x0 + w * 0.5f - 74.f, bp.y));
        bool hit = ImGui::InvisibleButton("##fxpill", ImVec2(148.f, 30.f));
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImDrawList* d = ImGui::GetWindowDrawList();
        ImVec2 bp2 = ImGui::GetItemRectMin();
        ImVec2 bp3 = ImGui::GetItemRectMax();
        d->AddRectFilled(bp2, bp3, IM_COL32(255, 255, 255, 31), 15.f);
        d->AddRect(bp2, bp3, IM_COL32(255, 255, 255, 41), 15.f, 0, 1.f);
        ImVec2 ts = textSize(bold, 11.f, summary);
        d->AddText(bold, 11.f, ImVec2((bp2.x + bp3.x - ts.x) * 0.5f, (bp2.y + bp3.y - ts.y) * 0.5f),
                   fxActive ? c32(pal.accent) : IM_COL32(255, 255, 255, 220), summary.c_str());
        if (hit) { sheet = 5; }
        ImGui::SetCursorScreenPos(ImVec2(x0, bp.y + 40.f));
        ImGui::Dummy(ImVec2(w, 0));
    }

    // UP NEXT row (first up-next track)
    {
        auto up = upNextTracks(3);
        if (!up.empty()) {
            const Track& nt = tracks[(size_t)up[0]];
            ImVec2 p = ImGui::GetCursorScreenPos();
            drawTextAt(dl, bold, 11.f, ImVec2(cx, p.y), IM_COL32(255, 255, 255, 184), "UP NEXT:");
            ImVec2 rp(cx, p.y + 20.f);
            std::string ntTitle = nt.title + " \xC2\xB7 " + nt.artist;
            drawTextClipped(dl, f, 13.f, ImVec2(rp.x + 42.f, rp.y + 8.f), contentW - 120.f, IM_COL32(255, 255, 255, 240), ntTitle);
            std::string dstr = fmtClock((float)nt.duration);
            ImVec2 dts = textSize(f, 12.f, dstr);
            drawTextAt(dl, f, 12.f, ImVec2(cx + contentW - dts.x - 46.f, rp.y + 9.f), IM_COL32(255, 255, 255, 140), dstr);
            ImGui::SetCursorScreenPos(ImVec2(rp.x + 36.f, rp.y));
            bool rowHit = ImGui::InvisibleButton("##upnextrow", ImVec2(contentW - 40.f, 36.f));
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImDrawList* d = ImGui::GetWindowDrawList();
            ImVec2 aa(rp.x, rp.y + 1.f), bb(rp.x + 34.f, rp.y + 35.f);
            if (nt.albumArt) d->AddImageRounded(texId(*nt.albumArt), aa, bb, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), 6.f);
            else drawArtPlaceholder(d, aa, bb, 6.f);
            ImGui::SetCursorScreenPos(ImVec2(cx + contentW - 32.f, rp.y));
            if (ImGui::InvisibleButton("##upmore", ImVec2(32.f, 36.f))) ImGui::OpenPopup("##upnextmenu");
            drawIconShape(d, IC_More, ImVec2(cx + contentW - 16.f, rp.y + 18.f), 12.f, IM_COL32(255, 255, 255, 205));
            if (ImGui::BeginPopup("##upnextmenu")) {
                for (int k = 0; k < (int)up.size(); ++k) {
                    const Track& ut = tracks[(size_t)up[(size_t)k]];
                    std::string lbl = ut.title + " - " + ut.artist;
                    if (ImGui::Selectable(ellipsize(f, 13.f, lbl, 240.f).c_str(), false, 0, ImVec2(280.f, 28.f))) playLibraryIndex(up[(size_t)k]);
                }
                ImGui::Separator();
                if (ImGui::Selectable("Open queue", false, 0, ImVec2(280.f, 28.f))) tab = 2;
                ImGui::EndPopup();
            }
            if (rowHit) playLibraryIndex(up[0]);
            ImGui::SetCursorScreenPos(ImVec2(x0, rp.y + 46.f));
        }
    }
    // bottom spacer
    ImGui::Dummy(ImVec2(w, 54.f));
    (void)curLine;
}

void App::drawPlaying(ImVec2 avail)
{
    const Track* t = currentTrack();
    bool fb = (cfg.layout == 0 && specialMode() == 0 && !doItVideoActive() && t && displayArt(t) && cfg.theme != 1);
    if (fb) { drawPlayingApple(avail); return; }
    if (cfg.layout == 1) { drawVinyl(avail); return; }
    if (cfg.layout == 2) { drawMinimal(avail); return; }

    // classic layout without edge-to-edge art (no artwork / AMOLED / special wall)
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* f = ImGui::GetFont();
    float w = avail.x;
    float x0 = ImGui::GetCursorScreenPos().x;
    ImGui::Dummy(ImVec2(w, 10.f));
    float artS = std::min(w - 48.f, 270.f);
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 a(x0 + (w - artS) * 0.5f, p.y), b(a.x + artS, a.y + artS);
    drawShadow(dl, a, b, 19.f, 18.f, 0.5f);
    drawArtworkBlock(dl, t, a, b, 19.f);
    // glossy border + sheen
    dl->AddRect(a, b, IM_COL32(255, 255, 255, 40), 19.f, 0, 1.f);
    dl->AddRectFilledMultiColor(ImVec2(a.x + 2, a.y + 2), ImVec2(b.x - 2, a.y + artS * 0.45f),
                                IM_COL32(255, 255, 255, 30), IM_COL32(255, 255, 255, 30), IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 0));
    ImGui::SetCursorScreenPos(ImVec2(x0, b.y + 16.f));
    ImGui::Dummy(ImVec2(w, 0));

    float dur = currentDuration();
    float off = displayOffset();
    float frac = dur > 0.f ? std::max(0.f, std::min(1.f, off / dur)) : 0.f;
    ImVec2 tp = ImGui::GetCursorScreenPos();
    drawTextClipped(dl, bold, 21.f, ImVec2(x0 + 20.f, tp.y), w - 40.f, c32(pal.text), t ? t->title : "Nothing playing");
    drawTextClipped(dl, f, 12.5f, ImVec2(x0 + 20.f, tp.y + 30.f), w - 40.f, c32(pal.dim),
                    t ? t->artist + ((!t->album.empty() && lowerAscii(t->album) != "unknown album") ? " \xC2\xB7 " + t->album : "") : "Pick a song from Library");
    ImGui::Dummy(ImVec2(w, 52.f));

    ImGui::SetCursorPosX(20.f);
    float f2 = frac;
    waveformBar("##np_seek_classic", f2, 40.f);
    ImVec2 tpos = ImGui::GetCursorScreenPos();
    drawTextAt(dl, f, 11.f, ImVec2(x0 + 20.f, tpos.y), c32(pal.dim), fmtClock(off));
    std::string dstr = fmtClock(dur);
    ImVec2 dts = textSize(f, 11.f, dstr);
    drawTextAt(dl, f, 11.f, ImVec2(x0 + w - 20.f - dts.x, tpos.y), c32(pal.dim), dstr);
    ImGui::Dummy(ImVec2(w, 16.f));

    ImGui::SetCursorPosX(20.f);
    drawTransport(44.f);
    ImGui::Dummy(ImVec2(w, 8.f));
    ImGui::SetCursorPosX(20.f);
    {
        float vw = std::min(280.f, w - 40.f);
        ImGui::SetCursorPosX(x0 + (w - vw) * 0.5f - x0);
        drawVolumeSlider(vw);
    }
    ImGui::Dummy(ImVec2(w, 14.f));

    // lyrics preview (glass panel)
    ImVec2 lp = ImGui::GetCursorScreenPos();
    {
        ImVec2 pa(x0 + 16.f, lp.y), pb(x0 + w - 16.f, lp.y + 128.f);
        dl->AddRectFilled(pa, pb, IM_COL32(0, 0, 0, 173), 20.f);
        dl->AddRect(pa, pb, IM_COL32(255, 255, 255, 30), 20.f, 0, 1.f);
        float ty = pa.y + 14.f;
        drawTextAt(dl, bold, 10.f, ImVec2(pa.x + 16.f, ty), c32(pal.accent), "LYRICS");
        drawTextAt(dl, f, 11.f, ImVec2(pb.x - 86.f, ty), c32(pal.accent), "View all");
        ty += 22.f;
        int curLine = lyrics::currentLine(lyr, currentOffset());
        if (lyr.synced && curLine >= 0) {
            drawTextClipped(dl, bold, 15.f, ImVec2(pa.x + 16.f, ty), pb.x - pa.x - 32.f, c32(pal.text), lyr.lines[(size_t)curLine].text);
            if (curLine + 1 < (int)lyr.lines.size())
                drawTextClipped(dl, f, 13.f, ImVec2(pa.x + 16.f, ty + 26.f), pb.x - pa.x - 32.f, c32(pal.text, 0.78f), lyr.lines[(size_t)curLine + 1].text);
        } else if (!lyr.lines.empty()) {
            for (int i = 0; i < 3 && i < (int)lyr.lines.size(); ++i) {
                drawTextClipped(dl, f, 13.f, ImVec2(pa.x + 16.f, ty + i * 22.f), pb.x - pa.x - 32.f, i == 0 ? c32(pal.text) : c32(pal.text, 0.7f), lyr.lines[(size_t)i].text);
            }
        } else {
            drawTextClipped(dl, f, 12.f, ImVec2(pa.x + 16.f, ty), pb.x - pa.x - 32.f, c32(pal.dim),
                            lyricsLoading ? "Finding lyrics..." : (lyricsError.empty() ? "Lyrics will appear here." : lyricsError));
        }
    }
    ImGui::SetCursorScreenPos(ImVec2(x0, lp.y + 134.f));
    ImGui::Dummy(ImVec2(w, 0));

    // UP NEXT list (3 rows)
    auto up = upNextTracks(3);
    ImVec2 up0 = ImGui::GetCursorScreenPos();
    drawTextAt(dl, bold, 10.f, ImVec2(x0 + 20.f, up0.y), c32(pal.text, 0.75f), "UP NEXT");
    float yy = up0.y + 22.f;
    for (int idx : up) {
        const Track& nt = tracks[(size_t)idx];
        ImVec2 rp(x0 + 16.f, yy);
        ImGui::SetCursorScreenPos(rp);
        ImGui::PushID(idx + 6000);
        bool hit = ImGui::InvisibleButton("##uprowc", ImVec2(w - 32.f, 50.f));
        ImGui::PopID();
        ImDrawList* d = ImGui::GetWindowDrawList();
        ImVec2 aa(rp.x + 6.f, rp.y + 5.f), bb(rp.x + 45.f, rp.y + 44.f);
        if (nt.albumArt) d->AddImageRounded(texId(*nt.albumArt), aa, bb, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), 8.f);
        else drawArtPlaceholder(d, aa, bb, 8.f);
        drawTextClipped(d, bold, 12.5f, ImVec2(rp.x + 56.f, rp.y + 8.f), w - 150.f, c32(pal.text), nt.title);
        drawTextClipped(d, f, 10.5f, ImVec2(rp.x + 56.f, rp.y + 27.f), w - 150.f, c32(pal.dim), nt.artist);
        if (hit) playLibraryIndex(idx);
        yy += 50.f;
    }
    (void)dur;
}

void App::drawVinyl(ImVec2 avail)
{
    const Track* t = currentTrack();
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* f = ImGui::GetFont();
    float w = avail.x;
    float x0 = ImGui::GetCursorScreenPos().x;
    ImGui::Dummy(ImVec2(w, 8.f));

    // turntable canvas 360x310 (scaled to column)
    float cw = std::min(w - 32.f, 380.f);
    float ch = cw * 310.f / 360.f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 canvas(x0 + (w - cw) * 0.5f, p.y);
    float s = cw / 360.f;
    ImVec2 discC(canvas.x + 168.f * s, canvas.y + 186.f * s);
    float discR = 145.f * s;

    // rotation: 90 deg/s while playing; drag to scratch (mobile MishTurntableView)
    bool playing = isPlayingNow();
    ImGui::SetCursorScreenPos(ImVec2(discC.x - discR, discC.y - discR));
    ImGui::InvisibleButton("##vinyldisc", ImVec2(discR * 2.f, discR * 2.f));
    bool discActive = ImGui::IsItemActive();
    bool discHover = ImGui::IsItemHovered();
    if (discHover || discActive) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (discActive) {
        ImVec2 mp = ImGui::GetIO().MousePos;
        float ang = std::atan2(mp.y - discC.y, mp.x - discC.x) * 180.f / kPi;
        if (!vinylDragging) {
            vinylDragging = true;
            vinylDragAngle = ang;
            vinylScratchOffset = currentOffset();
            vinylDragVel = 0.f;
        } else {
            float dA = ang - vinylDragAngle;
            while (dA > 180.f) dA -= 360.f;
            while (dA < -180.f) dA += 360.f;
            vinylAngle += dA * 1.5f;
            vinylDragVel = dA * 1.5f;
            vinylScratchOffset += (dA / 360.f) * (1.f / 1.5f) * 4.f; // one turn = 4 s at 90 deg/s
            vinylDragAngle = ang;
        }
    } else if (vinylDragging) {
        vinylDragging = false;
        float dur = currentDuration();
        if (dur > 0.f) {
            float off = currentOffset() + vinylDragVel * 0.02f;
            seekFraction(clamp01(off / dur));
        }
    }
    if (playing && !vinylDragging && dt > 0.f) {
        vinylAngle += dt * 90.f;
        if (vinylAngle >= 360.f) vinylAngle -= 360.f;
    }
    // double click left/right = seek -/+ 10 s (mobile)
    if (discHover && ImGui::IsMouseDoubleClicked(0)) {
        ImVec2 mp = ImGui::GetIO().MousePos;
        float dur = currentDuration();
        if (dur > 0.f) {
            float off = currentOffset() + (mp.x >= discC.x ? 10.f : -10.f);
            seekFraction(clamp01(off / dur));
        }
    }

    ImDrawList* d = ImGui::GetWindowDrawList();
    // turntable plinth
    d->AddRectFilled(ImVec2(canvas.x + 6.f * s, canvas.y + 22.f * s), ImVec2(canvas.x + 354.f * s, canvas.y + 304.f * s), IM_COL32(24, 24, 28, 255), 22.f * s);
    d->AddRect(ImVec2(canvas.x + 6.f * s, canvas.y + 22.f * s), ImVec2(canvas.x + 354.f * s, canvas.y + 304.f * s), IM_COL32(255, 255, 255, 26), 22.f * s, 0, 1.f);
    // vinyl disc with grooves
    d->AddCircleFilled(discC, discR, IM_COL32(14, 14, 16, 255), 64);
    for (int k = 0; k < 5; ++k) d->AddCircle(discC, discR * (0.97f - k * 0.07f), IM_COL32(255, 255, 255, 18), 64, 1.f);
    // rotating sheen
    float angR = vinylAngle * kPi / 180.f;
    for (int k = 0; k < 2; ++k) {
        float a0 = angR + (k == 0 ? -0.35f : kPi - 0.35f);
        d->PathArcTo(discC, discR * 0.96f, a0, a0 + 0.7f, 16);
        d->PathStroke(IM_COL32(255, 255, 255, 22), 0, discR * 0.16f);
    }
    // centre label = album art (rotating)
    float labelR = discR * 0.36f;
    const sf::Texture* art = t ? displayArt(t) : nullptr;
    if (art) {
        for (int k = 0; k < 1; ++k) drawCircleArt(d, *art, discC, labelR, 1.f);
    } else {
        d->AddCircleFilled(discC, labelR, IM_COL32(40, 40, 46, 255), 40);
        ImFont* lf = gUiLogoFont ? gUiLogoFont : bold;
        ImVec2 ts = textSize(lf, labelR * 0.5f, "mish");
        drawTextAt(d, lf, labelR * 0.5f, ImVec2(discC.x - ts.x * 0.5f, discC.y - ts.y * 0.5f), IM_COL32(212, 212, 216, 255), "mish");
    }
    d->AddCircleFilled(discC, discR * 0.045f, IM_COL32(8, 8, 10, 255), 16);
    // tonearm
    ImVec2 pivot(canvas.x + 300.f * s, canvas.y + 70.f * s);
    float dur = currentDuration();
    float frac = dur > 0.f ? clamp01(currentOffset() / dur) : 0.f;
    float armDeg = -8.f + (7.f + (22.f - 7.f) * frac) + (playing ? 3.f : 0.f);
    float armLen = 185.f * s;
    float armRad = armDeg * kPi / 180.f;
    // resting -8deg points down-left from the pivot; outer angle sweeps onto the record
    ImVec2 armEnd(pivot.x - std::cos(armRad) * armLen * 0.86f, pivot.y + std::sin(armRad + 1.0f) * armLen * 0.86f);
    d->AddCircleFilled(pivot, 16.f * s, IM_COL32(210, 212, 218, 255), 28);
    d->AddCircleFilled(pivot, 7.f * s, IM_COL32(120, 122, 130, 255), 20);
    d->AddLine(pivot, armEnd, IM_COL32(225, 227, 232, 235), 7.f * s);
    d->AddCircleFilled(armEnd, 7.f * s, IM_COL32(40, 40, 46, 255), 18);

    ImGui::SetCursorScreenPos(ImVec2(x0, canvas.y + ch + 4.f));
    ImGui::Dummy(ImVec2(w, 0));

    float off = displayOffset();
    float fracP = dur > 0.f ? clamp01(off / dur) : 0.f;
    ImVec2 tp = ImGui::GetCursorScreenPos();
    drawTextClipped(d, bold, 21.f, ImVec2(x0 + 20.f, tp.y), w - 40.f, c32(pal.text), t ? t->title : "Nothing playing");
    drawTextClipped(d, f, 12.5f, ImVec2(x0 + 20.f, tp.y + 30.f), w - 40.f, c32(pal.dim), t ? t->artist : "");
    ImGui::Dummy(ImVec2(w, 52.f));
    ImGui::SetCursorPosX(20.f);
    float f2 = fracP;
    waveformBar("##np_seek_vinyl", f2, 40.f);
    ImVec2 tpos = ImGui::GetCursorScreenPos();
    drawTextAt(d, f, 11.f, ImVec2(x0 + 20.f, tpos.y), c32(pal.dim), fmtClock(off));
    std::string dstr = fmtClock(dur);
    ImVec2 dts = textSize(f, 11.f, dstr);
    drawTextAt(d, f, 11.f, ImVec2(x0 + w - 20.f - dts.x, tpos.y), c32(pal.dim), dstr);
    ImGui::Dummy(ImVec2(w, 16.f));
    ImGui::SetCursorPosX(20.f);
    drawTransport(44.f);
    ImGui::Dummy(ImVec2(w, 20.f));
}

void App::drawMinimal(ImVec2 avail)
{
    const Track* t = currentTrack();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* f = ImGui::GetFont();
    float w = avail.x;
    float x0 = ImGui::GetCursorScreenPos().x;
    ImGui::Dummy(ImVec2(w, 18.f));
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 a(x0 + 20.f, p.y + 4.f), b(a.x + 68.f, a.y + 68.f);
    drawArtworkBlock(dl, t, a, b, 10.f);
    drawTextClipped(dl, bold, 18.f, ImVec2(b.x + 14.f, a.y + 6.f), w - 150.f, c32(pal.text), t ? t->title : "Nothing playing");
    drawTextClipped(dl, f, 12.f, ImVec2(b.x + 14.f, a.y + 32.f), w - 150.f, c32(pal.dim), t ? t->artist : "");
    ImVec2 dot(b.x + 18.f, a.y + 56.f);
    dl->AddCircleFilled(dot, 3.f, c32(pal.accent), 12);
    drawTextAt(dl, bold, 9.f, ImVec2(dot.x + 9.f, dot.y - 6.f), c32(pal.text, 0.75f), isPlayingNow() ? "PLAYING" : (userStopped ? "PAUSED" : "PAUSED"));
    ImGui::SetCursorScreenPos(ImVec2(x0 + w - 58.f, p.y + 20.f));
    if (ImGui::InvisibleButton("##minheart", ImVec2(40.f, 40.f)) && t) {
        if (likedPaths.count(t->fullPath)) likedPaths.erase(t->fullPath); else likedPaths.insert(t->fullPath);
    }
    bool liked = t && likedPaths.count(t->fullPath) > 0;
    drawIconShape(dl, liked ? IC_HeartFill : IC_Heart, ImVec2(x0 + w - 38.f, p.y + 40.f), 18.f, liked ? c32(pal.accent) : c32(pal.dim));
    ImGui::SetCursorScreenPos(ImVec2(x0, p.y + 86.f));
    ImGui::Dummy(ImVec2(w, 0));

    float dur = currentDuration();
    float off = displayOffset();
    float frac = dur > 0.f ? clamp01(off / dur) : 0.f;
    ImGui::SetCursorPosX(20.f);
    float f2 = frac;
    waveformBar("##np_seek_min", f2, 40.f);
    ImVec2 tpos = ImGui::GetCursorScreenPos();
    drawTextAt(dl, f, 11.f, ImVec2(x0 + 20.f, tpos.y), c32(pal.dim), fmtClock(off));
    std::string dstr = fmtClock(dur);
    ImVec2 dts = textSize(f, 11.f, dstr);
    drawTextAt(dl, f, 11.f, ImVec2(x0 + w - 20.f - dts.x, tpos.y), c32(pal.dim), dstr);
    ImGui::Dummy(ImVec2(w, 14.f));
    ImGui::SetCursorPosX(20.f);
    drawTransport(44.f);
    ImGui::Dummy(ImVec2(w, 20.f));
}

// ---------------------------------------------------------------------------
// Queue tab
// ---------------------------------------------------------------------------
void App::drawQueueTab(ImVec2 avail)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* f = ImGui::GetFont();
    float w = avail.x;
    float x0 = ImGui::GetCursorScreenPos().x;
    ImGui::Dummy(ImVec2(w, 2.f));
    drawTextClipped(dl, bold, 22.f, ImVec2(x0 + 20.f, ImGui::GetCursorScreenPos().y), w - 40.f, c32(pal.text), "Queue");
    ImGui::Dummy(ImVec2(w, 30.f));
    if (order.empty()) {
        ImVec2 ts = textSize(f, 12.f, "Nothing playing. Pick a song from Library.");
        drawTextAt(dl, f, 12.f, ImVec2(x0 + w * 0.5f - ts.x * 0.5f, ImGui::GetCursorScreenPos().y + 30.f), c32(pal.dim), "Nothing playing. Pick a song from Library.");
        return;
    }
    for (int pos = 0; pos < (int)order.size(); ++pos) {
        int i = order[(size_t)pos];
        if (i < 0 || i >= (int)tracks.size()) continue;
        const Track& t = tracks[(size_t)i];
        bool excluded = std::find(queueExcluded.begin(), queueExcluded.end(), t.fullPath) != queueExcluded.end();
        if (excluded && i != currentTrackIndex) continue;
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::PushID(pos + 7000);
        bool hit = ImGui::InvisibleButton("##qrow", ImVec2(w - 46.f, 63.f));
        ImGui::PopID();
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - 44.f, p.y + 10.f));
        ImGui::PushID(pos + 7500);
        bool moreHit = ImGui::InvisibleButton("##qmore", ImVec2(36.f, 43.f));
        ImGui::PopID();
        ImDrawList* d = ImGui::GetWindowDrawList();
        ImVec2 a(p.x + 20.f, p.y + 12.f), b(p.x + 59.f, p.y + 51.f);
        if (t.albumArt) d->AddImageRounded(texId(*t.albumArt), a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), 8.f);
        else drawArtPlaceholder(d, a, b, 8.f);
        bool now = (i == currentTrackIndex);
        drawTextClipped(d, bold, 12.5f, ImVec2(p.x + 70.f, p.y + 15.f), w - 170.f, now ? c32(pal.accent) : c32(pal.text), t.title);
        drawTextClipped(d, f, 11.f, ImVec2(p.x + 70.f, p.y + 35.f), w - 170.f, c32(pal.dim), t.artist);
        std::string dur = fmtClock((float)t.duration);
        drawTextAt(d, f, 11.f, ImVec2(p.x + w - 96.f, p.y + 25.f), c32(pal.dim), dur);
        drawIconShape(d, IC_More, ImVec2(p.x + w - 26.f, p.y + 32.f), 12.f, c32(pal.dim));
        if (moreHit) {
            trackMenuIndex = i;
            trackMenuSection = 1;
            ImGui::OpenPopup("##trackmenu");
        } else if (hit) {
            playOrderPos(pos);
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 63.f));
    }
    drawTrackMenuPopup();
}

// ---------------------------------------------------------------------------
// Lyrics tab
// ---------------------------------------------------------------------------
void App::drawLyricsTab(ImVec2 avail)
{
    const Track* t = currentTrack();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* f = ImGui::GetFont();
    float w = avail.x;
    float x0 = ImGui::GetCursorScreenPos().x;
    ImVec2 p = ImGui::GetCursorScreenPos();
    drawTextClipped(dl, bold, 24.f, ImVec2(x0 + 20.f, p.y + 2.f), w - 40.f, c32(pal.text), t ? t->title : "Lyrics");
    drawTextClipped(dl, f, 13.f, ImVec2(x0 + 20.f, p.y + 36.f), w - 40.f, c32(pal.dim), t ? t->artist : "");
    ImGui::Dummy(ImVec2(w, 64.f));
    ImGui::Dummy(ImVec2(w, 6.f));

    float time = currentOffset();
    if (lyricsLoading) {
        ImVec2 ts = textSize(f, 13.f, "Finding lyrics...");
        drawTextAt(dl, f, 13.f, ImVec2(x0 + w * 0.5f - ts.x * 0.5f, ImGui::GetCursorScreenPos().y + 40.f), c32(pal.dim), "Finding lyrics...");
        return;
    }
    if (lyr.lines.empty()) {
        float y0 = ImGui::GetCursorScreenPos().y + 60.f;
        drawIconShape(dl, IC_Lyrics, ImVec2(x0 + w * 0.5f, y0 + 20.f), 32.f, c32(pal.dim));
        std::string msg = lyricsError.empty() ? "Lyrics will appear here." : lyricsError;
        auto lines = wrapSetupLines(f, 13.f, msg, w - 80.f);
        float yy = y0 + 56.f;
        for (const std::string& l : lines) {
            ImVec2 ts = textSize(f, 13.f, l);
            drawTextAt(dl, f, 13.f, ImVec2(x0 + w * 0.5f - ts.x * 0.5f, yy), c32(pal.dim), l);
            yy += 20.f;
        }
        return;
    }

    if (lyr.synced) {
        int active = lyrics::currentLine(lyr, time);
        // auto-scroll the active line to the centre (mobile behavior)
        float lineH = 46.f;
        float viewH = ImGui::GetWindowHeight();
        float target = (active >= 0 ? active : 0) * lineH - viewH * 0.42f;
        if (lastScrolledLyric != active) {
            lastScrolledLyric = active;
            float cur = ImGui::GetScrollY();
            ImGui::SetScrollY(cur + (target - cur) * 0.65f);
        }
        for (int i = 0; i < (int)lyr.lines.size(); ++i) {
            std::string txt = lyr.lines[(size_t)i].text.empty() ? "\xE2\x99\xAA" : lyr.lines[(size_t)i].text;
            auto wrapped = wrapSetupLines(bold, 19.f, txt, w - 72.f);
            float boxH = std::max(lineH, (float)wrapped.size() * 25.f + 18.f);
            ImVec2 rp = ImGui::GetCursorScreenPos();
            bool isActive = (i == active);
            ImGui::PushID(i + 8000);
            bool hit = ImGui::InvisibleButton("##lyrline", ImVec2(w - 40.f, boxH));
            ImGui::PopID();
            if (isActive) {
                dl->AddRectFilled(ImVec2(x0 + 20.f, rp.y + 2.f), ImVec2(x0 + w - 20.f, rp.y + boxH - 2.f), IM_COL32(255, 255, 255, 38), 10.f);
            }
            float yy = rp.y + 9.f;
            for (const std::string& l : wrapped) {
                ImVec2 ts = textSize(bold, 19.f, l);
                ImU32 col = isActive ? IM_COL32(255, 255, 255, 250) : IM_COL32(255, 255, 255, 140);
                dl->AddText(bold, 19.f, ImVec2(x0 + w * 0.5f - ts.x * 0.5f + 1.f, yy + 1.f), IM_COL32(0, 0, 0, 150), l.c_str());
                dl->AddText(bold, 19.f, ImVec2(x0 + w * 0.5f - ts.x * 0.5f, yy), col, l.c_str());
                yy += 25.f;
            }
            if (hit && lyr.lines[(size_t)i].time >= 0.f) {
                float dur = currentDuration();
                if (dur > 0.f) seekFraction(clamp01(lyr.lines[(size_t)i].time / dur));
            }
            ImGui::SetCursorScreenPos(ImVec2(rp.x, rp.y + boxH));
        }
    } else {
        for (const auto& l : lyr.lines) {
            auto wrapped = wrapSetupLines(f, 16.f, l.text, w - 64.f);
            ImVec2 rp = ImGui::GetCursorScreenPos();
            float yy = rp.y;
            for (const std::string& s : wrapped) {
                drawTextClipped(dl, f, 16.f, ImVec2(x0 + 26.f, yy), w - 52.f, c32(pal.text, 0.9f), s);
                yy += 24.f;
            }
            ImGui::SetCursorScreenPos(ImVec2(rp.x, yy + 8.f));
            ImGui::Dummy(ImVec2(w, 0));
        }
    }
    (void)bold;
}

// ---------------------------------------------------------------------------
// About tab (AboutView.swift)
// ---------------------------------------------------------------------------
void App::drawAboutTab(ImVec2 avail)
{
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    ImFont* f = ImGui::GetFont();
    ImFont* logo = gUiLogoFont ? gUiLogoFont : bold;
    float w = avail.x;
    float x0 = ImGui::GetCursorScreenPos().x;
    const float cx = x0 + w * 0.5f;
    ImU32 green = c32(pal.accent);
    const ImU32 white = IM_COL32(255, 255, 255, 242);

    ImGui::Dummy(ImVec2(w, 26.f));
    ImVec2 p = ImGui::GetCursorScreenPos();
    // logo (7 taps unlocks the secret + confetti)
    ImVec2 tsLogo = textSize(logo, 62.f, "mish");
    ImVec2 logoPos(cx - tsLogo.x * 0.5f, p.y);
    ImGui::SetCursorScreenPos(logoPos);
    bool logoTap = ImGui::InvisibleButton("##aboutlogo", ImVec2(std::max(60.f, tsLogo.x), std::max(40.f, tsLogo.y)));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (logoTap) {
        if (animTime - lastTapTime < 1.2f) ++tapCount; else tapCount = 1;
        lastTapTime = animTime;
        if (tapCount >= 7) {
            if (!cfg.supportersUnlocked) {
                cfg.supportersUnlocked = true;
                dirty = true;
            }
            // confetti burst
            static std::mt19937 rng(std::random_device{}());
            std::uniform_real_distribution<float> ux(-1.f, 1.f);
            for (int i = 0; i < 80; ++i) {
                ConfettiP c;
                c.x = cx; c.y = p.y + tsLogo.y * 0.5f;
                float ang = ux(rng) * kPi;
                float sp = 90.f + (rng() % 260);
                c.vx = std::cos(ang) * sp; c.vy = std::sin(ang) * sp - 140.f;
                c.rot = ux(rng) * kPi; c.vr = ux(rng) * 8.f; c.t = 0.f; c.life = 1.4f + (rng() % 100) / 100.f;
                static const ImVec4 cols[4] = {kMishGreen, ImVec4(1, 1, 1, 1), ImVec4(1.f, 0.6f, 0.8f, 1), ImVec4(0.7f, 0.55f, 1, 1)};
                c.col = cols[rng() % 4];
                confetti.push_back(c);
            }
        }
    }
    bool glowOn = (cfg.supportersUnlocked && animTime - lastTapTime < 1.5f);
    if (glowOn) {
        for (int g = 5; g >= 1; --g) drawTextAt(dl, logo, 62.f, logoPos, c32(pal.accent, 0.06f), "mish");
    }
    drawTextAt(dl, logo, 62.f, logoPos, green, "mish");
    float yb = logoPos.y + tsLogo.y + 8.f;
    auto ctext = [&](ImFont* fn, float size, float y, ImU32 col, const std::string& s) {
        ImVec2 ts = textSize(fn, size, s);
        drawTextAt(dl, fn, size, ImVec2(cx - ts.x * 0.5f, y), col, s);
    };
    ctext(f, 12.f, yb, IM_COL32(255, 255, 255, 128), "Version 0.6.20 \xE2\x80\xA2 Build 25");
    yb += 26.f;
    ctext(bold, 16.f, yb, white, "made with love by josh :3");
    yb += 28.f;
#ifndef __APPLE__
    ctext(f, 11.5f, yb, IM_COL32(255, 255, 255, 178), std::string("Discord: ") + (cfg.discordEnabled ? "Connected" : "Off"));
#endif
    yb += 24.f;
    if (cfg.supportersUnlocked) {
        ctext(bold, 14.f, yb, green, "you found it \xE2\x99\xA5");
        yb += 26.f;
        ctext(bold, 12.5f, yb, white, "SUPPORTERS");
        yb += 24.f;
        struct Sup { const char* title; const char* note; };
        static const Sup sups[5] = {
            {"first android tester: sunscores/@lateforthetrain_", "\"thank you for the healings healings \xF0\x9F\x92\x9D\""},
            {"first partial iOS tester: Supa Sweeter/@superman776", "\"ur da goat. thx u\""},
            {"first windows tester/everything tester: professorevilscores/@reemran", "\"THANK YOU FOR TRYING THE MORE BAREBONES VERSIONNN lol(but seriously ur the coolest)\""},
            {"AMAZING MUSIC BALL KNOWER: parkerscores/@fish_monger_2021", "\"HE'S SO JOLLY(I LOVE YOU PARKER) THANK YOUUUUU\""},
            {"he found the secret because he didnt have need to ask me wowowo: catbury/@catbury", "\"this dude is tuff, everybody friend him on discord\""},
        };
        for (const Sup& s : sups) {
            auto l1 = wrapSetupLines(bold, 12.f, s.title, w - 56.f);
            for (const std::string& l : l1) {
                ImVec2 ts = textSize(bold, 12.f, l);
                drawTextAt(dl, bold, 12.f, ImVec2(cx - ts.x * 0.5f, yb), white, l);
                yb += 18.f;
            }
            auto l2a = wrapSetupLines(f, 11.f, s.note, w - 72.f);
            for (const std::string& l : l2a) {
                ImVec2 ts = textSize(f, 11.f, l);
                drawTextAt(dl, f, 11.f, ImVec2(cx - ts.x * 0.5f, yb), IM_COL32(255, 255, 255, 158), l);
                yb += 16.f;
            }
            yb += 10.f;
        }
        ctext(f, 11.f, yb, IM_COL32(255, 255, 255, 138), "to anyone who wants credits text me :P");
        yb += 24.f;
    } else {
        ctext(f, 11.f, yb, IM_COL32(255, 255, 255, 92), "psst... tap the logo");
        yb += 22.f;
    }
    // confetti update/draw
    ImGui::SetCursorScreenPos(ImVec2(x0, yb));
    ImGui::Dummy(ImVec2(w, 20.f));
    ImDrawList* d = ImGui::GetWindowDrawList();
    for (auto it = confetti.begin(); it != confetti.end();) {
        ConfettiP& c = *it;
        c.t += dt;
        c.vy += 320.f * dt;
        c.x += c.vx * dt; c.y += c.vy * dt;
        c.rot += c.vr * dt;
        if (c.t > c.life) { it = confetti.erase(it); continue; }
        float a = 1.f - clamp01((c.t - c.life * 0.6f) / (c.life * 0.4f));
        ImVec2 cc(c.x, c.y);
        float cs = 4.f, sn = std::sin(c.rot), co = std::cos(c.rot);
        ImVec2 pts[4] = {ImVec2(cc.x + (-cs * co - -cs * sn), cc.y + (-cs * sn + -cs * co)),
                         ImVec2(cc.x + (cs * co - -cs * sn), cc.y + (cs * sn + -cs * co)),
                         ImVec2(cc.x + (cs * co - cs * sn), cc.y + (cs * sn + cs * co)),
                         ImVec2(cc.x + (-cs * co - cs * sn), cc.y + (-cs * sn + cs * co))};
        d->AddConvexPolyFilled(pts, 4, c32(c.col, a));
        ++it;
    }
}

// ---------------------------------------------------------------------------
// Sheets (mobile sheets: Appearance, Background, Theme Studio, Theme Editor,
// Audio FX, AutoMix, Last.fm, Downloader, Playlist editor, Add Songs)
// ---------------------------------------------------------------------------
namespace {

const ImGuiWindowFlags kScreenFlags =
    ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
    ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus |
    ImGuiWindowFlags_NoSavedSettings;

// Sheets and the mishID editor are modal screens that must stay above the shell.
const ImGuiWindowFlags kSheetFlags =
    kScreenFlags & ~ImGuiWindowFlags_NoBringToFrontOnFocus;

bool sheetHeader(ImDrawList* dl, float x0, float colW, const char* title)
{
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    drawTextAt(dl, bold, 18.f, ImVec2(x0 + 20.f, 20.f), IM_COL32(255, 255, 255, 245), title);
    ImGui::SetCursorPos(ImVec2(x0 + colW - 84.f, 10.f));
    bool done = ImGui::InvisibleButton("##sheet_done", ImVec2(68.f, 40.f));
    if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImDrawList* d = ImGui::GetWindowDrawList();
    ImVec2 ts = textSize(bold, 15.f, "Done");
    d->AddText(bold, 15.f, ImVec2(x0 + colW - 20.f - ts.x, 20.f), c32(kMishGreen), "Done");
    return done;
}

void sheetSectionLabel(ImDrawList* dl, const char* label)
{
    ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
    drawTextAt(dl, bold, 11.f, ImVec2(ImGui::GetCursorScreenPos().x + 2.f, ImGui::GetCursorScreenPos().y + 4.f),
               IM_COL32(255, 255, 255, 158), label);
    ImGui::Dummy(ImVec2(0, 22.f));
}

void sheetCaption(const char* text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 0.52f));
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 4.f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0, 6.f));
}

} // namespace

void App::drawAppearanceSheet()
{
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float colW = columnWidth(), x0 = (disp.x - colW) * 0.5f;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::SetNextWindowFocus();
    ImGui::Begin("##sheet_appearance", nullptr, kSheetFlags);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, 150));
    dl->AddRectFilled(ImVec2(x0, 0), ImVec2(x0 + colW, disp.y), IM_COL32(16, 16, 20, 252), 22.f, ImDrawFlags_RoundCornersTop);
    if (sheetHeader(dl, x0, colW, "Appearance")) { sheet = 0; ImGui::End(); return; }
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.96f, 0.97f, 1));
    ImGui::SetCursorPos(ImVec2(x0 + 20.f, 62.f));
    ImGui::BeginChild("##appearance_body", ImVec2(colW - 40.f, disp.y - 76.f), false, ImGuiWindowFlags_NoBackground);
    {
        sheetSectionLabel(ImGui::GetWindowDrawList(), "THEME");
        static const char* themes3[3] = {"Smoked", "AMOLED", "Clear"};
        if (uiRowCombo("Base theme", cfg.theme, themes3, 3)) {
            dirty = true; blurDirty = true;
            if (activeCustomTheme >= 0) { activeCustomTheme = -1; saveThemes(); }
        }
        sheetCaption("Choose the overall look of Mish. Your selection is saved automatically.");
        sheetSectionLabel(ImGui::GetWindowDrawList(), "LAYOUT");
        static const char* layouts[3] = {"Classic", "Vinyl", "Minimal"};
        if (uiRowCombo("Layout", cfg.layout, layouts, 3)) dirty = true;
        sheetCaption("Switch between Classic, Vinyl and Minimal whenever you like.");
        if (uiRowToggle("Album artwork accent", cfg.accentFromArt)) { dirty = true; blurDirty = true; }
        sheetCaption("Allow album artwork to influence the player's accent styling.");
        ImGui::Dummy(ImVec2(0, 6));
        {
            static const char* styles6[6] = {"Off", "Auto (smart pick)", "Always crossfade", "Filter sweep + cut", "Echo freeze", "Tape stop"};
            int sel = cfg.automix ? std::max(1, std::min(5, cfg.automixStyle + 1)) : 0;
            if (uiRowCombo("AutoMix", sel, styles6, 6)) {
                cfg.automix = sel != 0;
                if (sel >= 1) cfg.automixStyle = sel - 1;
                dirty = true;
            }
        }
        sheetCaption("Smart transitions between songs: crossfades, filter sweeps and echo freezes.");
        ImGui::Dummy(ImVec2(0, 6));
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##open_automix", ImVec2(ImGui::GetContentRegionAvail().x, 44.f))) { sheet = 6; }
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        drawTextAt(ImGui::GetWindowDrawList(), gUiBoldFont ? gUiBoldFont : ImGui::GetFont(), 14.5f, ImVec2(p.x + 2.f, p.y + 12.f), IM_COL32(255, 255, 255, 240), "AutoMix settings...");
        ImGui::Dummy(ImVec2(0, 6));
        ImVec2 p2 = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##open_lastfm", ImVec2(ImGui::GetContentRegionAvail().x, 44.f))) { sheet = 7; }
        if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        drawTextAt(ImGui::GetWindowDrawList(), gUiBoldFont ? gUiBoldFont : ImGui::GetFont(), 14.5f, ImVec2(p2.x + 2.f, p2.y + 12.f), IM_COL32(255, 255, 255, 240), "Last.fm / Roblox Now Playing...");
        sheetCaption("Connect Last.fm so experiences that read your Last.fm Now Playing status can see tracks from Mish.");
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::End();
}

void App::drawBackgroundSheet()
{
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float colW = columnWidth(), x0 = (disp.x - colW) * 0.5f;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::SetNextWindowFocus();
    ImGui::Begin("##sheet_background", nullptr, kSheetFlags);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, 150));
    dl->AddRectFilled(ImVec2(x0, 0), ImVec2(x0 + colW, disp.y), IM_COL32(16, 16, 20, 252), 22.f, ImDrawFlags_RoundCornersTop);
    if (sheetHeader(dl, x0, colW, "Background")) { sheet = 0; ImGui::End(); return; }
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.96f, 0.97f, 1));
    ImGui::SetCursorPos(ImVec2(x0 + 20.f, 62.f));
    ImGui::BeginChild("##bg_body", ImVec2(colW - 40.f, disp.y - 76.f), false, ImGuiWindowFlags_NoBackground);
    {
        sheetSectionLabel(ImGui::GetWindowDrawList(), "ALBUM ARTWORK");
        if (uiRowToggle("Blurred Background", cfg.blurredBg)) { dirty = true; blurDirty = true; }
        float r = cfg.bgBlur;
        if (uiRowSlider("Blur Radius", r, 0.f, 100.f, "%.0f")) {
            cfg.bgBlur = std::max(0.f, std::min(100.f, r)); dirty = true; blurDirty = true;
        }
        ImFont* f = ImGui::GetFont();
        drawTextAt(ImGui::GetWindowDrawList(), f, 11.f, ImVec2(ImGui::GetCursorScreenPos().x + 2.f, ImGui::GetCursorScreenPos().y - 4.f), IM_COL32(255, 255, 255, 130), "Sharp");
        ImVec2 tp = ImGui::GetCursorScreenPos();
        std::string dr = "Dreamy";
        ImVec2 ts = textSize(f, 11.f, dr);
        drawTextAt(ImGui::GetWindowDrawList(), f, 11.f, ImVec2(tp.x + ImGui::GetContentRegionAvail().x - ts.x - 2.f, tp.y - 4.f), IM_COL32(255, 255, 255, 130), dr);
        ImGui::Dummy(ImVec2(0, 14.f));
        sheetSectionLabel(ImGui::GetWindowDrawList(), "VISUAL EFFECTS");
        if (uiRowToggle("Artist-specific backgrounds", cfg.artistModesEnabled)) dirty = true;
        sheetCaption("Controls the special Underscores and Jane Remover backgrounds.");
        if (uiRowToggle("Smile Plus album wall", cfg.smileWall)) dirty = true;
        sheetCaption("Scrolling album art wall on SMILE! :D plus+. Turn off to use the normal album art background.");
        ImGui::Dummy(ImVec2(0, 10.f));
        if (applePillOK(pal, "bg_reset", "Reset to Default", ImVec2(ImGui::GetContentRegionAvail().x, 46.f))) {
            cfg.blurredBg = true;
            cfg.bgBlur = 55.f;
            cfg.artistModesEnabled = true;
            cfg.smileWall = true;
            dirty = true;
            blurDirty = true;
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::End();
}

void App::drawThemeStudio()
{
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float colW = columnWidth(), x0 = (disp.x - colW) * 0.5f;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::SetNextWindowFocus();
    ImGui::Begin("##sheet_themestudio", nullptr, kSheetFlags);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, 150));
    dl->AddRectFilled(ImVec2(x0, 0), ImVec2(x0 + colW, disp.y), IM_COL32(16, 16, 20, 252), 22.f, ImDrawFlags_RoundCornersTop);
    if (sheetHeader(dl, x0, colW, "Theme Studio")) { sheet = 0; ImGui::End(); return; }
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.96f, 0.97f, 1));
    ImGui::SetCursorPos(ImVec2(x0 + 20.f, 62.f));
    ImGui::BeginChild("##studio_body", ImVec2(colW - 40.f, disp.y - 76.f), false, ImGuiWindowFlags_NoBackground);
    {
        ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
        ImFont* f = ImGui::GetFont();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 0.62f));
        ImGui::TextUnformatted("Your themes");
        ImGui::PopStyleColor();
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 0.52f));
        ImGui::TextWrapped("Choose a theme to make it active, then customize its colors, background, blur, and motion.");
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0, 8.f));

        // built-in base option
        {
            ImVec2 p = ImGui::GetCursorScreenPos();
            float w = ImGui::GetContentRegionAvail().x;
            if (ImGui::InvisibleButton("##base_theme_row", ImVec2(w, 58.f))) {
                activeCustomTheme = -1;
                saveThemes();
                blurDirty = true;
            }
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImDrawList* d = ImGui::GetWindowDrawList();
            d->AddRectFilled(ImVec2(p.x, p.y + 4.f), ImVec2(p.x + w, p.y + 58.f), IM_COL32(255, 255, 255, 16), 14.f);
            ImVec2 s0(p.x + 10.f, p.y + 10.f);
            d->AddRectFilled(s0, ImVec2(s0.x + 42.f, s0.y + 42.f), IM_COL32(40, 40, 46, 255), 10.f);
            d->AddCircleFilled(ImVec2(s0.x + 21.f, s0.y + 21.f), 9.f, c32(kMishGreen), 20);
            drawTextAt(d, bold, 14.f, ImVec2(p.x + 64.f, p.y + 14.f), IM_COL32(255, 255, 255, 240), "Mish base theme");
            drawTextAt(d, f, 11.5f, ImVec2(p.x + 64.f, p.y + 34.f), IM_COL32(255, 255, 255, 140), "Smoked / AMOLED / Clear from Appearance");
            if (activeCustomTheme < 0) drawIconShape(d, IC_Check, ImVec2(p.x + w - 22.f, p.y + 30.f), 13.f, c32(kMishGreen));
        }
        ImGui::Dummy(ImVec2(0, 6.f));

        int deleteIdx = -1;
        for (int i = 0; i < (int)themes.size(); ++i) {
            ThemeDef& t = themes[(size_t)i];
            ImVec2 p = ImGui::GetCursorScreenPos();
            float w = ImGui::GetContentRegionAvail().x;
            ImGui::PushID(i + 9000);
            bool rowHit = ImGui::InvisibleButton("##theme_row", ImVec2(w - 42.f, 62.f));
            ImGui::PopID();
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::SetCursorScreenPos(ImVec2(p.x + w - 42.f, p.y + 8.f));
            ImGui::PushID(i + 9200);
            bool delHit = ImGui::InvisibleButton("##theme_del", ImVec2(38.f, 44.f));
            ImGui::PopID();
            ImDrawList* d = ImGui::GetWindowDrawList();
            bool active = (i == activeCustomTheme);
            d->AddRectFilled(ImVec2(p.x, p.y + 4.f), ImVec2(p.x + w, p.y + 62.f), IM_COL32(255, 255, 255, active ? 26 : 14), 14.f);
            ImVec2 s0(p.x + 10.f, p.y + 12.f), s1(s0.x + 44.f, s0.y + 44.f);
            d->AddRectFilled(ImVec2(s0.x, s0.y), ImVec2(s0.x + 15.f, s1.y), c32(ImVec4(t.bg[0], t.bg[1], t.bg[2], 1)), 6.f, ImDrawFlags_RoundCornersLeft);
            d->AddRectFilled(ImVec2(s0.x + 15.f, s0.y), ImVec2(s0.x + 30.f, s1.y), c32(ImVec4(t.accent[0], t.accent[1], t.accent[2], 1)));
            d->AddRectFilled(ImVec2(s0.x + 30.f, s0.y), s1, c32(ImVec4(t.main[0], t.main[1], t.main[2], 1)), 6.f, ImDrawFlags_RoundCornersRight);
            d->AddRect(s0, s1, IM_COL32(255, 255, 255, 46), 10.f, 0, 1.f);
            std::string nm = trimStr(t.name).empty() ? "Untitled Theme" : t.name;
            static const char* motions[3] = {"Still", "Slow scrolling", "Tilt parallax"};
            std::string summary = std::string(motions[std::max(0, std::min(2, t.motion))]) + " \xC2\xB7 " + (t.bgImage.empty() ? "Color background" : "Custom image");
            drawTextClipped(d, bold, 14.f, ImVec2(p.x + 66.f, p.y + 14.f), w - 150.f, IM_COL32(255, 255, 255, 240), nm);
            drawTextClipped(d, f, 11.5f, ImVec2(p.x + 66.f, p.y + 34.f), w - 150.f, IM_COL32(255, 255, 255, 140), summary);
            if (active) drawIconShape(d, IC_Check, ImVec2(p.x + w - 68.f, p.y + 33.f), 12.f, c32(kMishGreen));
            drawIconShape(d, IC_Trash, ImVec2(p.x + w - 22.f, p.y + 33.f), 12.f, c32(pal.danger, themes.size() > 1 ? 0.85f : 0.3f));
            if (delHit && themes.size() > 1) {
                deleteIdx = i;
            } else if (rowHit) {
                activeCustomTheme = i;
                saveThemes();
                blurDirty = true;
                themeEditIndex = i;
                sheet = 4;
            }
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 62.f));
        }
        if (deleteIdx >= 0) applyThemeDeletion(deleteIdx);
        ImGui::Dummy(ImVec2(0, 8.f));
        {
            ImVec2 p = ImGui::GetCursorScreenPos();
            float w = ImGui::GetContentRegionAvail().x;
            if (ImGui::InvisibleButton("##theme_new", ImVec2(w, 46.f))) {
                ThemeDef t;
                t.name = "My Theme " + std::to_string(themes.size() + 1);
                themes.push_back(t);
                activeCustomTheme = (int)themes.size() - 1;
                saveThemes();
                blurDirty = true;
                themeEditIndex = activeCustomTheme;
                sheet = 4;
            }
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImDrawList* d = ImGui::GetWindowDrawList();
            d->AddCircleFilled(ImVec2(p.x + 14.f, p.y + 22.f), 12.f, c32(kMishGreen), 24);
            drawIconShape(d, IC_Plus, ImVec2(p.x + 14.f, p.y + 22.f), 9.f, c32(kInkOnAccent));
            drawTextAt(d, bold, 14.5f, ImVec2(p.x + 34.f, p.y + 12.f), c32(kMishGreen), "Create a theme");
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::End();
}

void App::drawThemeEditor()
{
    if (themeEditIndex < 0 || themeEditIndex >= (int)themes.size()) { sheet = 3; return; }
    ThemeDef& t = themes[(size_t)themeEditIndex];
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float colW = columnWidth(), x0 = (disp.x - colW) * 0.5f;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::SetNextWindowFocus();
    ImGui::Begin("##sheet_themeeditor", nullptr, kSheetFlags);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, 150));
    dl->AddRectFilled(ImVec2(x0, 0), ImVec2(x0 + colW, disp.y), IM_COL32(16, 16, 20, 252), 22.f, ImDrawFlags_RoundCornersTop);
    // header: back to Theme Studio + title
    {
        ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
        drawTextAt(dl, bold, 18.f, ImVec2(x0 + 20.f, 20.f), IM_COL32(255, 255, 255, 245), "Edit Theme");
        ImGui::SetCursorPos(ImVec2(x0 + colW - 84.f, 10.f));
        bool back = ImGui::InvisibleButton("##te_done", ImVec2(68.f, 40.f));
        ImVec2 ts = textSize(bold, 15.f, "Done");
        dl->AddText(bold, 15.f, ImVec2(x0 + colW - 20.f - ts.x, 20.f), c32(kMishGreen), "Done");
        if (back) { saveThemes(); sheet = 3; ImGui::End(); return; }
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.96f, 0.97f, 1));
    ImGui::SetCursorPos(ImVec2(x0 + 20.f, 62.f));
    ImGui::BeginChild("##te_body", ImVec2(colW - 40.f, disp.y - 76.f), false, ImGuiWindowFlags_NoBackground);
    {
        ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
        ImFont* f = ImGui::GetFont();
        bool changed = false;
        auto label = [&](const char* s) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 0.62f));
            ImGui::TextUnformatted(s);
            ImGui::PopStyleColor();
            ImGui::Dummy(ImVec2(0, 2.f));
        };
        label("Theme name");
        ImGui::SetNextItemWidth(-1.f);
        if (uiInput("##te_name", t.name, 64, "Give your theme a name")) changed = true;
        ImGui::Dummy(ImVec2(0, 8.f));
        label("Colors");
        if (uiRowColor("Accent color", t.accent)) changed = true;
        if (uiRowColor("Main color", t.main)) changed = true;
        if (uiRowColor("Background color", t.bg)) changed = true;
        sheetCaption("Accent is used for highlights and selected states. Main is the primary text and control color.");
        label("Background picture");
        {
            ImVec2 p = ImGui::GetCursorScreenPos();
            float w = ImGui::GetContentRegionAvail().x;
            ImVec2 b0(p.x + 6.f, p.y);
            ImGui::SetCursorScreenPos(b0);
            bool pick = applePillOK(pal, "te_pick_img", t.bgImage.empty() ? "Choose a picture" : "Replace picture", ImVec2(std::min(220.f, w), 42.f), true, 14.f);
            if (pick) {
                std::string file = openFileDialog({"jpg", "jpeg", "png", "webp", "bmp"});
                if (!file.empty()) { t.bgImage = file; changed = true; }
            }
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 50.f));
            if (!t.bgImage.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, pal.danger);
                if (ImGui::SmallButton("Remove background picture")) { t.bgImage.clear(); changed = true; }
                ImGui::PopStyleColor();
                ImGui::Dummy(ImVec2(0, 4.f));
            }
        }
        sheetCaption("Your selected image is copied into Mish's local storage, so it remains available offline.");
        label("Blur");
        if (uiRowToggle("Enable theme blur", t.blurEnabled)) changed = true;
        if (uiRowSlider("Blur amount", t.blurRadius, 0.f, 100.f, "%.0f")) changed = true;
        if (uiRowToggle("Override album-art blur", t.overridesBlur)) changed = true;
        sheetCaption("When override is enabled, this theme's blur amount replaces the normal album-art background blur setting.");
        label("Background tint");
        {
            float pct = t.overlay * 100.f;
            if (uiRowSlider("Tint strength", pct, 0.f, 90.f, "%.0f%%")) { t.overlay = pct / 100.f; changed = true; }
        }
        label("Animation");
        static const char* motionItems[3] = {"Still", "Slow scrolling", "Tilt parallax"};
        static const char* motionSubs[3] = {"A stationary background", "The background drifts gently", "The background responds to pointer movement"};
        if (uiRowCombo("Background motion", t.motion, motionItems, 3)) changed = true;
        int mm = std::max(0, std::min(2, t.motion));
        sheetCaption(motionSubs[mm]);
        label("Preview");
        {
            ImVec2 p = ImGui::GetCursorScreenPos();
            float w = ImGui::GetContentRegionAvail().x;
            ImVec2 a(p.x, p.y), b(p.x + w - 4.f, p.y + 126.f);
            ImDrawList* d = ImGui::GetWindowDrawList();
            ImU32 cTop = c32(ImVec4(t.bg[0], t.bg[1], t.bg[2], 1));
            ImU32 cBot = c32(ImVec4(t.bg[0] * 0.68f + t.accent[0] * 0.10f, t.bg[1] * 0.68f + t.accent[1] * 0.10f, t.bg[2] * 0.68f + t.accent[2] * 0.10f, 1));
            d->AddRectFilledMultiColor(a, b, cTop, cTop, cBot, cBot);
            d->AddRect(a, b, IM_COL32(255, 255, 255, 40), 14.f, 0, 1.f);
            ImFont* lf = gUiLogoFont ? gUiLogoFont : bold;
            ImVec2 ts = textSize(lf, 26.f, "mish");
            drawTextAt(d, lf, 26.f, ImVec2((a.x + b.x - ts.x) * 0.5f, a.y + 34.f), c32(ImVec4(t.main[0], t.main[1], t.main[2], 1)), "mish");
            ImVec2 nts = textSize(bold, 9.f, "NOW PLAYING");
            drawTextAt(d, bold, 9.f, ImVec2((a.x + b.x - nts.x) * 0.5f, a.y + 76.f), c32(ImVec4(t.accent[0], t.accent[1], t.accent[2], 1)), "NOW PLAYING");
            d->AddRectFilled(ImVec2((a.x + b.x) * 0.5f - 45.f, a.y + 96.f), ImVec2((a.x + b.x) * 0.5f + 45.f, a.y + 100.f), c32(ImVec4(t.accent[0], t.accent[1], t.accent[2], 1)), 2.f);
            ImGui::Dummy(ImVec2(w, 134.f));
        }
        (void)f;
        if (changed) { saveThemes(); blurDirty = true; }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::End();
}

void App::drawFxSheet()
{
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float colW = columnWidth(), x0 = (disp.x - colW) * 0.5f;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::SetNextWindowFocus();
    ImGui::Begin("##sheet_fx", nullptr, kSheetFlags);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, 150));
    dl->AddRectFilled(ImVec2(x0, 0), ImVec2(x0 + colW, disp.y), IM_COL32(0x10, 0x10, 0x14, 252), 22.f, ImDrawFlags_RoundCornersTop);
    {
        ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
        drawTextAt(dl, bold, 18.f, ImVec2(x0 + 20.f, 20.f), IM_COL32(255, 255, 255, 245), "Audio FX");
        ImFont* f = ImGui::GetFont();
        ImGui::SetCursorPos(ImVec2(x0 + 20.f, 14.f));
        // Reset button (left of Done): drawn + invisible button
        ImGui::SetCursorPos(ImVec2(x0 + colW - 140.f, 10.f));
        bool resetHit = ImGui::InvisibleButton("##fx_reset", ImVec2(56.f, 40.f));
        drawTextAt(dl, f, 14.f, ImVec2(x0 + colW - 140.f, 21.f), c32(kMishGreen), "Reset");
        ImGui::SetCursorPos(ImVec2(x0 + colW - 84.f, 10.f));
        bool doneHit = ImGui::InvisibleButton("##fx_done", ImVec2(68.f, 40.f));
        ImVec2 ts = textSize(f, 15.f, "Done");
        drawTextAt(dl, f, 15.f, ImVec2(x0 + colW - 20.f - ts.x, 20.f), c32(kMishGreen), "Done");
        if (resetHit) {
            cfg.pitch = 0.f; cfg.speed = 1.f; cfg.eqEnabled = false; cfg.eqPreset = 0;
            for (int i = 0; i < 9; ++i) cfg.eq[i] = 0.f;
            dirty = true; fxPending = true;
        }
        if (doneHit) { sheet = 0; ImGui::End(); return; }
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.96f, 0.97f, 1));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1, 1, 1, 0.07f));
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, kMishGreen);
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, ImVec4(0.75f, 0.95f, 0.75f, 1));
    ImGui::PushStyleColor(ImGuiCol_CheckMark, kMishGreen);
    ImGui::SetCursorPos(ImVec2(x0 + 20.f, 62.f));
    ImGui::BeginChild("##fx_body", ImVec2(colW - 40.f, disp.y - 76.f), false, ImGuiWindowFlags_NoBackground);
    {
        ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
        ImFont* f = ImGui::GetFont();
        ImDrawList* d = ImGui::GetWindowDrawList();
        bool changed = false;
        auto cardBegin = [&](float h) -> ImVec2 {
            ImVec2 p = ImGui::GetCursorScreenPos();
            float w = ImGui::GetContentRegionAvail().x;
            ImVec2 a(p.x, p.y), b(p.x + w, p.y + h);
            ImGui::GetWindowDrawList()->AddRectFilled(a, b, IM_COL32(255, 255, 255, 18), 18.f);
            ImGui::GetWindowDrawList()->AddRect(a, b, IM_COL32(255, 255, 255, 26), 18.f, 0, 1.f);
            ImGui::Dummy(ImVec2(w, 0.f));
            ImGui::Dummy(ImVec2(0, 0.f));
            return ImVec2(p.x, p.y);
        };
        // ---- PITCH ----
        {
            ImVec2 base = cardBegin(118.f);
            float shownPitch = std::fabs(cfg.pitch) < 0.05f ? 0.f : cfg.pitch;
            char val[32]; std::snprintf(val, sizeof(val), "%+.1f st", shownPitch);
            drawTextAt(d, bold, 10.f, ImVec2(base.x + 14.f, base.y + 12.f), IM_COL32(255, 255, 255, 158), "PITCH");
            ImVec2 vts = textSize(bold, 13.f, val);
            drawTextAt(d, bold, 13.f, ImVec2(base.x + ImGui::GetContentRegionAvail().x - vts.x + 20.f - 14.f, base.y + 10.f), c32(kMishGreen), val);
            // - slider +
            ImGui::SetCursorScreenPos(ImVec2(base.x + 12.f, base.y + 34.f));
            float rowW = ImGui::GetContentRegionAvail().x - 24.f;
            ImVec2 mp = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("##pitch_minus", ImVec2(32.f, 32.f))) { cfg.pitch = std::max(-12.f, std::round((cfg.pitch - 0.5f) * 2.f) / 2.f); changed = true; }
            d->AddCircleFilled(ImVec2(mp.x + 16.f, mp.y + 16.f), 15.f, IM_COL32(255, 255, 255, 28), 20);
            drawTextAt(d, bold, 16.f, ImVec2(mp.x + 11.f, mp.y + 5.f), IM_COL32(255, 255, 255, 220), "-");
            ImGui::SameLine(0, 8.f);
            ImGui::SetNextItemWidth(rowW - 80.f);
            float pv = cfg.pitch;
            if (ImGui::SliderFloat("##pitch_slider", &pv, -12.f, 12.f, "")) { cfg.pitch = std::round(pv * 2.f) / 2.f; changed = true; }
            ImGui::SameLine(0, 8.f);
            ImVec2 pp = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("##pitch_plus", ImVec2(32.f, 32.f))) { cfg.pitch = std::min(12.f, std::round((cfg.pitch + 0.5f) * 2.f) / 2.f); changed = true; }
            d->AddCircleFilled(ImVec2(pp.x + 16.f, pp.y + 16.f), 15.f, IM_COL32(255, 255, 255, 28), 20);
            drawTextAt(d, bold, 16.f, ImVec2(pp.x + 11.f, pp.y + 5.f), IM_COL32(255, 255, 255, 220), "+");
            // chips
            static const float pitchChips[7] = {-12, -6, -3, 0, 3, 6, 12};
            float chipX = base.x + 14.f;
            ImGui::SetCursorScreenPos(ImVec2(chipX, base.y + 76.f));
            for (int i = 0; i < 7; ++i) {
                char lbl[8]; std::snprintf(lbl, sizeof(lbl), "%g", pitchChips[i]);
                ImVec2 ts = textSize(f, 11.f, lbl);
                float cw = std::max(30.f, ts.x + 16.f);
                ImVec2 cp = ImGui::GetCursorScreenPos();
                ImGui::PushID(i + 9300);
                bool hit = ImGui::InvisibleButton("##pchip", ImVec2(cw, 24.f));
                ImGui::PopID();
                bool sel = std::fabs(cfg.pitch - pitchChips[i]) < 0.01f;
                d->AddRectFilled(ImVec2(cp.x, cp.y), ImVec2(cp.x + cw, cp.y + 24.f), sel ? c32(kMishGreen) : IM_COL32(255, 255, 255, 26), 12.f);
                d->AddText(f, 11.f, ImVec2(cp.x + (cw - ts.x) * 0.5f, cp.y + (24.f - ts.y) * 0.5f), sel ? c32(kInkOnAccent) : IM_COL32(255, 255, 255, 210), lbl);
                if (hit) { cfg.pitch = pitchChips[i]; changed = true; }
                ImGui::SetCursorScreenPos(ImVec2(cp.x + cw + 6.f, cp.y));
            }
            ImGui::SetCursorScreenPos(ImVec2(base.x, base.y + 118.f + 10.f));
            ImGui::Dummy(ImVec2(1.f, 1.f));
        }
        // ---- SPEED ----
        {
            ImVec2 base = cardBegin(150.f);
            char val[32]; std::snprintf(val, sizeof(val), "%.2f\xC3\x97", cfg.speed);
            drawTextAt(d, bold, 10.f, ImVec2(base.x + 14.f, base.y + 12.f), IM_COL32(255, 255, 255, 158), "SPEED");
            ImVec2 vts = textSize(bold, 13.f, val);
            drawTextAt(d, bold, 13.f, ImVec2(base.x + ImGui::GetContentRegionAvail().x - vts.x + 20.f - 14.f, base.y + 10.f), c32(kMishGreen), val);
            ImGui::SetCursorScreenPos(ImVec2(base.x + 12.f, base.y + 34.f));
            float rowW = ImGui::GetContentRegionAvail().x - 24.f;
            ImVec2 mp = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("##speed_minus", ImVec2(32.f, 32.f))) { cfg.speed = std::max(0.5f, std::round((cfg.speed - 0.05f) * 20.f) / 20.f); changed = true; }
            d->AddCircleFilled(ImVec2(mp.x + 16.f, mp.y + 16.f), 15.f, IM_COL32(255, 255, 255, 28), 20);
            drawTextAt(d, bold, 16.f, ImVec2(mp.x + 11.f, mp.y + 5.f), IM_COL32(255, 255, 255, 220), "-");
            ImGui::SameLine(0, 8.f);
            ImGui::SetNextItemWidth(rowW - 80.f);
            float sv = cfg.speed;
            if (ImGui::SliderFloat("##speed_slider", &sv, 0.5f, 2.f, "")) { cfg.speed = std::max(0.5f, std::min(2.f, std::round(sv * 20.f) / 20.f)); changed = true; }
            ImGui::SameLine(0, 8.f);
            ImVec2 pp = ImGui::GetCursorScreenPos();
            if (ImGui::InvisibleButton("##speed_plus", ImVec2(32.f, 32.f))) { cfg.speed = std::min(2.f, std::round((cfg.speed + 0.05f) * 20.f) / 20.f); changed = true; }
            d->AddCircleFilled(ImVec2(pp.x + 16.f, pp.y + 16.f), 15.f, IM_COL32(255, 255, 255, 28), 20);
            drawTextAt(d, bold, 16.f, ImVec2(pp.x + 11.f, pp.y + 5.f), IM_COL32(255, 255, 255, 220), "+");
            static const float speedChips[6] = {0.5f, 0.75f, 1.f, 1.25f, 1.5f, 2.f};
            ImGui::SetCursorScreenPos(ImVec2(base.x + 14.f, base.y + 76.f));
            for (int i = 0; i < 6; ++i) {
                char lbl[16];
                if (speedChips[i] == 1.f) std::snprintf(lbl, sizeof(lbl), "1\xC3\x97");
                else std::snprintf(lbl, sizeof(lbl), "%g\xC3\x97", speedChips[i]);
                ImVec2 ts = textSize(f, 11.f, lbl);
                float cw = std::max(34.f, ts.x + 16.f);
                ImVec2 cp = ImGui::GetCursorScreenPos();
                ImGui::PushID(i + 9400);
                bool hit = ImGui::InvisibleButton("##schip", ImVec2(cw, 24.f));
                ImGui::PopID();
                bool sel = std::fabs(cfg.speed - speedChips[i]) < 0.01f;
                d->AddRectFilled(ImVec2(cp.x, cp.y), ImVec2(cp.x + cw, cp.y + 24.f), sel ? c32(kMishGreen) : IM_COL32(255, 255, 255, 26), 12.f);
                d->AddText(f, 11.f, ImVec2(cp.x + (cw - ts.x) * 0.5f, cp.y + (24.f - ts.y) * 0.5f), sel ? c32(kInkOnAccent) : IM_COL32(255, 255, 255, 210), lbl);
                if (hit) { cfg.speed = speedChips[i]; changed = true; }
                ImGui::SetCursorScreenPos(ImVec2(cp.x + cw + 6.f, cp.y));
            }
            drawTextClipped(d, f, 11.f, ImVec2(base.x + 14.f, base.y + 112.f), ImGui::GetContentRegionAvail().x - 28.f, IM_COL32(255, 255, 255, 140),
                            "Speed keeps the pitch the same. Pitch keeps the speed.");
            ImGui::SetCursorScreenPos(ImVec2(base.x, base.y + 150.f + 12.f));
            ImGui::Dummy(ImVec2(1.f, 1.f));
        }
        // ---- EQUALIZER ----
        {
            ImVec2 base = cardBegin(300.f);
            drawTextAt(d, bold, 10.f, ImVec2(base.x + 14.f, base.y + 12.f), IM_COL32(255, 255, 255, 158), "EQUALIZER");
            ImGui::SetCursorScreenPos(ImVec2(base.x + ImGui::GetContentRegionAvail().x - 64.f, base.y + 4.f));
            uiToggle("##eq_toggle", cfg.eqEnabled);
            if (ImGui::IsItemClicked()) { changed = true; }
            // preset chips
            float chipX = base.x + 14.f;
            ImGui::SetCursorScreenPos(ImVec2(chipX, base.y + 32.f));
            for (int i = 0; i < audiofx::kPresetCount; ++i) {
                const char* nm = audiofx::kPresetNames[i];
                ImVec2 ts = textSize(f, 11.f, nm);
                float cw = std::max(34.f, ts.x + 16.f);
                ImVec2 cp = ImGui::GetCursorScreenPos();
                ImGui::PushID(i + 9500);
                bool hit = ImGui::InvisibleButton("##epreset", ImVec2(cw, 24.f));
                ImGui::PopID();
                bool sel = true;
                for (int b = 0; b < 9; ++b) if (std::fabs(cfg.eq[b] - audiofx::kPresets[i][b]) > 0.05f) { sel = false; break; }
                d->AddRectFilled(ImVec2(cp.x, cp.y), ImVec2(cp.x + cw, cp.y + 24.f), sel ? c32(kMishGreen) : IM_COL32(255, 255, 255, 26), 12.f);
                d->AddText(f, 11.f, ImVec2(cp.x + (cw - ts.x) * 0.5f, cp.y + (24.f - ts.y) * 0.5f), sel ? c32(kInkOnAccent) : IM_COL32(255, 255, 255, 210), nm);
                if (hit) { for (int b = 0; b < 9; ++b) cfg.eq[b] = audiofx::kPresets[i][b]; cfg.eqPreset = i; cfg.eqEnabled = true; changed = true; }
                ImGui::SetCursorScreenPos(ImVec2(cp.x + cw + 5.f, cp.y));
            }
            // 9 vertical sliders
            static const char* bands[9] = {"60", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"};
            float sw = (ImGui::GetContentRegionAvail().x - 16.f) / 9.f;
            ImGui::SetCursorScreenPos(ImVec2(base.x + 14.f, base.y + 72.f));
            if (!cfg.eqEnabled) ImGui::BeginDisabled();
            for (int b = 0; b < 9; ++b) {
                if (b) ImGui::SameLine(0, 0.f);
                ImGui::PushID(b + 9600);
                float g = cfg.eq[b];
                if (uiVSlider("##eqb", g, -12.f, 12.f, 140.f, bands[b], "%.1f")) {
                    cfg.eq[b] = std::round(g * 2.f) / 2.f;
                    cfg.eqEnabled = true;
                    changed = true;
                }
                ImGui::PopID();
            }
            if (!cfg.eqEnabled) ImGui::EndDisabled();
            (void)sw;
            ImGui::SetCursorScreenPos(ImVec2(base.x, base.y + 300.f + 12.f));
            ImGui::Dummy(ImVec2(1.f, 1.f));
        }
        if (changed) { dirty = true; fxPending = true; }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor(5);
    ImGui::End();
}

void App::drawAutoMixSheet()
{
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float colW = columnWidth(), x0 = (disp.x - colW) * 0.5f;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::SetNextWindowFocus();
    ImGui::Begin("##sheet_automix", nullptr, kSheetFlags);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, 150));
    dl->AddRectFilled(ImVec2(x0, 0), ImVec2(x0 + colW, disp.y), IM_COL32(16, 16, 20, 252), 22.f, ImDrawFlags_RoundCornersTop);
    if (sheetHeader(dl, x0, colW, "AutoMix")) { sheet = 0; ImGui::End(); return; }
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.96f, 0.97f, 1));
    ImGui::SetCursorPos(ImVec2(x0 + 20.f, 62.f));
    ImGui::BeginChild("##automix_body", ImVec2(colW - 40.f, disp.y - 76.f), false, ImGuiWindowFlags_NoBackground);
    {
        if (uiRowToggle("AutoMix", cfg.automix)) { dirty = true; }
        sheetCaption("Mish analyzes your songs (tempo, loudness, brightness) and picks a transition between them. Songs with similar tempo and energy get a crossfade; clashing ones get a filter sweep or an echo freeze so the change sounds intentional.");
        sheetSectionLabel(ImGui::GetWindowDrawList(), "STYLE");
        if (!cfg.automix) ImGui::BeginDisabled();
        static const char* styles[5] = {"Auto (smart pick)", "Always crossfade", "Filter sweep + cut", "Echo freeze", "Tape stop"};
        int st = std::max(0, std::min(4, cfg.automixStyle));
        if (uiRowCombo("Transition", st, styles, 5)) { cfg.automixStyle = st; dirty = true; }
        if (!cfg.automix) ImGui::EndDisabled();
        sheetCaption("Auto chooses per song pair. The other options force one transition every time. AutoMix is skipped when Repeat One is on, and the first plays of a song need a few seconds for analysis.");
        sheetSectionLabel(ImGui::GetWindowDrawList(), "CROSSFADE LENGTH");
        if (uiRowSlider("Seconds", cfg.automixSeconds, 1.f, 12.f, "%.1f s")) dirty = true;
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::End();
}

void App::drawDownloadSheet()
{
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float colW = columnWidth(), x0 = (disp.x - colW) * 0.5f;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::SetNextWindowFocus();
    ImGui::Begin("##sheet_download", nullptr, kSheetFlags);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, 150));
    dl->AddRectFilled(ImVec2(x0, 0), ImVec2(x0 + colW, disp.y), IM_COL32(0x0D, 0x0D, 0x11, 252), 22.f, ImDrawFlags_RoundCornersTop);
    if (sheetHeader(dl, x0, colW, "Mish audio downloader")) { sheet = 0; ImGui::End(); return; }
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.96f, 0.97f, 1));
    ImGui::SetCursorPos(ImVec2(x0 + 20.f, 62.f));
    ImGui::BeginChild("##dl_body", ImVec2(colW - 40.f, disp.y - 76.f), false, ImGuiWindowFlags_NoBackground);
    {
        ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
        ImFont* f = ImGui::GetFont();
        sheetCaption("Mish Downloader: just find a good YouTube or SoundCloud song link. Mish then saves the song on your computer and adds it to your library.");
        ImGui::SetNextItemWidth(-1.f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.f);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.f, 12.f));
        ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(1, 1, 1, 0.08f));
        inputString("##dl_url", urlText, 1024, 0, "finddd yourself a YouTube or SoundCloud link...");
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);
        ImGui::Dummy(ImVec2(0, 8.f));
        bool hasUrl = !trimStr(urlText).empty();
        if (applePillOK(pal, "dl_go", "download file", ImVec2(ImGui::GetContentRegionAvail().x, 46.f), hasUrl, 14.5f)) {
            std::string u = trimStr(urlText);
            downloader.enqueue(u);
            urlText.clear();
        }
        ImGui::Dummy(ImVec2(0, 16.f));
        ImVec2 hp = ImGui::GetCursorScreenPos();
        drawTextAt(ImGui::GetWindowDrawList(), bold, 11.f, ImVec2(hp.x + 2.f, hp.y), c32(kMishGreen), "YOUR DOWNLOADS");
        ImGui::Dummy(ImVec2(0, 22.f));
        auto items = downloader.snapshot();
        for (int i = (int)items.size() - 1; i >= 0; --i) {
            const dl::Item& it = items[(size_t)i];
            ImVec2 p = ImGui::GetCursorScreenPos();
            float w = ImGui::GetContentRegionAvail().x;
            ImDrawList* d = ImGui::GetWindowDrawList();
            bool finished = it.status == dl::Status::Done || it.status == dl::Status::Failed;
            d->AddRectFilled(ImVec2(p.x, p.y), ImVec2(p.x + w, p.y + 74.f), IM_COL32(255, 255, 255, 16), 14.f);
            std::string title = it.filename.empty() ? it.url : it.filename;
            drawTextClipped(d, bold, 13.f, ImVec2(p.x + 12.f, p.y + 10.f), w - 100.f, IM_COL32(255, 255, 255, 240), title);
            std::string status;
            ImU32 stCol = IM_COL32(255, 255, 255, 150);
            switch (it.status) {
                case dl::Status::Queued: status = "Waiting..."; break;
                case dl::Status::Downloading: status = "Downloading " + std::to_string((int)(it.progress * 100.f)) + "%"; break;
                case dl::Status::Done: status = "Saved to your library"; stCol = c32(kMishGreen); break;
                case dl::Status::Failed: status = it.error.empty() ? "Download failed" : it.error; stCol = IM_COL32(255, 90, 90, 255); break;
            }
            drawTextClipped(d, f, 11.f, ImVec2(p.x + 12.f, p.y + 30.f), w - 90.f, stCol, status);
            // progress bar
            d->AddRectFilled(ImVec2(p.x + 12.f, p.y + 54.f), ImVec2(p.x + w - 12.f, p.y + 58.f), IM_COL32(255, 255, 255, 31), 2.f);
            if (it.progress > 0.f)
                d->AddRectFilled(ImVec2(p.x + 12.f, p.y + 54.f), ImVec2(p.x + 12.f + std::max(2.f, (w - 24.f) * clamp01(it.progress)), p.y + 58.f), c32(kMishGreen), 2.f);
            if (finished) {
                ImGui::SetCursorScreenPos(ImVec2(p.x + w - 76.f, p.y + 10.f));
                ImGui::PushID(i + 9700);
                bool dismiss = ImGui::InvisibleButton("##dl_dismiss", ImVec2(64.f, 26.f));
                ImGui::PopID();
                ImVec2 dts = textSize(bold, 11.f, "Dismiss");
                drawTextAt(d, bold, 11.f, ImVec2(p.x + w - 12.f - dts.x, p.y + 14.f), c32(kMishGreen), "Dismiss");
                (void)dismiss;
            }
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 82.f));
        }
        sheetCaption("YouTube and SoundCloud send AAC audio as part of a compression thing. Mish saves the link straight into your library folder.");
        if (applePillOK(pal, "dl_clear", "Clear completed", ImVec2(170.f, 40.f), true, 13.f)) downloader.clearFinished();
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::End();
}

void App::drawLastfmSheet()
{
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float colW = columnWidth(), x0 = (disp.x - colW) * 0.5f;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::SetNextWindowFocus();
    ImGui::Begin("##sheet_lastfm", nullptr, kSheetFlags);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, 150));
    dl->AddRectFilled(ImVec2(x0, 0), ImVec2(x0 + colW, disp.y), IM_COL32(18, 18, 22, 252), 22.f, ImDrawFlags_RoundCornersTop);
    if (sheetHeader(dl, x0, colW, "Last.fm")) { sheet = 0; ImGui::End(); return; }
    if (lastfmKeyBuf.empty() && lastfmSecretBuf.empty()) {
        lastfmKeyBuf = cfg.lastfmKey;
        lastfmSecretBuf = cfg.lastfmSecret;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.96f, 0.97f, 1));
    ImGui::SetCursorPos(ImVec2(x0 + 20.f, 62.f));
    ImGui::BeginChild("##lf_body", ImVec2(colW - 40.f, disp.y - 76.f), false, ImGuiWindowFlags_NoBackground);
    {
        ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
        sheetSectionLabel(ImGui::GetWindowDrawList(), "LAST.FM API CREDENTIALS");
        ImGui::SetNextItemWidth(-1.f);
        uiInput("##lf_key", lastfmKeyBuf, 64, "API key");
        ImGui::Dummy(ImVec2(0, 6.f));
        ImGui::SetNextItemWidth(-1.f);
        uiInput("##lf_secret", lastfmSecretBuf, 64, "API shared secret", true);
        sheetCaption("Create an API account on Last.fm and enter its API key and shared secret. The shared secret is stored in mish_config.txt on this device.");
        sheetSectionLabel(ImGui::GetWindowDrawList(), "CONNECTION");
        bool connected = !cfg.lastfmSession.empty();
        ImDrawList* d = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        if (connected) {
            d->AddCircleFilled(ImVec2(p.x + 8.f, p.y + 10.f), 7.f, c32(kMishGreen), 18);
            drawIconShape(d, IC_Check, ImVec2(p.x + 8.f, p.y + 10.f), 9.f, c32(kInkOnAccent));
            drawTextAt(d, bold, 14.f, ImVec2(p.x + 24.f, p.y), IM_COL32(255, 255, 255, 240), "Connected as " + cfg.lastfmUser);
        } else {
            d->AddCircle(ImVec2(p.x + 8.f, p.y + 10.f), 7.f, IM_COL32(255, 255, 255, 120), 18, 1.4f);
            drawTextAt(d, ImGui::GetFont(), 14.f, ImVec2(p.x + 24.f, p.y), IM_COL32(255, 255, 255, 150), "Not connected");
        }
        ImGui::Dummy(ImVec2(0, 30.f));
        if (applePillOK(pal, "lf_save", "Save credentials and authorize", ImVec2(ImGui::GetContentRegionAvail().x, 44.f), true, 14.f)) {
            cfg.lastfmKey = trimStr(lastfmKeyBuf);
            cfg.lastfmSecret = trimStr(lastfmSecretBuf);
            dirty = true;
            std::string err;
            lfToken = lastfm::requestToken(cfg.lastfmKey, cfg.lastfmSecret, err);
            if (!lfToken.empty()) {
                cfg.lastfmStatus = "Approve Mish on Last.fm in the browser. Then return here and tap 'I've approved Mish, finish connection'.";
                openUrl(lastfm::authUrl(cfg.lastfmKey, lfToken));
            } else {
                cfg.lastfmStatus = "Last.fm auth failed: " + err;
            }
            app::saveConfig(cfg);
        }
        ImGui::Dummy(ImVec2(0, 6.f));
        bool canFinish = !lfToken.empty() && !trimStr(lastfmKeyBuf).empty() && !trimStr(lastfmSecretBuf).empty();
        if (applePillOK(pal, "lf_finish", "I've approved Mish, finish connection", ImVec2(ImGui::GetContentRegionAvail().x, 44.f), canFinish, 13.5f)) {
            std::string session, user, err;
            if (lastfm::finishAuth(trimStr(lastfmKeyBuf), trimStr(lastfmSecretBuf), lfToken, session, user, err)) {
                cfg.lastfmSession = session; cfg.lastfmUser = user;
                cfg.lastfmStatus = "Mish is connected to Last.fm. Start a track to publish Now Playing information.";
                lastfm::configure(cfg.lastfmKey, cfg.lastfmSecret, cfg.lastfmSession, cfg.lastfmUser);
                cfg.lastfmStatus = lastfm::snapshot().status;
                lfToken.clear();
            } else {
                cfg.lastfmStatus = "Last.fm connection failed: " + err;
            }
            dirty = true;
            app::saveConfig(cfg);
        }
        if (connected) {
            ImGui::Dummy(ImVec2(0, 6.f));
            if (applePillOK(pal, "lf_disc", "Disconnect Last.fm", ImVec2(ImGui::GetContentRegionAvail().x, 44.f), true, 13.5f)) {
                lastfm::disconnect();
                cfg.lastfmSession.clear();
                cfg.lastfmUser.clear();
                cfg.lastfmStatus = "Disconnected. Your API key and shared secret remain saved on this device.";
                dirty = true;
                app::saveConfig(cfg);
            }
        }
        sheetCaption("Mish opens Last.fm in your browser for approval. After approving it, return here and tap the finish button. Songs longer than 30 seconds scrobble after half the track or 4 minutes. Offline scrobbles are saved and sent later.");
        sheetSectionLabel(ImGui::GetWindowDrawList(), "LAST ACTIVITY");
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 0.7f));
        ImGui::TextWrapped("%s", cfg.lastfmStatus.empty() ? "No activity yet." : cfg.lastfmStatus.c_str());
        ImGui::PopStyleColor();
        lastfm::Snapshot snap = lastfm::snapshot();
        if (snap.offlineCount > 0) {
            ImGui::Dummy(ImVec2(0, 6.f));
            sheetCaption((std::to_string(snap.offlineCount) + " scrobble(s) waiting to be sent.").c_str());
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::End();
}

void App::drawPlaylistEditorSheet()
{
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float colW = columnWidth(), x0 = (disp.x - colW) * 0.5f;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::SetNextWindowFocus();
    ImGui::Begin("##sheet_pleditor", nullptr, kSheetFlags);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, 150));
    dl->AddRectFilled(ImVec2(x0, 0), ImVec2(x0 + colW, disp.y), IM_COL32(18, 18, 22, 252), 22.f, ImDrawFlags_RoundCornersTop);
    {
        ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
        bool creating = plEditIndex < 0;
        ImVec2 ts = textSize(bold, 18.f, creating ? "New Playlist" : "Edit Playlist");
        drawTextAt(dl, bold, 18.f, ImVec2(x0 + colW * 0.5f - ts.x * 0.5f, 20.f), IM_COL32(255, 255, 255, 245), creating ? "New Playlist" : "Edit Playlist");
        ImGui::SetCursorPos(ImVec2(x0 + 12.f, 10.f));
        bool cancel = ImGui::InvisibleButton("##pl_cancel", ImVec2(72.f, 40.f));
        drawTextAt(dl, ImGui::GetFont(), 15.f, ImVec2(x0 + 20.f, 20.f), c32(kMishGreen), "Cancel");
        ImGui::SetCursorPos(ImVec2(x0 + colW - 76.f, 10.f));
        bool save = ImGui::InvisibleButton("##pl_save", ImVec2(64.f, 40.f));
        ImVec2 sts = textSize(bold, 15.f, "Save");
        bool canSave = !trimStr(plEditName).empty();
        drawTextAt(dl, bold, 15.f, ImVec2(x0 + colW - 20.f - sts.x, 20.f), c32(kMishGreen, canSave ? 1.f : 0.35f), "Save");
        if (cancel) { sheet = (libDetail == 2) ? sheet : 0; sheet = 0; ImGui::End(); return; }
        if (save && canSave) {
            if (creating) {
                app::Playlist pl;
                pl.name = trimStr(plEditName);
                pl.coverPath = plEditCover;
                cfg.playlists.push_back(pl);
                detailPlaylist = (int)cfg.playlists.size() - 1;
            } else if (plEditIndex < (int)cfg.playlists.size()) {
                cfg.playlists[(size_t)plEditIndex].name = trimStr(plEditName);
                cfg.playlists[(size_t)plEditIndex].coverPath = plEditCover;
            }
            dirty = true;
            app::saveConfig(cfg);
            sheet = 0;
            ImGui::End();
            return;
        }
    }
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.96f, 0.97f, 1));
    ImGui::SetCursorPos(ImVec2(x0 + 20.f, 62.f));
    ImGui::BeginChild("##pl_body", ImVec2(colW - 40.f, disp.y - 76.f), false, ImGuiWindowFlags_NoBackground);
    {
        float w = ImGui::GetContentRegionAvail().x;
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImVec2 a(p.x + (w - 150.f) * 0.5f, p.y), b(a.x + 150.f, a.y + 150.f);
        ImDrawList* d = ImGui::GetWindowDrawList();
        std::shared_ptr<sf::Texture> cov = plEditCover.empty() ? nullptr : loadTexCached(plEditCover);
        if (cov) d->AddImageRounded(texId(*cov), a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), 14.f);
        else { d->AddRectFilled(a, b, IM_COL32(34, 34, 40, 255), 14.f); drawIconShape(d, IC_Queue, ImVec2((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f), 40.f, IM_COL32(255, 255, 255, 190)); }
        ImGui::Dummy(ImVec2(w, 160.f));
        ImVec2 cp = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(ImVec2(cp.x + (w - 190.f) * 0.5f, cp.y));
        if (applePillOK(pal, "pl_cover", plEditCover.empty() ? "Choose cover" : "Change cover", ImVec2(190.f, 40.f), true, 13.5f)) {
            std::string file = openFileDialog({"jpg", "jpeg", "png", "webp", "bmp"});
            if (!file.empty()) plEditCover = file;
        }
        ImGui::SetCursorScreenPos(ImVec2(cp.x, cp.y + 48.f));
        if (!plEditCover.empty()) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (w - 130.f) * 0.5f);
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.f, 0.4f, 0.4f, 1));
            if (ImGui::SmallButton("Remove cover")) plEditCover.clear();
            ImGui::PopStyleColor();
        }
        ImGui::SetCursorScreenPos(ImVec2(cp.x, cp.y + 86.f));
        ImGui::SetNextItemWidth(-1.f);
        uiInput("##pl_name", plEditName, 80, "Playlist name");
        sheetCaption("Pick any picture from your files. Without one, the playlist shows its first song's art.");
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::End();
}

void App::drawAddSongsSheet()
{
    if (addSongsPlaylist < 0 || addSongsPlaylist >= (int)cfg.playlists.size()) { sheet = 0; return; }
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float colW = columnWidth(), x0 = (disp.x - colW) * 0.5f;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::SetNextWindowFocus();
    ImGui::Begin("##sheet_addsongs", nullptr, kSheetFlags);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(ImVec2(0, 0), disp, IM_COL32(0, 0, 0, 150));
    dl->AddRectFilled(ImVec2(x0, 0), ImVec2(x0 + colW, disp.y), IM_COL32(18, 18, 22, 252), 22.f, ImDrawFlags_RoundCornersTop);
    if (sheetHeader(dl, x0, colW, "Add Songs")) { sheet = 0; ImGui::End(); return; }
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.96f, 0.97f, 1));
    ImGui::SetCursorPos(ImVec2(x0 + 20.f, 62.f));
    ImGui::BeginChild("##addsongs_body", ImVec2(colW - 40.f, disp.y - 76.f), false, ImGuiWindowFlags_NoBackground);
    {
        ImFont* bold = gUiBoldFont ? gUiBoldFont : ImGui::GetFont();
        ImFont* f = ImGui::GetFont();
        ImGui::SetNextItemWidth(-1.f);
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 12.f);
        uiInput("##addsongs_search", addSongsSearch, 80, "Search your library");
        ImGui::PopStyleVar();
        ImGui::Dummy(ImVec2(0, 8.f));
        app::Playlist& pl = cfg.playlists[(size_t)addSongsPlaylist];
        ImDrawList* d = ImGui::GetWindowDrawList();
        for (int i = 0; i < (int)tracks.size(); ++i) {
            const Track& t = tracks[(size_t)i];
            std::string q = lowerAscii(trimStr(addSongsSearch));
            if (!q.empty() && lowerAscii(t.title).find(q) == std::string::npos && lowerAscii(t.artist).find(q) == std::string::npos) continue;
            bool inPl = std::find(pl.paths.begin(), pl.paths.end(), t.fullPath) != pl.paths.end();
            ImVec2 p = ImGui::GetCursorScreenPos();
            float w = ImGui::GetContentRegionAvail().x;
            ImGui::PushID(i + 9800);
            bool hit = ImGui::InvisibleButton("##addsongrow", ImVec2(w, 54.f));
            ImGui::PopID();
            if (ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImVec2 a(p.x + 4.f, p.y + 5.f), b(a.x + 44.f, a.y + 44.f);
            if (t.albumArt) d->AddImageRounded(texId(*t.albumArt), a, b, ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, 255), 6.f);
            else drawArtPlaceholder(d, a, b, 6.f);
            drawTextClipped(d, bold, 13.f, ImVec2(p.x + 58.f, p.y + 9.f), w - 100.f, IM_COL32(255, 255, 255, 240), t.title);
            drawTextClipped(d, f, 11.f, ImVec2(p.x + 58.f, p.y + 28.f), w - 100.f, IM_COL32(255, 255, 255, 140), t.artist);
            ImVec2 ic(p.x + w - 20.f, p.y + 27.f);
            if (inPl) {
                d->AddCircleFilled(ic, 10.f, c32(kMishGreen), 20);
                drawIconShape(d, IC_Check, ic, 10.f, c32(kInkOnAccent));
            } else {
                d->AddCircle(ic, 10.f, IM_COL32(255, 255, 255, 160), 20, 1.6f);
                drawIconShape(d, IC_Plus, ic, 10.f, IM_COL32(255, 255, 255, 200));
            }
            if (hit) {
                if (!inPl) pl.paths.push_back(t.fullPath);
                dirty = true;
                app::saveConfig(cfg);
            }
            ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + 54.f));
        }
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Main UI shell
// ---------------------------------------------------------------------------
void App::drawMainUI(sf::RenderWindow& window)
{
    (void)window;
    applyStyle();
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    const float colW = columnWidth();
    const float x0 = (disp.x - colW) * 0.5f;
    const float navH = 64.f;

    // background + top-level shell window
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(disp);
    ImGui::Begin("##shell", nullptr, kScreenFlags);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(ImVec2(0, 0), disp, false);
    drawBackground(dl, disp);
    dl->PopClipRect();

    // content column
    ImGui::SetCursorPos(ImVec2(x0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 4.f);
    ImGui::BeginChild("##page", ImVec2(colW, disp.y - navH), false, ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar();
    ImVec2 avail = ImGui::GetContentRegionAvail();
    if (tab != 1 || cfg.layout == 2) ImGui::Dummy(ImVec2(avail.x, 58.f));
    switch (tab) {
        case 0: drawLibrary(avail); break;
        case 1: drawPlaying(avail); break;
        case 2: drawQueueTab(avail); break;
        case 3: drawLyricsTab(avail); break;
        case 4: drawAboutTab(avail); break;
        default: break;
    }
    ImGui::Dummy(ImVec2(avail.x, 24.f));
    ImGui::EndChild();

    drawBottomNav(dl, x0, colW, disp.y - navH);

    // top bar child (drawn on top of the page; art scrolls underneath on Playing)
    ImGui::SetCursorPos(ImVec2(x0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::BeginChild("##topbar", ImVec2(colW, 56.f), false,
                      ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    drawTopBar(ImGui::GetWindowDrawList(), x0, colW, 0.f);
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::End();
}

// ---------------------------------------------------------------------------
// Frame (per-frame UI entry point)
// ---------------------------------------------------------------------------
void App::frame(sf::RenderWindow& window)
{
    pal = makePal();
    applyStyle();

    if (stage == 0) {
        drawIntro();
        if (introClock.getElapsedTime().asSeconds() >= 2.6f) {
            bool signedUp = !cfg.mishName.empty() && !cfg.mishUser.empty();
            stage = cfg.setupComplete ? (signedUp ? 3 : 2) : 1;
            setupStep = 0;
            setupFolderPicked = false;
            setupIndexing = false;
            setupError.clear();
            mishIdNameBuf = cfg.mishName;
            mishIdUserBuf = cfg.mishUser;
            if (stage == 3 && tracks.empty()) { ensureLibraryLoaded(); }
        }
    } else if (stage == 1) {
        drawSetupWizard();
    } else if (stage == 2) {
        drawMishIdSignup(false);
    } else {
        drawMainUI(window);
        if (mishIdEditing) {
            drawMishIdSignup(true);
        } else if (sheet == 1) drawAppearanceSheet();
        else if (sheet == 2) drawBackgroundSheet();
        else if (sheet == 3) drawThemeStudio();
        else if (sheet == 4) drawThemeEditor();
        else if (sheet == 5) drawFxSheet();
        else if (sheet == 6) drawAutoMixSheet();
        else if (sheet == 7) drawLastfmSheet();
        else if (sheet == 8) drawDownloadSheet();
        else if (sheet == 9) drawPlaylistEditorSheet();
        else if (sheet == 10) drawAddSongsSheet();
    }
}

