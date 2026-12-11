// NATCOM Data Degrader - historical codec emulations with real bit-level error injection
#pragma once
#include <atomic>
#include "Primitives.h"
#include "RefCodecs.h"

namespace natcom
{
//==============================================================================
// Bit error injector: every codec asks it for an XOR mask over the bits it just produced.
struct ErrorModel
{
    float ber = 0.0f;
    Rng rng { 12345u };
    uint64_t bitsTotal = 0, bitsFlipped = 0;
    uint32_t mask (int nbits)
    {
        bitsTotal += (uint64_t) nbits;
        if (ber <= 1.0e-9f) return 0;
        uint32_t m = 0;
        for (int i = 0; i < nbits; ++i)
            if (rng.uni() < ber) { m |= 1u << i; ++bitsFlipped; }
        return m;
    }
    // packet-level: returns true if the packet is lost
    bool packetLost (int nbits, float scale)
    {
        bitsTotal += (uint64_t) nbits;
        const bool lost = rng.uni() < clampf (ber * scale, 0.0f, 0.95f);
        if (lost) bitsFlipped += (uint64_t) (nbits / 8);
        return lost;
    }
};

enum CodecId
{
    kAuto = 0, kLpc10, kG726, kCvsd, kSpeakSpell, kSam, kOki, kMuLaw, kSp1200, kFaxT4, kRa144, kCdPcm, kGsm, kMp3, kVoip,
    kNumCodecs
};

struct Codec
{
    virtual ~Codec() = default;
    virtual void prepare (float /*codecRate*/) {}
    virtual void reset() {}
    virtual float tick (float x, ErrorModel& em) = 0;
    virtual int latency() const { return 0; }          // in codec samples
    virtual void setSource (int /*sourceIdx*/) {}
    virtual void setBits (int /*bits*/) {}
};

//==============================================================================
struct Pcm16 : Codec
{
    float tick (float x, ErrorModel& em) override
    {
        int v = (int) std::lrintf (clampf (x, -1.0f, 1.0f) * 32767.0f);
        uint16_t u = (uint16_t) (v & 0xFFFF);
        u ^= (uint16_t) em.mask (16);
        return (float) (int16_t) u * (1.0f / 32768.0f);
    }
};

//==============================================================================
struct MuLaw : Codec
{
    static uint8_t encode (int16_t pcm)
    {
        const int BIAS = 0x84, CLIP = 32635;
        int sign = (pcm >> 8) & 0x80;
        int v = pcm; if (sign) v = -v; if (v > CLIP) v = CLIP;
        v += BIAS;
        int exponent = 7;
        for (int mask = 0x4000; (v & mask) == 0 && exponent > 0; --exponent, mask >>= 1) {}
        const int mant = (v >> (exponent + 3)) & 0x0F;
        return (uint8_t) ~(sign | (exponent << 4) | mant);
    }
    static int16_t decode (uint8_t u)
    {
        u = (uint8_t) ~u;
        const int sign = u & 0x80, exponent = (u >> 4) & 7, mant = u & 15;
        int s = ((mant << 3) + 0x84) << exponent;
        s -= 0x84;
        return (int16_t) (sign ? -s : s);
    }
    float tick (float x, ErrorModel& em) override
    {
        uint8_t c = encode ((int16_t) std::lrintf (clampf (x, -1.0f, 1.0f) * 32000.0f));
        c ^= (uint8_t) em.mask (8);
        return (float) decode (c) / 32000.0f;
    }
};

//==============================================================================
// Generalised G.726-style ADPCM, 2..5 bits. Encoder and decoder keep separate state
// so that bit errors make them diverge (and slowly re-converge) like the real thing.
struct Adpcm : Codec
{
    struct State { float pred = 0.0f, step = 0.02f; };
    State enc, dec;
    int bits = 4;
    void setBits (int b) override { bits = (int) clampf ((float) b, 2.0f, 5.0f); }
    void reset() override { enc = {}; dec = {}; }
    static void update (State& s, int code, int nmag)
    {
        const int mag = code & (nmag - 1);
        const float r = nmag > 1 ? (float) mag / (float) (nmag - 1) : 0.0f;
        float delta = ((float) mag + 0.5f) * s.step;
        if (code & nmag) delta = -delta;
        s.pred = s.pred * 0.985f + delta;
        s.pred = clampf (s.pred, -1.5f, 1.5f);
        s.step *= 0.84f + 0.95f * r * r;
        s.step += (0.004f - s.step) * 0.004f;   // leakage: encoder/decoder re-converge after bit errors (as in G.726)
        s.step = clampf (s.step, 3.0e-4f, 0.45f);
    }
    float tick (float x, ErrorModel& em) override
    {
        const int nmag = 1 << (bits - 1);
        const float diff = x - enc.pred;
        int mag = (int) std::floor (std::fabs (diff) / enc.step);
        mag = std::min (mag, nmag - 1);
        int code = mag | (diff < 0 ? nmag : 0);
        update (enc, code, nmag);
        code ^= (int) em.mask (bits);
        update (dec, code, nmag);
        return dec.pred;
    }
};

//==============================================================================
// IMA/OKI-style 4-bit ADPCM (MSM5205 flavour)
struct OkiAdpcm : Codec
{
    struct State { int pred = 0, idx = 0; };
    State enc, dec;
    static int stepOf (int i)
    {
        static const int t[49] = { 16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552 };
        return t[i];
    }
    static void apply (State& s, int code)
    {
        const int step = stepOf (s.idx);
        int vp = step >> 3;
        if (code & 4) vp += step;
        if (code & 2) vp += step >> 1;
        if (code & 1) vp += step >> 2;
        s.pred += (code & 8) ? -vp : vp;
        s.pred = std::max (-2048, std::min (2047, s.pred));
        static const int adj[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };
        s.idx = std::max (0, std::min (48, s.idx + adj[code & 7]));
    }
    void reset() override { enc = {}; dec = {}; }
    float tick (float x, ErrorModel& em) override
    {
        int diff = (int) std::lrintf (clampf (x, -1.0f, 1.0f) * 2047.0f) - enc.pred;
        int code = 0;
        if (diff < 0) { code = 8; diff = -diff; }
        int step = stepOf (enc.idx);
        if (diff >= step) { code |= 4; diff -= step; }
        if (diff >= (step >> 1)) { code |= 2; diff -= step >> 1; }
        if (diff >= (step >> 2)) { code |= 1; }
        apply (enc, code);
        code ^= (int) em.mask (4);
        apply (dec, code);
        return (float) dec.pred / 2047.0f;
    }
};

//==============================================================================
// CVSD: 1-bit continuously variable slope delta. Runs at 2x the codec rate internally.
struct Cvsd : Codec
{
    struct State { float ref = 0.0f, step = 0.004f; int hist = 0; };
    State enc, dec;
    float prevIn = 0.0f, lpOut = 0.0f;
    void reset() override { enc = {}; dec = {}; prevIn = lpOut = 0; }
    static void apply (State& s, int bit)
    {
        s.hist = ((s.hist << 1) | bit) & 7;
        s.ref = s.ref * 0.995f + (bit ? s.step : -s.step);
        if (s.hist == 7 || s.hist == 0) s.step = std::min (0.12f, s.step * 1.12f + 0.0005f);
        else s.step = std::max (0.006f, s.step * 0.965f);
    }
    float sub (float x, ErrorModel& em)
    {
        int bit = x > enc.ref ? 1 : 0;
        apply (enc, bit);
        bit ^= (int) em.mask (1);
        apply (dec, bit);
        return dec.ref;
    }
    float tick (float x, ErrorModel& em) override
    {
        const float mid = 0.5f * (prevIn + x);
        prevIn = x;
        const float a = sub (mid, em), b = sub (x, em);
        const float y = 0.5f * (a + b);
        lpOut += 0.7f * (y - lpOut);
        return lpOut;
    }
};

//==============================================================================
// Linear predictive helpers
inline void levinson (const float* r, int order, float* a, float* k, float& err)
{
    float tmp[24];
    for (int i = 0; i <= order; ++i) a[i] = 0.0f;
    a[0] = 1.0f; err = r[0];
    for (int i = 1; i <= order; ++i)
    {
        float acc = r[i];
        for (int j = 1; j < i; ++j) acc += a[j] * r[i - j];
        float ki = err > 1.0e-12f ? -acc / err : 0.0f;
        ki = clampf (ki, -0.985f, 0.985f);
        k[i] = ki;
        for (int j = 1; j < i; ++j) tmp[j] = a[j] + ki * a[i - j];
        for (int j = 1; j < i; ++j) a[j] = tmp[j];
        a[i] = ki;
        err *= (1.0f - ki * ki);
    }
}
inline void stepUp (const float* k, int order, float* a)
{
    float tmp[24];
    for (int i = 0; i <= order; ++i) a[i] = 0.0f;
    a[0] = 1.0f;
    for (int i = 1; i <= order; ++i)
    {
        for (int j = 1; j < i; ++j) tmp[j] = a[j] + k[i] * a[i - j];
        for (int j = 1; j < i; ++j) a[j] = tmp[j];
        a[i] = k[i];
    }
}

//==============================================================================
// LPC vocoder family: LPC-10 (FS-1015), Speak&Spell (TMS5220-like), SAM (singing formant)
struct LpcVocoder : Codec
{
    enum Mode { Lpc10, SpeakSpell, Sam };
    static constexpr int ORDER = 10, MAXN = 1300;
    Mode mode;
    int N = 180, pos = 0, source = 5;
    float fs = 8000.0f;
    std::vector<float> in, outq, next;
    float prevK[ORDER + 1] {}, prevScale = 0.0f, phase = 0.0f, prevPeriod = 80.0f;
    float yhist[ORDER + 1] {};
    Rng rng { 777u };

