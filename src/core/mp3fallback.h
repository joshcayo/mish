#pragma once

#include <QString>

#include <cstdint>
#include <vector>

// Some MP3 files (for example files with certain first-frame headers) make
// SFML's SoundBuffer::loadFromFile fail. Decode them with dr_mp3 and hand the
// PCM data to SFML instead.
bool decodeMp3ToPcm(const QString& path,
                    std::vector<std::int16_t>& samples,
                    unsigned int& sampleRate,
                    unsigned int& channelCount);
