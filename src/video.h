#pragma once
// Tiny self-contained video player for the desktop build.
//
// SFML cannot decode H.264, so the mobile background videos (Do It, Beauty
// Sleep) are shipped as MISHVID1 frame packs: a small header + a JPEG per
// frame (generated with ffmpeg from the original mp4s, see
// assets/backgrounds/*.mishvid). Playback decodes only the current frame with
// SFML's own JPEG decoder, so no external tools or codecs are needed at
// runtime.

#include <SFML/Graphics.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

class MishVideo {
public:
    bool load(const std::filesystem::path& path);
    bool ok() const { return m_ok; }
    int width() const { return m_width; }
    int height() const { return m_height; }
    int frameCount() const { return m_frameCount; }
    int fps() const { return m_fps; }
    float duration() const { return m_fps > 0 ? (float)m_frameCount / (float)m_fps : 0.f; }

    // Shows the frame at `seconds` (wraps at the end). Decodes only when the
    // frame index changes.
    void showAt(float seconds);

    // Advances an internal clock while `playing` and shows the matching frame.
    void advance(float dt, bool playing);

    void reset();

    const sf::Texture* texture() const { return m_hasFrame ? &m_tex : nullptr; }

private:
    bool decode(int index);

    bool m_ok = false;
    bool m_hasFrame = false;
    int m_width = 0;
    int m_height = 0;
    int m_fps = 0;
    int m_frameCount = 0;
    int m_cur = -1;
    float m_clock = 0.f;
    std::vector<std::uint32_t> m_offsets;
    std::vector<std::uint32_t> m_sizes;
    std::ifstream m_file;
    sf::Texture m_tex;
};