    explicit LpcVocoder (Mode m) : mode (m) { in.assign (MAXN, 0.0f); outq.assign (MAXN, 0.0f); next.assign (MAXN, 0.0f); }
    void prepare (float codecRate) override
    {
        fs = codecRate; N = std::min (MAXN, std::max (60, (int) std::lrintf (0.0225f * fs)));
        reset();
    }
    void reset() override
    {
        pos = 0; prevScale = 0; phase = 0;
        std::fill (in.begin(), in.end(), 0.0f); std::fill (outq.begin(), outq.end(), 0.0f);
        for (auto& v : prevK) v = 0.0f;
        for (auto& v : yhist) v = 0.0f;
    }
    int latency() const override { return N; }
    void setSource (int s) override { source = s; }

    float tick (float x, ErrorModel& em) override
    {
        in[(size_t) pos] = x;
        const float y = outq[(size_t) pos];
        if (++pos >= N) { frame (em); pos = 0; }
        return y;
    }

    static int quantAsin (float k, int bits)
    {
        const int levels = (1 << bits) - 1;
        const float s = std::asin (clampf (k, -0.985f, 0.985f)) / (kPi * 0.5f);
        return (int) std::lrintf ((s * 0.5f + 0.5f) * (float) levels);
    }
    static float dequantAsin (int q, int bits)
    {
        const int levels = (1 << bits) - 1;
        q = std::max (0, std::min (levels, q));
        return clampf (std::sin (((float) q / (float) levels - 0.5f) * 2.0f * kPi * 0.5f), -0.985f, 0.985f);
    }

