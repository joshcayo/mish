#include "videopack.h"

#include <QFile>

#include <cmath>
#include <cstring>

namespace {

constexpr int kHeaderSize = 20; // magic(8) + w(2) + h(2) + fps(2) + pad(2) + count(4)

quint16 rd16(const unsigned char* p)
{
    return quint16(quint16(p[0]) | (quint16(p[1]) << 8));
}

quint32 rd32(const unsigned char* p)
{
    return quint32(p[0]) | (quint32(p[1]) << 8) |
           (quint32(p[2]) << 16) | (quint32(p[3]) << 24);
}

} // namespace

bool VideoPack::load(const QString& resourcePath)
{
    m_ok = false;
    m_cur = -1;
    m_width = m_height = m_fps = m_frameCount = 0;
    m_offsets.clear();
    m_sizes.clear();
    m_frame = QImage();
    m_data.clear();

    QFile file(resourcePath);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    m_data = file.readAll();
    file.close();
    if (m_data.size() < kHeaderSize)
        return false;

    const auto* raw = reinterpret_cast<const unsigned char*>(m_data.constData());
    if (std::memcmp(raw, "MISHVID1", 8) != 0)
        return false;

    const int w = rd16(raw + 8);
    const int h = rd16(raw + 10);
    const int fps = rd16(raw + 12);
    const quint32 count = rd32(raw + 16);
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096 || fps <= 0 || fps > 240)
        return false;
    if (count == 0 || count > 200000)
        return false;

    const qint64 tableEnd = kHeaderSize + qint64(count) * 4;
    if (m_data.size() < tableEnd)
        return false;

    m_sizes.resize(int(count));
    for (quint32 i = 0; i < count; ++i)
        m_sizes[int(i)] = rd32(raw + kHeaderSize + i * 4);
    m_offsets.resize(int(count));
    quint64 off = quint64(tableEnd);
    for (quint32 i = 0; i < count; ++i) {
        m_offsets[int(i)] = quint32(off);
        off += m_sizes[int(i)];
        if (off > quint64(m_data.size()))
            return false;
    }

    m_width = w;
    m_height = h;
    m_fps = fps;
    m_frameCount = int(count);
    m_ok = true;
    return true;
}

double VideoPack::duration() const
{
    return m_fps > 0 ? double(m_frameCount) / double(m_fps) : 0.0;
}

void VideoPack::reset()
{
    m_cur = -1;
    m_frame = QImage();
}

bool VideoPack::decode(int index)
{
    if (!m_ok || index < 0 || index >= m_frameCount)
        return false;
    if (index == m_cur && !m_frame.isNull())
        return false;

    const quint32 size = m_sizes[index];
    const quint32 offset = m_offsets[index];
    if (size == 0 || quint64(offset) + quint64(size) > quint64(m_data.size()))
        return false;

    QImage img;
    const auto* bytes = reinterpret_cast<const unsigned char*>(m_data.constData() + offset);
    if (!img.loadFromData(bytes, int(size)))
        return false;
    m_frame = img;
    m_cur = index;
    return true;
}

bool VideoPack::showSeconds(double seconds)
{
    if (!m_ok || m_frameCount <= 0)
        return false;
    double s = seconds;
    if (!std::isfinite(s) || s < 0.0)
        s = 0.0;
    qint64 idx = qint64(std::floor(s * double(m_fps)));
    if (idx < 0)
        idx = 0;
    idx %= m_frameCount;
    return decode(int(idx));
}
