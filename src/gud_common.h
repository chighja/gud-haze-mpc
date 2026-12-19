// gud_common.h - small realtime-safe DSP helpers shared by GUDhaze and GUDvoid (BIG1990).
// SPDX-License-Identifier: MIT
#ifndef GUD_COMMON_H
#define GUD_COMMON_H
#include <cmath>
#include <vector>
#include <algorithm>
#include <cstring>
#include <cstdint>
#include "dsp/math.h"

namespace gud {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

inline float wrap01(float p) { p -= std::floor(p); return p; }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float sat(float x) { return std::tanh(x); }
inline float flush(float x) { return std::fabs(x) < 1.0e-20f ? 0.0f : x; }

// one-pole smoother
struct Sm
{
    float v = 0.0f, t = 0.0f, c = 1.0f;
    void time(float ms, float sr) { const float n = ms * 0.001f * sr; c = n <= 1.0f ? 1.0f : 1.0f - std::exp(-1.0f / n); }
    void snap(float x) { v = t = x; }
    float next() { v += c * (t - v); return v; }
};

// one-pole lowpass with settable cutoff
struct LP1
{
    float a = 1.0f, z = 0.0f;
    void set(float hz, float sr) { a = 1.0f - std::exp(-kTwoPi * std::min(hz, sr * 0.45f) / sr); }
    float run(float x) { z += a * (x - z); return z; }
    void reset() { z = 0.0f; }
};
struct HP1
{
    LP1 lp;
    void set(float hz, float sr) { lp.set(hz, sr); }
    float run(float x) { return x - lp.run(x); }
    void reset() { lp.reset(); }
};

struct Rng
{
    uint32_t s = 0x1234567u;
    float bi() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(int32_t)s * (1.0f / 2147483648.0f); }
};

// ring buffer with cubic (Hermite) fractional read. read() is called BEFORE write() for the same sample; d >= 2.
class Delay
{
public:
    void prepare(int maxSamples)
    {
        int n = 16; while (n < maxSamples + 8) n <<= 1;
        buf_.assign((size_t)n, 0.0f); mask_ = n - 1; w_ = 0; max_ = maxSamples;
    }
    void reset() { std::fill(buf_.begin(), buf_.end(), 0.0f); w_ = 0; }
    int maxDelay() const { return max_; }
    void write(float x) { buf_[(size_t)w_] = x; w_ = (w_ + 1) & mask_; }
    float read(float d) const
    {
        if (d < 2.0f) d = 2.0f; else if (d > (float)max_) d = (float)max_;
        const float pos = (float)w_ - d;
        const float fl = std::floor(pos); const float f = pos - fl; const int i = (int)fl;
        const float y0 = buf_[(size_t)((i - 1) & mask_)], y1 = buf_[(size_t)(i & mask_)];
        const float y2 = buf_[(size_t)((i + 1) & mask_)], y3 = buf_[(size_t)((i + 2) & mask_)];
        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }
    float readInt(int d) const { return buf_[(size_t)((w_ - d) & mask_)]; }
private:
    std::vector<float> buf_; int mask_ = 15, w_ = 0, max_ = 0;
};

} // namespace gud
#endif
