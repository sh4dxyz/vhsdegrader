// NATCOM Data Degrader - DSP primitives (no JUCE dependency)
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace natcom
{
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

inline float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf (float a, float b, float t) { return a + (b - a) * t; }
inline float dbToLin (float d) { return std::pow (10.0f, d * 0.05f); }
inline float sanitize (float v) { return std::isfinite (v) ? v : 0.0f; }
inline float softClip (float x)
{
    const float a = std::fabs (x);
    if (a < 0.8f) return x;
    const float s = x < 0 ? -1.0f : 1.0f;
    return s * (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f));
}

//==============================================================================
struct Rng
{
    uint32_t s = 0x9E3779B9u;
    explicit Rng (uint32_t seed = 0x9E3779B9u) : s (seed ? seed : 1u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }
    float bi() { return uni() * 2.0f - 1.0f; }
    float gauss() { return (uni() + uni() + uni() + uni() - 2.0f) * 1.7320508f; }
};

//==============================================================================
struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0; }
    float tick (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void set (float nb0, float nb1, float nb2, float a0, float na1, float na2)
    {
        const float i = 1.0f / a0;
        b0 = nb0 * i; b1 = nb1 * i; b2 = nb2 * i; a1 = na1 * i; a2 = na2 * i;
    }
    void lowpass (float fs, float f, float q = 0.70710678f)
    {
        f = clampf (f, 10.0f, fs * 0.49f);
        const float w = kTwoPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 - c) * 0.5f, 1 - c, (1 - c) * 0.5f, 1 + al, -2 * c, 1 - al);
    }
    void highpass (float fs, float f, float q = 0.70710678f)
    {
        f = clampf (f, 5.0f, fs * 0.49f);
        const float w = kTwoPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set ((1 + c) * 0.5f, -(1 + c), (1 + c) * 0.5f, 1 + al, -2 * c, 1 - al);
    }
    void bandpass (float fs, float f, float q)
    {
        f = clampf (f, 10.0f, fs * 0.49f);
        const float w = kTwoPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set (al, 0, -al, 1 + al, -2 * c, 1 - al);
    }
    void peaking (float fs, float f, float q, float gainDb)
    {
        f = clampf (f, 10.0f, fs * 0.49f);
        const float A = std::pow (10.0f, gainDb / 40.0f);
        const float w = kTwoPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * q);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void lowShelf (float fs, float f, float gainDb, float slope = 1.0f)
    {
        f = clampf (f, 10.0f, fs * 0.49f);
        const float A = std::pow (10.0f, gainDb / 40.0f), w = kTwoPi * f / fs, c = std::cos (w), sq = 2.0f * std::sqrt (A);
        const float al = std::sin (w) * 0.5f * std::sqrt ((A + 1.0f / A) * (1.0f / slope - 1.0f) + 2.0f);
        set (A * ((A + 1) - (A - 1) * c + sq * al), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - sq * al),
             (A + 1) + (A - 1) * c + sq * al, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - sq * al);
    }
    void highShelf (float fs, float f, float gainDb, float slope = 1.0f)
    {
        f = clampf (f, 10.0f, fs * 0.49f);
        const float A = std::pow (10.0f, gainDb / 40.0f), w = kTwoPi * f / fs, c = std::cos (w), sq = 2.0f * std::sqrt (A);
        const float al = std::sin (w) * 0.5f * std::sqrt ((A + 1.0f / A) * (1.0f / slope - 1.0f) + 2.0f);
        set (A * ((A + 1) + (A - 1) * c + sq * al), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - sq * al),
             (A + 1) - (A - 1) * c + sq * al, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - sq * al);
    }
    // magnitude response (for UI)
    float magnitude (float fs, float f) const
    {
        const float w = kTwoPi * f / fs;
        const std::complex<float> z1c = std::polar (1.0f, -w), z2c = std::polar (1.0f, -2 * w);
        const auto num = b0 + b1 * z1c + b2 * z2c;
        const auto den = 1.0f + a1 * z1c + a2 * z2c;
        return std::abs (num / den);
    }
};

