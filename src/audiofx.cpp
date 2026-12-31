#include "audiofx.h"

#include <algorithm>
#include <cmath>

namespace audiofx {

const char* const kPresetNames[kPresetCount] = {
    "Flat", "Bass", "Warm", "Vocal", "Rock", "Air", "Lo-fi"
};

const float kPresets[kPresetCount][kBandCount] = {
    { 0,  0,  0,  0,  0,  0,  0,  0,  0 }, // Flat
    { 6,  5,  4,  2,  0, -1, -1,  0,  1 }, // Bass
    { 3,  2,  1,  2, -1, -2, -2, -3, -4 }, // Warm
    { 0, -1, -1,  0,  2,  3,  3,  2,  1 }, // Vocal
    { 4,  3,  1, -1, -2, -1,  2,  3,  4 }, // Rock
    { 0,  0, -1, -1,  0,  1,  2,  4,  5 }, // Air
    { 3,  4,  2,  1, -2, -4, -5, -7, -9 }, // Lo-fi
};

const float kBandFreqs[kBandCount] = {
    60.f, 120.f, 250.f, 500.f, 1000.f, 2000.f, 4000.f, 8000.f, 16000.f
};

namespace {

constexpr float kPi = 3.14159265358979323846f;

struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
};

Biquad peaking(float sampleRate, float freq, float q, float gainDb)
{
    Biquad bq;
    const float A = std::pow(10.0f, gainDb / 40.0f);
    const float w0 = 2.0f * kPi * freq / sampleRate;
    const float alpha = std::sin(w0) / (2.0f * q);
    const float cosw = std::cos(w0);
    const float a0 = 1.0f + alpha / A;
    bq.b0 = (1.0f + alpha * A) / a0;
    bq.b1 = (-2.0f * cosw) / a0;
    bq.b2 = (1.0f - alpha * A) / a0;
    bq.a1 = (-2.0f * cosw) / a0;
    bq.a2 = (1.0f - alpha / A) / a0;
    return bq;
}

// Applies the EQ to interleaved float samples in place.
void applyEq(std::vector<float>& buf, unsigned channels, unsigned sampleRate, const float* gains)
{
    const size_t frames = buf.size() / channels;
    for (int band = 0; band < kBandCount; ++band) {
        const float gain = gains[band];
        if (std::fabs(gain) < 0.01f) continue;
        if (kBandFreqs[band] >= sampleRate * 0.45f) continue;
        const Biquad c = peaking((float)sampleRate, kBandFreqs[band], 1.4f, gain);
        for (unsigned ch = 0; ch < channels; ++ch) {
            float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
            for (size_t i = 0; i < frames; ++i) {
                const float x = buf[i * channels + ch];
                const float y = c.b0 * x + c.b1 * x1 + c.b2 * x2 - c.a1 * y1 - c.a2 * y2;
                x2 = x1; x1 = x;
                y2 = y1; y1 = y;
                buf[i * channels + ch] = y;
            }
        }
    }
}

// Linear-interpolation resampling: factor > 1 = higher pitch + shorter.
std::vector<float> resample(const std::vector<float>& in, unsigned channels, double factor)
{
    const size_t inFrames = in.size() / channels;
    if (inFrames == 0) return {};
    const size_t outFrames = (size_t)std::floor((double)inFrames / factor);
    if (outFrames == 0) return {};

    std::vector<float> out(outFrames * channels);
    for (size_t f = 0; f < outFrames; ++f) {
        const double src = (double)f * factor;
        const size_t i0 = (size_t)src;
        const size_t i1 = std::min(i0 + 1, inFrames - 1);
        const float frac = (float)(src - (double)i0);
        for (unsigned ch = 0; ch < channels; ++ch) {
            const float a = in[i0 * channels + ch];
            const float b = in[i1 * channels + ch];
            out[f * channels + ch] = a + (b - a) * frac;
        }
    }
    return out;
}

// WSOLA time-stretch. speed > 1 = shorter/faster, pitch unchanged.
std::vector<float> timeStretch(const std::vector<float>& in, unsigned channels, double speed)
{
    const size_t inFrames = in.size() / channels;
    if (inFrames == 0) return {};

    const size_t N = 2048;         // grain length (frames)
    const size_t hopOut = N / 2;   // output hop (50% overlap)
    const size_t W = 48;           // search window / overlap correlation length
    const size_t targetFrames = (size_t)std::ceil((double)inFrames / speed);
    const size_t numFrames = targetFrames / hopOut + 2;
    const size_t outAllocFrames = (numFrames - 1) * hopOut + N;

    std::vector<float> out(outAllocFrames * channels, 0.0f);
    std::vector<float> win(N);
    for (size_t i = 0; i < N; ++i) {
        win[i] = 0.5f * (1.0f - std::cos(2.0f * kPi * (float)i / (float)(N - 1)));
    }

    auto sampleAt = [&](std::int64_t frame, unsigned ch) -> float {
        if (frame < 0 || frame >= (std::int64_t)inFrames) return 0.0f;
        return in[(size_t)frame * channels + ch];
    };

    std::int64_t prevStart = 0;
    for (size_t k = 0; k < numFrames; ++k) {
        const double nominalD = (double)k * (double)hopOut * speed;
        const std::int64_t nominal = (std::int64_t)std::llround(nominalD);
        std::int64_t start = nominal;

        if (k > 0) {
            const std::int64_t contStart = prevStart + (std::int64_t)hopOut;
            const std::int64_t lo = std::max<std::int64_t>(0, nominal - (std::int64_t)W);
            const std::int64_t hi = std::min<std::int64_t>(
                (std::int64_t)inFrames - (std::int64_t)W - 1, nominal + (std::int64_t)W);

            float bestScore = -1e30f;
            std::int64_t bestStart = nominal;
            for (std::int64_t cand = lo; cand <= hi; ++cand) {
                float score = 0.0f;
                for (size_t j = 0; j < W; ++j) {
                    float a = 0.0f, b = 0.0f;
                    for (unsigned ch = 0; ch < channels; ++ch) {
                        a += sampleAt(cand + (std::int64_t)j, ch);
                        b += sampleAt(contStart + (std::int64_t)j, ch);
                    }
                    score += a * b;
                }
                if (score > bestScore) {
                    bestScore = score;
                    bestStart = cand;
                }
            }
            start = std::max<std::int64_t>(0, std::min<std::int64_t>((std::int64_t)inFrames - 1, bestStart));
        }

        const size_t outStart = k * hopOut;
        for (size_t i = 0; i < N; ++i) {
            const size_t of = outStart + i;
            if (of >= outAllocFrames) break;
            const float w = win[i];
            for (unsigned ch = 0; ch < channels; ++ch) {
                out[of * channels + ch] += sampleAt(start + (std::int64_t)i, ch) * w;
            }
        }
        prevStart = start;
    }

    const size_t keepFrames = std::min(targetFrames, outAllocFrames);
    out.resize(keepFrames * channels);
    return out;
}

} // namespace

