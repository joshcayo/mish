#include "video.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

std::uint16_t rd16(const unsigned char* p)
{
    return (std::uint16_t)((std::uint16_t)p[0] | ((std::uint16_t)p[1] << 8));
}

std::uint32_t rd32(const unsigned char* p)
{
    return (std::uint32_t)p[0] | ((std::uint32_t)p[1] << 8) |
           ((std::uint32_t)p[2] << 16) | ((std::uint32_t)p[3] << 24);
}

constexpr std::size_t kHeaderSize = 20; // magic(8) + w(2) + h(2) + fps(2) + pad(2) + count(4)

} // namespace

bool MishVideo::load(const std::filesystem::path& path)
{
    m_ok = false;
    m_hasFrame = false;
    m_cur = -1;
    m_clock = 0.f;
    m_width = m_height = m_fps = m_frameCount = 0;
    m_offsets.clear();
    m_sizes.clear();
    if (m_file.is_open()) m_file.close();
    m_file.clear();
    m_file.open(path, std::ios::binary);
    if (!m_file.is_open()) return false;

    unsigned char hdr[kHeaderSize];
    if (!m_file.read(reinterpret_cast<char*>(hdr), (std::streamsize)kHeaderSize)) return false;
    if (std::memcmp(hdr, "MISHVID1", 8) != 0) return false;

    int w = (int)rd16(hdr + 8);
    int h = (int)rd16(hdr + 10);
    int fps = (int)rd16(hdr + 12);
    std::uint32_t count = rd32(hdr + 16);
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096 || fps <= 0 || fps > 240) return false;
    if (count == 0 || count > 200000) return false;

    m_sizes.resize(count);
    if (!m_file.read(reinterpret_cast<char*>(m_sizes.data()),
                     (std::streamsize)count * (std::streamsize)sizeof(std::uint32_t)))
        return false;

    std::uint64_t off = kHeaderSize + (std::uint64_t)count * 4u;
    m_offsets.resize(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        m_offsets[i] = (std::uint32_t)off;
        off += m_sizes[i];
        if (off > 0xFFFFFFFFull) return false;
    }

    m_file.seekg(0, std::ios::end);
    std::streamoff fileLen = m_file.tellg();
    if (fileLen < 0 || (std::uint64_t)fileLen != off) return false;

    m_width = w;
    m_height = h;
    m_fps = fps;
    m_frameCount = (int)count;
    if (!m_tex.resize({(unsigned)w, (unsigned)h})) return false;
    m_tex.setSmooth(true);
    m_ok = true;
    decode(0);
    return true;
}

bool MishVideo::decode(int index)
{
    if (!m_ok || index < 0 || index >= m_frameCount) return false;
    if (index == m_cur && m_hasFrame) return true;

    std::vector<char> buf(m_sizes[(size_t)index]);
    if (buf.empty()) return false;
    m_file.clear();
    m_file.seekg((std::streamoff)m_offsets[(size_t)index], std::ios::beg);
    if (!m_file.read(buf.data(), (std::streamsize)buf.size())) return false;

    sf::Image img;
    if (!img.loadFromMemory(buf.data(), buf.size())) return false;
    m_tex.update(img);
    m_cur = index;
    m_hasFrame = true;
    return true;
}

void MishVideo::showAt(float seconds)
{
    if (!m_ok || m_frameCount <= 0) return;
    float s = seconds;
    if (!std::isfinite(s) || s < 0.f) s = 0.f;
    double frames = (double)s * (double)m_fps;
    long long idx = (long long)std::floor(frames);
    if (idx < 0) idx = 0;
    idx %= m_frameCount;
    decode((int)idx);
}

void MishVideo::advance(float dt, bool playing)
{
    if (!m_ok) return;
    if (playing && dt > 0.f) {
        m_clock += dt;
        float d = duration();
        if (d > 0.f && m_clock > 3600.f) m_clock = std::fmod(m_clock, d);
    }
    showAt(m_clock);
}

void MishVideo::reset()
{
    m_clock = 0.f;
    m_cur = -1;
    m_hasFrame = false;
    if (m_ok) decode(0);
}