    void frame (ErrorModel& em)
    {
        // ---- analysis
        static const int kBits[ORDER] = { 5, 5, 5, 5, 4, 4, 4, 4, 3, 2 };
        const int nBitsCoefs = (mode == SpeakSpell) ? 4 : 0;
        std::vector<float>& w = next; // reuse as temp window
        float r[ORDER + 1];
        for (int i = 0; i < N; ++i) w[(size_t) i] = in[(size_t) i] * (0.54f - 0.46f * std::cos (kTwoPi * i / (N - 1)));
        for (int l = 0; l <= ORDER; ++l) { float a = 0; for (int i = l; i < N; ++i) a += w[(size_t) i] * w[(size_t) (i - l)]; r[l] = a; }
        float energy = 0; for (int i = 0; i < N; ++i) energy += in[(size_t) i] * in[(size_t) i];
        const float rms = std::sqrt (energy / (float) N);
        float a[ORDER + 1], k[ORDER + 1] {}, e = 0;
        r[0] = r[0] * 1.0001f + 1.0e-9f;
        levinson (r, ORDER, a, k, e);

        // pitch via normalised autocorrelation
        const int minLag = std::max (8, (int) (fs / (source == 2 ? 130.0f : 400.0f)));
        const int maxLag = std::min (N - 8, (int) (fs / (source == 2 ? 28.0f : 55.0f)));
        float best = 0, e0 = 1.0e-9f;
        for (int i = 0; i < N; ++i) e0 += in[(size_t) i] * in[(size_t) i];
        int bestLag = 0;
        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            float c = 0, e1 = 1.0e-9f;
            for (int i = lag; i < N; ++i) { c += in[(size_t) i] * in[(size_t) (i - lag)]; e1 += in[(size_t) (i - lag)] * in[(size_t) (i - lag)]; }
            const float nc = c / std::sqrt (e0 * e1);
            if (nc > best) { best = nc; bestLag = lag; }
        }
        const float thr = source == 1 ? 0.62f : (source == 0 ? 0.30f : 0.40f);
        bool voiced = best > thr && bestLag > 0;
        float period = voiced ? (float) bestLag : prevPeriod;

        // ---- quantise (with bit errors applied on the integer fields)
        int kq[ORDER];
        for (int i = 0; i < ORDER; ++i)
        {
            const int b = nBitsCoefs ? std::min (kBits[i], nBitsCoefs + (i < 2 ? 1 : 0)) : kBits[i];
            int q = quantAsin (k[i + 1], b);
            q ^= (int) em.mask (b);
            kq[i] = (int) (dequantAsin (q, b) * 1000.0f);
        }
        int gq = (int) std::lrintf (clampf ((20.0f * std::log10 (rms + 1.0e-6f) + 66.0f) / 66.0f, 0.0f, 1.0f) * 31.0f);
        gq ^= (int) em.mask (5);
        gq = std::max (0, std::min (31, gq));
        const float gain = std::pow (10.0f, ((float) gq / 31.0f * 66.0f - 66.0f) / 20.0f) * (gq == 0 ? 0.0f : 1.0f);

        int vq = voiced ? 1 : 0; vq ^= (int) em.mask (1); voiced = vq != 0;
        float freq = fs / period;
        if (mode == SpeakSpell) freq = 105.0f + 0.15f * (freq - 105.0f);            // nearly monotone toy voice
        if (mode == Sam)
        {
            const float midi = std::round (69.0f + 12.0f * std::log2 (std::max (30.0f, freq) / 440.0f));
            freq = 440.0f * std::pow (2.0f, (midi - 69.0f) / 12.0f);
        }
        // pitch field: 7 bits log scale with bit errors
        {
            const float lo = 30.0f, hi = 700.0f;
            int pq = (int) std::lrintf (std::log2 (clampf (freq, lo, hi) / lo) / std::log2 (hi / lo) * 127.0f);
            pq ^= (int) em.mask (7);
            pq = std::max (0, std::min (127, pq));
            freq = lo * std::pow (hi / lo, (float) pq / 127.0f);
        }

