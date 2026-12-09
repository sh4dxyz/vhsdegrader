// Offline DSP test: renders synthetic material through every engine/codec, checks sanity, writes WAVs.
// Build:  zig c++ -O2 -std=c++17 -o dsp_test tests/dsp_test.cpp   (or any C++17 compiler)
#include "../Source/DSP/Engine.h"
#include <cstdio>
#include <cstdlib>
#include <string>
using namespace natcom;

static void writeWav (const std::string& path, const std::vector<float>& l, const std::vector<float>& r, int sr)
{
    FILE* f = fopen (path.c_str(), "wb"); if (!f) return;
    const uint32_t n = (uint32_t) l.size(), dataBytes = n * 4, riff = 36 + dataBytes, fmtLen = 16, byteRate = (uint32_t) sr * 4;
    const uint16_t pcm = 1, ch = 2, align = 4, bits = 16; const uint32_t srr = (uint32_t) sr;
    fwrite ("RIFF", 1, 4, f); fwrite (&riff, 4, 1, f); fwrite ("WAVEfmt ", 1, 8, f); fwrite (&fmtLen, 4, 1, f);
    fwrite (&pcm, 2, 1, f); fwrite (&ch, 2, 1, f); fwrite (&srr, 4, 1, f); fwrite (&byteRate, 4, 1, f); fwrite (&align, 2, 1, f); fwrite (&bits, 2, 1, f);
    fwrite ("data", 1, 4, f); fwrite (&dataBytes, 4, 1, f);
    for (uint32_t i = 0; i < n; ++i)
    {
        int16_t a = (int16_t) std::lrintf (clampf (l[i], -1, 1) * 32767), b = (int16_t) std::lrintf (clampf (r[i], -1, 1) * 32767);
        fwrite (&a, 2, 1, f); fwrite (&b, 2, 1, f);
    }
    fclose (f);
}

struct Source
{
    static void voice (std::vector<float>& o, int sr, float seconds, float f0, uint32_t seed)
    {
        Rng rng (seed); const int n = (int) (seconds * sr); o.assign ((size_t) n, 0.0f);
        Biquad f1, f2, f3; f1.bandpass ((float) sr, 650, 6); f2.bandpass ((float) sr, 1100, 8); f3.bandpass ((float) sr, 2600, 10);
        float ph = 0;
        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / (float) sr;
            const float syll = std::max (0.0f, std::sin (kTwoPi * 3.2f * t)); const float env = syll * syll;
            const float f = f0 * (1.0f + 0.02f * std::sin (kTwoPi * 5.0f * t) + 0.1f * std::sin (kTwoPi * 0.7f * t));
            ph += f / (float) sr; if (ph >= 1) ph -= 1;
            const float glot = ph < 0.4f ? std::sin (kPi * ph / 0.4f) : 0.0f;
            const float v = glot * 2.0f - 0.6f + rng.gauss() * 0.02f;
            o[(size_t) i] = (f1.tick (v) * 3.0f + f2.tick (v) * 2.0f + f3.tick (v) * 1.5f) * env * 0.5f;
        }
    }
    static void drums (std::vector<float>& o, int sr, float seconds, uint32_t seed)
    {
        Rng rng (seed); const int n = (int) (seconds * sr); o.assign ((size_t) n, 0.0f);
        const float beat = 60.0f / 100.0f;
        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / (float) sr; const float bt = std::fmod (t, beat * 4.0f);
            float v = 0;
            for (int k = 0; k < 4; ++k)
            {
                const float tk = bt - beat * (float) k; if (tk < 0 || tk > 0.4f) continue;
                if (k == 0 || k == 2) { const float fr = 50 + 120 * std::exp (-tk * 30.0f); v += std::sin (kTwoPi * fr * tk) * std::exp (-tk * 9.0f) * 0.9f; }
                if (k == 1 || k == 3) v += (rng.bi() * 0.5f + std::sin (kTwoPi * 190 * tk) * 0.5f) * std::exp (-tk * 22.0f) * 0.7f;
            }
            const float th = std::fmod (t, beat * 0.5f); v += rng.bi() * std::exp (-th * 70.0f) * 0.25f;
            o[(size_t) i] = v;
        }
    }
    static void synth (std::vector<float>& o, int sr, float seconds)
    {
        const int n = (int) (seconds * sr); o.assign ((size_t) n, 0.0f);
        const float notes[4] = { 220.0f, 277.18f, 329.63f, 440.0f }; float ph[4] = {};
        for (int i = 0; i < n; ++i)
        {
            float v = 0; const float t = (float) i / (float) sr; const int seg = ((int) (t / 1.0f)) & 3;
            for (int k = 0; k < 4; ++k) { const float f = notes[(k + seg) & 3] * (1.0f + 0.003f * (float) k); ph[k] += f / (float) sr; if (ph[k] >= 1) ph[k] -= 1; v += (ph[k] * 2 - 1) * 0.12f; }
            o[(size_t) i] = v * (0.6f + 0.4f * std::sin (kTwoPi * 0.5f * t));
        }
    }
};

