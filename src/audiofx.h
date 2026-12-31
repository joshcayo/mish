#pragma once
// Audio FX for desktop mish: 9-band graphic EQ + pitch shift + speed.
//
// SFML can't run a real-time DSP chain, so the current track's samples are
// processed once when it loads (or when a setting changes) and the result is
// loaded into a second sf::SoundBuffer.
//   EQ      : 9 peaking biquads (60 Hz .. 16 kHz)
//   Pitch   : resampling by 2^(semitones/12)
//   Speed   : WSOLA time-stretch so speed and pitch are independent

#include <cstdint>
#include <vector>

namespace audiofx {

constexpr int kBandCount = 9;
constexpr int kPresetCount = 7;

extern const char* const kPresetNames[kPresetCount];
extern const float kPresets[kPresetCount][kBandCount];
extern const float kBandFreqs[kBandCount];

struct Params {
    bool eqEnabled = false;
    float gains[kBandCount] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
    float pitch = 0.0f; // semitones -12..12
    float speed = 1.0f; // 0.5..2.0
};

bool isActive(const Params& p);

// Processes interleaved 16-bit PCM. Output is interleaved 16-bit PCM too.
void process(const std::vector<std::int16_t>& in,
             unsigned channels,
             unsigned sampleRate,
             const Params& p,
             std::vector<std::int16_t>& out);

} // namespace audiofx