        // ---- synthesis into 'next'
        float kcur[ORDER + 1];
        for (int i = 0; i < ORDER; ++i) kcur[i + 1] = (float) kq[i] * 0.001f;
        const int nSub = 4, subLen = N / nSub;
        const float inc = freq / fs;
        float ss = 0.0f;
        for (int s = 0; s < nSub; ++s)
        {
            float ki[ORDER + 1], ai[ORDER + 1];
            const float t = (float) (s + 1) / (float) nSub;
            for (int i = 1; i <= ORDER; ++i) ki[i] = lerpf (prevK[i], kcur[i], t);
            stepUp (ki, ORDER, ai);
            const int s0 = s * subLen, s1 = (s == nSub - 1) ? N : s0 + subLen;
            for (int n = s0; n < s1; ++n)
            {
                float exc;
                if (voiced)
                {
                    phase += inc;
                    float pulse = 0.0f;
                    if (phase >= 1.0f) { phase -= 1.0f; pulse = 1.0f; }
                    exc = pulse * std::sqrt (1.0f / std::max (inc, 0.003f)) * 0.9f + rng.gauss() * 0.03f;
                }
                else exc = rng.gauss();
                float yv = exc;
                for (int j = 1; j <= ORDER; ++j) yv -= ai[j] * yhist[j - 1];
                yv = clampf (yv, -1.0e4f, 1.0e4f);
                for (int j = ORDER - 1; j > 0; --j) yhist[j] = yhist[j - 1];
                yhist[0] = yv;
                next[(size_t) n] = yv; ss += yv * yv;
            }
        }
        const float scale = std::min (30.0f, gain * std::sqrt ((float) N / (ss + 1.0e-9f)));
        for (int n = 0; n < N; ++n)
        {
            const float t = (float) n / (float) N;
            next[(size_t) n] *= lerpf (prevScale, scale, std::min (1.0f, t * 4.0f));
        }
        prevScale = scale;
        for (int i = 1; i <= ORDER; ++i) prevK[i] = kcur[i];
        prevPeriod = period;
        for (int n = 0; n < N; ++n) outq[(size_t) n] = next[(size_t) n];
        if (mode == Sam)  // formant emphasis: gentle two-pole resonators for the 'singing' character
        {
            float z1 = 0, z2 = 0;
            for (int n = 0; n < N; ++n) { const float x0 = outq[(size_t) n]; const float y0 = x0 + 1.2f * z1 - 0.62f * z2; z2 = z1; z1 = y0; outq[(size_t) n] = 0.55f * y0 + 0.45f * x0; }
        }
    }
};

//==============================================================================
// Residual-excited LPC (GSM full-rate / RealAudio-flavoured): RPE excitation with bit-level errors
struct RpeLpc : Codec
{
    static constexpr int MAXN = 1300, MAXO = 12;
    int order, frameMs10, decim, resBits, coefBits;
    float fs = 8000.0f, outScale;
    int N = 160, sub = 40, pos = 0;
    std::vector<float> in, outq, xhist, exc;
    float prevK[MAXO + 1] {}, yhist[MAXO] {};
    Biquad eq;   // measured on the original STREAM render: a little less low-mid than the bare RPE-LPC synthesis

