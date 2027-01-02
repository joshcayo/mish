#pragma once
// 5-band graphic equalizer for mish.
// Runs on SFML's audio thread through Sound::setEffectProcessor.
// UI thread changes Settings (atomics); the Processor reads them each buffer.

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace mish::eq {

constexpr int kBandCount = 5;
constexpr float kMaxGainDb = 12.0f;

// Band centres: low shelf, three peaks, high shelf.
inline constexpr float kBandFreqs[kBandCount] = {60.0f, 250.0f, 1000.0f, 4000.0f, 12000.0f};

// Settings shared between the UI thread and the audio thread.
struct Settings
{
    std::atomic<bool> enabled{false};
    std::atomic<float> gains[kBandCount];
    std::atomic<unsigned int> resetCounter{0};

    Settings()
    {
        for (auto& g : gains)
            g.store(0.0f, std::memory_order_relaxed);
    }
};

struct Coeffs
{
    float b0 = 1.0f;
    float b1 = 0.0f;
    float b2 = 0.0f;
    float a1 = 0.0f;
    float a2 = 0.0f;
};

struct FilterState
{
    float s1 = 0.0f;
    float s2 = 0.0f;

    void reset() { s1 = s2 = 0.0f; }
};

// Build one band filter. Band 0 is a low shelf, the last band a high shelf,
// the rest are peaking filters (RBJ cookbook). 0 dB returns an identity filter.
inline Coeffs makeBand(int band, float sampleRate, float gainDb)
{
    Coeffs f;
    if (sampleRate <= 0.0f || band < 0 || band >= kBandCount || std::abs(gainDb) < 0.01f)
        return f;

    const float f0 = std::min(kBandFreqs[band], sampleRate * 0.45f);
    const double A = std::pow(10.0, static_cast<double>(gainDb) / 40.0);
    const double w0 = 2.0 * 3.14159265358979323846 * static_cast<double>(f0) / static_cast<double>(sampleRate);
    const double cosW = std::cos(w0);
    const double sinW = std::sin(w0);

    double b0, b1, b2, a0, a1, a2;
    if (band == 0 || band == kBandCount - 1) {
        // Shelving filter, slope S = 1.
        const double alpha = sinW * 0.5 * std::sqrt(2.0);
        const double shelf = 2.0 * std::sqrt(A) * alpha;
        if (band == 0) {
            // Low shelf
            b0 = A * ((A + 1.0) - (A - 1.0) * cosW + shelf);
            b1 = 2.0 * A * ((A - 1.0) - (A + 1.0) * cosW);
            b2 = A * ((A + 1.0) - (A - 1.0) * cosW - shelf);
            a0 = (A + 1.0) + (A - 1.0) * cosW + shelf;
            a1 = -2.0 * ((A - 1.0) + (A + 1.0) * cosW);
            a2 = (A + 1.0) + (A - 1.0) * cosW - shelf;
        } else {
            // High shelf
            b0 = A * ((A + 1.0) + (A - 1.0) * cosW + shelf);
            b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * cosW);
            b2 = A * ((A + 1.0) + (A - 1.0) * cosW - shelf);
            a0 = (A + 1.0) - (A - 1.0) * cosW + shelf;
            a1 = 2.0 * ((A - 1.0) - (A + 1.0) * cosW);
            a2 = (A + 1.0) - (A - 1.0) * cosW - shelf;
        }
    } else {
        // Peaking EQ, Q = 1.
        const double alpha = sinW / 2.0;
        b0 = 1.0 + alpha * A;
        b1 = -2.0 * cosW;
        b2 = 1.0 - alpha * A;
        a0 = 1.0 + alpha / A;
        a1 = -2.0 * cosW;
        a2 = 1.0 - alpha / A;
    }

    const double inv = 1.0 / a0;
    f.b0 = static_cast<float>(b0 * inv);
    f.b1 = static_cast<float>(b1 * inv);
    f.b2 = static_cast<float>(b2 * inv);
    f.a1 = static_cast<float>(a1 * inv);
    f.a2 = static_cast<float>(a2 * inv);
    return f;
}

