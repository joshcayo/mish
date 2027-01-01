#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QVector>

// Reads MISHVID1 frame packs (header + one JPEG per frame), the same
// assets the mobile app's Do It / Beauty Sleep videos were packed into.
class VideoPack {
public:
    bool load(const QString& resourcePath);
    bool isLoaded() const { return m_ok; }
    int width() const { return m_width; }
    int height() const { return m_height; }
    int fps() const { return m_fps; }
    int frameCount() const { return m_frameCount; }
    double duration() const;
    int currentIndex() const { return m_cur; }
    const QImage& currentImage() const { return m_frame; }

    // Decodes the frame for `seconds` when it differs from the current one.
    // Returns true when a new frame was decoded.
    bool showSeconds(double seconds);
    void reset();

private:
    bool decode(int index);

    bool m_ok = false;
    int m_width = 0;
    int m_height = 0;
    int m_fps = 0;
    int m_frameCount = 0;
    int m_cur = -1;
    QByteArray m_data;
    QVector<quint32> m_offsets;
    QVector<quint32> m_sizes;
    QImage m_frame;
};