    RpeLpc (int ord, int frameMsTimes10, int dec, int rbits, int cbits, float gainComp)
        : order (ord), frameMs10 (frameMsTimes10), decim (dec), resBits (rbits), coefBits (cbits), outScale (gainComp)
    { in.assign (MAXN, 0); outq.assign (MAXN, 0); xhist.assign (MAXN + MAXO, 0); exc.assign (MAXN, 0); }
    void prepare (float codecRate) override
    {
        fs = codecRate;
        eq.peaking (fs, 900.0f, 0.5f, -3.0f);
        N = std::min (MAXN, std::max (80, (int) std::lrintf ((float) frameMs10 * 0.0001f * fs)));
        sub = std::max (decim * 4, N / 4); reset();
    }
    void reset() override
    {
        pos = 0;
        std::fill (in.begin(), in.end(), 0.0f); std::fill (outq.begin(), outq.end(), 0.0f);
        std::fill (xhist.begin(), xhist.end(), 0.0f);
        for (auto& v : prevK) v = 0; for (auto& v : yhist) v = 0; eq.reset();
    }
    int latency() const override { return N; }
    float tick (float x, ErrorModel& em) override
    {
        in[(size_t) pos] = x;
        const float y = outq[(size_t) pos];
        if (++pos >= N) { frame (em); pos = 0; }
        return y;
    }
    void frame (ErrorModel& em)
    {
        float r[MAXO + 1], a[MAXO + 1], k[MAXO + 1] {}, e;
        std::vector<float> w ((size_t) N);
        for (int i = 0; i < N; ++i) w[(size_t) i] = in[(size_t) i] * (0.54f - 0.46f * std::cos (kTwoPi * i / (N - 1)));
        for (int l = 0; l <= order; ++l) { float s = 0; for (int i = l; i < N; ++i) s += w[(size_t) i] * w[(size_t) (i - l)]; r[l] = s; }
        r[0] = r[0] * 1.0001f + 1.0e-9f;
        levinson (r, order, a, k, e);
        float kq[MAXO + 1];
        for (int i = 1; i <= order; ++i)
        {
            int q = LpcVocoder::quantAsin (k[i], coefBits);
            q ^= (int) em.mask (coefBits);
            kq[i] = LpcVocoder::dequantAsin (q, coefBits);
        }
        const int nSub = N / sub;
        std::vector<float> res ((size_t) sub);
        std::vector<float> synthOut ((size_t) N);
        for (int s = 0; s < nSub; ++s)
        {
            float ki[MAXO + 1], ai[MAXO + 1];
            const float t = (float) (s + 1) / (float) nSub;
            for (int i = 1; i <= order; ++i) ki[i] = lerpf (prevK[i], kq[i], t);
            stepUp (ki, order, ai);
            const int s0 = s * sub;
            // open-loop residual of the input through the (quantised) analysis filter
            for (int n = 0; n < sub; ++n)
            {
                float v = in[(size_t) (s0 + n)];
                for (int j = 1; j <= order; ++j)
                {
                    const int idx = s0 + n - j;
                    v += ai[j] * (idx >= 0 ? in[(size_t) idx] : xhist[(size_t) (MAXO + idx)]);
                }
                res[(size_t) n] = v;
            }
            // choose best RPE grid
            int bestM = 0; float bestE = -1;
            for (int m = 0; m < decim; ++m) { float en = 0; for (int n = m; n < sub; n += decim) en += res[(size_t) n] * res[(size_t) n]; if (en > bestE) { bestE = en; bestM = m; } }
            float xmax = 1.0e-6f;
            for (int n = bestM; n < sub; n += decim) xmax = std::max (xmax, std::fabs (res[(size_t) n]));
            int xq = (int) std::lrintf (clampf (4.2f * std::log2 (xmax / 1.0e-4f), 0.0f, 63.0f));
            xq ^= (int) em.mask (6);
            xq = std::max (0, std::min (63, xq));
            const float xmaxq = 1.0e-4f * std::pow (2.0f, (float) xq / 4.2f);
            int mq = bestM; if (decim > 1) { mq ^= (int) em.mask (2); mq %= decim; }
            std::fill (exc.begin(), exc.begin() + sub, 0.0f);
            const int levels = 1 << resBits;
            for (int n = bestM, j = 0; n < sub; n += decim, ++j)
            {
                int q = (int) std::floor ((clampf (res[(size_t) n] / xmax, -0.999f, 0.999f) * 0.5f + 0.5f) * (float) levels);
                q = std::max (0, std::min (levels - 1, q));
                q ^= (int) em.mask (resBits);
                q = std::max (0, std::min (levels - 1, q));
                const float v = ((((float) q + 0.5f) / (float) levels) * 2.0f - 1.0f) * xmaxq;
                const int pp = (mq + j * decim);
                if (pp < sub) exc[(size_t) pp] = v;
            }
            for (int n = 0; n < sub; ++n)
            {
                float yv = exc[(size_t) n] * outScale;
                for (int j = 1; j <= order; ++j) yv -= ai[j] * yhist[j - 1];
                yv = clampf (yv, -8.0f, 8.0f);
                for (int j = order - 1; j > 0; --j) yhist[j] = yhist[j - 1];
                yhist[0] = yv;
                synthOut[(size_t) (s0 + n)] = yv;
            }
        }
        for (int i = 1; i <= order; ++i) prevK[i] = kq[i];
        // keep input history for next frame's inverse filter
        for (int j = 0; j < MAXO; ++j) { const int idx = N - MAXO + j; xhist[(size_t) j] = idx >= 0 ? in[(size_t) idx] : 0.0f; }
        for (int n = 0; n < nSub * sub; ++n) outq[(size_t) n] = eq.tick (synthOut[(size_t) n]);
        for (int n = nSub * sub; n < N; ++n) outq[(size_t) n] = 0.0f;
    }
};