// Linear-phase high-pass: x (delayed) minus three cascaded moving averages (a linear-phase low-pass). O(1) per sample.
// About 12 dB/oct below the corner, no phase rotation (the music keeps its waveform, as on the original).
struct LinHp
{
    int N = 1, D = 0; std::vector<float> b1, b2, b3, dl; int p = 0, dp = 0; double s1 = 0, s2 = 0, s3 = 0;
    static float ma3 (float f, float fs, int n) { if (f <= 0) return 1.0f; const double w = kPi * f / fs; const double h = std::sin (n * w) / (n * std::sin (w)); return (float) (h * h * h); }
    void design (float fs, float corner)
    {
        int n = 3; while (n < 20001 && ma3 (corner, fs, n) > 0.293f) n += 2;   // 1 - H = 0.707 at the corner
        N = n; D = 3 * (N - 1) / 2;
        b1.assign ((size_t) N, 0.0f); b2 = b1; b3 = b1; dl.assign ((size_t) D + 1, 0.0f); reset();
    }
    void reset() { std::fill (b1.begin(), b1.end(), 0.0f); std::fill (b2.begin(), b2.end(), 0.0f); std::fill (b3.begin(), b3.end(), 0.0f); std::fill (dl.begin(), dl.end(), 0.0f); p = dp = 0; s1 = s2 = s3 = 0; }
    int delay() const { return D; }
    float tick (float x, float amount = 1.0f)   // amount 0 = pure delay (same latency), 1 = full high-pass
    {
        s1 += x - b1[(size_t) p]; b1[(size_t) p] = x; const float y1 = (float) (s1 / N);
        s2 += y1 - b2[(size_t) p]; b2[(size_t) p] = y1; const float y2 = (float) (s2 / N);
        s3 += y2 - b3[(size_t) p]; b3[(size_t) p] = y2; const float y3 = (float) (s3 / N);
        if (++p >= N) { p = 0; s1 = s2 = s3 = 0; for (int k = 0; k < N; ++k) { s1 += b1[(size_t) k]; s2 += b2[(size_t) k]; s3 += b3[(size_t) k]; } }   // kill float drift
        dl[(size_t) dp] = x; dp = (dp + 1) % (D + 1); const float xd = dl[(size_t) dp];
        return xd - amount * y3;
    }
};

// N cascaded biquads (steep filters)
template <int N>
struct Cascade
{
    std::array<Biquad, N> f;
    void reset() { for (auto& b : f) b.reset(); }
    float tick (float x) { for (auto& b : f) x = b.tick (x); return x; }
    void lowpass (float fs, float fc)
    {
        // Butterworth-ish Q distribution for 2N-order
        for (int i = 0; i < N; ++i)
        {
            const float q = 1.0f / (2.0f * std::cos ((2 * i + 1) * kPi / (4.0f * N)));
            f[(size_t) i].lowpass (fs, fc, q);
        }
    }
    void highpass (float fs, float fc)
    {
        for (int i = 0; i < N; ++i)
        {
            const float q = 1.0f / (2.0f * std::cos ((2 * i + 1) * kPi / (4.0f * N)));
            f[(size_t) i].highpass (fs, fc, q);
        }
    }
    float magnitude (float fs, float fr) const { float m = 1; for (auto& b : f) m *= b.magnitude (fs, fr); return m; }
};

// Linkwitz-Riley 4th order low-pass
struct LR4
{
    Biquad a, b;
    void reset() { a.reset(); b.reset(); }
    void set (float fs, float f) { a.lowpass (fs, f); b.lowpass (fs, f); }
    float tick (float x) { return b.tick (a.tick (x)); }
};

struct OnePole
{
    float z = 0, a = 0;
    void setCutoff (float fs, float f) { a = 1.0f - std::exp (-kTwoPi * clampf (f, 1.0f, fs * 0.49f) / fs); }
    float lp (float x) { z += a * (x - z); return z; }
    float hp (float x) { z += a * (x - z); return x - z; }
    void reset() { z = 0; }
};

//==============================================================================
// Simple circular delay line with linear interpolation
struct DelayLine
{
    std::vector<float> buf;
    int w = 0, mask = 0;
    void init (int minSize)
    {
        int n = 1; while (n < minSize + 4) n <<= 1;
        buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0;
    }
    void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
    float read (float d) const
    {
        const float rp = (float) w - 1.0f - d;
        const float fl = std::floor (rp);
        const int i0 = ((int) fl) & mask;
        const float fr = rp - fl;
        return buf[(size_t) i0] + (buf[(size_t) ((i0 + 1) & mask)] - buf[(size_t) i0]) * fr;
    }
    float readInt (int d) const { return buf[(size_t) ((w - 1 - d) & mask)]; }
    void clear() { std::fill (buf.begin(), buf.end(), 0.0f); }
};