// Direct Form II transposed: y = b0*x + s1; s1 = b1*x - a1*y + s2; s2 = b2*x - a2*y.
inline float runBand(const Coeffs& c, FilterState& s, float x)
{
    const float y = c.b0 * x + s.s1;
    s.s1 = c.b1 * x - c.a1 * y + s.s2;
    s.s2 = c.b2 * x - c.a2 * y;
    return y;
}

// Audio-thread state. Create one per sf::Sound; never touch it from the UI thread.
class Processor
{
public:
    Processor(std::shared_ptr<Settings> settings, float sampleRate)
        : m_settings(std::move(settings)),
          m_sampleRate(sampleRate > 0.0f ? sampleRate : 48000.0f)
    {
        m_state.reserve(8 * kBandCount);
    }

    // Process interleaved float frames. input may be null (silence).
    // Writes outputFrameCount frames and keeps outputFrameCount unchanged.
    void process(const float* input, float* output, unsigned int inputFrameCount,
                 unsigned int& outputFrameCount, unsigned int channelCount)
    {
        const unsigned int frames = outputFrameCount;
        if (!output || frames == 0 || channelCount == 0)
            return;

        const bool enabled = m_settings && m_settings->enabled.load(std::memory_order_relaxed);
        const unsigned int reset =
            m_settings ? m_settings->resetCounter.load(std::memory_order_relaxed) : 0u;

        for (int b = 0; b < kBandCount; ++b) {
            float g = 0.0f;
            if (enabled && m_settings)
                g = m_settings->gains[b].load(std::memory_order_relaxed);
            g = std::clamp(g, -kMaxGainDb, kMaxGainDb);
            if (!m_initialized || std::abs(g - m_lastGains[b]) > 0.001f) {
                m_lastGains[b] = g;
                m_coeff[b] = makeBand(b, m_sampleRate, g);
            }
        }
        const bool doReset = !m_initialized || reset != m_lastReset;
        m_lastReset = reset;
        m_initialized = true;

        if (m_channelCount != channelCount) {
            m_channelCount = channelCount;
            m_state.assign(static_cast<std::size_t>(channelCount) * kBandCount, FilterState{});
        }
        if (doReset) {
            for (FilterState& s : m_state)
                s.reset();
        }

        const unsigned int inFrames = input ? inputFrameCount : 0u;

        if (!enabled) {
            const unsigned int copyFrames = std::min(frames, inFrames);
            if (copyFrames > 0)
                std::copy_n(input, static_cast<std::size_t>(copyFrames) * channelCount, output);
            if (copyFrames < frames)
                std::fill_n(output + static_cast<std::size_t>(copyFrames) * channelCount,
                            static_cast<std::size_t>(frames - copyFrames) * channelCount, 0.0f);
            return;
        }

        for (unsigned int frame = 0; frame < frames; ++frame) {
            const float* in =
                frame < inFrames ? input + static_cast<std::size_t>(frame) * channelCount : nullptr;
            float* out = output + static_cast<std::size_t>(frame) * channelCount;
            for (unsigned int ch = 0; ch < channelCount; ++ch) {
                float x = in ? in[ch] : 0.0f;
                FilterState* chain = &m_state[static_cast<std::size_t>(ch) * kBandCount];
                for (int b = 0; b < kBandCount; ++b)
                    x = runBand(m_coeff[b], chain[b], x);
                out[ch] = std::clamp(x, -1.0f, 1.0f);
            }
        }
    }

private:
    std::shared_ptr<Settings> m_settings;
    float m_sampleRate = 48000.0f;
    bool m_initialized = false;
    unsigned int m_lastReset = 0;
    unsigned int m_channelCount = 0;
    float m_lastGains[kBandCount] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    Coeffs m_coeff[kBandCount];
    std::vector<FilterState> m_state;
};

} // namespace mish::eq