//==============================================================================
// Granular time scrambler: Hann grains of G samples (hop G/2, constant sum), each one read at its own random offset in [-D, +D].
// Measured on the original's FAX and TAPE renders: the waveform stays coherent only over a few ms, with the delay jumping by up to
// +-25 ms from one grain to the next, independently on each channel; the spectrum is kept (incoherent overlap costs ~1.2 dB).
struct Scrambler
{
    std::vector<float> ring; int mask = 0, w = 0, G = 64, H = 32, D = 0, phase = 0, offA = 0, offB = 0, Hmax = 32, pendingH = 0;
    Rng rng { 777u }; uint32_t seed = 777u;
    bool badA = false, badB = false; float env = 0.0f, hashGain = 2.2f, hashLp = 0.0f;
    void prepare (float fs, float grainMs, float spreadMs, uint32_t sd)
    {
        H = std::max (4, (int) (grainMs * 0.0005f * fs)); G = 2 * H; Hmax = H; pendingH = 0; D = std::max (0, (int) (spreadMs * 0.001f * fs));
        int n = 1; while (n < 2 * D + G + 8) n <<= 1;
        ring.assign ((size_t) n, 0.0f); mask = n - 1; seed = sd; reset();
    }
    void reset() { std::fill (ring.begin(), ring.end(), 0.0f); w = 0; phase = 0; offA = offB = 0; badA = badB = false; env = 0.0f; rng.s = seed; }
    int latency() const { return D; }
    void setSpread (float fs, float spreadMs) { D = std::min ((int) (spreadMs * 0.001f * fs), (int) (ring.size() - (size_t) G - 8) / 2); }
    // shorter grains (never longer than prepared): taken at the next grain boundary, no allocation
    void setGrainMs (float fs, float grainMs) { const int h = std::max (4, std::min (Hmax, (int) (grainMs * 0.0005f * fs))); if (h != H) pendingH = h; }
    // lineErr: called once per grain, returns true when that grain ("scan line") is hit by errors
    template <typename ErrFn> float tick (float x, ErrFn lineErr)
    {
        ring[(size_t) (w & mask)] = x;
        const float a = std::fabs (x); env += (a > env ? 0.02f : 0.0005f) * (a - env);
        if (phase == 0 && pendingH > 0) { H = pendingH; G = 2 * H; pendingH = 0; }
        if (phase == 0) { offA = D > 0 ? (int) (rng.uni() * (float) (2 * D + 1)) - D : 0; badA = lineErr(); }
        if (phase == H) { offB = D > 0 ? (int) (rng.uni() * (float) (2 * D + 1)) - D : 0; badB = lineErr(); }
        const int pb = (phase + H) % G;
        const float wA = 0.5f - 0.5f * std::cos (kTwoPi * (float) phase / (float) G), wB = 0.5f - 0.5f * std::cos (kTwoPi * (float) pb / (float) G);
        float sA = ring[(size_t) ((w - D - offA) & mask)], sB = ring[(size_t) ((w - D - offB) & mask)];
        if (badA || badB)
        {   // a corrupted line decodes to loud hash: softened white noise over what is left of the line (measured: lows kept, top end ~6 dB down)
            hashLp += 0.45f * (rng.bi() - hashLp);
            const float h = hashLp * 1.9f * env * hashGain;
            if (badA) sA = sA * 0.8f + h;
            if (badB) sB = sB * 0.8f + h;
        }
        ++w; if (++phase >= G) phase = 0;
        return sA * wA + sB * wB;
    }
};

//==============================================================================
// FAX: the audio is sent as scan lines; each line lands with its own timing error (see Scrambler). Bit errors wreck whole lines.
struct FaxT4 : Codec
{
    Scrambler sc;
    static uint32_t nextSeed() { static std::atomic<uint32_t> n { 0x51A7u }; return n.fetch_add (0x9E37u); }
    float rate = 24000.0f;
    FaxT4() { sc.prepare (rate, 32.0f, 25.0f, nextSeed()); }
    void prepare (float codecRate) override { rate = codecRate; sc.prepare (rate, 32.0f, 25.0f, sc.seed); }
    void reset() override { sc.reset(); }
    int latency() const override { return sc.latency(); }
    float tick (float x, ErrorModel& em) override { sc.hashGain = 1.3f * std::pow (std::max (0.5f, em.ber / 0.0081f), 1.6f); return 1.1f * sc.tick (x, [&em] { return em.mask (32) != 0; }); }   // makeup for the incoherent overlap
};

//==============================================================================
// SP-1200 style: 12-bit converter with companded-like noise floor
struct Sp1200 : Codec
{
    Rng rng { 99u };
    float tick (float x, ErrorModel& em) override
    {
        const float v = clampf (x, -1.0f, 1.0f) + rng.bi() * 0.0004f;
        int q = (int) std::lrintf (v * 2047.0f);
        q ^= (int) em.mask (12);
        q = (q << 20) >> 20;   // sign-extend 12 bit
        return (float) q / 2047.0f;
    }
};