struct Spec
{
    static void report (const char* tag, const std::vector<float>& x, int sr)
    {
        const int N = 4096; FFT fft; fft.init (N); std::vector<double> ps (N / 2 + 1, 0.0); std::vector<float> re (N), im (N);
        for (size_t s0 = (size_t) sr; s0 + N <= x.size(); s0 += N / 2)
        {
            for (int i = 0; i < N; ++i) { re[(size_t) i] = x[s0 + (size_t) i] * (0.5f - 0.5f * std::cos (kTwoPi * i / N)); im[(size_t) i] = 0; }
            fft.run (re.data(), im.data(), false);
            for (int k = 0; k <= N / 2; ++k) ps[(size_t) k] += re[(size_t) k] * re[(size_t) k] + im[(size_t) k] * im[(size_t) k];
        }
        double tot = 1e-30; for (auto v : ps) tot += v;
        const double edges[] = { 50, 100, 160, 250, 400, 630, 1000, 1600, 2500, 4000, 6300, 10000, 16000, 22000 };
        double e = 0, pk = 0; for (float v : x) { e += (double) v * v; pk = std::max (pk, (double) std::fabs (v)); }
        printf ("%-26s rms=%6.1f pk=%6.1f |", tag, 20 * std::log10 (std::sqrt (e / x.size()) + 1e-12), 20 * std::log10 (pk + 1e-12));
        for (int b = 0; b < 13; ++b)
        {
            double s = 0; for (int k = 0; k <= N / 2; ++k) { const double fr = (double) k * sr / N; if (fr >= edges[b] && fr < edges[b + 1]) s += ps[(size_t) k]; }
            printf ("%4.0f", 10 * std::log10 (s / tot + 1e-12));
        }
        printf ("\n");
    }
};

static bool finiteOK (const std::vector<float>& v, float lim) { for (float x : v) if (!std::isfinite (x) || std::fabs (x) > lim) return false; return true; }

static void render (Engine& eng, Params p, const std::vector<float>& in, int sr, std::vector<float>& L, std::vector<float>& R, int blk = 512)
{
    L = in; R = in; for (size_t i = 0; i < R.size(); ++i) R[i] *= 0.9f;
    HostInfo h; h.bpm = 100;
    for (size_t i = 0; i < L.size(); i += (size_t) blk) { const int n = (int) std::min ((size_t) blk, L.size() - i); eng.process (L.data() + i, R.data() + i, n, p, h); }
    (void) sr;
}

