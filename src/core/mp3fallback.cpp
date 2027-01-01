#include "mp3fallback.h"

#include <QFile>

#define DR_MP3_IMPLEMENTATION
#define DRMP3_API static
#define DR_MP3_NO_STDIO
#include "../SFML/extlibs/headers/dr_mp3/dr_mp3.h"

bool decodeMp3ToPcm(const QString& path,
                    std::vector<std::int16_t>& samples,
                    unsigned int& sampleRate,
                    unsigned int& channelCount)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray data = file.readAll();
    file.close();
    if (data.isEmpty())
        return false;

    drmp3 decoder{};
    if (!drmp3_init_memory(&decoder, data.constData(), size_t(data.size()), nullptr))
        return false;

    const drmp3_uint64 frameCount = drmp3_get_pcm_frame_count(&decoder);
    if (frameCount == 0 || decoder.channels == 0 || decoder.sampleRate == 0) {
        drmp3_uninit(&decoder);
        return false;
    }

    const drmp3_uint64 totalSamples = frameCount * decoder.channels;
    samples.resize(size_t(totalSamples));

    drmp3_seek_to_pcm_frame(&decoder, 0);
    drmp3_uint64 readFrames = 0;
    const drmp3_uint64 expectedFrames = frameCount;
    while (readFrames < expectedFrames) {
        const drmp3_uint64 want = std::min<drmp3_uint64>(expectedFrames - readFrames, 4096);
        const drmp3_uint64 got = drmp3_read_pcm_frames_s16(
            &decoder, want, samples.data() + size_t(readFrames * decoder.channels));
        if (got == 0)
            break;
        readFrames += got;
    }

    sampleRate = decoder.sampleRate;
    channelCount = decoder.channels;
    drmp3_uninit(&decoder);

    if (readFrames == 0)
        return false;
    samples.resize(size_t(readFrames * channelCount));
    return true;
}