//==============================================================================
// MP3-era spectral coder (STFT, band scale-factors, coarse quantisation, birdies, scalefactor errors)
struct Mp3Era : Codec
{
    static constexpr int N = 1024, H = 512;
    FFT fft;
    std::vector<float> win, inbuf, olabuf, outq, re, im;
    int pos = 0;
    Rng rng { 31337u };
    Mp3Era()
    {
        fft.init (N); win.resize (N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = std::sin (kPi * ((float) i + 0.5f) / N);
        inbuf.assign (N, 0.0f); olabuf.assign (N + H, 0.0f); outq.assign (H, 0.0f); re.assign (N, 0.0f); im.assign (N, 0.0f);
    }
    int latency() const override { return N; }
    void reset() override { std::fill (inbuf.begin(), inbuf.end(), 0.0f); std::fill (olabuf.begin(), olabuf.end(), 0.0f); std::fill (outq.begin(), outq.end(), 0.0f); pos = 0; }
    float tick (float x, ErrorModel& em) override
    {
        const float y = outq[(size_t) pos];
        inbuf[(size_t) (N - H + pos)] = x;
        if (++pos >= H) { process (em); pos = 0; }
        return y;
    }
    void process (ErrorModel& em)
    {
        for (int i = 0; i < N; ++i) { re[(size_t) i] = inbuf[(size_t) i] * win[(size_t) i]; im[(size_t) i] = 0.0f; }
        fft.run (re.data(), im.data(), false);
        static const int edges[] = { 0, 4, 8, 12, 16, 20, 24, 30, 36, 44, 52, 62, 74, 90, 110, 134, 162, 196, 238, 288, 342, 418, 513 };
        const int nb = (int) (sizeof (edges) / sizeof (int)) - 1;
        const int cutoffBin = 400;   // ~ 16 kbps band-limit feel
        for (int b = 0; b < nb; ++b)
        {
            const int lo = edges[b], hi = edges[b + 1];
            float en = 0; for (int k = lo; k < hi; ++k) en += re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k];
            float rms = std::sqrt (en / (float) (hi - lo)) + 1.0e-6f;
            int sf = (int) std::lrintf (clampf (2.0f * std::log2 (rms) + 24.0f, 0.0f, 63.0f));
            sf ^= (int) em.mask (6); sf = std::max (0, std::min (63, sf));
            const float rq = std::pow (2.0f, ((float) sf - 24.0f) * 0.5f);
            const float step = rq * 0.85f;
            for (int k = lo; k < hi; ++k)
            {
                if (k > cutoffBin) { re[(size_t) k] = im[(size_t) k] = 0; continue; }
                int qr = (int) std::lrintf (clampf (re[(size_t) k] / step, -7.0f, 7.0f));
                int qi = (int) std::lrintf (clampf (im[(size_t) k] / step, -7.0f, 7.0f));
                if (em.ber > 1.0e-9f) { qr ^= (int) em.mask (3); qi ^= (int) em.mask (3); qr = std::max (-8, std::min (8, qr)); qi = std::max (-8, std::min (8, qi)); }
                else { em.bitsTotal += 8; }
                re[(size_t) k] = (float) qr * step; im[(size_t) k] = (float) qi * step;
            }
        }
        // restore Hermitian symmetry
        for (int k = 1; k < N / 2; ++k) { re[(size_t) (N - k)] = re[(size_t) k]; im[(size_t) (N - k)] = -im[(size_t) k]; }
        im[0] = 0; im[N / 2] = 0;
        fft.run (re.data(), im.data(), true);
        for (int i = 0; i < N; ++i) olabuf[(size_t) i] += re[(size_t) i] * win[(size_t) i];
        for (int i = 0; i < H; ++i) outq[(size_t) i] = olabuf[(size_t) i];
        for (int i = 0; i < N; ++i) olabuf[(size_t) i] = olabuf[(size_t) (i + H)];
        for (int i = N; i < N + H; ++i) olabuf[(size_t) i] = 0;
        for (int i = 0; i < N - H; ++i) inbuf[(size_t) i] = inbuf[(size_t) (i + H)];
    }
};

//==============================================================================
// VoIP: mu-law packets, packet-loss concealment (repeat + fade), jitter slips
struct Voip : Codec
{
    int P = 320, pos = 0, lostRun = 0;
    std::vector<float> cur, outq, last;
    MuLaw mu;
    Rng rng { 2024u };
    Voip() { cur.assign (2048, 0); outq.assign (2048, 0); last.assign (2048, 0); }
    void prepare (float fs) override { P = std::min (2000, std::max (64, (int) std::lrintf (0.02f * fs))); reset(); }
    void reset() override { pos = 0; lostRun = 0; std::fill (cur.begin(), cur.end(), 0.0f); std::fill (outq.begin(), outq.end(), 0.0f); std::fill (last.begin(), last.end(), 0.0f); }
    int latency() const override { return P; }
    float tick (float x, ErrorModel& em) override
    {
        const float y = outq[(size_t) pos];
        cur[(size_t) pos] = x;
        if (++pos >= P)
        {
            pos = 0;
            if (em.packetLost (P * 8, 30.0f))
            {
                ++lostRun;
                const float g = std::pow (0.6f, (float) lostRun);
                for (int i = 0; i < P; ++i) outq[(size_t) i] = last[(size_t) i] * g;
            }
            else
            {
                lostRun = 0;
                ErrorModel clean; clean.ber = 0;
                for (int i = 0; i < P; ++i) { outq[(size_t) i] = mu.tick (cur[(size_t) i], clean); last[(size_t) i] = outq[(size_t) i]; }
            }
        }
        return y;
    }
};


//==============================================================================
// ---- Reference codecs (bit-exact implementations; bit errors are applied to the real encoded bitstream) ----

// ITU-T G.726 / G.723 ADPCM: 16, 24, 32 and 40 kbit/s (2..5 bits per sample), Sun reference implementation.
struct G726Ref : Codec
{
    void* st[4] {};
    int bits = 4;
    G726Ref() { for (int i = 0; i < 4; ++i) st[i] = ref::g726New (i + 2); }
    ~G726Ref() override { for (auto* p : st) ref::g726Free (p); }
    void setBits (int b) override { bits = (int) clampf ((float) b, 2.0f, 5.0f); }
    void reset() override { for (auto* p : st) ref::g726Reset (p); }
    float tick (float x, ErrorModel& em) override
    {
        void* s = st[bits - 2];
        const int pcm = (int) std::lrintf (clampf (x, -1.0f, 1.0f) * 32767.0f);
        int code = ref::g726Encode (s, pcm);
        code ^= (int) em.mask (bits);
        code &= (1 << bits) - 1;
        return (float) ref::g726Decode (s, code) * (1.0f / 32768.0f);
    }
};