int main (int argc, char** argv)
{
    const std::string outDir = argc > 1 ? argv[1] : "."; const int sr = argc > 2 ? atoi (argv[2]) : 44100;
    std::vector<float> voice, drums, synth;
    Source::voice (voice, sr, 8.0f, 120.0f, 1); Source::drums (drums, sr, 8.0f, 2); Source::synth (synth, sr, 8.0f);
    std::vector<float> mix (voice.size());
    for (size_t i = 0; i < mix.size(); ++i) mix[i] = 0.6f * voice[i] + 0.5f * drums[i] + 0.5f * synth[i];
    printf ("%-26s %-18s |  50 100 160 250 400 630  1k 1.6k 2.5k  4k 6.3k 10k 16k (dB rel total)\n", "case", "levels(dBFS)");
    Spec::report ("INPUT mix", mix, sr);
    int failures = 0;
    // --- reference codecs: round-trip SNR on the synthetic voice (delay-aligned)
    {
        std::vector<float> v8; { std::vector<float> tmp; Source::voice (tmp, 8000, 6.0f, 120.0f, 5); v8 = tmp; }
        struct Case { const char* name; std::unique_ptr<Codec> c; double minSnr; };
        std::vector<Case> cases;
        for (int b = 2; b <= 5; ++b) { auto c = std::make_unique<G726Ref>(); c->setBits (b); static char nm[4][32]; snprintf (nm[b - 2], 32, "G.726 %d-bit (%dk)", b, b * 8); cases.push_back ({ nm[b - 2], std::move (c), b == 2 ? 6.0 : (b == 3 ? 12.0 : 18.0) }); }
        cases.push_back ({ "GSM 06.10", std::make_unique<GsmRef>(), 3.0 });
        cases.push_back ({ "LPC-10 FS1015", std::make_unique<Lpc10Ref>(), -30.0 });
        cases.push_back ({ "MU-LAW", std::make_unique<MuLaw>(), 30.0 });
        for (auto& cs : cases)
        {
            ErrorModel em; em.ber = 0; std::vector<float> y (v8.size());
            for (size_t i = 0; i < v8.size(); ++i) y[i] = cs.c->tick (v8[i], em);
            double best = -99; int bestLag = 0;
            for (int lag = 0; lag < 400; lag += 1)
            {
                double sig = 1e-12, err = 1e-12;
                for (size_t i = 4000; i + (size_t) lag < v8.size() - 100; ++i) { const double a = v8[i], b2 = y[i + (size_t) lag]; sig += a * a; err += (a - b2) * (a - b2); }
                const double snr = 10 * std::log10 (sig / err); if (snr > best) { best = snr; bestLag = lag; }
            }
            printf ("ref codec %-20s lag=%3d  SNR=%5.1f dB %s\n", cs.name, bestLag, best, best >= cs.minSnr ? "ok" : "!! too low");
            if (best < cs.minSnr) ++failures;
        }
    }
    Engine eng; eng.prepare (sr);
    std::vector<float> L, R;

    // --- every engine with default params
    for (int e = 0; e < kNumEngines; ++e)
    {
        Params p; p.engine = e; p.vapor = 0.0f; eng.prepare (sr);
        render (eng, p, mix, sr, L, R);
        std::string tag = std::string ("engine ") + engineInfo (e).name;
        Spec::report (tag.c_str(), L, sr);
        if (!finiteOK (L, 4.0f) || !finiteOK (R, 4.0f)) { printf ("  !! non-finite/huge output\n"); ++failures; }
        writeWav (outDir + "/engine_" + std::to_string (e) + "_" + engineInfo (e).name + ".wav", L, R, sr);
    }
    // --- every codec on the V.34 engine, and with errors
    for (int c = 1; c < kNumCodecs; ++c)
    {
        for (int pass = 0; pass < 2; ++pass)
        {
            Params p; p.engine = kDirect; p.codec = c; p.bitErr = pass ? 0.6f : 0.0f; p.vapor = 0; p.qamAny = false; p.connection = 1.0f; p.noise = 0; eng.prepare (sr);
            render (eng, p, voice, sr, L, R);
            char tag[64]; snprintf (tag, sizeof tag, "codec %d%s", c, pass ? " +errors" : "");
            Spec::report (tag, L, sr);
            if (!finiteOK (L, 6.0f) || !finiteOK (R, 6.0f)) { printf ("  !! non-finite/huge output\n"); ++failures; }
        }
    }
    // --- stress: random parameter sweeps in odd block sizes
    {
        Rng r (4242); eng.prepare (sr);
        L = mix; R = mix; HostInfo h; h.bpm = 133; h.hasPpq = true; h.playing = true;
        size_t i = 0; const int sizes[] = { 1, 7, 64, 333, 1024, 4096 };
        while (i + 4096 < L.size())
        {
            Params p;
            p.engine = (int) (r.uni() * kNumEngines) % kNumEngines; p.codec = (int) (r.uni() * kNumCodecs) % kNumCodecs; p.order = (int) (r.uni() * 6) % 6;
            p.noise = r.uni(); p.bitErr = r.uni(); p.snap = r.uni(); p.baud = r.uni(); p.rotate = r.bi(); p.connection = r.uni(); p.mix = r.uni();
            p.speed = 300.0f + r.uni() * 53000.0f; p.sync = r.uni() < 0.5f; p.syncDiv = (int) (r.uni() * 6) % 6; p.chance = r.uni(); p.action = (int) (r.uni() * 4) % 4;
            p.hiss = r.uni(); p.impulse = r.uni(); p.echo = r.uni(); p.echoCxl = r.uni(); p.drift = r.bi() * 40; p.jitter = r.uni(); p.clockPpm = r.bi() * 2000; p.weather = r.uni(); p.wxSpeed = r.uni();
            p.dubs = 1 + (int) (r.uni() * 4) % 4; p.freeze = r.uni(); p.hold = r.uni() < 0.2f; p.drop = r.uni() < 0.1f; p.retrain = r.uni() < 0.1f; p.monitor = r.uni() < 0.2f ? r.uni() : 0;
            p.lowKeep = r.uni() < 0.5f ? 40 + r.uni() * 300 : 0; p.loHz = r.uni() < 0.5f ? 20 : 100 + r.uni() * 1000; p.hiHz = r.uni() < 0.5f ? 20000 : 2000 + r.uni() * 8000;
            p.phone = r.uni() < 0.3f; p.tone = r.bi(); p.width = r.uni() * 2; p.vapor = r.uni(); p.punch = r.uni(); p.conceal = (int) (r.uni() * 4) % 4; p.adpcmBits = 2 + (int) (r.uni() * 4) % 4;
            const int n = sizes[(int) (r.uni() * 6) % 6];
            eng.process (L.data() + i, R.data() + i, n, p, h); h.ppq += n * 133.0 / 60.0 / sr; i += (size_t) n;
        }
        if (!finiteOK (L, 8.0f) || !finiteOK (R, 8.0f)) { printf ("stress: !! non-finite/huge output\n"); ++failures; } else printf ("stress: ok (%zu samples)\n", i);
    }
    // --- default 'vapor' preset render with all sources
    {
        Params p; p.engine = kV32bis; eng.prepare (sr);
        render (eng, p, mix, sr, L, R);
        Spec::report ("DEFAULT (vapor 55%)", L, sr);
        writeWav (outDir + "/default_mix.wav", L, R, sr);
        render (eng, p, voice, sr, L, R); writeWav (outDir + "/default_voice.wav", L, R, sr);
        render (eng, p, drums, sr, L, R); writeWav (outDir + "/default_drums.wav", L, R, sr);
        Params q = p; q.engine = kV34; q.connection = 0.55f; q.weather = 0.6f; q.bitErr = 0.4f; render (eng, q, drums, sr, L, R); writeWav (outDir + "/v34_bad_line_drums.wav", L, R, sr);
        // retrain test
        Params r2 = p; r2.retrain = false; eng.prepare (sr);
        L = mix; R = mix; HostInfo h; size_t i = 0; bool fired = false;
        while (i + 512 <= L.size()) { r2.retrain = (i > (size_t) sr * 3 && !fired); if (r2.retrain) fired = true; if (i > (size_t) sr * 3 + 4096) r2.retrain = false; eng.process (L.data() + i, R.data() + i, 512, r2, h); i += 512; }
        writeWav (outDir + "/retrain_demo.wav", L, R, sr);
        printf ("telemetry: snr=%.1f ber=%.2e evm=%.3f baud=%.0f state=%d retrains=%u latency=%.1fms\n", eng.tele.snr.load(), eng.tele.ber.load(), eng.tele.evm.load(), eng.tele.baud.load(), eng.tele.state.load(), eng.tele.retrains.load(), eng.tele.latencyMs.load());
    }
    printf ("%s (%d failures)\n", failures ? "FAILED" : "ALL OK", failures);
    return failures ? 1 : 0;
}