bool isActive(const Params& p)
{
    if (p.eqEnabled) {
        for (int i = 0; i < kBandCount; ++i) {
            if (std::fabs(p.gains[i]) > 0.01f) return true;
        }
    }
    if (std::fabs(p.pitch) > 0.001f) return true;
    if (std::fabs(p.speed - 1.0f) > 0.001f) return true;
    return false;
}

void process(const std::vector<std::int16_t>& in,
             unsigned channels,
             unsigned sampleRate,
             const Params& p,
             std::vector<std::int16_t>& out)
{
    out.clear();
    if (in.empty() || channels == 0 || sampleRate == 0) return;

    std::vector<float> buf(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        buf[i] = (float)in[i] / 32768.0f;
    }

    if (p.eqEnabled) {
        applyEq(buf, channels, sampleRate, p.gains);
    }

    const double pitchFactor = std::pow(2.0, (double)p.pitch / 12.0);
    if (std::fabs(pitchFactor - 1.0) > 1e-4) {
        buf = resample(buf, channels, pitchFactor);
    }

    // After resampling the duration is D / pitchFactor. The wanted final
    // duration is D / speed, so stretch by speed / pitchFactor.
    const double stretch = (double)p.speed / pitchFactor;
    if (std::fabs(stretch - 1.0) > 1e-3 && !buf.empty()) {
        buf = timeStretch(buf, channels, stretch);
    }

    out.resize(buf.size());
    for (size_t i = 0; i < buf.size(); ++i) {
        float v = buf[i] * 32768.0f;
        v = std::max(-32768.0f, std::min(32767.0f, v));
        out[i] = (std::int16_t)std::lround(v);
    }
}

} // namespace audiofx