// GSM 06.10 full-rate (RPE-LTP), libgsm. 160 samples <-> 260 bits.
struct GsmRef : Codec
{
    void* h = nullptr;
    int pos = 0;
    int16_t in[160] {}, out[160] {}, last[160] {};
    uint8_t frameBytes[33] {};
    int lostRun = 0;
    GsmRef() { h = ref::gsmNew(); }
    ~GsmRef() override { ref::gsmFree (h); }
    int latency() const override { return 160; }
    void reset() override { ref::gsmReset (h); pos = 0; lostRun = 0; std::memset (in, 0, sizeof in); std::memset (out, 0, sizeof out); std::memset (last, 0, sizeof last); }
    float tick (float x, ErrorModel& em) override
    {
        const float y = (float) out[pos] * (1.0f / 32768.0f);
        in[pos] = (int16_t) std::lrintf (clampf (x, -1.0f, 1.0f) * 32767.0f);
        if (++pos >= 160) { pos = 0; frame (em); }
        return y;
    }
    void frame (ErrorModel& em)
    {
        ref::gsmEncode (h, in, frameBytes);
        // flip bits of the 260 payload bits (the 4-bit signature nibble is not transmitted)
        for (int b = 0; b < 33; ++b)
        {
            const int n = b == 0 ? 4 : 8;
            frameBytes[b] ^= (uint8_t) em.mask (n);
        }
        if (ref::gsmDecode (h, frameBytes, out)) { std::memcpy (last, out, sizeof out); lostRun = 0; }
        else { ++lostRun; const float g = std::pow (0.5f, (float) lostRun); for (int i = 0; i < 160; ++i) out[i] = (int16_t) ((float) last[i] * g); }
    }
};

// LPC-10 (FS-1015, 2400 bit/s): 180 samples <-> 54 bits, reference vocoder.
struct Lpc10Ref : Codec
{
    void* enc = nullptr; void* dec = nullptr;
    int pos = 0;
    float in[180] {}, out[180] {};
    // Measured on the original's V.22BIS render: much more bass and fewer upper mids than the bare LPC-10 synthesiser gives on music
    Biquad eqLo, eqHi, eqMid;
    Lpc10Ref() { enc = ref::lpc10EncNew(); dec = ref::lpc10DecNew(); eqLo.lowShelf (8000.0f, 90.0f, 28.0f); eqHi.highShelf (8000.0f, 700.0f, -5.0f); eqMid.peaking (8000.0f, 1000.0f, 1.0f, -2.5f); }
    ~Lpc10Ref() override { ref::lpc10EncFree (enc); ref::lpc10DecFree (dec); }
    int latency() const override { return 880; }   // look-ahead of the reference analyser + synthesis delay (measured against the dry signal)
    void reset() override { ref::lpc10EncReset (enc); ref::lpc10DecReset (dec); eqLo.reset(); eqHi.reset(); eqMid.reset(); pos = 0; std::memset (in, 0, sizeof in); std::memset (out, 0, sizeof out); }
    float tick (float x, ErrorModel& em) override
    {
        const float y = out[pos];
        in[pos] = clampf (x, -1.0f, 1.0f);
        if (++pos >= 180) { pos = 0; frame (em); }
        return y;
    }
    void frame (ErrorModel& em)
    {
        int32_t bits[54];
        ref::lpc10Encode (enc, in, bits);
        uint32_t m0 = em.mask (27), m1 = em.mask (27);
        for (int i = 0; i < 27; ++i) { bits[i] ^= (int32_t) ((m0 >> i) & 1u); bits[27 + i] ^= (int32_t) ((m1 >> i) & 1u); }
        ref::lpc10Decode (dec, bits, out);
        for (auto& v : out) v = softClip (eqMid.tick (eqHi.tick (eqLo.tick (sanitize (v)))) * 1.7f);   // the reference synthesiser is quiet on music: makeup gain
    }
};

//==============================================================================
inline std::unique_ptr<Codec> makeCodec (int id)
{
    switch (id)
    {
        case kLpc10:       return std::make_unique<Lpc10Ref>();
        case kG726:        return std::make_unique<G726Ref>();
        case kCvsd:        return std::make_unique<Cvsd>();
        case kSpeakSpell:  return std::make_unique<LpcVocoder> (LpcVocoder::SpeakSpell);
        case kSam:         return std::make_unique<LpcVocoder> (LpcVocoder::Sam);
        case kOki:         return std::make_unique<OkiAdpcm>();
        case kMuLaw:       return std::make_unique<MuLaw>();
        case kSp1200:      return std::make_unique<Sp1200>();
        case kFaxT4:       return std::make_unique<FaxT4>();
        case kRa144:       return std::make_unique<RpeLpc> (10, 225, 4, 2, 5, 1.6f);
        case kCdPcm:       return std::make_unique<Pcm16>();
        case kGsm:         return std::make_unique<GsmRef>();
        case kMp3:         return std::make_unique<Mp3Era>();
        case kVoip:        return std::make_unique<Voip>();
        default:           return std::make_unique<Pcm16>();
    }
}

// sample-rate forced by a codec (0 = use engine rate)
inline float codecForcedRate (int id)
{
    switch (id)
    {
        case kSp1200: return 26040.0f;
        case kFaxT4:  return 24000.0f;
        case kRa144:  return 11025.0f;
        case kMp3:    return 22050.0f;
        case kVoip:   return 16000.0f;
        case kCdPcm:  return 44100.0f;
        default:      return 0.0f;
    }
}
} // namespace natcom