//==============================================================================
// Radix-2 FFT (in-place, complex float arrays)
struct FFT
{
    int n = 0, logn = 0;
    std::vector<float> cs, sn;
    std::vector<int> rev;
    void init (int size)
    {
        n = size; logn = 0; while ((1 << logn) < n) ++logn;
        cs.resize ((size_t) n / 2); sn.resize ((size_t) n / 2); rev.resize ((size_t) n);
        for (int i = 0; i < n / 2; ++i) { cs[(size_t) i] = std::cos (kTwoPi * i / n); sn[(size_t) i] = -std::sin (kTwoPi * i / n); }
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < logn; ++b) if (i & (1 << b)) r |= 1 << (logn - 1 - b); rev[(size_t) i] = r; }
    }
    void run (float* re, float* im, bool inverse) const
    {
        for (int i = 0; i < n; ++i) { const int j = rev[(size_t) i]; if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); } }
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len >> 1, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int j = 0; j < half; ++j)
                {
                    const float wr = cs[(size_t) (j * step)], wi = inverse ? -sn[(size_t) (j * step)] : sn[(size_t) (j * step)];
                    const int a = i + j, b = a + half;
                    const float tr = re[b] * wr - im[b] * wi, ti = re[b] * wi + im[b] * wr;
                    re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
                }
        }
        if (inverse) { const float s = 1.0f / (float) n; for (int i = 0; i < n; ++i) { re[i] *= s; im[i] *= s; } }
    }
};

//==============================================================================
// Linear-phase windowed-sinc low-pass (steep 'brickwall' used when converting back from a low codec rate)
struct Fir
{
    std::vector<float> taps, buf; int n = 0, pos = 0;
    void design (float fs, float fc, int length)
    {
        n = length | 1; taps.assign ((size_t) n, 0.0f); buf.assign ((size_t) n * 2, 0.0f); pos = 0;
        const float wc = kTwoPi * clampf (fc, 10.0f, fs * 0.49f) / fs; double sum = 0;
        for (int i = 0; i < n; ++i)
        {
            const float m = (float) i - (float) (n - 1) * 0.5f;
            const float sinc = std::fabs (m) < 1.0e-6f ? wc / kPi : std::sin (wc * m) / (kPi * m);
            const float x = (float) i / (float) (n - 1);
            const float w = 0.35875f - 0.48829f * std::cos (kTwoPi * x) + 0.14128f * std::cos (2 * kTwoPi * x) - 0.01168f * std::cos (3 * kTwoPi * x);   // Blackman-Harris
            taps[(size_t) i] = sinc * w; sum += taps[(size_t) i];
        }
        for (auto& t : taps) t = (float) ((double) t / sum);
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); pos = 0; }
    float tick (float x)
    {
        buf[(size_t) pos] = x; buf[(size_t) (pos + n)] = x;
        const float* b = &buf[(size_t) pos + 1];   // oldest..newest = b[0..n-1]
        float acc = 0; for (int i = 0; i < n; ++i) acc += taps[(size_t) i] * b[i];
        if (++pos >= n) pos = 0;
        return acc;
    }
    int delay() const { return (n - 1) / 2; }
};

//==============================================================================
// Hilbert transformer (FIR, odd length NT, delay (NT-1)/2)
template <int NT>
struct HilbertT
{
    static constexpr int N = NT, D = (NT - 1) / 2;
    float taps[N] {};
    float hist[N] {};
    int pos = 0;
    HilbertT()
    {
        for (int i = 0; i < N; ++i)
        {
            const int k = i - D;
            float h = 0.0f;
            if (k & 1) h = 2.0f / (kPi * (float) k);
            const float x = (float) i / (float) (N - 1);
            const float w = 0.42f - 0.5f * std::cos (kTwoPi * x) + 0.08f * std::cos (2.0f * kTwoPi * x);   // Blackman
            taps[i] = h * w;
        }
    }
    void reset() { std::fill (std::begin (hist), std::end (hist), 0.0f); pos = 0; }
    // returns Q (Hilbert), I is x delayed by D samples
    void tick (float x, float& i, float& q)
    {
        hist[pos] = x;
        float acc = 0.0f;
        int idx = pos;
        for (int k = 0; k < N; ++k) { acc += taps[k] * hist[idx]; idx = idx == 0 ? N - 1 : idx - 1; }
        int di = pos - D; if (di < 0) di += N;
        i = hist[di]; q = acc;
        pos = (pos + 1) % N;
    }
};
using Hilbert = HilbertT<31>;
using HilbertLong = HilbertT<127>;
} // namespace natcom
